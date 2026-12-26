#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES)

#include <algorithm>
#include <climits>
#include <cmath>
#include <exception>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/color_loader.h"
#include "domains/systems/debug.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/options.h"
#include "domains/systems/translations.h"
#include "game.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/game_ui.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/font_loader.h"
#include "legacy_frontends/sdl/smooth_camera.h"
#include "sim/session/sim_ui_marshal_port.h"
#if defined(SDL_SOUND)
    #include "legacy_frontends/audio/sdlsound.h"
#endif

#if defined(_WIN32)
    #if 1 // HACK: Hack to prevent reordering of #include "platform_win.h" by IWYU
        #include "domains/systems/platform_win.h"
    #endif
#endif

using namespace sdltiles_shared;

namespace
{

void prewarm_untextured_geometry_pipelines( const SDL_Renderer_Ptr &target_renderer )
{
    if( !target_renderer || IsRendererSoftware( target_renderer ) ||
        renderer_coordinator.should_abort_frame() ) {
        return;
    }
    SDL_Texture_Ptr warmup_target = CreateTexture( target_renderer, SDL_PIXELFORMAT_RGBA32,
                                    SDL_TEXTUREACCESS_TARGET, 4, 4 );
    if( !warmup_target ) {
        return;
    }
    scoped_render_target target_scope( target_renderer, warmup_target.get(),
                                       shared_variant_pass_or_null() );
    if( !target_scope.is_valid() ) {
        drain_renderer_recovery();
        return;
    }
    SDL_BlendMode prior_blend = SDL_BLENDMODE_NONE;
    GetRenderDrawBlendMode( target_renderer, prior_blend );
    on_out_of_scope restore_blend( [&target_renderer, prior_blend]() {
        SetRenderDrawBlendMode( target_renderer, prior_blend );
    } );
    quad_batch batch;
    batch.append_quad( 0.0f, 0.0f, 1.0f, 1.0f, SDL_FColor{ 0.0f, 0.0f, 0.0f, 1.0f } );
    for( const SDL_BlendMode mode : {
             SDL_BLENDMODE_NONE, SDL_BLENDMODE_BLEND
         } ) {
        SetRenderDrawBlendMode( target_renderer, mode );
        render_quad_batch( target_renderer, batch );
    }
    SDL_FlushRenderer( target_renderer.get() );
    if( !target_scope.restore() ) {
        drain_renderer_recovery();
    }
}

std::vector<std::string> collect_ui_non_ascii_glyphs()
{
    static constexpr std::size_t kMaxPrewarmGlyphs = 256U;
    const std::vector<std::string> labels = {
        _( "Weight" ), _( "Moves" ), _( "Health" ), _( "Focus" ), _( "Stamina" ),
        _( "Safe" ), _( "Weather" ), _( "Wind" ), _( "Sound" ), _( "Speed" ),
        _( "Hunger" ), _( "Thirst" ), _( "Fatigue" ), _( "Weariness" ), _( "Pain" ),
        _( "Morale" ), _( "Head" ), _( "Torso" ), _( "L Arm" ), _( "R Arm" ),
        _( "L Leg" ), _( "R Leg" ), _( "Power" ), _( "Turn" ), _( "Time" ),
        _( "Temp" ), _( "Light" ), _( "Vehicle" ), _( "Fuel" ), _( "Battery" ),
        _( "North" ), _( "South" ), _( "East" ), _( "West" ), _( "Press ? for help" )
    };
    std::unordered_set<std::string> seen;
    std::vector<std::string> out;
    out.reserve( 128U );
    for( const std::string &label : labels ) {
        std::size_t i = 0;
        while( i < label.size() && out.size() < kMaxPrewarmGlyphs ) {
            const unsigned char lead = static_cast<unsigned char>( label[i] );
            const std::size_t len = ( lead < 0x80U ) ? 1U :
                                    ( ( lead & 0xE0U ) == 0xC0U ) ? 2U :
                                    ( ( lead & 0xF0U ) == 0xE0U ) ? 3U :
                                    ( ( lead & 0xF8U ) == 0xF0U ) ? 4U : 1U;
            if( len > 1U && i + len <= label.size() ) {
                std::string glyph = label.substr( i, len );
                if( seen.insert( glyph ).second ) {
                    out.push_back( std::move( glyph ) );
                }
            }
            i += len;
        }
        if( out.size() >= kMaxPrewarmGlyphs ) {
            break;
        }
    }
    return out;
}

void prewarm_all_fonts( const SDL_Renderer_Ptr &target_renderer )
{
    if( !target_renderer ) {
        return;
    }
    const std::vector<std::string> ui_glyphs = collect_ui_non_ascii_glyphs();
    std::unordered_set<Font *> warmed;
    for( const Font_Ptr *const fp : {
             &font, &gui_font, &map_font, &overmap_font
         } ) {
        if( fp == nullptr || !*fp ) {
            continue;
        }
        Font *const raw = fp->get();
        if( !warmed.insert( raw ).second ) {
            continue;
        }
        raw->prewarm_ascii( target_renderer );
        if( !ui_glyphs.empty() ) {
            raw->prewarm_glyphs( target_renderer, ui_glyphs );
        }
    }
}

} // namespace

