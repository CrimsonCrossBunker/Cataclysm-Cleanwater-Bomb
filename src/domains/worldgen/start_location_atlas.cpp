#include "domains/worldgen/start_location.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/city.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "sim/world/world_runtime.h"

static const oter_type_str_id oter_type_shelter( "shelter" );
static const oter_type_str_id oter_type_shelter_under( "shelter_under" );
static const overmap_special_id overmap_special_atlas_public_university( "atlas_public_university" );
static const start_location_id start_location_sloc_desert_island( "sloc_desert_island" );
static const start_location_id start_location_sloc_university_dorm( "sloc_university_dorm" );

namespace
{

using target_cache = std::unordered_map<oter_id, const omt_types_parameters *>;
using start_result = std::pair<tripoint_abs_omt, std::unordered_map<std::string, std::string>>;

struct atlas_placement_candidate {
    const overmap_special *special = nullptr;
    om_direction::type rotation = om_direction::type::north;
    tripoint_rel_omt target;
};

bool has_rural_land_sample( const point_abs_om &omp )
{
    for( const int y : {
             2, OMAPY / 2, OMAPY - 3
         } ) {
        for( const int x : {
                 2, OMAPX / 2, OMAPX - 3
             } ) {
            const point_abs_omt sample = project_combine( omp, point_om_omt( x, y ) );
            if( !north_america::in_urban_footprint( sample, 11 ) &&
                north_america::raster( sample, 1, 1 ).front() == north_america::terrain::land ) {
                return true;
            }
        }
    }
    return false;
}

std::vector<point_abs_om> collect_nearby_atlas_overmaps( const point_abs_om &origin,
        bool atlas_outskirts )
{
    const int radius = atlas_outskirts ? 32 : 2;
    std::vector<point_abs_om> nearby;
    for( const point_abs_om &omp : closest_points_first( origin, radius ) ) {
        if( atlas_outskirts && !has_rural_land_sample( omp ) ) {
            continue;
        }
        nearby.push_back( omp );
        if( atlas_outskirts && nearby.size() >= 12 ) {
            break;
        }
    }
    return nearby;
}

template<typename MatchFn>
std::optional<start_result> find_atlas_campus_start(
    overmapbuffer &omb, const ccb::sim::WorldRuntime *world,
    const std::vector<point_abs_om> &nearby, const point_abs_omt &anchor,
    const MatchFn &match )
{
    tripoint_abs_omt best = tripoint_abs_omt::invalid;
    int best_distance = INT_MAX;
    const omt_types_parameters *chosen = nullptr;
    for( const point_abs_om &omp : nearby ) {
        const overmap *omap = omb.get_existing( omp );
        if( omap == nullptr && north_america::active( world ) &&
            !north_america::public_campuses_in( omp ).empty() ) {
            omap = &omb.get( omp );
        }
        if( omap == nullptr ) {
            continue;
        }
        for( int y = 0; y < OMAPY; ++y ) {
            for( int x = 0; x < OMAPX; ++x ) {
                const tripoint_om_omt p( x, y, 0 );
                const auto *variant = match( omap->ter( p ) );
                if( variant == nullptr ||
                    omap->overmap_special_at( p ) != overmap_special_atlas_public_university ) {
                    continue;
                }
                const tripoint_abs_omt abs_pos = project_combine( omp, p );
                const int distance = square_dist( anchor.raw(), abs_pos.xy().raw() );
                if( distance < best_distance ) {
                    best_distance = distance;
                    best = abs_pos;
                    chosen = variant;
                }
            }
        }
    }
    if( chosen != nullptr ) {
        return start_result{ best, chosen->parameters };
    }
    return std::nullopt;
}

bool allowed_atlas_site( const start_location &loc, const overmap &omap,
                         const tripoint_om_omt &p, bool campus_start, bool outskirts )
{
    if( !campus_start && outskirts && !omap.is_far_from_city( p ) ) {
        return false;
    }
    if( !loc.requires_city() ) {
        return true;
    }
    return std::any_of( omap.cities.begin(), omap.cities.end(),
    [&]( const city & candidate ) {
        return loc.can_belong_to_city( p, candidate );
    } );
}

template<typename MatchFn>
std::optional<start_result> find_existing_atlas_match(
    const start_location &loc, const overmap &omap, const point_abs_om &omp,
    const point_abs_omt &anchor, int min_z, int max_z, bool outskirts,
    const MatchFn &match )
{
    int best_distance = INT_MAX;
    tripoint_om_omt best = tripoint_om_omt::invalid;
    const omt_types_parameters *target = nullptr;
    for( int z = min_z; z <= max_z; ++z ) {
        for( int y = 0; y < OMAPY; ++y ) {
            for( int x = 0; x < OMAPX; ++x ) {
                const tripoint_om_omt p( x, y, z );
                const auto *variant = match( omap.ter( p ) );
                if( variant == nullptr ) {
                    continue;
                }
                const int dist = square_dist( anchor.raw(), project_combine( omp, p.xy() ).raw() );
                const bool closer = dist < best_distance ||
                                    ( dist == best_distance && std::abs( z ) < std::abs( best.z() ) );
                if( closer && allowed_atlas_site( loc, omap, p, false, outskirts ) ) {
                    best = p;
                    best_distance = dist;
                    target = variant;
                }
            }
        }
    }
    if( target != nullptr ) {
        return start_result{ project_combine( omp, best ), target->parameters };
    }
    return std::nullopt;
}

std::vector<point> flood_atlas_island( std::vector<north_america::terrain> &surface,
                                       const point &first, bool &crosses_boundary )
{
    const auto index = []( const point & p ) {
        return p.y * OMAPX + p.x;
    };
    std::vector<point> island( 1, first );
    surface[index( first )] = north_america::terrain::ocean;
    crosses_boundary = false;
    for( std::size_t i = 0; i < island.size(); ++i ) {
        const point tile = island[i];
        for( const point &d : four_cardinal_directions ) {
            const point adjacent = tile + d;
            if( adjacent.x < 0 || adjacent.x >= OMAPX ||
                adjacent.y < 0 || adjacent.y >= OMAPY ) {
                crosses_boundary = true;
            } else if( surface[index( adjacent )] == north_america::terrain::land ) {
                island.push_back( adjacent );
                surface[index( adjacent )] = north_america::terrain::ocean;
            }
        }
    }
    return island;
}

std::optional<start_result> find_atlas_island_start(
    const start_location &loc, const overmap &omap, const point_abs_om &omp,
    const point_abs_omt &anchor, bool campus_start, bool outskirts )
{
    const point_abs_omt corner = project_to<coords::omt>( omp );
    std::vector<north_america::terrain> surface = north_america::raster( corner, OMAPX, OMAPY );
    int best_distance = INT_MAX;
    tripoint_om_omt best = tripoint_om_omt::invalid;
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const point first( x, y );
            if( surface[y * OMAPX + x] != north_america::terrain::land ) {
                continue;
            }
            bool crosses_boundary = false;
            const std::vector<point> island = flood_atlas_island( surface, first, crosses_boundary );
            if( crosses_boundary || island.size() > 256 ) {
                continue;
            }
            for( const point &tile : island ) {
                const tripoint_om_omt candidate( tile.x, tile.y, 0 );
                const oter_id &terrain = omap.ter( candidate );
                const int dist = square_dist( anchor.raw(),
                                              project_combine( omp, candidate.xy() ).raw() );
                if( dist < best_distance &&
                    allowed_atlas_site( loc, omap, candidate, campus_start, outskirts ) &&
                    ( is_ot_match( "field", terrain, ot_match_type::type ) ||
                      is_ot_match( "forest", terrain, ot_match_type::prefix ) ) ) {
                    best = candidate;
                    best_distance = dist;
                }
            }
        }
    }
    if( !best.is_invalid() ) {
        return start_result{ project_combine( omp, best ), {} };
    }
    return std::nullopt;
}

