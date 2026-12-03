#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_LEGACY_WORLD_GLOBALS_H
#define CATA_SRC_LEGACY_FRONTENDS_LEGACY_WORLD_GLOBALS_H

#include <memory>
#include <string>
#include <vector>

class avatar;
class Character;
class computer;
class const_talker;
class Creature;
class item_location;
class map;
class mapbuffer;
class npc;
class overmapbuffer;
class talker;
class vehicle;
class viewer;
class worldfactory;
class zone_data;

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

#endif // CATA_SRC_LEGACY_FRONTENDS_LEGACY_WORLD_GLOBALS_H