void sdltiles_shared::prewarm_renderer_resources()
{
    if( test_mode || !renderer ) {
        return;
    }
    if( tilecontext ) {
        tilecontext->prewarm_smooth_lighting();
    }
    prewarm_all_fonts( renderer );
    prewarm_untextured_geometry_pipelines( renderer );
}

namespace
{

#if !defined(__ANDROID__)
void probe_max_display_dims( int &max_width, int &max_height )
{
    const int current_display_id = std::stoi( get_option<std::string>( "DISPLAY" ) );
    SDL_DisplayMode current_display;
    if( !GetDesktopDisplayMode( current_display_id, &current_display ) ) {
        dbg( D_WARNING ) << "Failed to get current Display Mode, assuming infinite display size.";
        max_width = INT_MAX;
        max_height = INT_MAX;
        return;
    }
    if( get_option<std::string>( "FULLSCREEN" ) == "no" ) {
        SDL_Window_Ptr test_window = CreateGameWindow(
                                         "test_window", current_display_id,
                                         EVEN_MINIMUM_TERM_WIDTH * fontwidth,
                                         EVEN_MINIMUM_TERM_HEIGHT * fontheight,
                                         CATA_WINDOW_RESIZABLE | CATA_WINDOW_HIGH_DPI | CATA_WINDOW_MAXIMIZED );
        printErrorIf( !SDL_SyncWindow( test_window.get() ), "Maximized size probe did not settle" );
        GetWindowSizeInPixels( test_window.get(), &max_width, &max_height );
        test_window.reset();
        SDL_QuitSubSystem( SDL_INIT_VIDEO );
        SDL_InitSubSystem( SDL_INIT_VIDEO );
    } else {
        max_width = current_display.w;
        max_height = current_display.h;
    }
}

void init_term_size_and_scaling_factor()
{
    scaling_factor = 1;
    point terminal( get_option<int>( "TERMINAL_X" ), get_option<int>( "TERMINAL_Y" ) );
    const std::string sf_opt = get_option<std::string>( "SCALING_FACTOR" );
    if( sf_opt == "2" ) {
        scaling_factor = 2;
    } else if( sf_opt == "4" ) {
        scaling_factor = 4;
    }
    if( scaling_factor > 1 ) {
        int max_width = 0;
        int max_height = 0;
        probe_max_display_dims( max_width, max_height );
        if( terminal.x * fontwidth > max_width ||
            EVEN_MINIMUM_TERM_WIDTH * fontwidth * scaling_factor > max_width ) {
            if( EVEN_MINIMUM_TERM_WIDTH * fontwidth * scaling_factor > max_width ) {
                dbg( D_WARNING ) << "SCALING_FACTOR set too high for display size, resetting to 1";
                scaling_factor = 1;
                terminal.x = max_width / fontwidth;
                terminal.y = max_height / fontheight;
                get_options().get_option( "SCALING_FACTOR" ).setValue( "1" );
            } else {
                terminal.x = max_width / fontwidth;
            }
        }
        if( terminal.y * fontheight > max_height ||
            EVEN_MINIMUM_TERM_HEIGHT * fontheight * scaling_factor > max_height ) {
            if( EVEN_MINIMUM_TERM_HEIGHT * fontheight * scaling_factor > max_height ) {
                dbg( D_WARNING ) << "SCALING_FACTOR set too high for display size, resetting to 1";
                scaling_factor = 1;
                terminal.x = max_width / fontwidth;
                terminal.y = max_height / fontheight;
                get_options().get_option( "SCALING_FACTOR" ).setValue( "1" );
            } else {
                terminal.y = max_height / fontheight;
            }
        }
        terminal.x -= terminal.x % scaling_factor;
        terminal.y -= terminal.y % scaling_factor;
        terminal.x = std::max( EVEN_MINIMUM_TERM_WIDTH * scaling_factor, terminal.x );
        terminal.y = std::max( EVEN_MINIMUM_TERM_HEIGHT * scaling_factor, terminal.y );
        get_options().get_option( "TERMINAL_X" ).setValue( terminal.x );
        get_options().get_option( "TERMINAL_Y" ).setValue( terminal.y );
        get_options().save();
    }
    TERMINAL_WIDTH = terminal.x / scaling_factor;
    TERMINAL_HEIGHT = terminal.y / scaling_factor;
}
#else
void init_term_size_and_scaling_factor()
{
    scaling_factor = 1;
    point terminal( get_option<int>( "TERMINAL_X" ), get_option<int>( "TERMINAL_Y" ) );
    TERMINAL_WIDTH = terminal.x / scaling_factor;
    TERMINAL_HEIGHT = terminal.y / scaling_factor;
}
#endif

void init_initial_tile_contexts()
{
    dbg( D_INFO ) << "Initializing SDL Tiles context";
    fartilecontext = std::make_shared<cata_tiles>( renderer, geometry, ts_cache );
    if( use_far_tiles ) {
        try {
            ui_adaptor dummy( ui_adaptor::disable_uis_below{} );
            fartilecontext->load_tileset( get_option<std::string>( "DISTANT_TILES" ),
                                          true, false, true, false );
        } catch( const std::exception &err ) {
            dbg( D_ERROR ) << "failed to check for tileset: " << err.what();
            use_far_tiles = false;
        }
    }
    closetilecontext = std::make_shared<cata_tiles>( renderer, geometry, ts_cache );
    try {
        ui_adaptor dummy( ui_adaptor::disable_uis_below{} );
        closetilecontext->load_tileset( get_option<std::string>( "TILES" ),
                                        true, false, true, false );
        store_tilecontext_safe( closetilecontext );
    } catch( const std::exception &err ) {
        dbg( D_ERROR ) << "failed to check for tileset: " << err.what();
        use_tiles = false;
    }
    overmap_tilecontext = std::make_unique<cata_tiles>( renderer, geometry, ts_cache );
    try {
        ui_adaptor dummy( ui_adaptor::disable_uis_below{} );
        overmap_tilecontext->load_tileset( get_option<std::string>( "OVERMAP_TILES" ),
                                           true, false, true, true );
    } catch( const std::exception &err ) {
        dbg( D_ERROR ) << "failed to check for overmap tileset: " << err.what();
        use_tiles = false;
    }
}

window_dimensions get_window_dimensions_impl( const catacurses::window &win,
        const point &pos, const point &size )
{
    window_dimensions dim;
    if( use_tiles && g && win == game_windows( *g ).w_terrain ) {
        dim.scaled_font_size.x = tilecontext->get_tile_width();
        dim.scaled_font_size.y = tilecontext->get_tile_height();
    } else if( map_font && g && win == game_windows( *g ).w_terrain ) {
        dim.scaled_font_size.x = map_font->width;
        dim.scaled_font_size.y = map_font->height;
    } else if( overmap_font && g && win == game_windows( *g ).w_overmap ) {
        if( use_tiles && use_tiles_overmap ) {
            dim.scaled_font_size.x = overmap_tilecontext->get_tile_width();
            dim.scaled_font_size.y = overmap_tilecontext->get_tile_height();
        } else {
            dim.scaled_font_size.x = overmap_font->width;
            dim.scaled_font_size.y = overmap_font->height;
        }
    } else {
        dim.scaled_font_size.x = fontwidth;
        dim.scaled_font_size.y = fontheight;
    }

    dim.scaled_font_size *= get_scaling_factor();

    if( win ) {
        cata_cursesport::WINDOW *const pwin = win.get<cata_cursesport::WINDOW>();
        dim.window_pos_cell = pwin->pos;
        dim.window_size_cell.x = pwin->width;
        dim.window_size_cell.y = pwin->height;
    } else {
        dim.window_pos_cell = pos;
        dim.window_size_cell = size;
    }

    dim.window_pos_pixel = point( dim.window_pos_cell.x * fontwidth,
                                  dim.window_pos_cell.y * fontheight );
    if( use_tiles && g && win == game_windows( *g ).w_terrain ) {
        dim.window_size_pixel.x = TERRAIN_WINDOW_TERM_WIDTH * fontwidth;
        dim.window_size_pixel.y = TERRAIN_WINDOW_TERM_HEIGHT * fontheight;
    } else if( use_tiles && use_tiles_overmap && g && win == game_windows( *g ).w_overmap ) {
        dim.window_size_pixel.x = OVERMAP_WINDOW_TERM_WIDTH * fontwidth;
        dim.window_size_pixel.y = OVERMAP_WINDOW_TERM_HEIGHT * fontheight;
    } else {
        dim.window_size_pixel.x = dim.window_size_cell.x * dim.scaled_font_size.x;
        dim.window_size_pixel.y = dim.window_size_cell.y * dim.scaled_font_size.y;
    }
    return dim;
}

int map_font_width()
{
    if( use_tiles && tilecontext ) {
        return tilecontext->get_tile_width();
    }
    const Font *f = map_font ? map_font.get() : font.get();
    if( !f ) {
        debugmsg( "map_font and font are both null in map_font_width" );
        return 1;
    }
    return f->width;
}

int map_font_height()
{
    if( use_tiles && tilecontext ) {
        return tilecontext->get_tile_height();
    }
    const Font *f = map_font ? map_font.get() : font.get();
    if( !f ) {
        debugmsg( "map_font and font are both null in map_font_height" );
        return 1;
    }
    return f->height;
}

int overmap_font_width()
{
    if( use_tiles && overmap_tilecontext && use_tiles_overmap ) {
        return overmap_tilecontext->get_tile_width();
    }
    const Font *f = overmap_font ? overmap_font.get() : font.get();
    if( !f ) {
        debugmsg( "overmap_font and font are both null in overmap_font_width" );
        return 1;
    }
    return f->width;
}

int overmap_font_height()
{
    if( use_tiles && overmap_tilecontext && use_tiles_overmap ) {
        return overmap_tilecontext->get_tile_height();
    }
    const Font *f = overmap_font ? overmap_font.get() : font.get();
    if( !f ) {
        debugmsg( "overmap_font and font are both null in overmap_font_height" );
        return 1;
    }
    return f->height;
}

} // namespace

