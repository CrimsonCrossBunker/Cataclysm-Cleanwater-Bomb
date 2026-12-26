#include <algorithm>
#include <array>
#include <bitset>
#include <clocale>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/android_hud.h"
    #include "core/android_ui_mode.h"
#endif
#if defined(TILES)
    #include "legacy_frontends/sdl/frame_profiler.h"
#endif
#include "domains/worldgen/ascii_art.h"
#include "avatar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/construction_group.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/map/map_internal.h"
#include "domains/map/drawing_primitives.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/systems/filesystem.h"
#include "domains/items/flag.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/systems/game_constants.h"
#include "legacy_frontends/menus/game_ui.h"
#include "domains/iexamine/iexamine.h"
#include "imgui/imgui.h"
#include "legacy_frontends/game_windows.h"
#if defined(TILES)
    #include "legacy_frontends/sdl/smooth_camera.h"
#endif
#include "legacy_frontends/input/input_context.h"
#include "domains/items/item_factory.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/menus/game_tile_info_ui.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/legacy_prompt_ports.h"
#include "legacy_frontends/menus/live_view.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/vehicle_ui.h"
#include "domains/map/lightmap.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/map_memory.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monattack.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/output_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/systems/path_info.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/speed_description.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/timed_event.h"
#include "domains/map/tileray.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#if !defined(TUI)
    #include "legacy_frontends/curses/cursesport.h"
#endif
#if defined(TILES)
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdl_utils.h"
#endif

enum class om_vision_level : int8_t;

#if defined(TUI)
    extern void check_encoding(); // NOLINT
    extern void ensure_term_size(); // NOLINT
#endif

void game_ui::init_ui()
{
    static bool first_init = true;

    if( first_init ) {
#if defined(TUI)
        check_encoding();
#endif

        first_init = false;

#if defined(TILES)
        pixel_minimap_option = get_option<bool>( "PIXEL_MINIMAP" );
        if( get_option<std::string>( "PIXEL_MINIMAP_BG" ) == "theme" ) {
            SDL_Color pixel_minimap_color = curses_color_to_SDL( c_black );
            pixel_minimap_r = pixel_minimap_color.r;
            pixel_minimap_g = pixel_minimap_color.g;
            pixel_minimap_b = pixel_minimap_color.b;
            pixel_minimap_a = pixel_minimap_color.a;
        } else {
            pixel_minimap_r = 0x00;
            pixel_minimap_g = 0x00;
            pixel_minimap_b = 0x00;
            pixel_minimap_a = 0xFF;
        }
#endif // TILES
    }

#if !defined(TUI)
    TERMX = get_terminal_width();
    TERMY = get_terminal_height();

    get_options().get_option( "TERMINAL_X" ).setValue( TERMX * get_scaling_factor() );
    get_options().get_option( "TERMINAL_Y" ).setValue( TERMY * get_scaling_factor() );
    get_options().save();
#else
    TERMY = getmaxy( catacurses::stdscr );
    TERMX = getmaxx( catacurses::stdscr );

    ensure_term_size();

    if( TERMY % 2 ) {
        FULL_SCREEN_HEIGHT = EVEN_MINIMUM_TERM_HEIGHT + 1;
    } else {
        FULL_SCREEN_HEIGHT = EVEN_MINIMUM_TERM_HEIGHT;
    }
#endif
}

void game::toggle_fullscreen()
{
#if !defined(TILES)
    fullscreen = !fullscreen;
    mark_main_ui_adaptor_resize();
#else
    toggle_fullscreen_window();
#endif
}

void game::toggle_pixel_minimap() const
{
#if defined(TILES)
    if( pixel_minimap_option ) {
        clear_window_area( game_windows( *this ).w_pixel_minimap );
    }
    pixel_minimap_option = !pixel_minimap_option;
    mark_main_ui_adaptor_resize();
#endif // TILES
}

bool game::is_tileset_isometric() const
{
#if defined(TILES)
    return use_tiles && tilecontext && tilecontext->is_isometric();
#else
    return false;
#endif
}

