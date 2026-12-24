#include "domains/worldgen/overmap_internal.h"
#include "domains/game/world_ops.h"
#include "domains/systems/rng.h"

static const oter_str_id oter_forest( "forest" );
static const oter_str_id oter_forest_thick( "forest_thick" );
static const oter_str_id oter_forest_water( "forest_water" );

namespace
{
std::vector<point_om_omt> choose_forest_trail_points(
    const ccb::sim::WorldRuntime *const world,
    const region_settings_forest_trail &forest_trail,
    std::vector<point_om_omt> &forest_points,
    const point_om_omt &actual_center_point,
    const point_om_omt &northmost, const point_om_omt &southmost,
    const point_om_omt &westmost, const point_om_omt &eastmost )
{
    int max_random_points = forest_trail.random_point_min + forest_points.size() /
                            forest_trail.random_point_size_scalar;
    max_random_points = std::min( max_random_points, forest_trail.random_point_max );

    std::vector<point_om_omt> chosen_points = { actual_center_point };
    int random_point_count = 0;
    std::shuffle( forest_points.begin(), forest_points.end(), ccb::sim::random::engine( world ) );
    for( const auto &random_point : forest_points ) {
        if( random_point_count >= max_random_points ) {
            break;
        }
        random_point_count++;
        chosen_points.emplace_back( random_point );
    }

    if( ccb::sim::random::chance( world, forest_trail.border_point_chance ) ) {
        chosen_points.emplace_back( northmost );
    }
    if( ccb::sim::random::chance( world, forest_trail.border_point_chance ) ) {
        chosen_points.emplace_back( southmost );
    }
    if( ccb::sim::random::chance( world, forest_trail.border_point_chance ) ) {
        chosen_points.emplace_back( westmost );
    }
    if( ccb::sim::random::chance( world, forest_trail.border_point_chance ) ) {
        chosen_points.emplace_back( eastmost );
    }
    return chosen_points;
}
} // namespace

void overmap::place_forest_trails()
{
    std::unordered_set<point_om_omt> visited;

    const auto is_forest = [&]( const point_om_omt & p ) {
        if( !inbounds( p, 1 ) ) {
            return false;
        }
        const oter_id current_terrain = ter( tripoint_om_omt( p, 0 ) );
        return current_terrain == oter_forest || current_terrain == oter_forest_thick ||
               current_terrain == oter_forest_water;
    };
    const region_settings_forest_trail &forest_trail = settings->get_settings_forest_trail();

    for( int i = 0; i < OMAPX; i++ ) {
        for( int j = 0; j < OMAPY; j++ ) {
            tripoint_om_omt seed_point( i, j, 0 );

            oter_id oter = ter( seed_point );
            if( !is_ot_match( "forest", oter, ot_match_type::prefix ) ) {
                continue;
            }

            // If we've already visited this point, we don't need to
            // process it since it's already part of another forest.
            if( visited.find( seed_point.xy() ) != visited.end() ) {
                continue;
            }

            // Get the contiguous forest from this point.
            std::vector<point_om_omt> forest_points =
                ff::point_flood_fill_4_connected<std::vector>( seed_point.xy(), visited, is_forest );

            // If we don't have enough points to build a trail, move on.
            if( forest_points.empty() ||
                forest_points.size() < static_cast<size_t>
                ( forest_trail.minimum_forest_size ) ) {
                continue;
            }

            // If we don't rng a forest based on our settings, move on.
            if( !ccb::sim::random::chance( world(),  forest_trail.chance ) ) {
                continue;
            }

            // Get the north and south most points in the forest.
            auto north_south_most = std::minmax_element( forest_points.begin(),
            forest_points.end(), []( const point_om_omt & lhs, const point_om_omt & rhs ) {
                return lhs.y() < rhs.y();
            } );

            // Get the west and east most points in the forest.
            auto west_east_most = std::minmax_element( forest_points.begin(),
            forest_points.end(), []( const point_om_omt & lhs, const point_om_omt & rhs ) {
                return lhs.x() < rhs.x();
            } );

            // We'll use these points later as points that are guaranteed to be
            // at a boundary and will form a good foundation for the trail system.
            point_om_omt northmost = *north_south_most.first;
            point_om_omt southmost = *north_south_most.second;
            point_om_omt westmost = *west_east_most.first;
            point_om_omt eastmost = *west_east_most.second;

            // Do a simplistic calculation of the center of the forest (rather than
            // calculating the actual centroid--it's not that important) to have another
            // good point to form the foundation of the trail system.
            point_om_omt center( westmost.x() + ( eastmost.x() - westmost.x() ) / 2,
                                 northmost.y() + ( southmost.y() - northmost.y() ) / 2 );

            point_om_omt center_point = center;

            // Because we didn't do the centroid of a concave polygon, there's no
            // guarantee that our center point is actually within the bounds of the
            // forest. Just find the point within our set that is closest to our
            // center point and use that.
            point_om_omt actual_center_point =
                *std::min_element( forest_points.begin(), forest_points.end(),
            [&center_point]( const point_om_omt & lhs, const point_om_omt & rhs ) {
                return square_dist( lhs, center_point ) < square_dist( rhs,
                        center_point );
            } );

            std::vector<point_om_omt> chosen_points = choose_forest_trail_points(
                        world(), forest_trail, forest_points, actual_center_point,
                        northmost, southmost, westmost, eastmost );

            // Finally, connect all the points and make a forest trail out of them.
            const overmap_connection_id &overmap_connection_forest_trail =
                settings->overmap_connection.trail_connection;
            connect_closest_points( chosen_points, 0, *overmap_connection_forest_trail );
        }
    }
}

