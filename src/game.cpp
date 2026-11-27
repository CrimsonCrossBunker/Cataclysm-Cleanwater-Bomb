#include "game.h"
#include "domains/game/game_internal.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "achievement.h"
#include "android_ui_mode.h"
#include "avatar.h"
#include "cached_options.h"
#include "cata_imgui.h"
#include "cata_path.h"
#include "char_validity_check.h"
#include "character.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "cursesport.h" // IWYU pragma: keep
#include "debug.h"
#include "debug_capture.h"
#include "dialogue.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "filesystem.h"
#include "game_constants.h"
#include "gamemode.h"
#include "game_ui.h"
#include "global_vars.h"
#include "imgui/imgui_stdlib.h"
#include "item_wakeup.h"
#include "kill_tracker.h"
#include "level_cache.h"
#include "live_view.h"
#include "lua_platform_loader.h"
#include "lua_platform_runtime.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_memory.h"
#include "map_viewpoint.h"
#include "memorial_logger.h"
#include "messages.h"
#include "mp_world_session.h"
#include "npc_lifetime.h"
#include "options.h"
#include "output.h"
#include "panels.h"
#include "past_achievements_info.h"
#include "path_info.h"
#include "player_control.h"
#include "popup.h"
#include "power_network.h"
#include "render_backend.h"
#include "scent_map.h"
#include "sdltiles.h" // IWYU pragma: keep
#include "sim/world/content_database.h"
#include "sim/world/sim_config.h"
#include "sim/world/simulation_region.h"
#include "sim/world/world_runtime.h"
#include "sounds.h"
#include "stats_tracker.h"
#include "string_formatter.h"
#include "talker.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "ui_manager.h"
#include "uistate.h"
#include "units.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "worldfactory.h"
#if defined(__ANDROID__)
    #include "android_hud.h"
#endif
#if defined(TILES)
    #include "cata_tiles.h"
    #include "legacy_frontends/sdl/sdl_utils.h"
#endif // TILES

//The one and only game instance
std::unique_ptr<game> g;

//The one and only uistate instance
uistatedata uistate;

namespace
{

const dimension_id dimension_world_default( "default" );

void achievement_attained( const achievement *a, bool achievements_enabled )
{
    if( achievements_enabled ) {
        add_msg( m_good, _( "You completed the achievement \"%s\"." ),
                 a->name() );
        std::string popup_option = get_option<std::string>( "ACHIEVEMENT_COMPLETED_POPUP" );
        bool show_popup;
        if( test_mode || popup_option == "never" ) {
            show_popup = false;
        } else if( popup_option == "always" ) {
            show_popup = true;
        } else if( popup_option == "first" ) {
            show_popup = !get_past_achievements().is_completed( a->id );
        } else {
            debugmsg( "Unexpected ACHIEVEMENT_COMPLETED_POPUP option value %s", popup_option );
            show_popup = false;
        }

        if( show_popup ) {
            std::string message = colorize( _( "Achievement completed!" ), c_light_green );
            message += "\n\n";
            message += get_achievements().ui_text_for( a );
            message += "\n";
            message += colorize( _( "Achievement completion popups can be\nconfigured via the "
                                    "Interface options" ), c_dark_gray );
            ( void )ccb::internal::game_split::notify_popup_or_headless( "game::achievement_attained",
                    message );
        }
    }
    get_event_bus().send<event_type::player_gets_achievement>( a->id, achievements_enabled );
}

void achievement_failed( const achievement *a, bool achievements_enabled )
{
    if( !a->is_conduct() ) {
        return;
    }
    if( achievements_enabled ) {
        add_msg( m_bad, _( "You lost the conduct \"%s\"." ), a->name() );
    }
    get_event_bus().send<event_type::player_fails_conduct>( a->id, achievements_enabled );
}

} // namespace

