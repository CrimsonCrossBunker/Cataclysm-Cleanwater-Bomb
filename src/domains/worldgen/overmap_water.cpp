#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <unordered_set>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/game/world_ops.h"
#include "domains/map/flood_fill.h"
#include "domains/map/map_scale_constants.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_noise.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"

bool overmap::place_north_american_water( std::vector<north_america::terrain> &tiles )
{
    using north_america::terrain;
    constexpr int width = OMAPX + 2;
    tiles = north_america::cached_terrain_rect(
                world(), global_base_point() - point::south_east, width, OMAPY + 2 );
    const auto at = [&]( const point & p ) {
        return tiles[( p.y + 1 ) * width + p.x + 1];
    };
    const bool has_lake = settings->overmap_lake.has_value();
    const bool has_ocean = settings->overmap_ocean.has_value();
    if( !has_lake && !has_ocean ) {
        return true;
    }
    const region_settings_lake *const lake = has_lake ? &settings->get_settings_lake() : nullptr;
    const std::optional<int> ocean_depth = has_ocean ?
                                           std::optional<int>( settings->get_settings_ocean().ocean_depth ) : std::nullopt;
    const oter_id ocean_surface( "ocean_surface" );
    const oter_id ocean_shore( "ocean_shore" );
    const oter_id ocean_water( "ocean_water_cube" );
    const oter_id ocean_bed( "ocean_bed" );
    const oter_id lake_bed( "lake_bed" );
    const oter_id lake_water_cube( "lake_water_cube" );
    const oter_id river( "river_center" );
    bool has_land = false;
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const tripoint_om_omt p( x, y, 0 );
            const terrain type = at( p.xy().raw() );
            if( type == terrain::land || type == terrain::river ) {
                has_land = true;
                if( type == terrain::river ) {
                    ter_set( p, river );
                    if( const auto bed = north_america::water_bed_layer(
                                             world(), global_base_point() + p.xy().raw() ) ) {
                        for( int z = -1; z >= std::max( -OVERMAP_DEPTH, *bed ); --z ) {
                            ter_set( tripoint_om_omt( p.xy(), z ),
                                     z == *bed ? lake_bed : lake_water_cube );
                        }
                    }
                }
                continue;
            }

            const bool ocean = type == terrain::ocean;
            if( ( ocean && !has_ocean ) || ( !ocean && !has_lake ) ) {
                has_land = true;
                continue;
            }

            bool shore = false;
            for( int dy = -1; dy <= 1 && !shore; ++dy ) {
                for( int dx = -1; dx <= 1 && !shore; ++dx ) {
                    const terrain neighbor = at( p.xy().raw() + point( dx, dy ) );
                    shore = neighbor != type && neighbor != terrain::river;
                }
            }
            // A lake can have islands and outlets. Keep the same subsurface IDs as
            // procedural water, so existing mapgen can use the atlas transparently.
            ter_set( p, ocean ? ( shore ? ocean_shore : ocean_surface ) :
                     ( shore ? lake->shore : lake->surface ) );
            const auto atlas_bed = ocean ?
                                   north_america::ocean_bed_layer(
                                       world(), global_base_point() + p.xy().raw() ) :
                                   north_america::water_bed_layer(
                                       world(), global_base_point() + p.xy().raw() );
            if( !shore || atlas_bed ) {
                const int depth = atlas_bed.value_or( ocean ? *ocean_depth : lake->lake_depth );
                for( int z = -1; z > depth && z >= -OVERMAP_DEPTH; --z ) {
                    ter_set( tripoint_om_omt( p.xy(), z ), ocean ? ocean_water : lake->interior );
                }
                if( depth >= -OVERMAP_DEPTH ) {
                    ter_set( tripoint_om_omt( p.xy(), depth ), ocean ? ocean_bed : lake->bed );
                }
            }
        }
    }
    return has_land;
}