namespace sdltiles_shared
{

bool apply_resize_layout( int w, int h )
{
    WindowWidth = w;
    WindowHeight = h;
    refresh_drawable_dims();
#if defined(__ANDROID__)
    const point terminal = get_android_terminal_size();
#else
    const point terminal = desktop_terminal_size();
#endif
    const bool terminal_changed = terminal.x != TERMINAL_WIDTH || terminal.y != TERMINAL_HEIGHT;
    if( terminal_changed ) {
        TERMINAL_WIDTH = terminal.x;
        TERMINAL_HEIGHT = terminal.y;
        catacurses::stdscr = catacurses::newwin( TERMINAL_HEIGHT, TERMINAL_WIDTH, point::zero );
    }
    return terminal_changed;
}

} // namespace sdltiles_shared

void resize_term( const int cell_w, const int cell_h )
{
#if defined(__ANDROID__)
    ( void )cell_w;
    ( void )cell_h;
    renderer_coordinator.notify_resize();
#else
    const point logical = window_size_for_pixels( point { cell_w *fontwidth * scaling_factor,
                          cell_h *fontheight *scaling_factor
                                                        } );
    SetWindowSize( sdltiles_shared::window.get(), logical.x, logical.y );
    renderer_coordinator.notify_resize();
#endif
}