template<typename MatchFn>
std::vector<atlas_placement_candidate> collect_atlas_start_placements(
    bool campus_start, int min_z, int max_z, const MatchFn &match )
{
    std::vector<atlas_placement_candidate> placements;
    for( const overmap_special &special : overmap_specials::get_all() ) {
        if( ( campus_start && special.id != overmap_special_atlas_public_university ) ||
            special.has_flag( "BLOB" ) || special.has_flag( "AUTO_NESTED" ) ) {
            continue;
        }
        const auto tiles = special.get_subtype() == overmap_special_subtype::fixed ?
                           special.get_terrains() : special.preview_terrains();
        for( const overmap_special_terrain &tile : tiles ) {
            if( tile.terrain.is_null() || tile.p.z() < min_z || tile.p.z() > max_z ) {
                continue;
            }
            for( const om_direction::type dir : om_direction::all ) {
                if( match( tile.terrain->get_rotated( dir ) ) != nullptr ) {
                    placements.push_back( { &special, dir, om_direction::rotate( tile.p, dir ) } );
                }
                if( !special.is_rotatable() ) {
                    break;
                }
            }
        }
    }
    return placements;
}

template<typename MatchFn>
std::optional<start_result> try_place_atlas_start_on_overmap(
    const start_location &loc, overmap &omap, const point_abs_om &omp,
    const point_abs_omt &anchor, bool campus_start, bool outskirts,
    const std::vector<atlas_placement_candidate> &placements, const MatchFn &match )
{
    std::vector<point_om_omt> sites;
    sites.reserve( OMAPX * OMAPY );
    for( int y = 2; y < OMAPY - 2; ++y ) {
        for( int x = 2; x < OMAPX - 2; ++x ) {
            const tripoint_om_omt p( x, y, 0 );
            if( !omap.ter( p )->is_road() && !omap.ter( p )->is_highway_reserved() ) {
                sites.push_back( p.xy() );
            }
        }
    }
    std::stable_sort( sites.begin(), sites.end(), [&]( const point_om_omt & a,
    const point_om_omt & b ) {
        return square_dist( anchor.raw(), project_combine( omp, a ).raw() ) <
               square_dist( anchor.raw(), project_combine( omp, b ).raw() );
    } );
    for( const point_om_omt &site : sites ) {
        const tripoint_om_omt root( site, 0 );
        if( !allowed_atlas_site( loc, omap, root, campus_start, outskirts ) ) {
            continue;
        }
        for( const atlas_placement_candidate &entry : placements ) {
            const tripoint_om_omt p = root + entry.target;
            if( p.xy() != site &&
                ( !overmap::inbounds( p ) ||
                  !allowed_atlas_site( loc, omap, p, campus_start, outskirts ) ) ) {
                continue;
            }
            if( !omap.place_atlas_start_special( *entry.special, root, entry.rotation ).empty() ) {
                if( const auto *variant = match( omap.ter( p ) ) ) {
                    return start_result{ project_combine( omp, p ), variant->parameters };
                }
            }
        }
    }
    return std::nullopt;
}

