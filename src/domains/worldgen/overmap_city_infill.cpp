#include "domains/worldgen/overmap_city_internal.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/common_types.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/city.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/regional_settings.h"

static const oter_type_str_id oter_type_road( "road" );

static const overmap_special_id overmap_special_botanical_garden( "botanical_garden" );
static const overmap_special_id overmap_special_hospital( "hospital" );
static const overmap_special_id overmap_special_nature_trail_city( "nature_trail_city" );
static const overmap_special_id overmap_special_park( "park" );
static const overmap_special_id overmap_special_park_5( "park_5" );
static const overmap_special_id overmap_special_park_7( "park_7" );
static const overmap_special_id overmap_special_park_central_2x2( "park_central_2x2" );
static const overmap_special_id overmap_special_park_corner_L( "park_corner_L" );
static const overmap_special_id overmap_special_park_greenway_3x1( "park_greenway_3x1" );
static const overmap_special_id overmap_special_park_regional_3x2( "park_regional_3x2" );
static const overmap_special_id overmap_special_playground( "playground" );
static const overmap_special_id overmap_special_s_apt( "s_apt" );
static const overmap_special_id overmap_special_s_apt_2( "s_apt_2" );
static const overmap_special_id overmap_special_shopping_plaza( "shopping_plaza" );
static const overmap_special_id
overmap_special_urban_13_dense_house_apt_house( "urban_13_dense_house_apt_house" );
static const overmap_special_id
overmap_special_urban_14_dense_house_mart_food( "urban_14_dense_house_mart_food" );
static const overmap_special_id
overmap_special_urban_25_dense_diner_apt( "urban_25_dense_diner_apt" );
static const overmap_special_id overmap_special_urban_29_dense_row( "urban_29_dense_row" );
static const overmap_special_id overmap_special_urban_35_hospital( "urban_35_hospital" );

namespace ccb::internal::overmap_city
{

namespace
{

bool touches_apartment_tower( const overmap &om, const tripoint_om_omt &tile )
{
    for( const om_direction::type dir : om_direction::all ) {
        const tripoint_om_omt adjacent = tile + om_direction::displace( dir );
        if( overmap::inbounds( adjacent ) ) {
            const std::string &type = om.ter( adjacent )->get_type_id().str();
            if( type.rfind( "apartments_con_tower_", 0 ) == 0 ||
                type.rfind( "apartments_mod_tower_", 0 ) == 0 ) {
                return true;
            }
        }
    }
    return false;
}

bool try_place_atlas_special(
    overmap &om, const point_abs_omt &origin, const atlas_lot &lot, const overmap_special_id &id,
    om_direction::type direction,
    const std::vector<unsigned char> &blocked_roads,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &special_placements,
    const std::vector<const north_america::place *> &owners,
    std::unordered_set<point_om_omt> &city_tiles,
    std::unordered_map<const north_america::place *, std::unordered_set<overmap_special_id>>
    &placed_unique,
    std::unordered_map<overmap_special_id, std::vector<tripoint_rel_omt>> &footprints,
    double max_relief_m = north_america::floor_height_m )
{
    if( id.is_null() || !id.is_valid() || city_tiles.count( lot.pos.xy() ) ) {
        return false;
    }
    const overmap_special &special = *id;
    const bool city_unique = special.has_flag( "CITY_UNIQUE" );
    const north_america::place *owner = owners[urban_cell( lot.pos.xy() )];
    if( ( city_unique && owner != nullptr && placed_unique[owner].count( id ) ) ||
        !special.get_constraints().city_size.contains( lot.town->size ) ) {
        return false;
    }
    auto [footprint, first_visit] = footprints.try_emplace( id );
    if( first_visit ) {
        for( const overmap_special_locations &entry : special.required_locations() ) {
            footprint->second.push_back( entry.p );
        }
    }
    ( void )origin;
    const bool use_elevation = north_america::elevation_active( om.world() );
    double low = 0.0;
    double high = 0.0;
    if( use_elevation ) {
        low = high = om.cached_surface_elevation_center( lot.pos.xy() );
    }
    const bool single_column = !footprint->second.empty() &&
                               std::all_of( footprint->second.begin(), footprint->second.end(),
    []( const tripoint_rel_omt & p ) {
        return p.xy().raw() == point::zero;
    } );
    const int margin = single_column ? 0 : 1;
    const bool apartment_tower = id.str() == "apartments_con_new" ||
                                 id.str() == "apartments_mod_new";
    for( const tripoint_rel_omt &offset : footprint->second ) {
        const tripoint_om_omt tile = lot.pos + om_direction::rotate( offset, direction );
        if( !overmap::inbounds( tile, margin ) || special_placements.count( tile ) ||
            ( offset.z() == 0 && ( city_tiles.count( tile.xy() ) ||
                                   blocked_roads[tile.y() * OMAPX + tile.x()] != 0 ||
                                   owners[urban_cell( tile.xy() )] != owners[urban_cell( lot.pos.xy() )] ||
                                   ( apartment_tower && touches_apartment_tower( om, tile ) ) ) ) ) {
            return false;
        }
        if( use_elevation && offset.z() == 0 && tile != lot.pos ) {
            const double height = om.cached_surface_elevation_center( tile.xy() );
            low = std::min( low, height );
            high = std::max( high, height );
            if( high - low > max_relief_m ) {
                return false;
            }
        }
    }
    if( !om.can_place_special( special, lot.pos, direction, false, margin ) ) {
        return false;
    }
    for( const tripoint_om_omt &used : om.place_special( special, lot.pos, direction,
            *lot.town, false, false, margin ) ) {
        city_tiles.insert( used.xy() );
    }
    if( city_unique && owner != nullptr ) {
        placed_unique[owner].insert( id );
    }
    return true;
}

struct atlas_lot_placer {
    overmap &om;
    const point_abs_omt &origin;
    const std::vector<unsigned char> &blocked_roads;
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &special_placements;
    const std::vector<const north_america::place *> &owners;
    const std::unordered_map<const north_america::place *, urban_region_profile> &city_profiles;
    std::unordered_set<point_om_omt> &city_tiles;
    std::unordered_map<const north_america::place *, std::unordered_set<overmap_special_id>>
            placed_unique = {};
    std::unordered_map<overmap_special_id, std::vector<tripoint_rel_omt>> footprints = {};
    std::size_t park_budget = 0;
    std::size_t park_tiles_placed = 0;
    std::vector<point_om_omt> park_anchors = {};
    std::vector<point_om_omt> large_park_anchors = {};