game::game() :
    liveview( *liveview_ptr ),
    scent_ptr( *this ),
    achievements_tracker_ptr( *stats_tracker_ptr, achievement_attained, achievement_failed, true ),
    m( *map_ptr ),
    current_map( *current_map_ptr ),
    u( *u_ptr ),
    scent( *scent_ptr ),
    timed_events( *timed_event_manager_ptr ),
    uquit( QUIT_NO ),
    safe_mode( SAFE_MODE_ON ),
    u_shared_ptr( &u, null_deleter{} ),
    next_npc_id( 1 ),
    next_mission_id( 1 ),
    next_item_uid( 1 ),
    next_monster_uid( 1 ),
    next_vehicle_uid( 1 ),
    last_mouse_edge_scroll( std::chrono::steady_clock::now() ),
    dimension_prefix( dimension_world_default )
{
    current_map.set( &m );
    first_redraw_since_waiting_started = true;
    reset_light_level();
    events().subscribe( &*stats_tracker_ptr );
    events().subscribe( &*kill_tracker_ptr );
    events().subscribe( &*memorial_logger_ptr );
    events().subscribe( &*achievements_tracker_ptr );
    events().subscribe( &*spell_events_ptr );
    debug_menu::debug_capture::instance().on_game_load( events() );
    world_generator = std::make_unique<worldfactory>();
    render_backend_ptr = create_render_backend();
    content_db_ptr = std::make_unique<ccb::sim::ContentDatabase>( ccb::sim::ContentDatabase::empty() );
    sim_config_ptr = std::make_unique<ccb::sim::SimConfig>( ccb::sim::SimConfig::defaults() );
    primary_region_ptr = std::make_unique<ccb::sim::SimulationRegion>(
                             ccb::sim::ObserverId::primary() );
    primary_region_ptr->bind( &m, &scent, ccb::protocol::world_coord{}, 11 );
    ccb::sim::WorldRuntimeServices services;
    services.content = content_db_ptr.get();
    services.config = sim_config_ptr.get();
    services.primary_map = &m;
    services.active_map = &current_map;
    services.primary_scent = &scent;
    services.creatures = &*critter_tracker;
    services.weather = &weather;
    services.events = &*event_bus_ptr;
    services.timed_events = &timed_events;
    services.stats = &*stats_tracker_ptr;
    services.achievements = &*achievements_tracker_ptr;
    services.memorial = &*memorial_logger_ptr;
    services.globals = &global_variables_instance;
    services.item_wakeups = &*item_wakeup_manager_ptr;
    services.controls = &*player_controls_ptr;
    services.npc_lifetimes = &*npc_lifetimes_ptr;
    services.primary_avatar = &u;
    services.player_view = &u;
    services.active_scenario = scen;
    world_runtime_ptr = std::make_unique<ccb::sim::WorldRuntime>( services, 1 );
    world_runtime_ptr->regions().register_primary( primary_region_ptr.get() );
    world_runtime_ptr->bind_owner_thread(
        static_cast<std::uint64_t>( std::hash<std::thread::id> {}( std::this_thread::get_id() ) ) );
}

game::~game()
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        android_hud::clear_snapshot();
    }
#endif
    cata::lua_platform::shutdown();
    if( debug_menu::debug_capture::is_initialized() ) {
        debug_menu::debug_capture::instance().on_game_shutdown();
    }
}

bool is_valid_in_w_terrain( const point_rel_ms &p )
{
    return p.x() >= 0 && p.x() < TERRAIN_WINDOW_WIDTH && p.y() >= 0 && p.y() < TERRAIN_WINDOW_HEIGHT;
}
#if defined(TUI)
    // in ncurses_def.cpp
    extern void check_encoding(); // NOLINT
    extern void ensure_term_size(); // NOLINT
#endif