void toggle_fullscreen_window()
{
#if defined(EMSCRIPTEN)
    return;
#endif
    static point restore_size = window_size_for_pixels( point {
        get_option<int>( "TERMINAL_X" ) * fontwidth * scaling_factor,
        get_option<int>( "TERMINAL_Y" ) * fontheight *scaling_factor
    } );

    if( fullscreen ) {
        if( !SetWindowFullscreen( sdltiles_shared::window.get(), FullscreenMode::windowed ) ) {
            printErrorIf( true, "SetWindowFullscreen(windowed) failed" );
            return;
        }
        RestoreWindow( sdltiles_shared::window.get() );
        SetWindowSize( sdltiles_shared::window.get(), restore_size.x, restore_size.y );
        const point minimum = window_size_for_pixels( point{ fontwidth *EVEN_MINIMUM_TERM_WIDTH * scaling_factor,
                              fontheight *EVEN_MINIMUM_TERM_HEIGHT * scaling_factor } );
        SetWindowMinimumSize( sdltiles_shared::window.get(), minimum.x, minimum.y );
    } else {
        restore_size = point{ WindowWidth, WindowHeight };
        if( !SetWindowFullscreen( sdltiles_shared::window.get(), FullscreenMode::fullscreen_desktop ) ) {
            printErrorIf( true, "SetWindowFullscreen(fullscreen_desktop) failed" );
            return;
        }
    }
    renderer_coordinator.notify_resize();
    fullscreen = !fullscreen;
}