template<typename MatchFn>
std::optional<int> resolve_outskirts_shelter_z( const start_location_placement_constraints &c,
        const MatchFn &match )
{
    for( const int z : {
             0, -1
         } ) {
        if( !c.allowed_z_levels.contains( z ) ) {
            continue;
        }
        const oter_type_str_id &type = z == 0 ? oter_type_shelter : oter_type_shelter_under;
        if( !type.is_valid() ) {
            continue;
        }
        if( std::all_of( om_direction::all.begin(), om_direction::all.end(),
        [&]( om_direction::type dir ) {
        return match( type->get_rotated( dir ) ) != nullptr;
        } ) ) {
            return z;
        }
    }
    return std::nullopt;
}

} // namespace

const omt_types_parameters *start_location::match_atlas_target(
    target_cache &matches, const oter_id &terrain, bool allow_atlas_aliases ) const
{
    auto [cached, inserted] = matches.try_emplace( terrain, nullptr );
    if( !inserted ) {
        return cached->second;
    }
    for( const omt_types_parameters &variant : _locations ) {
        const bool regional_house = allow_atlas_aliases && variant.omt == "house_w_1" &&
                                    terrain->get_type_id().str().rfind( "house_regional_", 0 ) == 0 &&
                                    !string_ends_with( terrain->get_type_id().str(), "_roof" );
        const bool atlas_river = allow_atlas_aliases && variant.omt == "river" &&
                                 terrain->is_river() && !terrain->is_road() && terrain->is_water();
        if( regional_house || atlas_river || is_ot_match( variant.omt, terrain, variant.omt_type ) ) {
            cached->second = &variant;
            break;
        }
    }
    return cached->second;
}