    bool try_place( const atlas_lot &lot, const overmap_special_id &id,
                    om_direction::type dir,
                    double max_relief_m = north_america::floor_height_m ) {
        return try_place_atlas_special( om, origin, lot, id, dir, blocked_roads, special_placements,
                                        owners, city_tiles, placed_unique, footprints,
                                        max_relief_m );
    }

    bool try_place_park( const atlas_lot &lot, const overmap_special_id &id,
                         om_direction::type dir, bool is_large ) {
        const std::size_t before = city_tiles.size();
        if( !try_place( lot, id, dir ) ) {
            return false;
        }
        park_tiles_placed += city_tiles.size() - before;
        park_anchors.push_back( lot.pos.xy() );
        if( is_large ) {
            large_park_anchors.push_back( lot.pos.xy() );
        }
        return true;
    }

    const urban_region_profile &profile_for( const atlas_lot &lot ) const {
        static const urban_region_profile fallback;
        const north_america::place *owner = owners[urban_cell( lot.pos.xy() )];
        const auto it = owner != nullptr ? city_profiles.find( owner ) : city_profiles.end();
        return it != city_profiles.end() ? it->second : fallback;
    }
};

bool park_spaced( const std::vector<point_om_omt> &anchors, point_om_omt pos, int min_dist )
{
    return std::none_of( anchors.begin(), anchors.end(), [pos, min_dist]( point_om_omt other ) {
        return square_dist( pos, other ) < min_dist;
    } );
}

bool is_highway_buffer_lot( const overmap &om, const point_abs_omt &origin, point_om_omt pos )
{
    for( int dy = -2; dy <= 2; ++dy ) {
        for( int dx = -2; dx <= 2; ++dx ) {
            const point_abs_omt probe = origin + pos.raw() + point( dx, dy );
            if( om.cached_controlled_highway( probe, true ) ) {
                return true;
            }
        }
    }
    return false;
}

std::size_t compute_atlas_park_budget(
    const std::vector<north_america::urban_district> &districts,
    const std::vector<const north_america::place *> &owners,
    const std::vector<atlas_lot> &fronts,
    const std::array < std::vector<atlas_lot>, atlas_max_infill_depth - 1 > &interiors )
{
    std::unordered_map<const north_america::place *, int> city_park_rates;
    for( const north_america::urban_district &district : districts ) {
        const north_america::place *owner = &north_america::cities()[district.city_index];
        city_park_rates.try_emplace( owner, regional_park_per_mille( *owner, district.center ) );
    }
    std::size_t weighted_sum = 0;
    const auto count_lot = [&]( const atlas_lot & lot ) {
        if( const north_america::place *owner = owners[urban_cell( lot.pos.xy() )] ) {
            const auto rate_it = city_park_rates.find( owner );
            const int rate = rate_it != city_park_rates.end() ? rate_it->second : 94;
            weighted_sum += static_cast<std::size_t>( rate );
        }
    };
    for( const atlas_lot &lot : fronts ) {
        count_lot( lot );
    }
    for( const auto &lots : interiors ) {
        for( const atlas_lot &lot : lots ) {
            count_lot( lot );
        }
    }
    return ( weighted_sum + 500 ) / 1000;
}

void place_large_atlas_parks( atlas_lot_placer &placer, const std::vector<atlas_lot> &fronts,
                              bool mapped_highways )
{
    const std::size_t large_park_budget = ( placer.park_budget * 3 ) / 5;
    if( large_park_budget < 3 ) {
        return;
    }
    static const std::array<std::pair<overmap_special_id, int>, 6> large_parks = { {
            { overmap_special_park_central_2x2, 4 },
            { overmap_special_park_greenway_3x1, 3 },
            { overmap_special_park_corner_L, 3 },
            { overmap_special_park_regional_3x2, 6 },
            { overmap_special_botanical_garden, 2 },
            { overmap_special_nature_trail_city, 2 }
        }
    };
    for( const atlas_lot &lot : fronts ) {
        if( placer.park_tiles_placed >= large_park_budget ) {
            break;
        }
        const bool hw_buffer = mapped_highways &&
                               is_highway_buffer_lot( placer.om, placer.origin, lot.pos.xy() );
        if( placer.city_tiles.count( lot.pos.xy() ) || lot.zone == urban_zone::industrial ||
            !park_spaced( placer.large_park_anchors, lot.pos.xy(), hw_buffer ? 5 : 7 ) ) {
            continue;
        }
        const int chance = hw_buffer ? 3 :
                           lot.zone == urban_zone::institutional ? 6 :
                           lot.zone == urban_zone::housing ? 7 : 10;
        if( !ccb::sim::random::chance( placer.om.world(), chance ) ) {
            continue;
        }
        const int start_pick = hw_buffer ? 1 : ccb::sim::random::range( placer.om.world(), 0,
                               static_cast<int>( large_parks.size() ) - 1 );
        for( std::size_t k = 0; k < large_parks.size(); ++k ) {
            const auto &[park_id, tile_count] = large_parks[( start_pick + k ) % large_parks.size()];
            if( ( tile_count == 6 && lot.zone == urban_zone::downtown && lot.dense ) ||
                placer.park_tiles_placed + tile_count > placer.park_budget + 2 ) {
                continue;
            }
            bool placed = false;
            for( unsigned i = 0; i < lot.frontage && !placed; ++i ) {
                placed = placer.try_place_park( lot, park_id, lot.entrances[i], true );
            }
            if( placed ) {
                break;
            }
        }
    }
}

bool try_place_tall_downtown( atlas_lot_placer &placer, const atlas_lot &lot )
{
    if( lot.zone != urban_zone::downtown || !north_america::elevation_active( placer.om.world() ) ||
        !ccb::sim::random::chance( placer.om.world(), 3 ) ) {
        return false;
    }
    const north_america::place *owner = placer.owners[urban_cell( lot.pos.xy() )];
    if( owner == nullptr ) {
        return false;
    }
    const int tier = owner->population >= 1000000 ? 3 : owner->population >= 250000 ? 2 : 1;
    const overmap_special_id tower( std::string( ccb::sim::random::chance( placer.om.world(), 3 ) ?
                                    "atlas_tall_hotel_" : "atlas_tall_office_" ) +
                                    std::to_string( tier ) );
    for( unsigned i = 0; i < lot.frontage; ++i ) {
        if( placer.try_place( lot, tower, lot.entrances[i] ) ) {
            return true;
        }
    }
    return false;
}

bool try_place_lot_any_entrance( atlas_lot_placer &placer, const atlas_lot &lot,
                                 const overmap_special_id &id, double max_relief_m )
{
    for( unsigned i = 0; i < lot.frontage; ++i ) {
        if( placer.try_place( lot, id, lot.entrances[i], max_relief_m ) ) {
            return true;
        }
    }
    return false;
}

void place_civic_anchor_pass( atlas_lot_placer &placer, const std::vector<atlas_lot> &fronts,
                              const overmap_special_id &anchor, urban_zone zone_filter,
                              double max_relief_m )
{
    for( const atlas_lot &lot : fronts ) {
        if( lot.zone != zone_filter || placer.city_tiles.count( lot.pos.xy() ) ) {
            continue;
        }
        try_place_lot_any_entrance( placer, lot, anchor, max_relief_m );
    }
}

void place_atlas_priority_civic_anchors( atlas_lot_placer &placer,
        const std::vector<atlas_lot> &fronts )
{
    static const std::array<overmap_special_id, 2> civic_anchors = { {
            overmap_special_hospital,
            overmap_special_urban_35_hospital
        }
    };
    static constexpr std::array<urban_zone, 4> preferred_zones = { {
            urban_zone::institutional, urban_zone::commercial,
            urban_zone::downtown, urban_zone::housing
        }
    };
    for( const overmap_special_id &anchor : civic_anchors ) {
        if( !anchor.is_valid() ) {
            continue;
        }
        for( const double max_relief_m : {
                 north_america::floor_height_m,
                 north_america::floor_height_m * 2.0
             } ) {
            for( const urban_zone zone_filter : preferred_zones ) {
                place_civic_anchor_pass( placer, fronts, anchor, zone_filter, max_relief_m );
            }
        }
    }
}

void place_atlas_large_fronts( atlas_lot_placer &placer, const std::vector<atlas_lot> &fronts )
{
    static const std::array<overmap_special_id, 4> dense_rows = { {
            overmap_special_urban_13_dense_house_apt_house,
            overmap_special_urban_14_dense_house_mart_food,
            overmap_special_urban_25_dense_diner_apt,
            overmap_special_urban_29_dense_row
        }
    };
    place_atlas_priority_civic_anchors( placer, fronts );
    for( const atlas_lot &lot : fronts ) {
        const int frequency = lot.zone == urban_zone::downtown ? 4 : lot.dense ? 8 : 14;
        if( !ccb::sim::random::chance( placer.om.world(), frequency ) ||
            placer.city_tiles.count( lot.pos.xy() ) ) {
            continue;
        }
        if( try_place_tall_downtown( placer, lot ) ) {
            continue;
        }
        const auto &large = buildings_for( lot.zone ).large;
        const urban_region_profile &profile = placer.profile_for( lot );
        overmap_special_id building = random_entry( placer.om.world(), large );
        if( lot.zone == urban_zone::housing && lot.dense && profile.multifamily_core >= 45 &&
            ccb::sim::random::chance( placer.om.world(), 2 ) ) {
            building = random_entry( placer.om.world(), dense_rows );
        } else if( lot.zone == urban_zone::commercial && lot.dense && profile.auto_scale < 70 &&
                   building == overmap_special_id( "strip_mall" ) ) {
            building = overmap_special_shopping_plaza;
        }
        try_place_lot_any_entrance( placer, lot, building, north_america::floor_height_m );
    }
}

void place_atlas_small_fronts( atlas_lot_placer &placer, const region_settings_city &city_spec,
                               const std::vector<atlas_lot> &fronts, bool mapped_highways )
{
    std::size_t remaining_fronts = fronts.size();
    for( const atlas_lot &lot : fronts ) {
        if( remaining_fronts > 0 ) {
            --remaining_fronts;
        }
        if( placer.city_tiles.count( lot.pos.xy() ) ) {
            continue;
        }
        const om_direction::type dir =
            lot.entrances[ccb::sim::random::range( placer.om.world(), 0, lot.frontage - 1 )];
        const bool mixed_housing = ( lot.zone == urban_zone::commercial ||
                                     lot.zone == urban_zone::institutional ) &&
                                   ccb::sim::random::chance( placer.om.world(), 5 );
        const urban_zone use = mixed_housing ? urban_zone::housing : lot.zone;
        const bool housing = use == urban_zone::housing;
        if( placer.park_tiles_placed < placer.park_budget && use != urban_zone::industrial ) {
            const bool hw_buffer = mapped_highways &&
                                   is_highway_buffer_lot( placer.om, placer.origin, lot.pos.xy() );
            if( park_spaced( placer.park_anchors, lot.pos.xy(), hw_buffer ? 2 : 3 ) ) {
                const std::size_t remaining_budget = placer.park_budget - placer.park_tiles_placed;
                const std::size_t raw_denom = remaining_budget > 0
                                              ? ( remaining_fronts * 2 ) / ( remaining_budget * 2 + 1 )
                                              : 40;
                const int denom = hw_buffer ? 2 :
                                  static_cast<int>( std::clamp<std::size_t>( raw_denom, 6, 48 ) );
                if( ccb::sim::random::chance( placer.om.world(), denom ) &&
                    placer.try_place_park( lot, city_spec.pick_park( placer.om.world() ), dir, false ) ) {
                    continue;
                }
            }
        }
        const urban_region_profile &profile = placer.profile_for( lot );
        if( housing ) {
            const overmap_special_id picked = pick_atlas_house(
                                                  placer.om.world(), profile, lot.regional_house, lot.dense, city_spec );
            if( !picked.is_null() && picked.is_valid() && placer.try_place( lot, picked, dir ) ) {
                continue;
            }
        } else if( use == urban_zone::commercial ||
                   ( use == urban_zone::downtown && !ccb::sim::random::chance( placer.om.world(), 4 ) ) ) {
            const overmap_special_id picked = pick_regional_retail(
                                                  placer.om.world(), profile, use, use == urban_zone::downtown, false );
            if( placer.try_place( lot, picked, dir ) ) {
                continue;
            }
        }
        const auto &small = buildings_for( use ).small;
        const int first = ccb::sim::random::range( placer.om.world(), 0,
                          static_cast<int>( small.size() ) - 1 );
        for( std::size_t i = 0; i < small.size(); ++i ) {
            if( placer.try_place( lot, small[( first + i ) % small.size()], dir ) ) {
                break;
            }
        }
    }
}

void place_atlas_lane_homes( atlas_lot_placer &placer, const region_settings_city &city_spec,
                             const std::vector<atlas_lot> &housing )
{
    static const oter_type_str_id service_lane( "atlas_service_lane" );
    const auto &small = buildings_for( urban_zone::housing ).small;
    for( const atlas_lot &lot : housing ) {
        if( placer.city_tiles.count( lot.pos.xy() ) ||
            placer.blocked_roads[urban_cell( lot.pos.xy() )] ) {
            continue;
        }
        for( const om_direction::type dir : om_direction::all ) {
            const tripoint_om_omt adjacent = lot.pos + om_direction::displace( dir );
            if( !overmap::inbounds( adjacent ) ) {
                continue;
            }
            const oter_id &lane = placer.om.ter( adjacent );
            if( lane->get_type_id() != service_lane ||
                lane->get_rotation() % 2 == static_cast<int>( dir ) % 2 ) {
                continue;
            }
            const overmap_special_id home = pick_atlas_house(
                                                placer.om.world(), placer.profile_for( lot ),
                                                lot.regional_house, lot.dense, city_spec );
            if( placer.try_place( lot, home, dir ) ||
                placer.try_place( lot, random_entry( placer.om.world(), small ), dir ) ) {
                break;
            }
        }
    }
}

void place_atlas_interior_lot( atlas_lot_placer &placer, const region_settings_city &city_spec,
                               const atlas_lot &lot )
{
    static const std::array<overmap_special_id, 4> green_space = {
        overmap_special_park, overmap_special_park_5, overmap_special_park_7, overmap_special_playground
    };
    static const std::array<overmap_special_id, 2> infill_apts = {
        overmap_special_s_apt, overmap_special_s_apt_2
    };
    if( placer.city_tiles.count( lot.pos.xy() ) ) {
        return;
    }
    const om_direction::type facing = lot.entrances[0];
    if( !placer.city_tiles.count( ( lot.pos + om_direction::displace( facing ) ).xy() ) ) {
        return;
    }
    if( placer.park_tiles_placed < placer.park_budget && lot.zone != urban_zone::industrial &&
        park_spaced( placer.park_anchors, lot.pos.xy(), 5 ) &&
        ccb::sim::random::chance( placer.om.world(), 9 ) &&
        placer.try_place_park( lot, random_entry( placer.om.world(), green_space ), facing, false ) ) {
        return;
    }
    const urban_region_profile &profile = placer.profile_for( lot );
    if( lot.zone == urban_zone::housing ) {
        if( lot.dense && !ccb::sim::random::chance( placer.om.world(), 4 ) &&
            placer.try_place( lot, random_entry( placer.om.world(), infill_apts ), facing ) ) {
            return;
        }
        const overmap_special_id picked = pick_atlas_house(
                                              placer.om.world(), profile, lot.regional_house, lot.dense, city_spec );
        if( !picked.is_null() && picked.is_valid() && placer.try_place( lot, picked, facing ) ) {
            return;
        }
    } else if( lot.zone == urban_zone::commercial ||
               ( lot.zone == urban_zone::downtown && !ccb::sim::random::chance( placer.om.world(), 3 ) ) ) {
        const overmap_special_id picked = pick_regional_retail(
                                              placer.om.world(), profile, lot.zone, lot.zone == urban_zone::downtown, false );
        if( placer.try_place( lot, picked, facing ) ) {
            return;
        }
    }
    const auto &small = buildings_for( lot.zone ).small;
    const int first = ccb::sim::random::range( placer.om.world(), 0,
                      static_cast<int>( small.size() ) - 1 );
    for( std::size_t i = 0; i < small.size(); ++i ) {
        if( placer.try_place( lot, small[( first + i ) % small.size()], facing ) ) {
            break;
        }
    }
}

bool near_controlled_highway_within( const overmap &om, const point_abs_omt &abs_p, int radius,
                                     bool city_streets )
{
    for( int dy = -radius; dy <= radius; ++dy ) {
        for( int dx = -radius; dx <= radius; ++dx ) {
            if( om.cached_controlled_highway( abs_p + point( dx, dy ), city_streets ) ) {
                return true;
            }
        }
    }
    return false;
}

bool special_has_other_road_access( const overmap &om, const tripoint_om_omt &special_pos,
                                    const tripoint_om_omt &excluded_road )
{
    for( const om_direction::type dir : om_direction::all ) {
        const tripoint_om_omt adj = special_pos + om_direction::displace( dir );
        if( adj == excluded_road || !overmap::inbounds( adj ) ) {
            continue;
        }
        const oter_id &aid = om.ter( adj );
        if( aid->is_road() || aid->has_flag( oter_flags::bridge ) ) {
            return true;
        }
    }
    return false;
}

bool should_trim_urban_stub(
    const overmap &om, const point_abs_omt &origin, const tripoint_om_omt &p,
    const std::vector<north_america::road_cell> &streets,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &special_placements,
    const std::unordered_set<point_om_omt> &ramp_points,
    bool mapped_highways, bool city_streets, om_direction::type &arm_out, bool &has_arm_out )
{
    const oter_id &existing = om.ter( p );
    if( existing->get_type_id() != oter_type_road ||
        special_placements.count( p ) ||
        existing->has_flag( oter_flags::bridge ) ) {
        return false;
    }
    const north_america::road_cell &cell = streets[p.y() * OMAPX + p.x()];
    if( cell.mapped_wide_connections != 0 ) {
        return false;
    }
    const point_abs_omt abs_p = origin + p.xy().raw();
    if( !north_america::in_urban_footprint( abs_p ) || ramp_points.count( p.xy() ) ||
        ( mapped_highways &&
          north_america::highway_service_connection_at( om.world(), abs_p, city_streets ) ) ) {
        return false;
    }
    const std::size_t links = existing->get_line();
    has_arm_out = links != 0;
    if( links == 0 ) {
        // Always remove completely isolated zero-link road tiles left behind by highway cuts.
        arm_out = om_direction::type::north;
        return true;
    }
    if( ( links & ( links - 1 ) ) != 0 ) {
        return false;
    }
    const bool near_hw = mapped_highways &&
                         near_controlled_highway_within( om, abs_p, 5, city_streets );
    if( cell.arterial_connections != 0 && !near_hw ) {
        return false;
    }
    om_direction::type arm = om_direction::type::north;
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( links, dir ) ) {
            arm = dir;
            break;
        }
    }
    for( const om_direction::type dir : om_direction::all ) {
        if( dir == arm ) {
            continue;
        }
        const tripoint_om_omt nbr = p + om_direction::displace( dir );
        if( !overmap::inbounds( nbr ) ) {
            return false;
        }
        const oter_id &nid = om.ter( nbr );
        if( nid->is_road() || nid->has_flag( oter_flags::bridge ) ||
            north_america::is_avenue_flank( nid ) ) {
            return false;
        }
        if( special_placements.count( nbr ) &&
            ( !near_hw || !special_has_other_road_access( om, nbr, p ) ) ) {
            return false;
        }
    }
    arm_out = arm;
    return true;
}

} // namespace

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
    const std::array < std::vector<atlas_lot>, atlas_max_infill_depth - 1 > &interiors )
{
    atlas_lot_placer placer{
        om, origin, blocked_roads, special_placements, owners, city_profiles, city_tiles,
        {}, {}, 0, 0, {}, {}
    };
    placer.park_budget = compute_atlas_park_budget( districts, owners, fronts, interiors );
    std::shuffle( fronts.begin(), fronts.end(), ccb::sim::random::engine( om.world() ) );
    place_large_atlas_parks( placer, fronts, mapped_highways );
    place_atlas_large_fronts( placer, fronts );
    place_atlas_lane_homes( placer, city_spec, lane_housing );
    place_atlas_small_fronts( placer, city_spec, fronts, mapped_highways );
    for( const auto &lots : interiors ) {
        for( const atlas_lot &lot : lots ) {
            place_atlas_interior_lot( placer, city_spec, lot );
        }
    }
}