void overmap::place_forest_trailheads()
{
    // No trailheads if there are no cities.
    const int city_size = settings->get_settings_city().city_size;
    if( city_size <= 0 ) {
        return;
    }

    const region_settings_forest_trail &settings_forest_trail = settings->get_settings_forest_trail();

    // Trailheads may be placed if all of the following are true:
    // 1. we're at a forest_trail_end_north/south/west/east,
    // 2. we're within trailhead_road_distance from an existing road
    // 3. rng rolls a success for our trailhead_chance from the configuration
    // 4. the trailhead special we've picked can be placed in the selected location

    const auto trailhead_close_to_road = [&]( const tripoint_om_omt & trailhead ) {
        bool close = false;
        for( const tripoint_om_omt &nearby_point : closest_points_first(
                 trailhead,
                 settings_forest_trail.trailhead_road_distance
             ) ) {
            if( check_ot( "road", ot_match_type::contains, nearby_point ) ) {
                close = true;
            }
        }
        return close;
    };

    const auto try_place_trailhead_special = [&]( const tripoint_om_omt & trail_end,
    const om_direction::type & dir ) {
        overmap_special_id trailhead = settings_forest_trail.trailheads.pick( world() );
        if( ccb::sim::random::chance( world(),  settings_forest_trail.trailhead_chance ) &&
            trailhead_close_to_road( trail_end ) &&
            can_place_special( *trailhead, trail_end, dir, false ) ) {
            const city &nearest_city = get_nearest_city( trail_end );
            place_special( *trailhead, trail_end, dir, nearest_city, false, false );
        }
    };

    for( int i = 2; i < OMAPX - 2; i++ ) {
        for( int j = 2; j < OMAPY - 2; j++ ) {
            const tripoint_om_omt p( i, j, 0 );
            oter_id oter = ter( p );
            if( is_ot_match( "forest_trail_end", oter, ot_match_type::prefix ) ) {
                try_place_trailhead_special( p, static_cast<om_direction::type>( oter->get_rotation() ) );
            }
        }
    }
}