start_result start_location::find_atlas_start( const ccb::sim::WorldRuntime *world,
        const point_abs_om &origin, const city *selected_city, bool outskirts ) const
{
    if( world == nullptr || world->overmaps() == nullptr ) {
        return { tripoint_abs_omt::invalid, {} };
    }
    overmapbuffer &omb = *world->overmaps();
    const point_abs_omt anchor = selected_city != nullptr ?
                                 project_combine( selected_city->pos_om, selected_city->pos ) :
                                 project_combine( origin, point_om_omt( OMAPX / 2, OMAPY / 2 ) );
    const int min_z = std::max( -OVERMAP_DEPTH, constraints_.allowed_z_levels.min );
    const int max_z = std::min( OVERMAP_HEIGHT, constraints_.allowed_z_levels.max );
    target_cache matches;
    const auto match = [&]( const oter_id & terrain ) {
        return match_atlas_target( matches, terrain, true );
    };

    const bool campus_start = requires_campus();
    const bool atlas_outskirts = outskirts && !campus_start && north_america::active( world );
    const std::vector<point_abs_om> nearby = collect_nearby_atlas_overmaps( origin, atlas_outskirts );
    if( campus_start ) {
        if( const std::optional<start_result> found =
                find_atlas_campus_start( omb, world, nearby, anchor, match ) ) {
            return *found;
        }
    }

    std::optional<std::vector<atlas_placement_candidate>> placements;
    for( const point_abs_om &omp : nearby ) {
        overmap &omap = omb.get( omp );
        if( !campus_start ) {
            if( const std::optional<start_result> existing =
                    find_existing_atlas_match( *this, omap, omp, anchor, min_z, max_z,
                                               outskirts, match ) ) {
                return *existing;
            }
        }
        if( id == start_location_sloc_desert_island && min_z <= 0 && max_z >= 0 ) {
            if( const std::optional<start_result> island =
                    find_atlas_island_start( *this, omap, omp, anchor, campus_start, outskirts ) ) {
                return *island;
            }
        }
        if( !placements ) {
            placements = collect_atlas_start_placements( campus_start, min_z, max_z, match );
        }
        if( !placements->empty() ) {
            if( const std::optional<start_result> placed =
                    try_place_atlas_start_on_overmap( *this, omap, omp, anchor, campus_start,
                            outskirts, *placements, match ) ) {
                return *placed;
            }
        }
    }
    return { tripoint_abs_omt::invalid, {} };
}

start_result start_location::find_player_initial_location_on_outskirts(
    const ccb::sim::WorldRuntime *world, const point_abs_om &origin ) const
{
    if( world == nullptr || world->overmaps() == nullptr ) {
        return { tripoint_abs_omt::invalid, {} };
    }
    overmapbuffer &omb = *world->overmaps();
    constexpr int radius = 2;
    const bool check_city_constraints = requires_city();
    target_cache targets;
    const auto find_target = [&]( const oter_id & terrain ) {
        return match_atlas_target( targets, terrain, false );
    };
    const std::optional<int> shelter_start = check_city_constraints ? std::nullopt :
            resolve_outskirts_shelter_z( constraints_, find_target );
    const int min_z = std::max( -OVERMAP_DEPTH, constraints_.allowed_z_levels.min );
    const int max_z = std::min( OVERMAP_HEIGHT, constraints_.allowed_z_levels.max );
    for( const point_abs_om &omp : closest_points_first( origin, radius ) ) {
        overmap &omap = omb.get( omp );
        std::vector<std::pair<tripoint_om_omt, const omt_types_parameters *>> candidates;
        for( int z = min_z; z <= max_z; ++z ) {
            for( int y = 0; y < OMAPY; ++y ) {
                for( int x = 0; x < OMAPX; ++x ) {
                    const tripoint_om_omt p( x, y, z );
                    const omt_types_parameters *target = find_target( omap.ter( p ) );
                    if( target == nullptr || !omap.is_far_from_city( p ) ) {
                        continue;
                    }
                    if( !check_city_constraints || std::any_of( omap.cities.begin(), omap.cities.end(),
                    [&]( const city & candidate ) {
                    return can_belong_to_city( p, candidate );
                    } ) ) {
                        candidates.emplace_back( p, target );
                    }
                }
            }
        }
        if( !candidates.empty() ) {
            const auto &chosen = random_entry( world, candidates );
            return { project_combine( omp, chosen.first ), chosen.second->parameters };
        }
        if( shelter_start ) {
            const tripoint_om_omt site = omap.place_outskirts_shelter();
            if( !site.is_invalid() ) {
                const tripoint_om_omt p( site.xy(), *shelter_start );
                if( const auto *target = find_target( omap.ter( p ) ) ) {
                    return { project_combine( omp, p ), target->parameters };
                }
            }
        }
    }
    return { tripoint_abs_omt::invalid, {} };
}
