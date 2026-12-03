#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_LEGACY_WORLD_GLOBALS_H
#define CATA_SRC_LEGACY_FRONTENDS_LEGACY_WORLD_GLOBALS_H

#include <memory>
#include <string>
#include <vector>

#include "calendar.h"
#include "options.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class achievements_tracker;
class avatar;
class Character;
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

#endif // CATA_SRC_LEGACY_FRONTENDS_LEGACY_WORLD_GLOBALS_H
