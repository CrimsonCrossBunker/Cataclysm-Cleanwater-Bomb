#include "game.h"
#include "domains/game/game_internal.h"
#include "overmapbuffer.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_command_handlers.h"
#include "domains/game/world_ops.h"
#include "session/multiplayer/mp_session_hooks_impl.h"
#include "sim/world/world_session_hooks.h"
#include "sim/session/session_domain_ops.h"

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
#include "craft_reservation.h"
#include "clzones.h"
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
#include "init.h"
#include "item_wakeup.h"
#include "kill_tracker.h"
#include "level_cache.h"
#include "lua_platform_loader.h"
#include "lua_platform_runtime.h"
#include "magic_enchantment.h"
#include "map_memory.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "memorial_logger.h"
#include "messages.h"
#include "mission.h"
#include "mp_world_session.h"
#include "npc_lifetime.h"
#include "options.h"
#include "output.h"
#include "past_achievements_info.h"
#include "path_info.h"
#include "player_control.h"
#include "power_network.h"
#include "render_backend.h"
#include "scent_map.h"
#include "session/live_sim_session.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/content_database.h"
#include "sim/world/sim_config.h"
#include "sim/world/simulation_region.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "sounds.h"
#include "stats_tracker.h"
#include "string_formatter.h"
#include "talker.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "uistate.h"
#include "units.h"
#include "vpart_position.h"
#include "worldfactory.h"

//The one and only game instance
std::unique_ptr<game> g;

//The one and only uistate instance
uistatedata uistate;

namespace
{

const dimension_id dimension_world_default( "default" );

scent_map *resolve_world_scent( const ccb::sim::WorldRuntime &rt ) noexcept
{
    const ccb::sim::SimWorld *const sw = rt.sim_world();
    if( sw != nullptr && sw->multiplayer_session_ptr->has_regions() ) {
        if( scent_map *const regional = sw->multiplayer_session_ptr->scent_for( rt.current_map() ) ) {
            return regional;
        }
    }
    return rt.services().primary_scent;
}

void achievement_attained( const ccb::sim::WorldRuntime *const rt,
                           const achievement *a, bool achievements_enabled )
{
    if( achievements_enabled ) {
        ccb::sim::messages::push( rt, m_good, _( "You completed the achievement \"%s\"." ),
                                  a->name() );
        const std::string popup_option = ( rt != nullptr && rt->options() != nullptr ) ?
                                         rt->options()->get_option( "ACHIEVEMENT_COMPLETED_POPUP" ).value_as<std::string>() :
                                         "never";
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
            if( rt != nullptr && rt->achievements() != nullptr ) {
                message += rt->achievements()->ui_text_for( a );
            }
            message += "\n";
            message += colorize( _( "Achievement completion popups can be\nconfigured via the "
                                    "Interface options" ), c_dark_gray );
            ( void )ccb::sim::prompts::notify_gameplay_popup( "game::achievement_attained",
                    message );
        }
    }
    if( rt != nullptr && rt->events() != nullptr ) {
        rt->events()->send<event_type::player_gets_achievement>( a->id, achievements_enabled );
    }
}

void achievement_failed( const ccb::sim::WorldRuntime *const rt,
                         const achievement *a, bool achievements_enabled )
{
    if( !a->is_conduct() ) {
        return;
    }
    if( achievements_enabled ) {
        ccb::sim::messages::push( rt, m_bad, _( "You lost the conduct \"%s\"." ), a->name() );
    }
    if( rt != nullptr && rt->events() != nullptr ) {
        rt->events()->send<event_type::player_fails_conduct>( a->id, achievements_enabled );
    }
}

} // namespace