void game_ui::init_ui()
{
    // clear the screen
    static bool first_init = true;

    if( first_init ) {
#if defined(TUI)
        check_encoding();
#endif

        first_init = false;

#if defined(TILES)
        //class variable to track the option being active
        //only set once, toggle action is used to change during game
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

    // First get TERMX, TERMY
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

    // try to make FULL_SCREEN_HEIGHT symmetric according to TERMY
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
        clear_window_area( w_pixel_minimap );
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
    // Disable UIs below to avoid accessing the tile context during loading.
    ui_adaptor ui( ui_adaptor::disable_uis_below {} );
    try {
        closetilecontext->reinit();
        closetilecontext->load_tileset( get_option<std::string>( "TILES" ),
                                        /*precheck=*/false, /*force=*/true,
                                        /*pump_events=*/true, /*terrain=*/false );
        closetilecontext->do_tile_loading_report();

        tilecontext = closetilecontext;
    } catch( const std::exception &err ) {
        const std::string msg = string_format( _( "Loading the tileset failed: %s" ), err.what() );
        if( ccb::internal::game_split::notify_popup_or_headless( "game::reload_tileset", msg ) ) {
            add_msg( m_bad, "%s", msg );
        }
    }
    if( use_far_tiles ) {
        try {
            if( fartilecontext->is_valid() ) {
                fartilecontext->reinit();
            }
            fartilecontext->load_tileset( get_option<std::string>( "DISTANT_TILES" ),
                                          /*precheck=*/false, /*force=*/true,
                                          /*pump_events=*/true, /*terrain=*/false );
            fartilecontext->do_tile_loading_report();
        } catch( const std::exception &err ) {
            const std::string msg = string_format( _( "Loading the zoomed out tileset failed: %s" ),
                                                   err.what() );
            if( ccb::internal::game_split::notify_popup_or_headless( "game::reload_tileset_far", msg ) ) {
                add_msg( m_bad, "%s", msg );
            }
        }
    }
    try {
        overmap_tilecontext->reinit();
        overmap_tilecontext->load_tileset( get_option<std::string>( "OVERMAP_TILES" ),
                                           /*precheck=*/false, /*force=*/true,
                                           /*pump_events=*/true, /*terrain=*/true );
        overmap_tilecontext->do_tile_loading_report();
    } catch( const std::exception &err ) {
        const std::string msg = string_format( _( "Loading the overmap tileset failed: %s" ), err.what() );
        if( ccb::internal::game_split::notify_popup_or_headless( "game::reload_tileset_overmap", msg ) ) {
            add_msg( m_bad, "%s", msg );
        }
    }
    g->reset_zoom();
    g->mark_main_ui_adaptor_resize();
#endif // TILES
}

// temporarily switch out of fullscreen for functions that rely
// on displaying some part of the sidebar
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
            // remove some space for the sidebar, this is the maximal space
            // (using standard font) that the terrain window can have
            const int sidebar_left = panel_manager::get_manager().get_width_left();
            const int sidebar_right = panel_manager::get_manager().get_width_right();

            TERRAIN_WINDOW_HEIGHT = TERMY;
            TERRAIN_WINDOW_WIDTH = TERMX - ( sidebar_left + sidebar_right );
            TERRAIN_WINDOW_TERM_WIDTH = TERRAIN_WINDOW_WIDTH;
            TERRAIN_WINDOW_TERM_HEIGHT = TERRAIN_WINDOW_HEIGHT;

            /**
             * In tiles mode w_terrain can have a different font (with a different
             * tile dimension) or can be drawn by cata_tiles which uses tiles that again
             * might have a different dimension then the normal font used everywhere else.
             *
             * TERRAIN_WINDOW_WIDTH/TERRAIN_WINDOW_HEIGHT defines how many squares can
             * be displayed in w_terrain (using it's specific tile dimension), not
             * including partially drawn squares at the right/bottom. You should
             * use it whenever you want to draw specific squares in that window or to
             * determine whether a specific square is draw on screen (or outside the screen
             * and needs scrolling).
             *
             * TERRAIN_WINDOW_TERM_WIDTH/TERRAIN_WINDOW_TERM_HEIGHT defines the size of
             * w_terrain in the standard font dimension (the font that everything else uses).
             * You usually don't have to use it, expect for positioning of windows,
             * because the window positions use the standard font dimension.
             *
             * The code here calculates size available for w_terrain, caps it at
             * max_view_size (the maximal view range than any character can have at
             * any time).
             * It is stored in TERRAIN_WINDOW_*.
             */
            to_map_font_dimension( TERRAIN_WINDOW_WIDTH, TERRAIN_WINDOW_HEIGHT );

            // Position of the player in the terrain window, it is always in the center
            POSX = TERRAIN_WINDOW_WIDTH / 2;
            POSY = TERRAIN_WINDOW_HEIGHT / 2;

            w_terrain = w_terrain_ptr = catacurses::newwin( TERRAIN_WINDOW_HEIGHT, TERRAIN_WINDOW_WIDTH,
                point( sidebar_left, 0 ) );

            // minimap is always MINIMAP_WIDTH x MINIMAP_HEIGHT in size
            w_minimap = w_minimap_ptr = catacurses::newwin( MINIMAP_HEIGHT, MINIMAP_WIDTH, point::zero );

            // need to init in order to avoid crash. gets updated by the panel code.
            w_pixel_minimap = catacurses::newwin( 1, 1, point::zero );

            ui.position_from_window( catacurses::stdscr );
        } );
        ui->mark_resize();
    }
    return ui;
}

void game::invalidate_main_ui_adaptor() const
{
    shared_ptr_fast<ui_adaptor> ui = main_ui_adaptor.lock();
    if( ui ) {
        ui->invalidate_ui();
    }
}

void game::mark_main_ui_adaptor_resize() const
{
    shared_ptr_fast<ui_adaptor> ui = main_ui_adaptor.lock();
    if( ui ) {
        ui->mark_resize();
    }
}

game::draw_callback_t::draw_callback_t( const std::function<void()> &cb )
    : cb( cb )
{
}

game::draw_callback_t::~draw_callback_t()
{
    if( added ) {
        g->invalidate_main_ui_adaptor();
    }
}

