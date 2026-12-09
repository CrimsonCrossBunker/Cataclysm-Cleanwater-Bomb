#include <algorithm>
#include <array>
#include <bitset>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/hash_utils.h"
#include "domains/game/init.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/messages.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/overmap_highway_split_internal.h"

using ccb::internal::overmap_highway_split::closest_corner_in_direction;
using ccb::internal::overmap_highway_split::highway_special_offset;
using ccb::internal::overmap_highway_split::point_outside_overmap_corner;

//TODO: generalize
//if point is on edge of overmap, wrap to other end
static tripoint_om_omt wrap_point( const tripoint_om_omt &p )
{
    point wrap( p.x(), p.y() );
    if( wrap.x == OMAPX - 1 || wrap.x == 0 ) {
        wrap.x = abs( wrap.x - ( OMAPX - 1 ) );
    }
    if( wrap.y == OMAPY - 1 || wrap.y == 0 ) {
        wrap.y = abs( wrap.y - ( OMAPY - 1 ) );
    }
    return tripoint_om_omt( wrap.x, wrap.y, p.z() );
}

bool overmap::highway_select_end_points( const std::vector<const overmap *> &neighbor_overmaps,
        std::array<tripoint_om_omt, HIGHWAY_MAX_CONNECTIONS> &end_points,
        std::bitset<HIGHWAY_MAX_CONNECTIONS> &neighbor_connections,
        const std::bitset<HIGHWAY_MAX_CONNECTIONS> &ocean_neighbors, int base_z )
{

    const region_settings_highway &highway_settings = settings->get_settings_highway();
    const int HIGHWAY_MAX_DEVIANCE = highway_settings.HIGHWAY_MAX_DEVIANCE;
    //used until intersections can be safely placed at corners of the overmap with two-bend pathing
    const int SAFE_DEVIANCE = HIGHWAY_MAX_DEVIANCE * 2;

    bool any_ocean_adjacent = ocean_neighbors.any();
    add_msg_debug( debugmode::DF_HIGHWAY,
                   "This overmap (%s) IS a highway overmap, with required connections: %s, %s, %s, %s",
                   loc.to_string_writable(),
                   neighbor_connections[0] ? "NORTH" : "",
                   neighbor_connections[1] ? "EAST" : "",
                   neighbor_connections[2] ? "SOUTH" : "",
                   neighbor_connections[3] ? "WEST" : "" );

    //if there are adjacent oceans, cut highway connections
    if( any_ocean_adjacent ) {
        for( int i = 0; i < HIGHWAY_MAX_CONNECTIONS; i++ ) {
            if( ocean_neighbors[i] ) {
                neighbor_connections[i] = false;
            }
        }
    }

    std::bitset<HIGHWAY_MAX_CONNECTIONS> new_end_point;
    for( int i = 0; i < HIGHWAY_MAX_CONNECTIONS; i++ ) {
        if( neighbor_connections[i] ) {
            if( neighbor_overmaps[i] != nullptr ) {
                //neighboring overmap highway edge connects to this overmap
                const tripoint_om_omt opposite_edge = neighbor_overmaps[i]->highway_connections[( i + 2 ) %
                    HIGHWAY_MAX_CONNECTIONS];
                if( opposite_edge == tripoint_om_omt::zero ||
                    opposite_edge == tripoint_om_omt::invalid ) {
                    // Neighbor has no highway data -- drop this connection.
                    neighbor_connections[i] = false;
                } else {
                    end_points[i] = wrap_point( opposite_edge );
                }
            } else {
                new_end_point[i] = true;
            }
        }
    }

    //if going N/S or E/W, new highways tend to go straight through an overmap
    for( int i = 0; i < HIGHWAY_MAX_CONNECTIONS; i++ ) {
        if( !new_end_point[i] ) {
            continue;
        }
        const tripoint_om_omt to_wrap = end_points[( i + 2 ) % HIGHWAY_MAX_CONNECTIONS];
        const tripoint_om_omt fallback_random_point = random_entry( world(),
                get_border( point_rel_om( four_adjacent_offsets[i] ), base_z, SAFE_DEVIANCE ) );
        if( to_wrap.is_invalid() ||
            ccb::sim::random::ratio( world(), highway_settings.straightness_chance, 1.0 ) ) {
            end_points[i] = fallback_random_point;
        } else {
            //additional check for an almost-straight point instead of a completely random point
            const tripoint_om_omt wrapped_point = wrap_point( to_wrap );
            const std::vector<tripoint_om_omt> border_points = get_border(
                        point_rel_om( four_adjacent_offsets[i] ), base_z, SAFE_DEVIANCE );
            std::vector<tripoint_om_omt> border_points_in_radius;
            for( const tripoint_om_omt &p : border_points ) {
                if( rl_dist( p, wrapped_point ) < HIGHWAY_MAX_DEVIANCE &&
                    point_outside_overmap_corner( p, SAFE_DEVIANCE ) ) {
                    border_points_in_radius.emplace_back( p );
                }
            }
            end_points[i] = random_entry( world(), border_points_in_radius );
        }
        if( is_water_body( ter( end_points[i] ) ) ) {
            end_points[i] += tripoint_rel_omt( 0, 0, 1 );
        }
    }
    return true;
}