namespace ccb::sim
{

SimWorld::SimWorld( const game &gm ) :
    scent_ptr(),
    achievements_tracker_ptr(
        *stats_tracker_ptr,
        [ & gm]( const achievement * a, bool enabled )
{
    achievement_attained( &gm.runtime(), a, enabled );
},
[&gm]( const achievement *a, bool enabled )
{
    achievement_failed( &gm.runtime(), a, enabled );
},
true ),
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
     dimension_prefix( dimension_world_default )
{
    current_map.set( &m );
    content_db_ptr = std::make_unique<ContentDatabase>( ContentDatabase::empty() );
    sim_config_ptr = std::make_unique<SimConfig>( SimConfig::defaults() );
    primary_region_ptr = std::make_unique<SimulationRegion>( ObserverId::primary() );
    primary_region_ptr->bind( &m, &scent, ccb::protocol::world_coord{}, 11 );
}

SimWorld::~SimWorld() = default;

} // namespace ccb::sim

game::game( mapbuffer *submaps, overmapbuffer *overmaps, worldfactory *worlds,
            zone_manager *zones, options_manager *opts ) :
    last_mouse_edge_scroll( std::chrono::steady_clock::now() ),
    frontend_windows_( nullptr, []( game_frontend_windows * ) {} )
{
    auto sim_world_owned = std::make_shared<ccb::sim::SimWorld>( *this );
    ccb::sim::SimWorld &sw = *sim_world_owned;

    if( submaps == nullptr ) {
        sw.owned_submaps_ptr = std::make_unique<mapbuffer>();
        submaps = sw.owned_submaps_ptr.get();
    }
    if( overmaps == nullptr ) {
        sw.owned_overmaps_ptr = std::make_unique<overmapbuffer>();
        overmaps = sw.owned_overmaps_ptr.get();
    }
    if( worlds == nullptr ) {
        sw.owned_worlds_ptr = std::make_unique<worldfactory>();
        worlds = sw.owned_worlds_ptr.get();
    }
    if( zones == nullptr ) {
        sw.owned_zones_ptr = std::make_unique<zone_manager>();
        zones = sw.owned_zones_ptr.get();
    }
    if( opts == nullptr ) {
        sw.owned_options_ptr = std::make_unique<options_manager>();
        opts = sw.owned_options_ptr.get();
    }

    sw.sim_ops_ptr = ccb::domains::game::create_world_sim_ops( *this );
    sw.session_domain_ops_ptr = ccb::domains::game::create_session_domain_ops();
    sw.mp_hooks_ptr = ccb::session::mp::create_mp_session_hooks();
    sw.critter_tracker->set_primary_character_shared( sw.u_shared_ptr );

    ccb::sim::WorldRuntimeServices services;
    services.content = sw.content_db_ptr.get();
    services.config = sw.sim_config_ptr.get();
    services.options = opts;
    services.primary_map = &sw.m;
    services.active_map = &sw.current_map;
    services.primary_scent = &sw.scent;
    services.scent_resolver = &resolve_world_scent;
    services.submaps = submaps;
    services.creatures = &*sw.critter_tracker;
    services.overmaps = overmaps;
    services.weather = &sw.weather;
    services.events = &*sw.event_bus_ptr;
    services.timed_events = &sw.timed_events;
    services.stats = &*sw.stats_tracker_ptr;
    services.achievements = &*sw.achievements_tracker_ptr;
    services.memorial = &*sw.memorial_logger_ptr;
    services.globals = &sw.global_variables_instance;
    services.item_wakeups = &*sw.item_wakeup_manager_ptr;
    services.zones = zones;
    services.missions = &*sw.missions_ptr;
    services.controls = &*sw.player_controls_ptr;
    services.npc_lifetimes = &*sw.npc_lifetimes_ptr;
    services.primary_avatar = &sw.u;
    services.primary_character = &sw.u;
    services.player_view = &sw.u;
    services.active_scenario = sw.scen;
    services.worlds = worlds;
    services.current_world = worlds->current_world;
    services.multiplayer_session = &*sw.multiplayer_session_ptr;
    services.factions = &*sw.faction_manager_ptr;
    services.kills = &*sw.kill_tracker_ptr;
    services.spells = &*sw.spell_events_ptr;
    services.power_networks = &*sw.power_networks_ptr;
    services.sim_ops = sw.sim_ops_ptr.get();
    services.session_domain_ops = sw.session_domain_ops_ptr.get();
    services.mp_hooks = sw.mp_hooks_ptr.get();
    services.legacy_host_game = this;

    world_runtime_ptr = std::make_unique<ccb::sim::WorldRuntime>( services, 1 );
    world_runtime_ptr->attach_sim_world( std::move( sim_world_owned ) );
    world_runtime_ptr->regions().register_primary( sw.primary_region_ptr.get() );
    world_runtime_ptr->bind_owner_thread(
        static_cast<std::uint64_t>( std::hash<std::thread::id> {}( std::this_thread::get_id() ) ) );

    ccb::sim::WorldRuntime *const rt = world_runtime_ptr.get();
    sw.m.bind_world( rt );
    sw.u.bind_world( rt );
    sw.critter_tracker->bind_world( rt );
    sw.weather.bind_world( rt );
    submaps->bind_world( rt );
    overmaps->bind_world( rt );
    zones->bind_world( rt );
    worlds->bind_world( rt );
    worlds->bind_options( opts );
    if( worlds->current_world != nullptr ) {
        worlds->current_world->bind_options( opts );
    }
    if( DynamicDataLoader::get_instance().options() == nullptr ) {
        DynamicDataLoader::get_instance().bind_options( opts );
    }
    DynamicDataLoader::get_instance().bind_runtime( rt );
    sw.missions_ptr->bind_world( rt );
    sw.event_bus_ptr->bind_world( rt );
    sw.timed_events.bind_world( rt );
    sw.scent.bind_world( rt );
    sw.item_wakeup_manager_ptr->bind_world( rt );
    sw.stats_tracker_ptr->bind_world( rt );
    sw.achievements_tracker_ptr->bind_world( rt );
    sw.memorial_logger_ptr->bind_world( rt );
    sw.global_variables_instance.bind_world( rt );
    sw.player_controls_ptr->bind_world( rt );
    sw.faction_manager_ptr->bind_world( rt );
    sw.multiplayer_session_ptr->bind_world( rt );
    sw.spell_events_ptr->bind_world( rt );
    get_craft_reservations().bind_world( rt );
    ccb::sim::messages::bind_world( rt );

    ccb::domains::game::register_default_world_commands( *world_runtime_ptr );
    ccb::session::shared_live_sim_session().bind_runtime( rt );

    first_redraw_since_waiting_started = true;
    reset_light_level();
    events().subscribe( &*sw.stats_tracker_ptr );
    events().subscribe( &*sw.kill_tracker_ptr );
    events().subscribe( &*sw.memorial_logger_ptr );
    events().subscribe( &*sw.achievements_tracker_ptr );
    events().subscribe( &*sw.spell_events_ptr );
    debug_menu::debug_capture::instance().on_game_load( events() );
    render_backend_ptr = create_render_backend();
}