void trim_unbuilt_urban_stubs(
    overmap &om, const point_abs_omt &origin,
    const std::vector<north_america::road_cell> &streets,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &special_placements,
    std::unordered_set<point_om_omt> &city_tiles,
    const oter_id &default_ground,
    bool mapped_highways, bool city_streets )
{
    std::unordered_set<point_om_omt> ramp_points;
    if( mapped_highways ) {
        for( const north_america::highway_ramp_outlet &outlet :
             north_america::highway_ramp_outlets( om.world(), origin, OMAPX, OMAPY, city_streets ) ) {
            const point local = outlet.tile.raw() - origin.raw();
            if( local.x >= 0 && local.x < OMAPX && local.y >= 0 && local.y < OMAPY ) {
                ramp_points.insert( point_om_omt( local ) );
            }
        }
    }
    for( int pass = 0; pass < 24; ++pass ) {
        bool trimmed = false;
        for( int y = 1; y < OMAPY - 1; ++y ) {
            for( int x = 1; x < OMAPX - 1; ++x ) {
                const tripoint_om_omt p( x, y, 0 );
                om_direction::type arm = om_direction::type::north;
                bool has_arm = false;
                if( !should_trim_urban_stub( om, origin, p, streets, special_placements,
                                             ramp_points, mapped_highways, city_streets,
                                             arm, has_arm ) ) {
                    continue;
                }
                om.ter_set( p, default_ground );
                city_tiles.erase( p.xy() );
                if( has_arm ) {
                    const tripoint_om_omt back = p + om_direction::displace( arm );
                    if( overmap::inbounds( back ) &&
                        om.ter( back )->get_type_id() == oter_type_road &&
                        !special_placements.count( back ) &&
                        !ramp_points.count( back.xy() ) &&
                        !( mapped_highways && om.cached_controlled_highway( origin + back.xy().raw(), city_streets ) ) ) {
                        const std::size_t back_links =
                            om.ter( back )->get_line() &
                            ~om_lines::set_segment( 0, om_direction::opposite( arm ) );
                        if( back_links != 0 ) {
                            om.ter_set( back, oter_type_road->get_linear( back_links ) );
                        } else {
                            om.ter_set( back, default_ground );
                            city_tiles.erase( back.xy() );
                        }
                    }
                }
                trimmed = true;
            }
        }
        if( !trimmed ) {
            break;
        }
    }
}

} // namespace ccb::internal::overmap_city
