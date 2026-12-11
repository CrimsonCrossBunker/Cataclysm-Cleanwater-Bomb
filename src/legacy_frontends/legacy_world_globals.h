#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_LEGACY_WORLD_GLOBALS_H
#define CATA_SRC_LEGACY_FRONTENDS_LEGACY_WORLD_GLOBALS_H

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/message_routing.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class achievements_tracker;
class Character;
using avatar = Character;
class computer;
class const_talker;
class Creature;
class creature_tracker;
class event_bus;
class global_variables;
class item_location;
class item_wakeup_manager;
class map;
class mapbuffer;
class memorial_logger;
class mission_store;
class npc;
class overmapbuffer;
class scenario;
class scent_map;
class stats_tracker;
class talker;
class timed_event_manager;
class vehicle;
class viewer;
class weather_manager;
class worldfactory;
class zone_data;
class zone_manager;

// Process-level legacy single-world stores kept strictly for legacy_frontends,
// main.cpp, and legacy Catch2 tests. SIM (L0/L1) must never include this header
// or access these globals directly; SIM receives explicit WorldRuntime / store
// references instead.
extern mapbuffer MAPBUFFER;
extern overmapbuffer overmap_buffer;
extern std::unique_ptr<worldfactory> world_generator;

// Legacy reality-bubble and dialogue/view helpers for non-SIM callers (legacy_frontends and tests).
map &reality_bubble();
map &get_map();
viewer &get_player_view();
avatar &get_avatar();
Character &get_player_character();
achievements_tracker &get_achievements();
creature_tracker &get_creature_tracker();
event_bus &get_event_bus();
memorial_logger &get_memorial();
const scenario *get_scenario();
void set_scenario( const scenario *new_scenario );
scent_map &get_scent();
stats_tracker &get_stats();
timed_event_manager &get_timed_events();
item_wakeup_manager &get_item_wakeups();
weather_manager &get_weather();
const weather_manager &get_weather_const();
global_variables &get_globals();
zone_manager &get_zone_manager();
mission_store &get_missions();
options_manager &get_options();
void register_legacy_options_hooks( options_manager &mgr ) noexcept;

inline bool has_option( const std::string &name )
{
    return get_options().has_option( name );
}

template<typename T>
inline T get_option( const std::string &name, bool convert = false )
{
    return get_options().get_option( name ).value_as<T>( convert );
}
std::unique_ptr<talker> get_talker_for( Creature &me );
std::unique_ptr<talker> get_talker_for( Creature *me );
std::unique_ptr<talker> get_talker_for( avatar &me );
std::unique_ptr<talker> get_talker_for( avatar *me );
std::unique_ptr<talker> get_talker_for( npc &guy );
std::unique_ptr<talker> get_talker_for( npc *guy );
std::unique_ptr<talker> get_talker_for( item_location &it );
std::unique_ptr<talker> get_talker_for( item_location *it );
std::unique_ptr<talker> get_talker_for( vehicle &me );
std::unique_ptr<const_talker> get_talker_for( const vehicle &me );
std::unique_ptr<talker> get_talker_for( vehicle *me );
std::unique_ptr<talker> get_talker_for( zone_data &me );
std::unique_ptr<const_talker> get_talker_for( const zone_data &me );
std::unique_ptr<talker> get_talker_for( zone_data *me );
std::unique_ptr<talker> get_talker_for( computer &me );
std::unique_ptr<talker> get_talker_for( computer *me );
std::unique_ptr<talker> get_talker_for( const std::vector<std::string> &topics );

namespace calendar
{
extern time_point turn;
bool once_every( const time_duration &event_frequency );
} // namespace calendar

void bind_legacy_world_clock( ccb::sim::WorldRuntime &rt ) noexcept;
void bind_legacy_world_calendar( ccb::sim::WorldRuntime &rt ) noexcept;

// Legacy free-function message log facades retained strictly for legacy_frontends,
// main.cpp, and legacy Catch2 tests.
namespace Messages
{
using display_message_snapshot = ccb::sim::messages::display_message_snapshot;

std::vector<std::pair<std::string, std::string>> recent_messages( size_t count );
std::vector<std::pair<std::string, std::string>> recent_messages_with_formatting( size_t count );
bool has_debug_filter( debugmode::debug_filter type );
void add_msg( std::string msg );
void add_msg( const game_message_params &params, std::string msg );
void add_observer_msg( const game_message_params &params, std::string message,
                       const std::optional<player_id> &owner );
std::vector<std::pair<std::string, std::string>> recent_messages_for_player(
            size_t count, const player_id &recipient );
void clear_messages();
void deactivate();
size_t size();
bool has_undisplayed_messages();
void display_messages();
std::vector<display_message_snapshot> take_display_messages_snapshot( bool &out_log_from_top );
void serialize( JsonOut &json );
void deserialize( const JsonObject &json );
void bind_world( const ccb::sim::WorldRuntime *world ) noexcept;
} // namespace Messages