int projected_window_width()
{
    return get_option<int>( "TERMINAL_X" ) * fontwidth;
}

int projected_window_height()
{
    return get_option<int>( "TERMINAL_Y" ) * fontheight;
}

void catacurses::init_interface()
{
    last_input = input_event();
    inputdelay = -1;

    InitSDL();

    get_options().init();
    get_options().load();
    set_language_from_options();

    font_loader fl;
    fl.load();
    fl.fontwidth = get_option<int>( "FONT_WIDTH" );
    fl.fontheight = get_option<int>( "FONT_HEIGHT" );
    fl.fontsize = get_option<int>( "FONT_SIZE" );
    fl.fontblending = get_option<bool>( "FONT_BLENDING" );
    fl.map_fontsize = get_option<int>( "MAP_FONT_SIZE" );
    fl.map_fontwidth = get_option<int>( "MAP_FONT_WIDTH" );
    fl.map_fontheight = get_option<int>( "MAP_FONT_HEIGHT" );
    fl.overmap_fontsize = get_option<int>( "OVERMAP_FONT_SIZE" );
    fl.overmap_fontwidth = get_option<int>( "OVERMAP_FONT_WIDTH" );
    fl.overmap_fontheight = get_option<int>( "OVERMAP_FONT_HEIGHT" );
    ::fontwidth = fl.fontwidth;
    ::fontheight = fl.fontheight;

    init_term_size_and_scaling_factor();
    WinCreate();
    refresh_mouse_config();
    init_initial_tile_contexts();

    color_loader<SDL_Color>().load( windowsPalette );
    init_colors();
#if defined(SDL_SOUND)
    if( sound_init_success ) {
        load_soundset();
    }
#endif

    font = std::make_unique<FontFallbackList>( renderer, pixel_format, fl.fontwidth, fl.fontheight,
            windowsPalette, fl.typeface, fl.fontsize, fl.fontblending );
    gui_font = std::make_unique<FontFallbackList>( renderer, pixel_format, fl.fontwidth, fl.fontheight,
               windowsPalette, fl.gui_typeface, fl.fontsize, fl.fontblending );
    map_font = std::make_unique<FontFallbackList>( renderer, pixel_format, fl.map_fontwidth,
               fl.map_fontheight, windowsPalette, fl.map_typeface, fl.map_fontsize, fl.fontblending );
    overmap_font = std::make_unique<FontFallbackList>( renderer, pixel_format, fl.overmap_fontwidth,
                   fl.overmap_fontheight, windowsPalette, fl.overmap_typeface, fl.overmap_fontsize, fl.fontblending );
    stdscr = newwin( get_terminal_height(), get_terminal_width(), point::zero );
    ccb::domains::systems::set_debug_ui_screen_ready( static_cast<bool>( stdscr ) );
    imclient->load_fonts( gui_font, font, windowsPalette, fl.gui_typeface, fl.typeface );
#if defined(__ANDROID__)
    preview_terminal_width = TERMINAL_WIDTH * fontwidth;
    preview_terminal_height = TERMINAL_HEIGHT * fontheight;
#endif
    renderer_coordinator.finish_bootstrap();
    drain_renderer_recovery();
}