void overmap::place_lakes( const std::vector<const overmap *> &neighbor_overmaps )
{
    const point_abs_omt origin = global_base_point();
    const unsigned int seed = world() != nullptr ? ccb::domains::game::get_seed( *world() ) : 0U;
    const om_noise::om_noise_layer_lake noise_func( origin, seed );
    const region_settings_lake &settings_lake = settings->get_settings_lake();
    double noise_threshold = settings_lake.noise_threshold_lake;
    const int lake_depth = settings_lake.lake_depth;

    // For cases where lakes take up most or all of the map, we need to stop the flood-fill
    // from being unbounded. However, the bounds cannot be simply the overmap edges, or the
    // shorelines will not be generated properly.
    inclusive_rectangle<point_om_omt> considered_bounds( point_om_omt( -5, -5 ),
            point_om_omt( OMAPX + 5, OMAPY + 5 ) );
    const auto is_lake = [&]( const point_om_omt & p ) {
        return considered_bounds.contains( p ) &&
               settings_lake.invert_lakes ^
               omt_lake_noise_threshold( world(), origin, p, noise_threshold );
    };

    // We'll keep track of our visited lake points so we don't repeat the work.
    std::unordered_set<point_om_omt> visited;

    for( int i = 0; i < OMAPX; i++ ) {
        for( int j = 0; j < OMAPY; j++ ) {
            point_om_omt seed_point( i, j );
            if( visited.find( seed_point ) != visited.end() ) {
                continue;
            }

            // It's a lake if it exceeds the noise threshold defined in the region settings.
            if( !is_lake( seed_point ) ) {
                continue;
            }

            // We're going to flood-fill our lake so that we can consider the entire lake when evaluating it
            // for placement, even when the lake runs off the edge of the current overmap.
            std::vector<point_om_omt> lake_points =
                ff::point_flood_fill_4_connected<std::vector>( seed_point, visited, is_lake );

            // If this lake doesn't exceed our minimum size threshold, then skip it. We can use this to
            // exclude the tiny lakes that don't provide interesting map features and exist mostly as a
            // noise artifact.
            if( lake_points.size() < static_cast<size_t>
                ( settings_lake.lake_size_min ) ) {
                continue;
            }

            // Build a set of "lake" points. We're actually going to combine both the lake points
            // we just found AND all of the rivers on the map, because we want our lakes to write
            // over any rivers that are placed already. Note that the assumption here is that river
            // overmap generation (e.g. place_rivers) runs BEFORE lake overmap generation.
            std::unordered_set<point_om_omt> lake_set( lake_points.begin(), lake_points.end() );

            // Before we place the lake terrain and get river points, generate a river to somewhere
            // in the lake from an existing river.
            if( !rivers.empty() ) {
                const tripoint_om_omt random_lake_point( random_entry( world(),  lake_set ), 0 );
                point_om_omt river_connection = point_om_omt::invalid;
                for( const tripoint_om_omt &find_river : closest_points_first( random_lake_point, OMAPX / 2 ) ) {
                    if( inbounds( find_river ) && ter( find_river )->is_river() ) {
                        river_connection = find_river.xy();
                        break;
                    }
                }
                if( !river_connection.is_invalid() ) {
                    place_river( neighbor_overmaps, overmap_river_node{ river_connection, random_lake_point.xy() } );
                }
            }

            for( int x = 0; x < OMAPX; x++ ) {
                for( int y = 0; y < OMAPY; y++ ) {
                    const tripoint_om_omt p( x, y, 0 );
                    if( ter( p )->is_river() ) {
                        lake_set.emplace( p.xy() );
                    }
                }
            }

            // Iterate through all of our lake points, rejecting the ones that are out of bounds. For
            // those that are inbounds, look at the 8 adjacent locations and see if they are also part
            // of our lake points set. If they are, that means that this location is entirely surrounded
            // by lake and should be considered a lake surface. If at least one adjacent location is not
            // part of this lake points set, that means this location should be considered a lake shore.
            // Either way, make the determination and set the overmap terrain.
            for( auto &p : lake_points ) {
                if( !inbounds( p ) ) {
                    continue;
                }

                bool shore = false;
                for( int ni = -1; ni <= 1 && !shore; ni++ ) {
                    for( int nj = -1; nj <= 1 && !shore; nj++ ) {
                        const point_om_omt n = p + point( ni, nj );
                        if( lake_set.find( n ) == lake_set.end() ) {
                            shore = true;
                        }
                    }
                }

                ter_set( tripoint_om_omt( p, 0 ), shore ? settings_lake.shore : settings_lake.surface );

                // If this is not a shore, we'll make our subsurface lake cubes and beds.
                if( !shore ) {
                    for( int z = -1; z > lake_depth; z-- ) {
                        ter_set( tripoint_om_omt( p, z ), settings_lake.interior );
                    }
                    ter_set( tripoint_om_omt( p, lake_depth ), settings_lake.bed );
                }
            }
        }
    }
}