namespace
{

template<typename FindPointFn, typename InboundsFn, typename PlacePathFn, typename PlaceSpecialFn>
void place_four_way_highway_layout(
    const ccb::sim::WorldRuntime *world,
    const region_settings_highway &highway_settings,
    const std::array<tripoint_om_omt, HIGHWAY_MAX_CONNECTIONS> &end_points,
    const int base_z, const int highway_max_deviance,
    std::vector<Highway_path> &paths,
    FindPointFn &&find_intersection_point,
    InboundsFn &&check_inbounds,
    PlacePathFn &&place_reserved_path,
    PlaceSpecialFn &&place_supported_special )
{
    const int center_variance = 10;
    tripoint_om_omt four_point( OMAPX / 2 + ccb::sim::random::range( world,  -center_variance,
                                center_variance ),
                                OMAPY / 2 + ccb::sim::random::range( world,  -center_variance, center_variance ), 0 );
    const double corner_threshold = OMAPX / 3.0;
    std::bitset<HIGHWAY_MAX_CONNECTIONS> corners_close; // starting at NE
    for( int i = 0; i < HIGHWAY_MAX_CONNECTIONS; i++ ) {
        corners_close[i] = rl_dist( end_points[i],
                                    end_points[( i + 1 ) % HIGHWAY_MAX_CONNECTIONS] ) <
                           corner_threshold * std::sqrt( 2.0 );
    }
    if( corners_close.count() == 1 ) {
        for( int i = 0; i < HIGHWAY_MAX_CONNECTIONS; i++ ) {
            if( corners_close[i] ) {
                four_point = closest_corner_in_direction( end_points[i],
                             end_points[( i + 1 ) % HIGHWAY_MAX_CONNECTIONS],
                             om_direction::opposite( om_direction::all[i] ) ).first;
            }
        }
    } else if( corners_close.count() == 2 ) {
        const int THREE_WAY_COUNT = 2;
        std::array<tripoint_om_omt, THREE_WAY_COUNT> three_way_intersections;
        std::array<om_direction::type, THREE_WAY_COUNT> three_way_direction;
        const overmap_special_id special = highway_settings.three_way_intersections.pick( world );
        for( int i = 0; i < HIGHWAY_MAX_CONNECTIONS; i++ ) {
            if( corners_close[i] ) {
                const int dir1 = i;
                const int dir2 = ( i + 1 ) % HIGHWAY_MAX_CONNECTIONS;
                const tripoint_om_omt &end1 = end_points[dir1];
                const tripoint_om_omt &end2 = end_points[dir2];
                const int three_way_index = i / 2;

                const om_direction::type opposite_dir = om_direction::opposite( om_direction::all[dir1] );
                three_way_direction[three_way_index] = opposite_dir;
                three_way_intersections[three_way_index] = find_intersection_point( special,
                        closest_corner_in_direction( end1, end2, opposite_dir ).first, opposite_dir,
                        highway_max_deviance );
                paths.emplace_back( place_reserved_path( end1,
                                    three_way_intersections[three_way_index], dir1,
                                    ( dir1 + 2 ) % HIGHWAY_MAX_CONNECTIONS, RIVER_Z ) );
                paths.emplace_back( place_reserved_path( end2,
                                    three_way_intersections[three_way_index], dir2,
                                    ( dir2 + 2 ) % HIGHWAY_MAX_CONNECTIONS, RIVER_Z ) );
            }
        }
        paths.emplace_back( place_reserved_path( three_way_intersections[0],
                            three_way_intersections[1],
                            static_cast<int>( om_direction::turn_left( three_way_direction[0] ) ),
                            static_cast<int>( om_direction::turn_left( three_way_direction[1] ) ), base_z ) );

        for( int i = 0; i < THREE_WAY_COUNT; i++ ) {
            highway_special_offset( three_way_intersections[i], three_way_direction[i] );
            place_supported_special( special, three_way_intersections[i], three_way_direction[i] );
        }
        return;
    }

    overmap_special_id special = highway_settings.four_way_intersections.pick( world );
    if( !check_inbounds( special, four_point, highway_max_deviance ) ) {
        special = highway_settings.fallback_four_way_intersection;
    }
    const om_direction::type intersection_dir = om_direction::type::north;
    four_point = find_intersection_point( special, four_point, intersection_dir,
                                          highway_max_deviance );

    for( int i = 0; i < HIGHWAY_MAX_CONNECTIONS; i++ ) {
        paths.emplace_back( place_reserved_path( end_points[i], four_point, i, ( i + 2 ) % 4,
                            base_z ) );
    }
    place_supported_special( special, four_point, om_direction::type::north );
}

} // namespace