void load_tileset()
{
    if( !tilecontext || !use_tiles ) {
        return;
    }
    closetilecontext->load_tileset( get_option<std::string>( "TILES" ),
                                    false, false, true, false );
    if( use_far_tiles ) {
        fartilecontext->load_tileset( get_option<std::string>( "DISTANT_TILES" ),
                                      false, false, true, false );
    }
    store_tilecontext_safe( closetilecontext );
    tilecontext->do_tile_loading_report();
    if( overmap_tilecontext ) {
        overmap_tilecontext->load_tileset( get_option<std::string>( "OVERMAP_TILES" ),
                                           false, false, true, true );
        overmap_tilecontext->do_tile_loading_report();
    }
    if( !test_mode ) {
        prewarm_renderer_resources();
    }
}

void catacurses::endwin()
{
    store_tilecontext_safe( nullptr );
    closetilecontext.reset();
    fartilecontext.reset();
    overmap_tilecontext.reset();
    font.reset();
    gui_font.reset();
    map_font.reset();
    overmap_font.reset();
    ui_manager::reset();
    WinDestroy();
}

template<>
SDL_Color color_loader<SDL_Color>::from_rgb( const int r, const int g, const int b )
{
    SDL_Color result;
    result.b = b;
    result.g = g;
    result.r = r;
    result.a = 0xFF;
    return result;
}

void rescale_tileset( int size )
{
    const cata_tiles *const prev_ctx = tilecontext.get();
    if( size <= pow( 2, get_option<int>( "SWAP_ZOOM" ) + 1 ) && use_far_tiles ) {
        store_tilecontext_safe( fartilecontext );
    } else {
        store_tilecontext_safe( closetilecontext );
    }
    const bool context_switched = prev_ctx != nullptr && tilecontext.get() != prev_ctx;
    if( !context_switched && !test_mode && get_option<bool>( "ANIMATIONS" ) &&
        get_option<bool>( "SMOOTH_ZOOM" ) && smooth_terrain_zoom_initialized() ) {
        const int prev_scale = static_cast<int>( std::lround( smooth_terrain_zoom_current() ) );
        smooth_terrain_zoom_set_target( size, /*snap=*/false );
        tilecontext->set_draw_scale_exact( smooth_terrain_zoom_current() );
        if( g ) {
            g->invalidate_main_ui_adaptor();
        }
        if( size < prev_scale ) {
            ccb::sim::session::request_snapshot_refresh_from_ui();
        }
        return;
    }
    smooth_terrain_zoom_set_target( size, /*snap=*/true );
    tilecontext->set_draw_scale( size );
    if( g ) {
        const int tile_w = tilecontext->get_tile_width();
        const int tile_h = tilecontext->get_tile_height();
        if( font && tile_w > 0 && tile_h > 0 ) {
            const int width = TERRAIN_WINDOW_TERM_WIDTH * font->width;
            const int height = TERRAIN_WINDOW_TERM_HEIGHT * font->height;
            if( width > 0 && height > 0 ) {
                TERRAIN_WINDOW_WIDTH = width / tile_w;
                TERRAIN_WINDOW_HEIGHT = height / tile_h;
                POSX = TERRAIN_WINDOW_WIDTH / 2;
                POSY = TERRAIN_WINDOW_HEIGHT / 2;
                const cata_cursesport::WINDOW *const win =
                    game_windows( *g ).w_terrain.get<cata_cursesport::WINDOW>();
                const ccb::session::RenderViewportGeometry prev_vp =
                    tilecontext->latest_viewport_geometry();
                const point dest = win != nullptr
                                   ? point( win->pos.x * fontwidth, win->pos.y * fontheight )
                                   : point( prev_vp.dest_x, prev_vp.dest_y );
                tilecontext->publish_viewport_geometry( dest, width, height );
            }
        }
        g->mark_main_ui_adaptor_resize();
        ccb::sim::session::request_snapshot_refresh_from_ui();
    }
}

int get_window_width()
{
    return WindowWidth;
}

int get_window_height()
{
    return WindowHeight;
}

window_dimensions get_window_dimensions( const catacurses::window &win )
{
    return get_window_dimensions_impl( win, point::zero, point::zero );
}