// helper function for code deduplication, as it is needed multiple times
float overmap::calculate_ocean_gradient( const point_om_omt &p, const point_abs_om this_om )
{
    const region_settings_ocean &settings_ocean = settings->get_settings_ocean();
    const int northern_ocean = settings_ocean.ocean_start_north.value_or( INT_MAX );
    const int eastern_ocean = settings_ocean.ocean_start_east.value_or( INT_MAX );
    const int western_ocean = settings_ocean.ocean_start_west.value_or( INT_MAX );
    const int southern_ocean = settings_ocean.ocean_start_south.value_or( INT_MAX );

    float ocean_adjust_N = 0.0f;
    float ocean_adjust_E = 0.0f;
    float ocean_adjust_W = 0.0f;
    float ocean_adjust_S = 0.0f;
    if( this_om.y() <= northern_ocean * -1 ) {
        ocean_adjust_N = 0.0005f * static_cast<float>( OMAPY - p.y()
                         + std::abs( ( this_om.y() + northern_ocean ) * OMAPY ) );
    }
    if( this_om.x() >= eastern_ocean ) {
        ocean_adjust_E = 0.0005f * static_cast<float>( p.x() + ( this_om.x() - eastern_ocean )
                         * OMAPX );
    }
    if( this_om.x() <= western_ocean * -1 ) {
        ocean_adjust_W = 0.0005f * static_cast<float>( OMAPX - p.x()
                         + std::abs( ( this_om.x() + western_ocean ) * OMAPX ) );
    }
    if( this_om.y() >= southern_ocean ) {
        ocean_adjust_S = 0.0005f * static_cast<float>( p.y() + ( this_om.y() - southern_ocean ) * OMAPY );
    }
    return std::max( { ocean_adjust_N, ocean_adjust_E, ocean_adjust_W, ocean_adjust_S } );
}

namespace
{
void connect_ocean_point_to_river( overmap &om,
                                   const std::vector<const overmap *> &neighbor_overmaps,
                                   const point_om_omt &lake_connection_point )
{
    int closest_distance = -1;
    point_om_omt closest_point;
    for( int x = 0; x < OMAPX; x++ ) {
        for( int y = 0; y < OMAPY; y++ ) {
            const tripoint_om_omt p( x, y, 0 );
            if( !om.ter( p )->is_river() ) {
                continue;
            }
            const int distance = square_dist( lake_connection_point, p.xy() );
            if( distance < closest_distance || closest_distance < 0 ) {
                closest_point = p.xy();
                closest_distance = distance;
            }
        }
    }
    if( closest_distance > 0 ) {
        om.place_river( neighbor_overmaps, overmap_river_node{ closest_point, lake_connection_point } );
    }
}
} // namespace