std::vector<Highway_path> overmap::place_highways(
    const std::vector<const overmap *> &neighbor_overmaps )
{
    if( world() == nullptr || world()->overmaps() == nullptr ) {
        return {};
    }
    overmapbuffer &omb = *world()->overmaps();
    highway_intersection_grid &highway_grid =
        omb.global_state.highway_intersections;

    std::vector<Highway_path> paths;
    const int base_z = RIVER_Z;

    const region_settings_highway &highway_settings = settings->get_settings_highway();
    const int HIGHWAY_MAX_DEVIANCE = highway_settings.HIGHWAY_MAX_DEVIANCE;

    std::pair<bool, std::bitset<HIGHWAY_MAX_CONNECTIONS>> handle_oceans = highway_handle_oceans();
    bool is_ocean = handle_oceans.first;
    std::bitset<HIGHWAY_MAX_CONNECTIONS> ocean_neighbors = handle_oceans.second;

    if( is_ocean ) {
        return paths;
    }

    highway_grid.set_options();
    if( highway_grid.get_grid_origin().is_invalid() ) {
        highway_grid.set_grid_origin( north_america::active( world() ) ? pos() : point_abs_om::zero );
        highway_grid.generate_feature_point( highway_grid.get_grid_origin() );
    }

    std::array<tripoint_om_omt, HIGHWAY_MAX_CONNECTIONS> end_points;
    std::fill( end_points.begin(), end_points.end(), tripoint_om_omt::invalid );
    std::optional<std::bitset<HIGHWAY_MAX_CONNECTIONS>> is_highway_neighbors = is_highway_overmap();
    std::bitset<HIGHWAY_MAX_CONNECTIONS> neighbor_connections;

    if( !is_highway_neighbors ) {
        add_msg_debug( debugmode::DF_HIGHWAY, "This overmap (%s) is NOT a highway overmap.",
                       loc.to_string_writable() );
        return paths;
    } else {
        neighbor_connections = *is_highway_neighbors;
        if( !highway_select_end_points( neighbor_overmaps, end_points, neighbor_connections,
                                        ocean_neighbors, base_z ) ) {
            return paths;
        }
    }

    const int neighbor_connection_count = neighbor_connections.count();
    switch( neighbor_connection_count ) {
        case 2: {
            if( neighbor_connections[0] && neighbor_connections[2] ) {
                paths.emplace_back( place_highway_reserved_path( end_points[0], end_points[2], 0, 2, base_z ) );
            } else if( neighbor_connections[1] && neighbor_connections[3] ) {
                paths.emplace_back( place_highway_reserved_path( end_points[1], end_points[3], 1, 3, base_z ) );
            } else {
                for( int i = 0; i < HIGHWAY_MAX_CONNECTIONS; i++ ) {
                    int next_edge = ( i + 1 ) % HIGHWAY_MAX_CONNECTIONS;
                    if( neighbor_connections[i] && neighbor_connections[next_edge] ) {
                        paths.emplace_back( place_highway_reserved_path( end_points[i], end_points[next_edge], i, next_edge,
                                            base_z ) );
                    }
                }
            }
            break;
        }
        case 3: {
            om_direction::type empty_direction = om_direction::type::north;
            for( int i = 0; i < HIGHWAY_MAX_CONNECTIONS; i++ ) {
                if( !neighbor_connections[i] ) {
                    empty_direction = om_direction::type( i );
                    break;
                }
            }
            tripoint_om_omt three_point( OMAPX / 2, OMAPY / 2, 0 );
            for( int i = 0; i < HIGHWAY_MAX_CONNECTIONS; i++ ) {
                if( i != static_cast<int>( empty_direction ) ) {
                    paths.emplace_back( place_highway_reserved_path( end_points[i], three_point, i, ( i + 2 ) % 4,
                                        RIVER_Z ) );
                }
            }
            const overmap_special_id special = highway_settings.three_way_intersections.pick( omb.world() );
            highway_special_offset( three_point, empty_direction );
            place_highway_supported_special( special, three_point, empty_direction );
            break;
        }
        case 4: {
            place_four_way_highway_layout(
                world(),
                highway_settings, end_points, base_z, HIGHWAY_MAX_DEVIANCE, paths,
            [this]( const overmap_special_id & sp, const tripoint_om_omt & pt,
            const om_direction::type & dir, const int border ) {
                return find_highway_intersection_point( sp, pt, dir, border );
            },
            [this]( const overmap_special_id & sp, const tripoint_om_omt & pt, const int border ) {
                return check_intersection_inbounds( sp, pt, border );
            },
            [this]( const tripoint_om_omt & p1, const tripoint_om_omt & p2, const int d1, const int d2,
            const int z ) {
                return place_highway_reserved_path( p1, p2, d1, d2, z );
            },
            [this]( const overmap_special_id & sp, const tripoint_om_omt & pt,
            const om_direction::type & dir ) {
                place_highway_supported_special( sp, pt, dir );
            } );
            break;
        }
        default: { // 1
            const tripoint_om_omt dummy_point = tripoint_om_omt::invalid;
            for( int i = 0; i < HIGHWAY_MAX_CONNECTIONS; i++ ) {
                if( !end_points[i].is_invalid() ) {
                    paths.emplace_back( place_highway_reserved_path( end_points[i], dummy_point, i, ( i + 2 ) % 4,
                                        base_z ) );
                }
            }
            break;
        }
    }

    highway_connections = end_points;
    return paths;
}

