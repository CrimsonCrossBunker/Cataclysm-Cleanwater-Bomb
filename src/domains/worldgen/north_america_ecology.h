#pragma once
#ifndef CATA_SRC_NORTH_AMERICA_ECOLOGY_H
#define CATA_SRC_NORTH_AMERICA_ECOLOGY_H

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"

class mapgendata;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace north_america
{
float forest_adjustment( point_abs_omt pos );
double rural_city_multiplier( point_abs_om pos );
int population_band( point_abs_omt pos );
int rural_population_band( point_abs_omt pos );
int rural_town_size( point_abs_omt pos );
int named_city_size( int population );

struct urban_district {
    point_abs_omt center;
    std::size_t city_index;
    unsigned open_edges = 0;
};

const std::vector<urban_district> &urban_districts_in( point_abs_om pos );
std::optional<std::size_t> max_urban_city_in( point_abs_om pos );
bool in_urban_footprint( point_abs_omt pos, int margin = 0 );
bool urban_footprint_intersects_box( point_abs_omt lo_omt, point_abs_omt hi_omt, int margin = 0 );
// Development density within a populated atlas district, from 0 to 100.
int urban_density( const urban_district &district, point_abs_omt pos );
int urban_district_size();

inline constexpr int minimum_zoned_population = 100'000;

enum class urban_zone { housing, commercial, downtown, industrial, institutional };

struct city_zone_center {
    point_abs_omt center;
    int radius;
    urban_zone zone;
};

const std::array<city_zone_center, 4> &city_zone_centers( std::size_t city_index );
std::string ecoregion_code( point_abs_omt pos );
ter_id street_tree_at( point_abs_omt pos );
oter_id native_habitat_terrain( point_abs_omt pos, const oter_id &original );
oter_id wilderness_terrain( point_abs_omt pos, const oter_id &original,
                            const ccb::sim::WorldRuntime *world = nullptr );
oter_id canonical_wilderness_terrain( const oter_id &oter );
oter_id habitat_base_terrain( const oter_id &terrain );
bool farm_boundary_at( point_abs_omt pos );
bool is_regionalizable_farm_field_type( std::string_view type_id );
oter_id regional_rural_farm_terrain( const ccb::sim::WorldRuntime *world, point_abs_omt pos,
                                     const oter_id &original, const overmap_special_id &special,
                                     bool &release_special );
bool draw_native_habitat( mapgendata &dat );
bool draw_regional_farm_field( mapgendata &dat );
void place_native_vegetation( mapgendata &dat );
void place_native_farm_cover( mapgendata &dat );
} // namespace north_america

#endif // CATA_SRC_NORTH_AMERICA_ECOLOGY_H
