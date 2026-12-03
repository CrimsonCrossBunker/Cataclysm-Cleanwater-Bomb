#include "legacy_frontends/legacy_world_globals.h"

#include "achievement.h"
#include "avatar.h"
#include "character.h"
#include "clzones.h"
#include "computer.h"
#include "creature.h"
#include "creature_tracker.h"
#include "domains/game/sim_world.h"
#include "event_bus.h"
#include "game.h"
#include "global_vars.h"
#include "item_location.h"
#include "item_wakeup.h"
#include "map.h"
#include "mapbuffer.h"
#include "memorial_logger.h"
#include "mission.h"
#include "npc.h"
#include "overmapbuffer.h"
#include "scenario.h"
#include "scent_map.h"
#include "sim/world/world_runtime.h"
#include "stats_tracker.h"
#include "talker.h"
#include "timed_event.h"
#include "vehicle.h"
#include "viewer.h"
#include "weather.h"
#include "worldfactory.h"

mapbuffer MAPBUFFER;
overmapbuffer overmap_buffer;
std::unique_ptr<worldfactory> world_generator;

map &reality_bubble()
{
    return *g->runtime().primary_map();
}

map &get_map()
{
    return g->runtime().current_map();
}

viewer &get_player_view()
{
    return *g->runtime().player_view();
}

avatar &get_avatar()
{
    return g->runtime().u();
}

Character &get_player_character()
{
    return g->runtime().player();
}

achievements_tracker &get_achievements()
{
    return *g->runtime().achievements();
}

creature_tracker &get_creature_tracker()
{
    return *g->runtime().creatures();
}

event_bus &get_event_bus()
{
    return *g->runtime().events();
}

memorial_logger &get_memorial()
{
    return *g->runtime().memorial();
}

const scenario *get_scenario()
{
    return g->runtime().scenario_ptr();
}

void set_scenario( const scenario *new_scenario )
{
    g->sim_world().scen = new_scenario;
    g->runtime().set_scenario( new_scenario );
}

scent_map &get_scent()
{
    return *g->runtime().scent();
}

stats_tracker &get_stats()
{
    return *g->runtime().stats();
}

timed_event_manager &get_timed_events()
{
    return *g->runtime().timed_events();
}

item_wakeup_manager &get_item_wakeups()
{
    return *g->runtime().item_wakeups();
}

weather_manager &get_weather()
{
    return *g->runtime().weather();
}

const weather_manager &get_weather_const()
{
    return *g->runtime().weather();
}

global_variables &get_globals()
{
    return *g->runtime().globals();
}

zone_manager &get_zone_manager()
{
    if( g != nullptr && g->runtime().zones() != nullptr ) {
        return *g->runtime().zones();
    }
    static zone_manager legacy_zones;
    return legacy_zones;
}

mission_store &get_missions()
{
    if( g != nullptr && g->runtime().missions() != nullptr ) {
        return *g->runtime().missions();
    }
    static mission_store legacy_missions;
    return legacy_missions;
}

options_manager &get_options()
{
    if( g != nullptr && g->runtime().options() != nullptr ) {
        return *g->runtime().options();
    }
    static options_manager legacy_options;
    return legacy_options;
}

std::unique_ptr<talker> get_talker_for( Creature &me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( Creature *me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( avatar &me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( avatar *me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( npc &guy )
{
    return talker::create( guy );
}

std::unique_ptr<talker> get_talker_for( npc *guy )
{
    return talker::create( guy );
}

std::unique_ptr<talker> get_talker_for( item_location &it )
{
    return talker::create( it );
}

std::unique_ptr<talker> get_talker_for( item_location *it )
{
    return talker::create( it );
}

std::unique_ptr<talker> get_talker_for( vehicle &me )
{
    return talker::create( me );
}

std::unique_ptr<const_talker> get_talker_for( const vehicle &me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( vehicle *me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( zone_data &me )
{
    return talker::create( me );
}

std::unique_ptr<const_talker> get_talker_for( const zone_data &me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( zone_data *me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( computer &me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( computer *me )
{
    return talker::create( me );
}

std::unique_ptr<talker> get_talker_for( const std::vector<std::string> &topics )
{
    return talker::create( topics );
}

time_point calendar::turn = calendar::turn_zero;

bool calendar::once_every( const time_duration &event_frequency )
{
    return calendar::once_every( calendar::turn, event_frequency );
}

namespace
{
std::int64_t legacy_clock_read( void * )
{
    return to_turn<int>( calendar::turn );
}

void legacy_clock_write( void *, std::int64_t t )
{
    calendar::turn = time_point::from_turn( static_cast<int>( t ) );
}
} // namespace

void bind_legacy_world_clock( ccb::sim::WorldRuntime &rt ) noexcept
{
    rt.clock().bind_external( legacy_clock_read, legacy_clock_write, nullptr );
}