game::~game()
{
    ccb::sim::session::release_game_windows( this );
    ccb::session::shared_live_sim_session().bind_runtime( nullptr );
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

ccb::sim::SimWorld &game::sim_world()
{
    return *world_runtime_ptr->sim_world();
}

const ccb::sim::SimWorld &game::sim_world() const
{
    return *world_runtime_ptr->sim_world();
}

cata_mp::world_session &game::multiplayer_session()
{
    return *sim_world().multiplayer_session_ptr;
}

npc_lifetime_registry &game::npc_lifetimes()
{
    return *sim_world().npc_lifetimes_ptr;
}

player_control_registry &game::player_controls()
{
    return *sim_world().player_controls_ptr;
}

player_control &game::local_player_controller()
{
    return *sim_world().local_player_control_ptr;
}

dimension_id game::get_dimension_prefix()
{
    return sim_world().dimension_prefix;
}

void game::set_seed( unsigned int s )
{
    sim_world().seed = s;
}

namespace cata::lua_platform
{

faction_manager &game_factions( game &gm )
{
    return *gm.sim_world().faction_manager_ptr;
}

int game_safe_mode_value( const game &gm )
{
    return static_cast<int>( gm.sim_world().safe_mode );
}

std::vector<lua_turn_task> &game_avatar_turn_tasks( game &gm )
{
    return gm.sim_world().lua_avatar_turn_tasks;
}

} // namespace cata::lua_platform
