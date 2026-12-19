#pragma once
#ifndef CATA_SRC_OVERMAP_CITY_INTERNAL_H
#define CATA_SRC_OVERMAP_CITY_INTERNAL_H

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "domains/map/point.h"
#include "domains/systems/common_types.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/omdata.h"

struct city;
class overmap;
struct region_settings_city;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace north_america
{
struct place;
struct road_cell;
struct urban_district;
} // namespace north_america

namespace ccb::internal::overmap_city
{

using urban_zone = north_america::urban_zone;

struct atlas_lot {
    tripoint_om_omt pos;
    const city *town = nullptr;
    overmap_special_id regional_house;
    urban_zone zone = urban_zone::housing;
    std::array<om_direction::type, 4> entrances = {};
    unsigned frontage = 0;
    bool dense = false;
};

struct urban_region_profile {
    int gun_scale = 100;
    int bank_scale = 100;
    int coffee_scale = 100;
    int bakery_scale = 100;
    int bodega_scale = 100;
    int auto_scale = 100;
    int dining_scale = 100;
    int dive_weight = 1;
    int multifamily_core = 30;
    int multifamily_edge = 14;
};

struct urban_buildings {
    std::vector<overmap_special_id> large;
    std::vector<overmap_special_id> small;
};

constexpr int atlas_max_infill_depth = 4;

inline int urban_cell( const point_om_omt &p )
{
    return p.y() * OMAPX + p.x();
}

urban_region_profile region_profile_for( std::string_view code, const std::string &city_name );
overmap_special_id pick_regional_retail( const ccb::sim::WorldRuntime *world,
        const urban_region_profile &p, urban_zone zone,
        bool mixed_downtown, bool rural_town );
overmap_special_id pick_atlas_house( const ccb::sim::WorldRuntime *world,
                                     const urban_region_profile &p,
                                     const overmap_special_id &regional_house, bool dense,
                                     const region_settings_city &city_spec );
const urban_buildings &buildings_for( urban_zone zone );
int regional_park_per_mille( const north_america::place &owner, point_abs_omt pos );

void place_atlas_service_lanes( overmap &om, const point_abs_omt &origin,
                                const std::vector<const north_america::place *> &owners,
                                const std::vector<atlas_lot> &fronts,
                                const std::vector<atlas_lot> &lane_housing,
                                std::vector<unsigned char> &blocked_roads );

void populate_atlas_neighborhood_lots(
    overmap &om, const region_settings_city &city_spec, const point_abs_omt &origin,
    bool mapped_highways,
    const std::vector<north_america::urban_district> &districts,
    const std::unordered_map<const north_america::place *, urban_region_profile> &city_profiles,
    const std::vector<unsigned char> &blocked_roads,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &special_placements,
    const std::vector<const north_america::place *> &owners,
    std::unordered_set<point_om_omt> &city_tiles,
    std::vector<atlas_lot> &fronts,
    const std::vector<atlas_lot> &lane_housing,
    const std::array < std::vector<atlas_lot>, atlas_max_infill_depth - 1 > &interiors );

void trim_unbuilt_urban_stubs(
    overmap &om, const point_abs_omt &origin,
    const std::vector<north_america::road_cell> &streets,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &special_placements,
    std::unordered_set<point_om_omt> &city_tiles,
    const oter_id &default_ground,
    bool mapped_highways, bool city_streets );

} // namespace ccb::internal::overmap_city

#endif // CATA_SRC_OVERMAP_CITY_INTERNAL_H
