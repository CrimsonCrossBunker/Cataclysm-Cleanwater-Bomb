#pragma once
#ifndef CATA_SRC_DOMAINS_SAVEGAME_SAVEGAME_INTERNAL_H
#define CATA_SRC_DOMAINS_SAVEGAME_SAVEGAME_INTERNAL_H

#include <list> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

class Character;
class JsonObject;
class JsonOut;
class item;
class player_id;
class submap;
struct basecamp_platform_recipe_escrow_item;
struct basecamp_platform_task;
struct item_comp;
struct maptile_soa;
struct terrain_growth_state;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

void serialize( const item_comp &value, JsonOut &jsout );
void deserialize( item_comp &value, const JsonObject &jo );

namespace ccb::internal::savegame_split
{

std::unordered_map<ter_str_id, std::pair<ter_str_id, furn_str_id>> &ter_migrations();
std::unordered_map<furn_str_id, std::pair<ter_str_id, furn_str_id>> &furn_migrations();
std::unordered_map<trap_str_id, trap_str_id> &tr_migrations();
std::unordered_map<field_type_str_id, field_type_str_id> &field_migrations();
std::set<itype_id> &charge_removal_blacklist();
std::set<itype_id> &temperature_removal_blacklist();

tripoint_bub_ms read_legacy_creature_pos( const JsonObject &data );
void split_loaded_stackable_container_contents( std::list<item> &items );
void split_loaded_stackable_container_contents( std::vector<item> &items );
void load_legacy_character_body_parts( Character &who, const JsonObject &data );

void read_recipe_escrow( const JsonObject &source,
                         std::vector<basecamp_platform_recipe_escrow_item> &escrow,
                         bool &structurally_valid );
void read_basecamp_platform_task_work(
    const JsonObject &task_data, basecamp_platform_task &task,
    bool upgrade_payload_present,
    const std::vector<basecamp_platform_recipe_escrow_item> &preserved_upgrade_escrow,
    bool preserved_upgrade_escrow_structurally_valid, bool &valid );
void validate_basecamp_platform_task_work_state(
    const basecamp_platform_task &task, bool escrow_terminal, bool &valid,
    ccb::sim::WorldRuntime *world = nullptr );

void store_player_session_fields( const Character &who, JsonOut &json );
player_id validate_restored_player_id( const JsonObject &data );
void load_player_session_fields( Character &who, const player_id &restored_player,
                                 const JsonObject &data );
void migrate_character_bionics( Character &who );

void store_submap_uniform_terrain( JsonOut &jsout, const ter_id &uniform_ter );
void store_submap_terrain_and_rad(
    JsonOut &jsout, const maptile_soa &m,
    const std::map<point_sm_ms, terrain_growth_state> &terrain_growth,
    const std::map<point_sm_ms, int> &finite_liquids );
void store_submap_tile_contents( JsonOut &jsout, const submap &sm, const maptile_soa &m );

} // namespace ccb::internal::savegame_split

#endif // CATA_SRC_DOMAINS_SAVEGAME_SAVEGAME_INTERNAL_H