void game::reload_tileset()
{
#if defined(TILES)
    ui_adaptor ui( ui_adaptor::disable_uis_below {} );
    try {
        closetilecontext->reinit();
        closetilecontext->load_tileset( get_option<std::string>( "TILES" ),
                                        false, true, true, false );
        closetilecontext->do_tile_loading_report();

        store_tilecontext_safe( closetilecontext );
        if( !test_mode && tilecontext ) {
            tilecontext->prewarm_smooth_lighting();
        }
    } catch( const std::exception &err ) {
        const std::string msg = string_format( _( "Loading the tileset failed: %s" ), err.what() );
        if( ccb::legacy_frontends::menus::notify_popup( "game::reload_tileset", msg ) ) {
            add_msg( m_bad, "%s", msg );
        }
    }
    if( use_far_tiles ) {
        try {
            if( fartilecontext->is_valid() ) {
                fartilecontext->reinit();
            }
            fartilecontext->load_tileset( get_option<std::string>( "DISTANT_TILES" ),
                                          false, true, true, false );
            fartilecontext->do_tile_loading_report();
        } catch( const std::exception &err ) {
            const std::string msg = string_format( _( "Loading the zoomed out tileset failed: %s" ),
                                                   err.what() );
            if( ccb::legacy_frontends::menus::notify_popup( "game::reload_tileset_far", msg ) ) {
                add_msg( m_bad, "%s", msg );
            }
        }
    }
    try {
        overmap_tilecontext->reinit();
        overmap_tilecontext->load_tileset( get_option<std::string>( "OVERMAP_TILES" ),
                                           false, true, true, true );
        overmap_tilecontext->do_tile_loading_report();
    } catch( const std::exception &err ) {
        const std::string msg = string_format( _( "Loading the overmap tileset failed: %s" ), err.what() );
        if( ccb::legacy_frontends::menus::notify_popup( "game::reload_tileset_overmap", msg ) ) {
            add_msg( m_bad, "%s", msg );
        }
    }
    g->reset_zoom();
    g->mark_main_ui_adaptor_resize();
#endif // TILES
}

void game::temp_exit_fullscreen()
{
    if( fullscreen ) {
        was_fullscreen = true;
        toggle_fullscreen();
    } else {
        was_fullscreen = false;
    }
}

void game::reenter_fullscreen()
{
    if( was_fullscreen ) {
        if( !fullscreen ) {
            toggle_fullscreen();
        }
    }
}

shared_ptr_fast<ui_adaptor> game::create_or_get_main_ui_adaptor()
{
    shared_ptr_fast<ui_adaptor> ui = main_ui_adaptor.lock();
    if( !ui ) {
        main_ui_adaptor = ui = make_shared_fast<ui_adaptor>();
        ui->on_redraw( []( ui_adaptor & ui ) {
            g->draw( ui );
        } );
        ui->on_screen_resize( [this]( ui_adaptor & ui ) {
            const int sidebar_left = panel_manager::get_manager().get_width_left();
            const int sidebar_right = panel_manager::get_manager().get_width_right();

            TERRAIN_WINDOW_HEIGHT = TERMY;
            TERRAIN_WINDOW_WIDTH = TERMX - ( sidebar_left + sidebar_right );
            TERRAIN_WINDOW_TERM_WIDTH = TERRAIN_WINDOW_WIDTH;
            TERRAIN_WINDOW_TERM_HEIGHT = TERRAIN_WINDOW_HEIGHT;

            to_map_font_dimension( TERRAIN_WINDOW_WIDTH, TERRAIN_WINDOW_HEIGHT );

            POSX = TERRAIN_WINDOW_WIDTH / 2;
            POSY = TERRAIN_WINDOW_HEIGHT / 2;

            game_frontend_windows &wins = game_windows( *this );
            wins.w_terrain = wins.w_terrain_ptr = catacurses::newwin( TERRAIN_WINDOW_HEIGHT,
                                                  TERRAIN_WINDOW_WIDTH,
                                                  point( sidebar_left, 0 ) );

            wins.w_minimap = wins.w_minimap_ptr = catacurses::newwin( MINIMAP_HEIGHT, MINIMAP_WIDTH,
                                                  point::zero );

            wins.w_pixel_minimap = catacurses::newwin( 1, 1, point::zero );

            ui.position_from_window( catacurses::stdscr );
        } );
        ui->mark_resize();
    }
    return ui;
}