std::pair<std::vector<tripoint_om_omt>, om_direction::type>
overmap::get_highway_segment_points( const pf::directed_node<tripoint_om_omt> &node ) const
{
    //highway segments can only draw N/E
    om_direction::type draw_dir = om_direction::type( static_cast<int>( node.dir ) % 2 );
    const tripoint_rel_omt draw_point_dir( point_rel_omt( four_adjacent_offsets[static_cast<int>
            ( om_direction::turn_right( draw_dir ) )] ), 0 );
    const tripoint_om_omt z0( node.pos.xy(), RIVER_Z );
    std::vector<tripoint_om_omt> draw_points = { z0, z0 + draw_point_dir };
    return std::make_pair( draw_points, draw_dir );
}

void overmap::finalize_highways( std::vector<Highway_path> &paths )
{
    const region_settings_highway &highway_settings = settings->get_settings_highway();
    // Segment of flat highway with a road bridge
    const overmap_special_id &segment_road_bridge = highway_settings.segment_road_bridge;

    // Replace roads that travelled over reserved highway segments
    auto handle_road_bridges = [this, &segment_road_bridge]( Highway_path & path ) {
        const int range = path.size();
        for( int i = 0; i < range; i++ ) {
            //only one of two points should ever need to be checked for roads specifically
            if( is_road( ter( path[i].path_node.pos ) ) ) {
                path[i].placed_special = segment_road_bridge;
            }
        }
    };

    for( Highway_path &path : paths ) {
        if( path.empty() ) {
            continue;
        }
        handle_road_bridges( path );

        for( const intrahighway_node &node : path ) {
            om_direction::type effective_dir = node.get_effective_dir();
            std::vector<overmap_special_locations> locs = node.placed_special->required_locations();
            bool is_special = false;
            for( overmap_special_locations &loc : locs ) {
                if( is_highway_special( ter( node.path_node.pos + om_direction::rotate( loc.p,
                        effective_dir ) ) ) ) {
                    is_special = true;
                    break;
                }
            }
            if( !is_special && node.is_segment && !node.is_ramp ) {
                place_highway_supported_special( node.placed_special,
                                                 node.path_node.pos, effective_dir );
            }
        }
    }
}

