#include "domains/worldgen/overmap_internal.h"
#include "domains/game/world_ops.h"
#include "domains/worldgen/north_america_soil.h"
#include "sim/world/world_runtime.h"

namespace ccb::internal::overmap_split
{

namespace
{

enum class rural_tier {
    none,
    agricultural_estate,
    rural_homestead
};

struct rural_neighborhood {
    int cropland = 0;
    int open = 0;
    int road = 0;
    int dense_wild = 0;
};

rural_tier classify_rural_special( const overmap_special &special )
{
    if( special.has_flag( "GLOBALLY_UNIQUE" ) || special.has_flag( "EXODII" ) ||
        special.has_flag( "URBAN" ) ) {
        return rural_tier::none;
    }
    const std::string &id = special.id.str();
    if( id == "tree farm" || id == "Sugar House" || id == "Isherwood Farm Mutable" ||
        id == "quiet_farm" || id == "farm_abandoned" || id == "ranch_camp" ) {
        return rural_tier::none;
    }
    if( special.has_flag( "FARM" ) || id == "Farm Supply Store" ||
        id == "Farm Supply Store Looted" ) {
        return rural_tier::agricultural_estate;
    }
    if( id == "desolate barn" || id == "rural_house" || id == "rural_house_turn" ||
        id == "rural_house_yard" || id == "church_rural" || id == "Rural Gas Station" ) {
        return rural_tier::rural_homestead;
    }
    return rural_tier::none;
}

bool surface_soil_suitable_for_farming( point_abs_ms center )
{
    const north_america::ground_profile ground = north_america::mapped_ground_at( center );
    return ground.wetland == '.' && north_america::permafrost_coverage_at( center ) < 50;
}

rural_neighborhood scan_rural_neighborhood( const overmap &om, const tripoint_om_omt &p )
{
    rural_neighborhood stats;
    for( int dy = -4; dy <= 4; ++dy ) {
        for( int dx = -4; dx <= 4; ++dx ) {
            const tripoint_om_omt q( p.x() + dx, p.y() + dy, 0 );
            if( !overmap::inbounds( q ) ) {
                continue;
            }
            const oter_id &tid = om.ter_unsafe( q );
            const std::string &raw = tid->get_type_id().str();
            if( tid->get_travel_cost_type() == oter_travel_cost_type::crop_field ||
                raw.compare( 0, 8, "hayfield" ) == 0 ) {
                ++stats.cropland;
                continue;
            }
            if( tid->is_road() || tid->is_highway() ) {
                ++stats.road;
                ++stats.open;
                continue;
            }
            if( raw == "field" || raw == "meadow_core" || raw == "meadow_end" ) {
                ++stats.open;
                continue;
            }
            const oter_id canon = north_america::canonical_wilderness_terrain( tid );
            const std::string &canon_id = canon->get_type_id().str();
            if( canon_id == "forest_thick" || canon_id == "forest_water" ||
                raw.rfind( "na_biome_shield_", 0 ) == 0 || raw == "na_biome_peatland" ||
                raw == "na_biome_tundra" || raw == "na_biome_alpine" ) {
                ++stats.dense_wild;
            }
        }
    }
    return stats;
}

} // namespace

bool rural_special_site_suitable( const overmap &om, const overmap_special &special,
                                  point_abs_omt base, const tripoint_om_omt &p,
                                  om_direction::type dir )
{
    if( !north_america::active( om.world() ) || p.z() != 0 ) {
        return true;
    }
    const overmap_special_placement_cache &cache = special.placement_cache();
    rural_tier tier = rural_tier::none;
    bool is_farm_mutable = false;
    if( cache.valid ) {
        tier = cache.rural_tier == special_rural_tier::agricultural_estate ?
               rural_tier::agricultural_estate :
               cache.rural_tier == special_rural_tier::rural_homestead ?
               rural_tier::rural_homestead : rural_tier::none;
        is_farm_mutable = cache.is_farm_mutable;
    } else {
        tier = classify_rural_special( special );
        const std::string &id = special.id.str();
        is_farm_mutable = id == "Farm Mutable" || id == "Horse Farm Mutable";
    }
    if( tier == rural_tier::none ) {
        return true;
    }
    const point_abs_ms center = project_to<coords::ms>( base + p.xy().raw() ) +
                                point( SEEX, SEEY );
    if( !surface_soil_suitable_for_farming( center ) ) {
        return false;
    }
    const auto check_locs = [&]( const std::vector<overmap_special_locations> &locs ) {
        for( const overmap_special_locations &elem : locs ) {
            if( elem.p.z() != 0 ) {
                continue;
            }
            const tripoint_om_omt rp = p + om_direction::rotate( elem.p, dir );
            const point_abs_ms tile_center = project_to<coords::ms>( base + rp.xy().raw() ) +
                                             point( SEEX, SEEY );
            if( !surface_soil_suitable_for_farming( tile_center ) ) {
                return false;
            }
        }
        return true;
    };
    const bool locs_ok = cache.valid ? check_locs( cache.req_locations ) :
                         check_locs( special.required_locations() );
    if( !locs_ok ) {
        return false;
    }
    const int coverage = north_america::cropland_coverage_at( center );
    const rural_neighborhood stats = scan_rural_neighborhood( om, p );
    if( tier == rural_tier::agricultural_estate ) {
        if( coverage < 12 && stats.cropland < 4 ) {
            return false;
        }
        if( stats.dense_wild > 44 || ( stats.cropland == 0 && stats.open < 14 ) ) {
            return false;
        }
        if( is_farm_mutable &&
            stats.cropland < 3 && ( coverage < 30 || stats.dense_wild > 36 ) ) {
            return false;
        }
        return true;
    }
    return stats.cropland >= 2 ||
           ( coverage >= 12 && stats.dense_wild <= 44 ) ||
           ( north_america::rural_population_band( base + p.xy().raw() ) >= 3 &&
             stats.road >= 2 && stats.dense_wild <= 40 );
}

} // namespace ccb::internal::overmap_split