void add_msg( std::string msg );
template<typename ...Args>
inline void add_msg( const std::string &msg, Args &&... args )
{
    return add_msg( string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg( const char *const msg, Args &&... args )
{
    return add_msg( string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg( const translation &msg, Args &&... args )
{
    return add_msg( string_format( msg.translated(), std::forward<Args>( args )... ) );
}

void add_msg( const game_message_params &params, std::string msg );
template<typename ...Args>
inline void add_msg( const game_message_params &params, const std::string &msg, Args &&... args )
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg( params, string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg( const game_message_params &params, const char *const msg, Args &&... args )
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg( params, string_format( msg, std::forward<Args>( args )... ) );
}
template<typename ...Args>
inline void add_msg( const game_message_params &params, const translation &msg, Args &&... args )
{
    if( params.type == m_debug && !debug_mode ) {
        return;
    }
    return add_msg( params, string_format( msg.translated(), std::forward<Args>( args )... ) );
}

// Legacy global RNG facades retained strictly for legacy_frontends, main.cpp, and legacy Catch2 tests.
const ccb::sim::WorldRuntime *legacy_rng_world() noexcept;
cata_default_random_engine &rng_get_engine();
void rng_set_engine_seed( unsigned int seed );
unsigned int rng_bits();
int rng( int lo, int hi );
time_duration rng( time_duration lo, time_duration hi );
bool one_in( int chance );
bool x_in_y( double x, double y );
bool x_in_y( const time_duration &a, const time_duration &b );
double rng_float( double lo, double hi );
template<typename U>
units::quantity<double, U> rng_float( units::quantity<double, U> lo,
                                      units::quantity<double, U> hi )
{
    return ::rng_float( legacy_rng_world(), lo, hi );
}
units::angle random_direction();
bool one_turn_in( const time_duration &duration );
int dice( int number, int sides );
int roll_remainder( double value );
inline int roll_remainder( float value )
{
    return ::roll_remainder( legacy_rng_world(), value );
}
double rng_normal( double lo, double hi );
inline double rng_normal( double hi )
{
    return ::rng_normal( legacy_rng_world(), hi );
}
double normal_roll( double mean, double stddev );
double exponential_roll( double lambda );
double chi_squared_roll( double trial_num );
double rng_exponential( double min, double mean );
inline double rng_exponential( double mean )
{
    return ::rng_exponential( legacy_rng_world(), mean );
}
std::string random_string( size_t length );

template<typename C, typename D, typename V = typename C::value_type>
inline V random_entry( const C &container, D default_value )
{
    return ::random_entry( legacy_rng_world(), container, std::move( default_value ) );
}
template<typename C>
inline auto random_entry_opt( C &container ) ->
std::optional<decltype( std::ref( *container.begin() ) )>
{
    return ::random_entry_opt( legacy_rng_world(), container );
}
template<typename C, typename V = typename C::value_type>
inline V random_entry( const C &container )
{
    return ::random_entry( legacy_rng_world(), container );
}
template<typename C, typename V = typename C::value_type>
inline std::enable_if_t < !is_std_array<C>::value, const V & >
random_entry_ref( const C &container )
{
    return ::random_entry_ref( legacy_rng_world(), container );
}
template<typename V, std::size_t N>
inline const V &random_entry_ref( const std::array<V, N> &container )
{
    return ::random_entry_ref( legacy_rng_world(), container );
}
template<typename C, typename V = typename C::value_type>
inline V random_entry_removed( C &container )
{
    return ::random_entry_removed( legacy_rng_world(), container );
}

std::optional<tripoint_bub_ms> random_point( const tripoint_range<tripoint_bub_ms> &range,
        const std::function<bool( const tripoint_bub_ms & )> &predicate );
int rng_map_coord( int border );
template<typename Point>
Point rng_map_point( int border = 0 )
{
    return ::rng_map_point<Point>( legacy_rng_world(), border );
}
template<typename Tripoint>
Tripoint rng_map_point( int border, int z )
{
    return ::rng_map_point<Tripoint>( legacy_rng_world(), border, z );
}

class game;
extern std::unique_ptr<game> g;

#endif // CATA_SRC_LEGACY_FRONTENDS_LEGACY_WORLD_GLOBALS_H