std::optional<std::bitset<HIGHWAY_MAX_CONNECTIONS>> overmap::is_highway_overmap() const
{
    if( world() == nullptr || world()->overmaps() == nullptr ) {
        return std::nullopt;
    }
    overmapbuffer &omb = *world()->overmaps();
    highway_intersection_grid &highway_grid =
        omb.global_state.highway_intersections;

    point_abs_om pos = this->pos();
    std::optional<std::bitset<HIGHWAY_MAX_CONNECTIONS>> result;

    // first, get the offset for every interhighway_node bounding this overmap
    // generate points if needed
    const std::vector<point_abs_om> bounds = highway_grid.find_feature_point_bounds( pos );

    // if we're on one of those intersection OMs, return immediately with all cardinal connection points
    for( int i = 0; i < HIGHWAY_MAX_CONNECTIONS; i++ ) {
        point_abs_om intersection_grid = bounds[i];
        if( highway_grid.get_feature_point( intersection_grid ).get_offset_pos() == pos ) {
            return result.emplace( "1111" );
        }
    }

    //otherwise, check EVERY path connected to bounds, generating if necessary
    std::unordered_set<std::pair<point_abs_om, point_abs_om>, cata::tuple_hash> path_cache;

    auto check_on_path = [&pos, &path_cache]( const point_abs_om & center,
    const point_abs_om & adjacent ) {
        std::optional<std::vector<point_abs_om>> resulting_path;

        //orthogonal line must always take a set of two points in the same order for highway overmap paths
        std::vector<point_abs_om> ordered_points = { center, adjacent };
        std::sort( ordered_points.begin(), ordered_points.end(), []( const point_abs_om & p1,
        const point_abs_om & p2 ) {
            return p1.y() == p2.y() ? p1.x() < p2.x() : p1.y() < p2.y();
        } );

        //repeat paths are possible; ignore them
        std::pair< point_abs_om, point_abs_om> front_back = { ordered_points.front(), ordered_points.back() };
        if( path_cache.find( front_back ) != path_cache.end() ) {
            return resulting_path;
        }
        path_cache.insert( front_back );
        std::vector<point_abs_om> highway_oms = orthogonal_line_to( front_back.first, front_back.second );

        std::string path_debug_output;
        for( const point_abs_om &p : highway_oms ) {
            path_debug_output += p.to_string_writable() + " ";
        }
        add_msg_debug( debugmode::DF_HIGHWAY, "for %s to %s, checking path: %s",
                       center.to_string_writable(),
                       adjacent.to_string_writable(), path_debug_output );

        if( std::find( highway_oms.begin(), highway_oms.end(), pos ) != highway_oms.end() ) {
            resulting_path.emplace( highway_oms );
        }
        return resulting_path;
    };

    std::vector<std::optional<std::vector<point_abs_om>>> highway_oms;
    for( const point_abs_om &bound_point : bounds ) {
        overmap_feature_grid_node bound_intersection =
            highway_grid.get_feature_point( bound_point );
        for( const overmap_feature_grid_node &intersection : highway_grid.find_grid_adjacent_features(
                 bound_intersection.get_grid_pos() ) ) {
            highway_oms.emplace_back( check_on_path( bound_intersection.get_offset_pos(),
                    intersection.get_offset_pos() ) );
        }
    }

    std::bitset<HIGHWAY_MAX_CONNECTIONS> connections;
    for( std::optional<std::vector<point_abs_om>> path : highway_oms ) {
        if( !!path ) {
            for( const point_abs_om &p : *path ) {
                for( int i = 0; i < HIGHWAY_MAX_CONNECTIONS; i++ ) {
                    if( p == pos + point_rel_om( four_adjacent_offsets[i] ) ) {
                        connections[i] = true;
                    }
                }
            }
            return result.emplace( connections );
        }
    }
    return result;
}

