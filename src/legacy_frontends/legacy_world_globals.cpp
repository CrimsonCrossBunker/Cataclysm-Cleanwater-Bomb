#include "legacy_frontends/legacy_world_globals.h"

#include "domains/systems/achievement.h"
#include "avatar.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/sim_world.h"
#include "domains/systems/event_bus.h"
#include "game.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "domains/items/item_wakeup.h"
#include "core/map_fwd.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/memorial_logger.h"
#include "domains/missions/mission.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/scenario.h"
#include "domains/creatures/scent_map.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/stats_tracker.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/timed_event.h"
#include "domains/vehicles/vehicle.h"
#include "domains/game/viewer.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"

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
    g->runtime().assign_scenario( new_scenario );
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
        register_legacy_options_hooks( *g->runtime().options() );
        return *g->runtime().options();
    }
    static options_manager legacy_options;
    register_legacy_options_hooks( legacy_options );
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
    rt.rng_engine() = ccb::sim::random::engine( nullptr );
    bind_legacy_world_calendar( rt );
}

namespace
{
const ccb::sim::WorldRuntime *legacy_message_world() noexcept
{
    return g != nullptr ? &g->runtime() : nullptr;
}
} // namespace

const ccb::sim::WorldRuntime *legacy_rng_world() noexcept
{
    return legacy_message_world();
}

cata_default_random_engine &rng_get_engine()
{
    return ccb::sim::random::engine( legacy_message_world() );
}

void rng_set_engine_seed( const unsigned int seed )
{
    ccb::sim::random::seed( nullptr, seed );
    if( const ccb::sim::WorldRuntime *const w = legacy_message_world() ) {
        ccb::sim::random::seed( w, seed );
    }
}

unsigned int rng_bits()
{
    return ccb::sim::random::bits( legacy_message_world() );
}

int rng( const int lo, const int hi )
{
    return ccb::sim::random::range( legacy_message_world(), lo, hi );
}

time_duration rng( const time_duration lo, const time_duration hi )
{
    return ccb::sim::random::range( legacy_message_world(), lo, hi );
}

bool one_in( const int chance )
{
    return ccb::sim::random::chance( legacy_message_world(), chance );
}

bool x_in_y( const double x, const double y )
{
    return ccb::sim::random::ratio( legacy_message_world(), x, y );
}

bool x_in_y( const time_duration &a, const time_duration &b )
{
    return ccb::sim::random::ratio( legacy_message_world(), a, b );
}

double rng_float( const double lo, const double hi )
{
    return ::rng_float( legacy_message_world(), lo, hi );
}

units::angle random_direction()
{
    return ::random_direction( legacy_message_world() );
}

bool one_turn_in( const time_duration &duration )
{
    return ::one_turn_in( legacy_message_world(), duration );
}

int dice( const int number, const int sides )
{
    return ::dice( legacy_message_world(), number, sides );
}

int roll_remainder( const double value )
{
    return ::roll_remainder( legacy_message_world(), value );
}

double rng_normal( const double lo, const double hi )
{
    return ::rng_normal( legacy_message_world(), lo, hi );
}

double normal_roll( const double mean, const double stddev )
{
    return ::normal_roll( legacy_message_world(), mean, stddev );
}

double exponential_roll( const double lambda )
{
    return ::exponential_roll( legacy_message_world(), lambda );
}

double chi_squared_roll( const double trial_num )
{
    return ::chi_squared_roll( legacy_message_world(), trial_num );
}

double rng_exponential( const double min, const double mean )
{
    return ::rng_exponential( legacy_message_world(), min, mean );
}

std::string random_string( const size_t length )
{
    return ::random_string( legacy_message_world(), length );
}

std::optional<tripoint_bub_ms> random_point( const tripoint_range<tripoint_bub_ms> &range,
        const std::function<bool( const tripoint_bub_ms & )> &predicate )
{
    return ::random_point( legacy_message_world(), range, predicate );
}

int rng_map_coord( const int border )
{
    return ::rng_map_coord( legacy_message_world(), border );
}

namespace Messages
{
std::vector<std::pair<std::string, std::string>> recent_messages( const size_t count )
{
    return ccb::sim::messages::recent( legacy_message_world(), count );
}

std::vector<std::pair<std::string, std::string>> recent_messages_with_formatting(
            const size_t count )
{
    return ccb::sim::messages::recent( legacy_message_world(), count, true );
}

bool has_debug_filter( debugmode::debug_filter type )
{
    return ccb::sim::messages::filter( type );
}

void add_msg( std::string msg )
{
    ccb::sim::messages::push( legacy_message_world(), std::move( msg ) );
}

void add_msg( const game_message_params &params, std::string msg )
{
    ccb::sim::messages::push( legacy_message_world(), params, std::move( msg ) );
}

void add_observer_msg( const game_message_params &params, std::string message,
                       const std::optional<player_id> &owner )
{
    ccb::sim::messages::observer( legacy_message_world(), params, std::move( message ), owner );
}

std::vector<std::pair<std::string, std::string>> recent_messages_for_player(
            const size_t count, const player_id &recipient )
{
    return ccb::sim::messages::recent_for_player( legacy_message_world(), count, recipient );
}

void clear_messages()
{
    ccb::sim::messages::clear( legacy_message_world() );
}

void deactivate()
{
    ccb::sim::messages::deactivate( legacy_message_world() );
}

size_t size()
{
    return ccb::sim::messages::size( legacy_message_world() );
}

bool has_undisplayed_messages()
{
    return ccb::sim::messages::has_undisplayed( legacy_message_world() );
}

void display_messages()
{
    ccb::sim::messages::display( legacy_message_world() );
}

std::vector<display_message_snapshot> take_display_messages_snapshot( bool &out_log_from_top )
{
    return ccb::sim::messages::snapshot( legacy_message_world(), out_log_from_top );
}

void serialize( JsonOut &json )
{
    ccb::sim::messages::serialize( legacy_message_world(), json );
}

void deserialize( const JsonObject &json )
{
    ccb::sim::messages::deserialize( legacy_message_world(), json );
}

void bind_world( const ccb::sim::WorldRuntime *const world ) noexcept
{
    ccb::sim::messages::bind_world( world );
}
} // namespace Messages

void add_msg( std::string msg )
{
    Messages::add_msg( std::move( msg ) );
}

void add_msg( const game_message_params &params, std::string msg )
{
    Messages::add_msg( params, std::move( msg ) );
}