window_dimensions get_window_dimensions( const point &pos, const point &size )
{
    return get_window_dimensions_impl( {}, pos, size );
}

window_dimensions get_window_dimensions_for_input( const catacurses::window &win )
{
    window_dimensions dim = get_window_dimensions( win );
    const int display_scale = get_scaling_factor();
    if( display_scale <= 1 ) {
        return dim;
    }
    dim.scaled_font_size.x /= display_scale;
    dim.scaled_font_size.y /= display_scale;
    const bool is_terrain_or_overmap =
        ( use_tiles && g && win == game_windows( *g ).w_terrain ) ||
        ( use_tiles && use_tiles_overmap && g && win == game_windows( *g ).w_overmap );
    if( !is_terrain_or_overmap ) {
        dim.window_size_pixel.x /= display_scale;
        dim.window_size_pixel.y /= display_scale;
    }
    return dim;
}

int get_terminal_width()
{
    return TERMINAL_WIDTH;
}

int get_terminal_height()
{
    return TERMINAL_HEIGHT;
}

int get_scaling_factor()
{
    return scaling_factor;
}

void to_map_font_dim_width( int &w )
{
    const int divisor = map_font_width();
    if( divisor == 0 ) {
        debugmsg( "map_font_width is 0 in to_map_font_dim_width" );
        return;
    }
    w = ( w * fontwidth ) / divisor;
}

void to_map_font_dim_height( int &h )
{
    const int divisor = map_font_height();
    if( divisor == 0 ) {
        debugmsg( "map_font_height is 0 in to_map_font_dim_height" );
        return;
    }
    h = ( h * fontheight ) / divisor;
}

void to_map_font_dimension( int &w, int &h )
{
    to_map_font_dim_width( w );
    to_map_font_dim_height( h );
}

void from_map_font_dimension( int &w, int &h )
{
    if( fontwidth == 0 || fontheight == 0 ) {
        debugmsg( "font dimensions are 0 in from_map_font_dimension" );
        return;
    }
    w = ( w * map_font_width() + fontwidth - 1 ) / fontwidth;
    h = ( h * map_font_height() + fontheight - 1 ) / fontheight;
}

void to_overmap_font_dimension( int &w, int &h )
{
    const int divisor_w = overmap_font_width();
    const int divisor_h = overmap_font_height();
    if( divisor_w == 0 || divisor_h == 0 ) {
        debugmsg( "overmap_font dimensions are 0 in to_overmap_font_dimension" );
        return;
    }
    w = ( w * fontwidth ) / divisor_w;
    h = ( h * fontheight ) / divisor_h;
}

bool catacurses::supports_256_colors()
{
    return false;
}

bool save_screenshot( const std::string &file_path )
{
    display_buffer_draw_scope draw_scope;
    if( !draw_scope.should_draw() ) {
        return false;
    }
    SDL_Rect viewport;
    RenderGetViewport( renderer, &viewport );
    SDL_Surface_Ptr surface = CreateRGBSurface( 0, viewport.w, viewport.h, 32, 0, 0, 0, 0 );
    if( printErrorIf( !RenderReadPixels( renderer, nullptr, GetSurfacePixelFormat( surface ),
                                         surface->pixels, surface->pitch ),
                      "save_screenshot: cannot read data from SDL_Renderer." ) ) {
        return false;
    }
    if( printErrorIf( !IMG_SavePNG( surface.get(), file_path.c_str() ),
                      std::string( "save_screenshot: cannot save screenshot file: " + file_path ).c_str() ) ) {
        return false;
    }
    return true;
}

#ifdef _WIN32
HWND getWindowHandle()
{
    return static_cast<HWND>( SDL_GetPointerProperty(
                                  SDL_GetWindowProperties( sdltiles_shared::window.get() ),
                                  SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr ) );
}
#endif

void set_title( const std::string &title )
{
    if( sdltiles_shared::window ) {
        SetWindowTitle( sdltiles_shared::window.get(), title.c_str() );
    }
}

const SDL_Renderer_Ptr &get_sdl_renderer()
{
    return renderer;
}

SDL_Window *get_sdl_window()
{
    return sdltiles_shared::window.get();
}

#endif // TILES