void highway_intersection_grid::set_options()
{
    const options_manager *const opts = DynamicDataLoader::get_instance().options();
    row_separation = options_manager::get_option<int>( opts, "HIGHWAY_GRID_ROW_SEPARATION" );
    column_separation = options_manager::get_option<int>( opts, "HIGHWAY_GRID_COLUMN_SEPARATION" );
    max_offset_variance = options_manager::get_option<int>( opts, "HIGHWAY_GRID_VARIANCE" );
}

void highway_intersection_grid::generate_offset( overmap_feature_grid_node &node,
        const ccb::sim::WorldRuntime *world )
{
    const int max_offset_variance = this->max_offset_variance;
    const ccb::sim::WorldRuntime *const wr = world != nullptr ? world : world_.get();
    auto no_lakes = [this, wr]( const point_abs_om & pt ) {
        if( north_america::active( wr ) ) {
            const auto cached = om_has_lake_cache.emplace( pt, false );
            if( cached.second ) {
                cached.first->second = north_america::suitable_for_highway_intersection( pt );
            }
            return cached.first->second;
        }
        if( wr == nullptr || wr->overmaps() == nullptr ) {
            return true;
        }
        const region_settings &settings = wr->overmaps()->get_settings(
                                              project_to<coords::omt>( tripoint_abs_om( pt, 0 ) ) );
        if( !settings.overmap_lake ) {
            return true;
        }
        auto val_emplaced = om_has_lake_cache.emplace( pt, false );
        // A little trickery, instead of doing find/emplace/set, we just use a single
        // emplace which returns the existing entry if it was already set. the .second
        // member is true if emplacement happened, which means it was *not* set, so
        // we have to actually test it for lakeness.
        if( val_emplaced.second ) {
            const region_settings_lake &lake_settings = settings.get_settings_lake();
            val_emplaced.first->second =
                !overmap::guess_has_lake( wr, pt, lake_settings.noise_threshold_lake,
                                          lake_settings.lake_size_min );
        }
        return val_emplaced.first->second;
    };
    const point_abs_om grid_pos = node.get_grid_pos();
    tripoint_abs_om as_tripoint( grid_pos, 0 );
    tripoint_range radius = points_in_radius( as_tripoint, max_offset_variance );
    std::vector<point_abs_om> intersection_candidates;

    for( const tripoint_abs_om &p : radius ) {
        if( p != as_tripoint && no_lakes( p.xy() ) ) { //intersection cannot generate at origin
            intersection_candidates.emplace_back( p.xy() );
        }
    }
    if( intersection_candidates.empty() ) {
        if( north_america::active( wr ) ) {
            node.set_offset_pos( grid_pos );
            return;
        }
        debugmsg( "no highway intersections could be generated in overmap radius of %d at overmap %s; reduce lake frequency",
                  max_offset_variance, grid_pos.to_string() );
    }
    node.set_offset_pos( random_entry( world,  intersection_candidates ) );
}