void game::invalidate_main_ui_adaptor() const
{
    viewport_only_redraw_pending_ = false;
    bump_render_state_revision();
    shared_ptr_fast<ui_adaptor> ui = main_ui_adaptor.lock();
    if( ui ) {
        ui->invalidate_ui();
    }
}

void game::invalidate_main_ui_viewport_only() const
{
    bump_render_state_revision();
    shared_ptr_fast<ui_adaptor> ui = main_ui_adaptor.lock();
    if( ui && !ui->is_invalidated() ) {
        viewport_only_redraw_pending_ = true;
        ui->invalidate_ui();
    }
}

void game::mark_main_ui_adaptor_resize() const
{
    bump_render_state_revision();
    shared_ptr_fast<ui_adaptor> ui = main_ui_adaptor.lock();
    if( ui ) {
        ui->mark_resize();
    }
}

game_draw_callback_t::game_draw_callback_t( const std::function<void()> &cb )
    : cb( cb )
{
}

game_draw_callback_t::~game_draw_callback_t()
{
    if( added ) {
        g->invalidate_main_ui_adaptor();
    }
}

void game_draw_callback_t::operator()()
{
    if( cb ) {
        cb();
    }
}

void game::add_draw_callback( const shared_ptr_fast<draw_callback_t> &cb )
{
    draw_callbacks.erase(
        std::remove_if( draw_callbacks.begin(), draw_callbacks.end(),
    []( const weak_ptr_fast<draw_callback_t> &cbw ) {
        return cbw.expired();
    } ),
    draw_callbacks.end()
    );
    draw_callbacks.emplace_back( cb );
    cb->set_added( true );
    invalidate_main_ui_adaptor();
}

void game::draw( ui_adaptor &ui )
{
    const bool viewport_only = std::exchange( viewport_only_redraw_pending_, false );
    if( !should_draw ) {
        return;
    }

    map &here = get_map();

    if( test_mode ) {
        return;
    }

    try_activate_zone_sort_viewport();

    const tripoint_rel_ms real_offset = sim_world().u.mind().view_offset;
    const ccb::domains::character::zone_sort_viewport_t &zone_viewport =
        ccb::domains::character::player_session( sim_world().u ).zone_sort_viewport;
    if( zone_viewport.active ) {
        sim_world().u.mind().view_offset = here.get_bub( zone_viewport.center ) - sim_world().u.pos_bub(
                                               here );
    }

    ter_view_p.z() = std::clamp(
                         ( sim_world().u.pos_bub() + sim_world().u.mind().view_offset ).z(),
                         here.min_z(), here.max_z() );
    ccb::domains::maps::build_map_cache( here,  ter_view_p.z() );
    here.update_visibility_cache( ter_view_p.z() );

    const catacurses::window &w_ter = game_windows( *this ).w_terrain;
    werase( w_ter );
    void_blink_curses();
    draw_ter();
    draw_vehicle_guidance();
    for( auto it = draw_callbacks.begin(); it != draw_callbacks.end(); ) {
        shared_ptr_fast<draw_callback_t> cb = it->lock();
        if( cb ) {
            ( *cb )();
            ++it;
        } else {
            it = draw_callbacks.erase( it );
        }
    }
    draw_async_anim_curses();
    if( blink_active_phase ) {
        draw_blink_curses();
    }
    wnoutrefresh( w_ter );

    {
#if defined(TILES)
        ccb::frame_profiler::scoped_phase prof_ui( ccb::frame_profiler::frame_phase::draw_sidebar_ui );
#endif
#if defined(__ANDROID__)
        if( android_ui_mode::is_new_ui_build() ) {
            if( !viewport_only ) {
                android_hud::publish_snapshot( sim_world().u, static_cast<int>( sim_world().safe_mode ) );
            }
        } else {
            draw_panels( !viewport_only );
        }
#else
        draw_panels( !viewport_only );
#endif
    }

    ui.set_cursor( w_ter, -sim_world().u.mind().view_offset.xy().raw() + point( POSX, POSY ) );

    sim_world().u.mind().view_offset = real_offset;
}