void game::draw_callback_t::operator()()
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
    cb->added = true;
    invalidate_main_ui_adaptor();
}
void game::draw( ui_adaptor &ui )
{
    // Skip drawing while an in-place reload (quickload / snapshot restore) is
    // tearing down and rebuilding game state; drawing then would touch
    // half-cleared structures.
    if( !should_draw ) {
        return;
    }

    map &here = get_map();

    if( test_mode ) {
        return;
    }

    try_activate_zone_sort_viewport();

    // Transient view_offset override for zone sort viewport lock.
    // Restored after rendering so save never sees the locked value.
    const tripoint_rel_ms real_offset = u.view_offset;
    if( u.zone_sort_viewport.active ) {
        u.view_offset = here.get_bub( u.zone_sort_viewport.center ) - u.pos_bub( here );
    }

    ter_view_p.z() = ( u.pos_bub() + u.view_offset ).z();
    here.build_map_cache( ter_view_p.z() );
    here.update_visibility_cache( ter_view_p.z() );

    werase( w_terrain );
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
    // Only draw blinking symbols when in active phase
    if( blink_active_phase ) {
        draw_blink_curses();
    }
    wnoutrefresh( w_terrain );

#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        // The New UI package owns its HUD in a native View overlay.  Do not
        // render the terminal sidebar underneath it.
        android_hud::publish_snapshot( u, static_cast<int>( safe_mode ) );
    } else {
        draw_panels( true );
    }
#else
    draw_panels( true );
#endif

    // Ensure that the cursor lands on the character when everything is drawn.
    // This allows screen readers to describe the area around the player, making it
    // much easier to play with them
    // (e.g. for blind players)
    ui.set_cursor( w_terrain, -u.view_offset.xy().raw() + point( POSX, POSY ) );

    u.view_offset = real_offset;
}
void game::draw_pixel_minimap( const catacurses::window &w )
{
    w_pixel_minimap = w;
}
bool game::is_in_viewport( const tripoint_bub_ms &p, int margin ) const
{
    map &here = get_map();

    const tripoint_rel_ms diff( u.pos_bub( here ) + u.view_offset - p );

    return ( std::abs( diff.x() ) <= getmaxx( w_terrain ) / 2 - margin ) &&
           ( std::abs( diff.y() ) <= getmaxy( w_terrain ) / 2 - margin );
}
#if defined(TILES)
    static constexpr int MAXIMUM_ZOOM_LEVEL = 4;
#endif
void game::zoom_out()
{
#if defined(TILES)
    if( uistate.tileset_zoom > MAXIMUM_ZOOM_LEVEL ) {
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
    if( uistate.overmap_tileset_zoom > MAXIMUM_ZOOM_LEVEL ) {
        uistate.overmap_tileset_zoom /= 2;
    } else {
        uistate.overmap_tileset_zoom = 64;
    }
    overmap_tilecontext->set_draw_scale( uistate.overmap_tileset_zoom );
#endif
}

void game::zoom_in()
{
#if defined(TILES)
    if( uistate.tileset_zoom == 64 ) {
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
    if( uistate.overmap_tileset_zoom == 64 ) {
        uistate.overmap_tileset_zoom = MAXIMUM_ZOOM_LEVEL;
    } else {
        uistate.overmap_tileset_zoom *= 2;
    }
    overmap_tilecontext->set_draw_scale( uistate.overmap_tileset_zoom );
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
        overmap_tilecontext->set_draw_scale( uistate.overmap_tileset_zoom );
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
    // check that the current '<world>/screenshots' directory exists
    cata_path map_directory = PATH_INFO::world_base_save_path() / "screenshots";
    assure_dir_exist( map_directory );

    // build file name: <map_dir>/screenshots/[<character_name>]_<date>.png
    // NOLINTNEXTLINE(cata-translate-string-literal)
    const std::string tmp_file_name = string_format( "[%s]_%s.png", get_player_character().get_name(),
        timestamp_now() );

    std::string file_name = ensure_valid_file_name( tmp_file_name );
    cata_path current_file_path = map_directory / file_name;

    // Take a screenshot of the viewport.
    if( take_screenshot( current_file_path.generic_u8string() ) ) {
        const std::string msg = string_format( _( "Successfully saved your screenshot to: %s" ),
                                               map_directory );
        if( ccb::internal::game_split::notify_popup_or_headless( "game::take_screenshot_ok", msg ) ) {
            add_msg( m_info, "%s", msg );
        }
        return true;
    } else {
        const std::string msg = _( "An error occurred while trying to save the screenshot." );
        if( ccb::internal::game_split::notify_popup_or_headless( "game::take_screenshot_err", msg ) ) {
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
    if( ccb::internal::game_split::notify_popup_or_headless( "game::take_screenshot_no_tiles", msg ) ) {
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

