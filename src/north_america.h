#pragma once
#ifndef CATA_SRC_NORTH_AMERICA_H
#define CATA_SRC_NORTH_AMERICA_H

#include <string>
#include <string_view>
#include <vector>

#include "coordinates.h"
#include "regional_climate.h"
#include "type_id.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace north_america
{

enum class terrain { land, ocean, lake, river };

struct place {
    std::string country;
    std::string region;
    std::string name;
    point_abs_omt position;
    int population;
};

bool available();
bool active( const ccb::sim::WorldRuntime *world );
// WAVE2-CROSS-SHARD: pending src/domains/iuse/iuse_actor_deploy.cpp:583 (Shard B), legacy_frontends/, tests/
bool active();
bool offer_starting_city( const ccb::sim::WorldRuntime *world );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool offer_starting_city();
const std::vector<place> &cities();
const std::vector<size_t> &cities_in( point_abs_om overmap );
bool suitable_for_highway_intersection( point_abs_om overmap );
bool military_base_region( point_abs_om overmap, unsigned seed );
regional_climate::coordinates location( point_abs_ms position );
// Empty outside the covered land. Coordinates use the same projection as the terrain atlas.
std::string_view jurisdiction_at( point_abs_ms position );
overmap_special_id regional_house_for( std::string_view jurisdiction );
std::string chart_discovery_key( std::string_view jurisdiction );
// New ambient spawns only. Existing monsters and mission targets keep their saved types.
mtype_id regional_monster( const ccb::sim::WorldRuntime *world, const mtype_id &type,
                           point_abs_ms position );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
mtype_id regional_monster( const mtype_id &type, point_abs_ms position );

struct regional_loot_table;

// Supplies the origin for nested loot groups without changing non-geographic item APIs.
class scoped_regional_loot
{
    public:
        explicit scoped_regional_loot( const ccb::sim::WorldRuntime *world, point_abs_ms position );
        // WAVE2-CROSS-SHARD: pending src/domains/creatures/mon_pets_items.cpp:366, mon_turns_death.cpp:465 (Shard D), tests/
        explicit scoped_regional_loot( point_abs_ms position );
        ~scoped_regional_loot();
        scoped_regional_loot( const scoped_regional_loot & ) = delete;
        scoped_regional_loot &operator=( const scoped_regional_loot & ) = delete;

    private:
        const regional_loot_table *previous;
};

const item_group_id &regional_item_group( const item_group_id &base );
const std::string &civic_flag_variant();
// The caller can include a border to make shoreline classification independent of generation order.
std::vector<terrain> raster( point_abs_omt origin, int width, int height, int stride = 1,
                             bool chart = false );

} // namespace north_america

#endif // CATA_SRC_NORTH_AMERICA_H