void overmap::place_forests()
{
    const region_settings_forest &settings_forest = settings->get_settings_forest();
    const oter_id default_oter_id( settings->default_oter[OVERMAP_DEPTH] );
    const point_abs_omt origin = global_base_point();
    const om_noise::om_noise_layer_forest f( origin,
            world() != nullptr ? ccb::domains::game::get_seed( *world() ) : 0U );
    const bool geographic_forest = north_america::active( world() );

    if( !geographic_forest ) {
        if( forest_size_adjust > settings_forest.noise_threshold_forest_thick ) {
            for( int x = 0; x < OMAPX; x++ ) {
                for( int y = 0; y < OMAPY; y++ ) {
                    const tripoint_om_omt p( x, y, 0 );
                    if( ter( p ) == default_oter_id ) {
                        ter_set( p, oter_forest_thick );
                    }
                }
            }
            return;
        }
        std::vector<uint8_t> forest_tier( OMAPX * OMAPY, 0 );
        for( int x = 0; x < OMAPX; x++ ) {
            for( int y = 0; y < OMAPY; y++ ) {
                const tripoint_om_omt p( x, y, 0 );
                if( ter( p ) != default_oter_id ) {
                    continue;
                }
                const float n = f.noise_at_with_floor(
                                    p.xy(), forest_size_adjust, settings_forest.noise_threshold_forest ) +
                                forest_size_adjust;
                if( n > settings_forest.noise_threshold_forest_thick ) {
                    forest_tier[x * OMAPY + y] = 2;
                } else if( n > settings_forest.noise_threshold_forest ) {
                    forest_tier[x * OMAPY + y] = 1;
                }
            }
        }
        for( int x = 0; x < OMAPX; x++ ) {
            for( int y = 0; y < OMAPY; y++ ) {
                const uint8_t tier = forest_tier[x * OMAPY + y];
                if( tier == 2 ) {
                    ter_set( { x, y, 0 }, oter_forest_thick );
                } else if( tier == 1 ) {
                    ter_set( { x, y, 0 }, oter_forest );
                }
            }
        }
        return;
    }

    for( int x = 0; x < OMAPX; x++ ) {
        for( int y = 0; y < OMAPY; y++ ) {
            const tripoint_om_omt p( x, y, 0 );
            const oter_id &oter = ter( p );

            // At this point in the process, we only want to consider converting the terrain into
            // a forest if it's currently the default terrain type (e.g. a field).
            if( oter != default_oter_id ) {
                continue;
            }

            const float adjustment = north_america::forest_adjustment( origin + p.xy().raw() );
            if( adjustment > settings_forest.noise_threshold_forest_thick ) {
                ter_set( p, oter_forest_thick );
                continue;
            }
            const float n = f.noise_at_with_floor(
                                p.xy(), adjustment, settings_forest.noise_threshold_forest ) +
                            adjustment;

            // If the noise here meets our threshold, turn it into a forest.
            if( n > settings_forest.noise_threshold_forest_thick ) {
                ter_set( p, oter_forest_thick );
            } else if( n > settings_forest.noise_threshold_forest ) {
                ter_set( p, oter_forest );
            }
        }
    }
}

namespace
{

bool is_omt_lake_noise( const ccb::sim::WorldRuntime *const rt,
                        const point_abs_omt &origin, const point_om_omt &offset,
                        const double noise_threshold )
{
    const om_noise::om_noise_layer_lake noise_func( origin,
            rt != nullptr ? ccb::domains::game::get_seed( *rt ) : 0U );
    // credit to ehughsbaird for thinking up this inbounds solution to infinite flood fill lag.
    bool inbounds = offset.x() > -5 && offset.y() > -5 && offset.x() < OMAPX + 5 &&
                    offset.y() < OMAPY + 5;
    if( !inbounds ) {
        return false;
    }
    return noise_func.noise_at( offset ) > noise_threshold;
}

} // namespace

bool overmap::omt_lake_noise_threshold( const ccb::sim::WorldRuntime *const rt,
                                        const point_abs_omt &origin, const point_om_omt &offset,
                                        const double noise_threshold )
{
    return is_omt_lake_noise( rt, origin, offset, noise_threshold );
}