void game_tile_info_ui::draw_pixel_minimap( game &g_inst, const catacurses::window &w )
{
    game_windows( g_inst ).w_pixel_minimap = w;
}

bool game::is_in_viewport( const tripoint_bub_ms &p, int margin ) const
{
    map &here = get_map();

    const tripoint_rel_ms diff( sim_world().u.pos_bub( here ) + sim_world().u.mind().view_offset - p );
    const catacurses::window &w_ter = game_windows( *this ).w_terrain;

    return ( std::abs( diff.x() ) <= getmaxx( w_ter ) / 2 - margin ) &&
           ( std::abs( diff.y() ) <= getmaxy( w_ter ) / 2 - margin );
}

#if defined(TILES)
    static constexpr int MAXIMUM_ZOOM_LEVEL = 4;
#endif

void game::zoom_out()
{
#if defined(TILES)
    if( !test_mode && get_option<bool>( "ANIMATIONS" ) && get_option<bool>( "SMOOTH_ZOOM" ) ) {
        uistate.tileset_zoom = next_smooth_zoom_out( uistate.tileset_zoom );
    } else if( uistate.tileset_zoom > MAXIMUM_ZOOM_LEVEL ) {
        uistate.tileset_zoom = uistate.tileset_zoom / 2;
    } else {
        uistate.tileset_zoom = 64;
    }
    rescale_tileset( uistate.tileset_zoom );
#endif
}

void game::zoom_out_overmap()
{
#if defined(TILES)
    const bool smooth = !test_mode && get_option<bool>( "ANIMATIONS" ) &&
                        get_option<bool>( "SMOOTH_ZOOM" );
    if( smooth ) {
        uistate.overmap_tileset_zoom = next_smooth_zoom_out( uistate.overmap_tileset_zoom );
    } else if( uistate.overmap_tileset_zoom > MAXIMUM_ZOOM_LEVEL ) {
        uistate.overmap_tileset_zoom /= 2;
    } else {
        uistate.overmap_tileset_zoom = 64;
    }
    if( !overmap_tilecontext ) {
        return;
    }
    if( smooth && smooth_overmap_zoom_initialized() ) {
        smooth_overmap_zoom_set_target( uistate.overmap_tileset_zoom, /*snap=*/false );
        overmap_tilecontext->set_draw_scale_exact( smooth_overmap_zoom_current() );
    } else {
        smooth_overmap_zoom_set_target( uistate.overmap_tileset_zoom, /*snap=*/true );
        overmap_tilecontext->set_draw_scale( uistate.overmap_tileset_zoom );
    }
#endif
}

void game::zoom_in()
{
#if defined(TILES)
    if( !test_mode && get_option<bool>( "ANIMATIONS" ) && get_option<bool>( "SMOOTH_ZOOM" ) ) {
        uistate.tileset_zoom = next_smooth_zoom_in( uistate.tileset_zoom );
    } else if( uistate.tileset_zoom == 64 ) {
        uistate.tileset_zoom = MAXIMUM_ZOOM_LEVEL;
    } else {
        uistate.tileset_zoom = uistate.tileset_zoom * 2;
    }
    rescale_tileset( uistate.tileset_zoom );
#endif
}

void game::zoom_in_overmap()
{
#if defined(TILES)
    const bool smooth = !test_mode && get_option<bool>( "ANIMATIONS" ) &&
                        get_option<bool>( "SMOOTH_ZOOM" );
    if( smooth ) {
        uistate.overmap_tileset_zoom = next_smooth_zoom_in( uistate.overmap_tileset_zoom );
    } else if( uistate.overmap_tileset_zoom == 64 ) {
        uistate.overmap_tileset_zoom = MAXIMUM_ZOOM_LEVEL;
    } else {
        uistate.overmap_tileset_zoom *= 2;
    }
    if( !overmap_tilecontext ) {
        return;
    }
    if( smooth && smooth_overmap_zoom_initialized() ) {
        smooth_overmap_zoom_set_target( uistate.overmap_tileset_zoom, /*snap=*/false );
        overmap_tilecontext->set_draw_scale_exact( smooth_overmap_zoom_current() );
    } else {
        smooth_overmap_zoom_set_target( uistate.overmap_tileset_zoom, /*snap=*/true );
        overmap_tilecontext->set_draw_scale( uistate.overmap_tileset_zoom );
    }
#endif
}