void overmap_feature_grid_node::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "grid_pos", grid_pos );
    out.member( "offset_pos", offset_pos );
    out.member( "adjacent_intersections", adjacent_features );
    out.end_object();
}

void overmap_feature_grid_node::deserialize( const JsonObject &obj )
{
    obj.read( "grid_pos", grid_pos );
    obj.read( "offset_pos", offset_pos );
    obj.read( "adjacent_intersections", adjacent_features );
}

void overmap::place_highway_supported_special( const overmap_special_id &special,
        const tripoint_om_omt &placement, const om_direction::type &dir )
{
    if( placement.is_invalid() ) {
        return;
    }
    const region_settings_highway &highway_settings = settings->get_settings_highway();

    place_special_forced( special, placement, dir );
    const std::vector<overmap_special_terrain> locs = special->get_terrains();

    const oter_id fallback_supports = highway_settings.fallback_supports.obj().get_first();

    for( const overmap_special_terrain &loc : locs ) {
        const tripoint_om_omt rotated = placement + om_direction::rotate( loc.p, dir );
        if( loc.terrain.id() == fallback_supports ) {
            place_special_forced( highway_settings.segment_bridge_supports,
                                  rotated, dir );
        }
    }
}

void overmap::place_highway_interchanges( std::vector<Highway_path> &highway_path )
{
    const region_settings_highway &highway_settings = settings->get_settings_highway();
    // Place only 1-4 outer-city interchanges per city, strictly outside urban blocks.
    const point_abs_omt origin = project_to<coords::omt>( pos() );
    std::unordered_map<point, int> city_interchange_counts;
    const int HIGHWAY_INTERCHANGE_SPACING = OMAPX / 2;
    const int HIGHWAY_INTERCHANGE_VARIANCE = HIGHWAY_INTERCHANGE_SPACING / 10;
    for( Highway_path &path : highway_path ) {
        int node_count = HIGHWAY_INTERCHANGE_SPACING + ccb::sim::random::range( world(),
                         -HIGHWAY_INTERCHANGE_VARIANCE,
                         HIGHWAY_INTERCHANGE_VARIANCE );
        for( intrahighway_node &node : path ) {
            if( !node.is_segment || node_count != 0 ) {
                if( node_count > 0 ) {
                    node_count--;
                }
                continue;
            }
            const tripoint_om_omt &node_pos = node.path_node.pos;
            const city &nearest = get_nearest_city( node_pos );
            const int city_dist = nearest ? square_dist( node_pos.xy(), nearest.pos ) : INT_MAX;
            const bool in_atlas_urban = north_america::active( world() ) &&
                                        north_america::in_urban_footprint( origin + node_pos.xy().raw(), 3 );
            if( in_atlas_urban || ( nearest && city_dist <= nearest.size + 4 ) ) {
                continue;
            }
            const int max_exits = nearest && nearest.size >= 16 ? 4 :
                                  nearest && nearest.size >= 8 ? 3 : 2;
            const point city_key = nearest ? nearest.pos.raw() : point::zero;
            int &city_exits = city_interchange_counts[city_key];
            if( nearest && city_dist <= nearest.size + 24 && city_exits >= max_exits ) {
                continue;
            }
            const overmap_special_id interchange = highway_settings.interchanges.pick( world() );
            const om_direction::type node_dir = node.get_effective_dir();
            if( can_place_special( *interchange, node_pos, node_dir, false ) ) {
                place_special( *interchange, node_pos, node_dir, nearest, false, true );
                node.is_interchange = true;
                if( nearest && city_dist <= nearest.size + 24 ) {
                    ++city_exits;
                }
                node_count = HIGHWAY_INTERCHANGE_SPACING;
            }
        }
    }
}