bool overmap::guess_has_lake( const ccb::sim::WorldRuntime *const rt,
                              const point_abs_om &p, const double noise_threshold,
                              int max_tile_count )
{
    const point_abs_omt origin = project_to<coords::omt>( p );
    int lake_tiles = 0;
    for( int i = 0; i < OMAPX && lake_tiles < max_tile_count; i++ ) {
        for( int j = 0; j < OMAPY; j++ ) {
            const point_om_omt seed_point( i, j );
            if( is_omt_lake_noise( rt, origin, seed_point, noise_threshold ) ) {
                lake_tiles++;
                if( lake_tiles >= max_tile_count ) {
                    break;
                }
            }
        }
    }
    return lake_tiles >= max_tile_count;
}

void overmap::place_swamps()
{
    static const oter_str_id oter_field( "field" );
    static const oter_str_id oter_river_center( "river_center" );
    const region_settings_forest &settings_forest = settings->get_settings_forest();
    // Buffer our river terrains by a variable radius and increment a counter for the location each
    // time it's included in a buffer. It's a floodplain that we'll then intersect later with some
    // noise to adjust how frequently it occurs.
    std::unique_ptr<cata::mdarray<int, point_om_omt>> floodptr =
                std::make_unique<cata::mdarray<int, point_om_omt>>( 0 );
    cata::mdarray<int, point_om_omt> &floodplain = *floodptr;
    for( int x = 0; x < OMAPX; x++ ) {
        for( int y = 0; y < OMAPY; y++ ) {
            const tripoint_om_omt pos( x, y, 0 );
            const oter_id &tid = ter_unsafe( pos );
            // TODO: Use is_river or similar not a ot match
            const bool is_river_tile = tid == oter_river_center ? true :
                                       ( tid == oter_field || tid == oter_forest ||
                                         tid == oter_forest_thick ) ? false :
                                       is_ot_match( "river", tid, ot_match_type::contains );
            if( is_river_tile ) {
                std::vector<point_om_omt> buffered_points =
                    closest_points_first(
                        pos.xy(),
                        ccb::sim::random::range( world(),  settings_forest.river_floodplain_buffer_distance_min,
                                                 settings_forest.river_floodplain_buffer_distance_max ) );
                for( const point_om_omt &p : buffered_points )  {
                    if( !inbounds( p ) ) {
                        continue;
                    }
                    floodplain[p] += 1;
                }
            }
        }
    }

    // Get a layer of noise to use in conjunction with our river buffered floodplain.
    const om_noise::om_noise_layer_floodplain f( global_base_point(),
            world() != nullptr ? ccb::domains::game::get_seed( *world() ) : 0U );

    std::vector<uint8_t> is_forest_tile( OMAPX * OMAPY, 0 );
    std::vector<float> swamp_noise( OMAPX * OMAPY, -1.0f );
    for( int x = 0; x < OMAPX; x++ ) {
        for( int y = 0; y < OMAPY; y++ ) {
            const tripoint_om_omt pos( x, y, 0 );
            const oter_id &tid = ter( pos );
            const bool is_forest_match =
                ( tid == oter_forest || tid == oter_forest_thick ) ? true :
                tid == oter_field ? false :
                is_ot_match( "forest", tid, ot_match_type::contains );
            if( is_forest_match ) {
                const int idx = x * OMAPY + y;
                is_forest_tile[idx] = 1;
                swamp_noise[idx] = f.noise_at( pos.xy() );
            }
        }
    }

    for( int x = 0; x < OMAPX; x++ ) {
        for( int y = 0; y < OMAPY; y++ ) {
            const int idx = x * OMAPY + y;
            // If this location isn't a forest, there's nothing to do here. We'll only grow swamps in existing
            // forest terrain.
            if( !is_forest_tile[idx] ) {
                continue;
            }

            const tripoint_om_omt pos( x, y, 0 );
            // If this was a part of our buffered floodplain, and the noise here meets the threshold, and the one_in rng
            // triggers, then we should flood this location and make it a swamp.
            const bool should_flood = ( floodplain[x][y] > 0 &&
                                        !ccb::sim::random::chance( world(),  floodplain[x][y] ) && swamp_noise[idx]
                                        > settings_forest.noise_threshold_swamp_adjacent_water );

            // If this location meets our isolated swamp threshold, regardless of floodplain values, we'll make it
            // into a swamp.
            const bool should_isolated_swamp = swamp_noise[idx] >
                                               settings_forest.noise_threshold_swamp_isolated;
            if( should_flood || should_isolated_swamp )  {
                ter_set( pos, oter_forest_water );
            }
        }
    }
}