void game::reset_zoom()
{
#if defined(TILES)
    uistate.tileset_zoom = DEFAULT_TILESET_ZOOM;
    rescale_tileset( uistate.tileset_zoom );
#endif // TILES
}

void game::set_zoom( const int level )
{
#if defined(TILES)
    const int safe_level = level > 0 ? level : DEFAULT_TILESET_ZOOM;
    if( uistate.tileset_zoom != safe_level ) {
        uistate.tileset_zoom = safe_level;
        rescale_tileset( uistate.tileset_zoom );
    }
#else
    static_cast<void>( level );
#endif // TILES
}

void game::set_overmap_zoom( const int level )
{
#if defined(TILES)
    const int safe_level = level > 0 ? level : DEFAULT_TILESET_ZOOM;
    if( uistate.overmap_tileset_zoom != safe_level ) {
        uistate.overmap_tileset_zoom = safe_level;
        smooth_overmap_zoom_set_target( uistate.overmap_tileset_zoom, /*snap=*/true );
        if( overmap_tilecontext ) {
            overmap_tilecontext->set_draw_scale( uistate.overmap_tileset_zoom );
        }
    }
#else
    static_cast<void>( level );
#endif // TILES
}

int game::get_zoom() const
{
#if defined(TILES)
    return uistate.tileset_zoom;
#else
    return DEFAULT_TILESET_ZOOM;
#endif
}

#if defined(TILES)
bool game::take_screenshot( std::string_view path ) const
{
    return save_screenshot( std::string( path ) );
}

bool game::take_screenshot() const
{
    cata_path map_directory = PATH_INFO::world_base_save_path() / "screenshots";
    assure_dir_exist( map_directory );

    // NOLINTNEXTLINE(cata-translate-string-literal)
    const std::string tmp_file_name = string_format( "[%s]_%s.png", get_player_character().get_name(),
                                      timestamp_now() );

    std::string file_name = ensure_valid_file_name( tmp_file_name );
    cata_path current_file_path = map_directory / file_name;

    if( take_screenshot( current_file_path.generic_u8string() ) ) {
        const std::string msg = string_format( _( "Successfully saved your screenshot to: %s" ),
                                               map_directory );
        if( ccb::legacy_frontends::menus::notify_popup( "game::take_screenshot_ok", msg ) ) {
            add_msg( m_info, "%s", msg );
        }
        return true;
    } else {
        const std::string msg = _( "An error occurred while trying to save the screenshot." );
        if( ccb::legacy_frontends::menus::notify_popup( "game::take_screenshot_err", msg ) ) {
            add_msg( m_bad, "%s", msg );
        }
        return false;
    }
}
#else
bool game::take_screenshot( std::string_view /*path*/ ) const
{
    return false;
}

bool game::take_screenshot() const
{
    const std::string msg = _( "This binary was not compiled with tiles support." );
    if( ccb::legacy_frontends::menus::notify_popup( "game::take_screenshot_no_tiles", msg ) ) {
        add_msg( m_info, "%s", msg );
    }
    return false;
}
#endif

namespace ccb::internal::game_split
{

void mark_tileset_draw_cache_dirty()
{
#if defined(TILES)
    tilecontext->set_draw_cache_dirty();
#endif
}

float calc_imgui_text_width( const char *text )
{
    return ImGui::CalcTextSize( text ).x;
}

float calc_imgui_menu_padding_width()
{
    return ImGui::CalcTextSize( " [X] " ).x + 2 * ( ImGui::GetStyle().WindowPadding.x +
            ImGui::GetStyle().WindowBorderSize );
}

float calc_imgui_viewport_width()
{
    return ImGui::GetMainViewport()->Size.x;
}

} // namespace ccb::internal::game_split
