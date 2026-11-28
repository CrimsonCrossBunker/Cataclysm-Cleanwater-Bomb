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
#include "cata_path.h"
#include "char_validity_check.h"
#include "character.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "current_map.h"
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
#include "item_wakeup.h"
#include "kill_tracker.h"
#include "level_cache.h"
#include "legacy_frontends/menus/live_view.h"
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
#include "legacy_frontends/menus/panels.h"
#include "past_achievements_info.h"
#include "path_info.h"
#include "player_control.h"
#include "legacy_frontends/menus/gameplay_prompts.h"
#include "power_network.h"
#include "render_backend.h"
#include "scent_map.h"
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
#include "uistate.h"
#include "units.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "worldfactory.h"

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
    dimension_prefix( dimension_world_default ),
    frontend_windows_( ccb::legacy_frontends::menus::create_game_frontend_windows(),
                       &ccb::legacy_frontends::menus::destroy_game_frontend_windows )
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