void overmap::place_ravines()
{
    const region_settings_ravine &settings_ravine = settings->get_settings_ravine();
    if( settings_ravine.num_ravines == 0 ) {
        return;
    }

    const oter_id rift( "ravine" );
    const oter_id rift_edge( "ravine_edge" );
    const oter_id rift_floor = settings_ravine.ravine_bottom_terrain_str_id.id();
    const oter_id rift_floor_edge( "ravine_floor_edge" );

    std::set<point_om_omt> rift_points;

    // We dont really care about the paths each ravine takes, so this can be whatever
    // The random return value was chosen because it easily produces decent looking windy ravines
    const pf::two_node_scoring_fn<point_om_omt> estimate =
    [&]( pf::directed_node<point_om_omt>, const std::optional<pf::directed_node<point_om_omt >> & ) {
        return pf::node_score( 0, ccb::sim::random::range( world(),  1, 2 ) );
    };
    // A path is generated for each of ravine, and all its constituent points are stored within the
    // rift_points set. In the code block below, the set is then used to determine edges and place the
    // actual terrain pieces of the ravine.
    const int ravine_range = settings_ravine.ravine_range;
    const int ravine_width = settings_ravine.ravine_width;
    const int ravine_depth = settings_ravine.ravine_depth;

    for( int n = 0; n < settings_ravine.num_ravines; n++ ) {
        const point_rel_omt offset( ccb::sim::random::range( world(),  -ravine_range,
                                    ravine_range ),
                                    ccb::sim::random::range( world(),  -ravine_range, ravine_range ) );
        const point_om_omt origin( ccb::sim::random::range( world(),  0, OMAPX ),
                                   ccb::sim::random::range( world(),  0, OMAPY ) );
        const point_om_omt destination = origin + offset;
        if( !inbounds( destination, ravine_width * 3 ) ) {
            continue;
        }
        const auto path = pf::greedy_path( origin, destination, point_om_omt( OMAPX, OMAPY ), estimate );
        for( const auto &node : path.nodes ) {
            for( int i = 1 - ravine_width; i < ravine_width;
                 i++ ) {
                for( int j = 1 - ravine_width; j < ravine_width;
                     j++ ) {
                    const point_om_omt n = node.pos + point( j, i );
                    if( inbounds( n, 1 ) ) {
                        rift_points.emplace( n );
                    }
                }
            }
        }
    }
    // We look at the 8 adjacent locations of each ravine point and see if they are also part of a
    // ravine, if at least one of them isn't, the location is part of the ravine's edge. Whatever the
    // case, the chosen ravine terrain is then propagated downwards until the ravine_depth specified
    // by the region settings.
    for( const point_om_omt &p : rift_points ) {
        bool edge = false;
        for( int ni = -1; ni <= 1 && !edge; ni++ ) {
            for( int nj = -1; nj <= 1 && !edge; nj++ ) {
                const point_om_omt n = p + point_rel_omt( ni, nj );
                if( rift_points.find( n ) == rift_points.end() || !inbounds( n ) ) {
                    edge = true;
                }
            }
        }
        for( int z = 0; z >= ravine_depth; z-- ) {
            if( z == ravine_depth ) {
                ter_set( tripoint_om_omt( p, z ), edge ? rift_floor_edge : rift_floor );
            } else {
                ter_set( tripoint_om_omt( p, z ), edge ? rift_edge : rift );
            }
        }
    }

}
