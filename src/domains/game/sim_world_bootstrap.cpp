#include "domains/game/sim_world_bootstrap.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_command_handlers.h"
#include "domains/game/world_ops.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "domains/systems/achievement.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/game/gamemode.h"
#include "domains/game/init.h"
#include "domains/items/item_wakeup.h"
#include "domains/combat/kill_tracker.h"
#include "domains/systems/magic.h"
#include "core/map_fwd.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/past_achievements_info.h"
#include "domains/character/player_control.h"
#include "domains/map/power_network.h"
#include "domains/creatures/scent_map.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/content_database.h"
#include "sim/world/sim_config.h"
#include "sim/world/simulation_region.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_sim_ops.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"

namespace
{

const dimension_id dimension_world_default( "default" );

scent_map *resolve_world_scent( const ccb::sim::WorldRuntime &rt ) noexcept
{
    if( rt.mp_hooks() != nullptr ) {
        if( scent_map *const regional = rt.mp_hooks()->scent_for_active_map( rt ) ) {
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

namespace ccb::internal::game_split
{

ccb::sim::SimWorld &sim_world_ref( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld *const sw = wr.sim_world();
    cata_assert( sw != nullptr );
    return *sw;
}

const ccb::sim::SimWorld &sim_world_ref( const ccb::sim::WorldRuntime &wr )
{
    const ccb::sim::SimWorld *const sw = wr.sim_world();
    cata_assert( sw != nullptr );
    return *sw;
}

} // namespace ccb::internal::game_split

namespace ccb::sim
{

SimWorld::SimWorld() :
    scent_ptr(),
    achievements_tracker_ptr(
        *stats_tracker_ptr,
        [this]( const achievement * a, bool enabled )
{
    achievement_attained( owner_runtime, a, enabled );
},
[this]( const achievement *a, bool enabled )
{
    achievement_failed( owner_runtime, a, enabled );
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

namespace ccb::domains::game
{

std::unique_ptr<ccb::sim::WorldRuntime> bootstrap_world_runtime( BootstrapWorldConfig cfg )
{
    auto sim_world_owned = std::make_shared<ccb::sim::SimWorld>();
    ccb::sim::SimWorld &sw = *sim_world_owned;

    mapbuffer *submaps = cfg.submaps;
    overmapbuffer *overmaps = cfg.overmaps;
    worldfactory *worlds = cfg.worlds;
    zone_manager *zones = cfg.zones;
    options_manager *opts = cfg.opts;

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

    sw.session_domain_ops_ptr = create_session_domain_ops();
    sw.mp_hooks_ptr = std::move( cfg.mp_hooks );
    sw.multiplayer_session_ptr = std::move( cfg.multiplayer_session );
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
    services.primary_character = &sw.u;
    services.player_view = &sw.u;
    services.active_scenario = sw.scen;
    services.worlds = worlds;
    services.current_world = worlds->current_world;
    services.multiplayer_session = sw.multiplayer_session_ptr.get();
    services.factions = &*sw.faction_manager_ptr;
    services.kills = &*sw.kill_tracker_ptr;
    services.spells = &*sw.spell_events_ptr;
    services.power_networks = &*sw.power_networks_ptr;
    services.session_domain_ops = sw.session_domain_ops_ptr.get();
    services.mp_hooks = sw.mp_hooks_ptr.get();

    auto runtime_ptr = std::make_unique<ccb::sim::WorldRuntime>( services, cfg.seed );
    ccb::sim::WorldRuntime *const rt = runtime_ptr.get();
    sw.owner_runtime = rt;
    sw.sim_ops_ptr = create_world_sim_ops( *rt );
    rt->set_sim_ops( sw.sim_ops_ptr.get() );

    rt->attach_sim_world( std::move( sim_world_owned ) );
    rt->regions().register_primary( sw.primary_region_ptr.get() );
    if( cfg.owner_thread_id != 0 ) {
        rt->bind_owner_thread( cfg.owner_thread_id );
    }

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
    if( cfg.bind_global_singletons ) {
        if( DynamicDataLoader::get_instance().options() == nullptr ) {
            DynamicDataLoader::get_instance().bind_options( opts );
        }
        DynamicDataLoader::get_instance().bind_runtime( rt );
        if( rt != nullptr ) {
            get_craft_reservations( *rt ).bind_world( rt );
        }
        ccb::sim::messages::bind_world( rt );
    }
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
    if( sw.mp_hooks_ptr != nullptr ) {
        sw.mp_hooks_ptr->bind_world_session( *rt );
    }
    sw.spell_events_ptr->bind_world( rt );

    register_default_world_commands( *rt );
    reset_light_level( *rt );

    sw.event_bus_ptr->subscribe( &*sw.stats_tracker_ptr );
    sw.event_bus_ptr->subscribe( &*sw.kill_tracker_ptr );
    sw.event_bus_ptr->subscribe( &*sw.memorial_logger_ptr );
    sw.event_bus_ptr->subscribe( &*sw.achievements_tracker_ptr );
    sw.event_bus_ptr->subscribe( &*sw.spell_events_ptr );

    return runtime_ptr;
}

} // namespace ccb::domains::game