void overmap::place_oceans( const std::vector<const overmap *> &neighbor_overmaps )
{
    const region_settings_ocean &settings_ocean = settings->get_settings_ocean();
    const int ocean_depth = settings_ocean.ocean_depth;
    const bool oceans_disabled = !settings_ocean.ocean_start_north.has_value() &&
                                 !settings_ocean.ocean_start_east.has_value() &&
                                 !settings_ocean.ocean_start_west.has_value() && !settings_ocean.ocean_start_south.has_value();

    const unsigned int seed = world() != nullptr ? ccb::domains::game::get_seed( *world() ) : 0U;
    const om_noise::om_noise_layer_ocean f( global_base_point(), seed );
    const point_abs_om this_om = pos();

    const auto is_ocean = [&]( const point_om_omt & p ) {
        // credit to ehughsbaird for thinking up this inbounds solution to infinite flood fill lag.
        if( oceans_disabled ) {
            // you know you could just turn oceans off in global_settings.json right?
            return false;
        }
        bool inbounds = p.x() > -5 && p.y() > -5 && p.x() < OMAPX + 5 && p.y() < OMAPY + 5;
        if( !inbounds ) {
            return false;
        }
        float ocean_adjust = calculate_ocean_gradient( p, this_om );
        if( ocean_adjust == 0.0f ) {
            // It's too soon!  Too soon for an ocean!!  ABORT!!!
            return false;
        }
        return f.noise_at( p ) + ocean_adjust > settings_ocean.noise_threshold_ocean;
    };

    const oter_id ocean_surface( "ocean_surface" );
    const oter_id ocean_shore( "ocean_shore" );
    const oter_id ocean_water_cube( "ocean_water_cube" );
    const oter_id ocean_bed( "ocean_bed" );

    // This code is repeated from is_lake(), see comments there for explanation.
    std::unordered_set<point_om_omt> visited;

    for( int i = 0; i < OMAPX; i++ ) {
        for( int j = 0; j < OMAPY; j++ ) {
            point_om_omt seed_point( i, j );
            if( visited.find( seed_point ) != visited.end() ) {
                continue;
            }

            if( !is_ocean( seed_point ) ) {
                continue;
            }

            std::vector<point_om_omt> ocean_points =
                ff::point_flood_fill_4_connected<std::vector>( seed_point, visited, is_ocean );

            // Ocean size is checked like lake size, but minimum size is much bigger.
            // you could change this, if you want little tiny oceans all over the place.
            // I'm not sure why you'd want that.  Use place_lakes, my friend.
            if( ocean_points.size() < static_cast<size_t>
                ( settings_ocean.ocean_size_min ) ) {
                continue;
            }

            std::unordered_set<point_om_omt> ocean_set( ocean_points.begin(), ocean_points.end() );

            for( int x = 0; x < OMAPX; x++ ) {
                for( int y = 0; y < OMAPY; y++ ) {
                    const tripoint_om_omt p( x, y, 0 );
                    if( ter( p )->is_river() ) {
                        ocean_set.emplace( p.xy() );
                    }
                }
            }

            for( auto &p : ocean_points ) {
                if( !inbounds( p ) ) {
                    continue;
                }

                bool shore = false;
                for( int ni = -1; ni <= 1 && !shore; ni++ ) {
                    for( int nj = -1; nj <= 1 && !shore; nj++ ) {
                        const point_om_omt n = p + point( ni, nj );
                        if( ocean_set.find( n ) == ocean_set.end() ) {
                            shore = true;
                        }
                    }
                }

                ter_set( tripoint_om_omt( p, 0 ), shore ? ocean_shore : ocean_surface );

                if( !shore ) {
                    for( int z = -1; z > ocean_depth; z-- ) {
                        ter_set( tripoint_om_omt( p, z ), ocean_water_cube );
                    }
                    ter_set( tripoint_om_omt( p, ocean_depth ), ocean_bed );
                }
            }

            // Get the north and south most points in our ocean.
            auto north_south_most = std::minmax_element( ocean_points.begin(), ocean_points.end(),
            []( const point_om_omt & lhs, const point_om_omt & rhs ) {
                return lhs.y() < rhs.y();
            } );

            point_om_omt northmost = *north_south_most.first;
            point_om_omt southmost = *north_south_most.second;

            // It's possible that our northmost/southmost points in the lake are not on this overmap, because our
            // lake may extend across multiple overmaps.
            if( inbounds( northmost ) ) {
                connect_ocean_point_to_river( *this, neighbor_overmaps, northmost );
            }

            if( inbounds( southmost ) ) {
                connect_ocean_point_to_river( *this, neighbor_overmaps, southmost );
            }
        }
    }
}
