#pragma once
#ifndef CATA_SRC_NORTH_AMERICA_H
#define CATA_SRC_NORTH_AMERICA_H

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_climate.h"
#include "domains/systems/type_id.h"

class mapgendata;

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
// STEP3-LEGACY-WRAPPER (LF-ONLY): legacy_frontends/overmap_ui.cpp, tests/north_america_test.cpp
bool active();
bool offer_starting_city( const ccb::sim::WorldRuntime *world );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool offer_starting_city();
const std::vector<place> &cities();
const std::vector<std::size_t> &cities_in( point_abs_om overmap );
const std::vector<point_abs_omt> &public_campuses_in( point_abs_om overmap );
bool suitable_for_highway_intersection( point_abs_om overmap );
bool military_base_region( point_abs_om overmap, unsigned seed );
regional_climate::coordinates location( point_abs_ms position );
point_abs_ms position_at( regional_climate::coordinates geo );
bool is_ocean_at( point_abs_ms position );
std::optional<int> ocean_bed_layer( const ccb::sim::WorldRuntime *world, point_abs_omt position );
std::optional<int> ocean_bed_layer( point_abs_omt position );
// Empty outside the covered land. Coordinates use the same projection as the terrain atlas.
std::string_view jurisdiction_at( point_abs_ms position );
std::string jurisdiction_name_at( point_abs_ms position );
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
        ~scoped_regional_loot();
        scoped_regional_loot( const scoped_regional_loot & ) = delete;
        scoped_regional_loot &operator=( const scoped_regional_loot & ) = delete;

    private:
        const regional_loot_table *previous;
};

// The override is owned by the regional table; nullptr means to keep the original group.
const item_group_id *regional_item_group( const item_group_id &base );
const std::string &civic_flag_variant();
// The caller can include a border to make shoreline classification independent of generation order.
std::vector<terrain> raster( point_abs_omt origin, int width, int height, int stride = 1,
                             bool chart = false );
std::vector<terrain> cached_terrain_rect( const ccb::sim::WorldRuntime *world,
        point_abs_omt origin, int width, int height );
void shape_shoreline( mapgendata &dat );
bool dry_building_site( const ccb::sim::WorldRuntime *world, point_abs_omt position );
bool dry_building_site( point_abs_omt position );
bool shoreline_water_tiles( const ccb::sim::WorldRuntime *world, point_abs_omt position,
                            std::array<terrain, 2 * SEEX * 2 * SEEY> &kinds,
                            std::array<double, 2 * SEEX * 2 * SEEY> *distances = nullptr );
bool shoreline_water_tiles( point_abs_omt position,
                            std::array<terrain, 2 * SEEX * 2 * SEEY> &kinds,
                            std::array<double, 2 * SEEX * 2 * SEEY> *distances = nullptr );

namespace detail
{
struct feature;
const std::vector<feature> &atlas_lakes();
std::size_t atlas_lake_count();
const feature &atlas_lake_at( std::size_t index );
const std::vector<feature> &atlas_rivers();
std::size_t atlas_river_count();
const feature &atlas_river_at( std::size_t index );
const std::vector<std::vector<point>> &feature_paths( const feature &f );
const std::vector<std::pair<point, point>> *feature_band_edges( const feature &f, int band );
std::pair<point, point> feature_bounds( const feature &f );
int edge_band_for_y( int y );
bool feature_contains( const feature &f, point p );
bool atlas_loaded();
bool atlas_contains_land( point p );
void for_each_land_in( point min, point max, const std::function<bool( const feature & )> &fn );
void for_each_lake_in( point min, point max, const std::function<bool( const feature & )> &fn );
void for_each_lake_at( point p, const std::function<bool( const feature & )> &fn );
void for_each_lake_near( point p, point padding, const std::function<bool( const feature & )> &fn );
void for_each_river_in( point min, point max, point padding,
                        const std::function<bool( const feature & )> &fn );
bool river_near( point p, int radius );
point water_bucket_cell( point p );
void paint_water_mask( point first_sample, int width, int height, int spacing,
                       std::vector<terrain> &tiles );
std::vector<point> nearest_water_cells( const std::vector<terrain> &mask, int width, int height );
} // namespace detail

} // namespace north_america

#endif // CATA_SRC_NORTH_AMERICA_H
