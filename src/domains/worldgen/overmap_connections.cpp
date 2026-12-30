#include "domains/worldgen/overmap_internal.h"
#include "domains/systems/rng.h"
#include "domains/worldgen/overmap_speculative_prefetch.h"

#include <array>
#include <cstddef>
#include <map>
#include <string>
#include <utility>

#include "domains/worldgen/overmap_connections_internal.h"
#include "domains/worldgen/overmap_internal.h"

static const overmap_connection_id overmap_connection_local_road( "local_road" );

namespace
{

const overmap_road_cell_scratch &fetch_road_cell(
    const overmap &om, const overmap_connection &connection,
    const point_abs_omt &origin, const point_om_omt &source, const point_om_omt &dest,
    const point_om_omt &pt, int z, bool protect_highway, bool city_streets,
    bool avoid_wet_shore, bool must_be_unexplored,
    overmap_gen_scratch &scratch, std::uint32_t cell_stamp )
{
    const int idx = pt.y() * OMAPX + pt.x();
    overmap_road_cell_scratch &cell = scratch.road_cells[idx];
    if( scratch.road_cell_stamps[idx] == cell_stamp ) {
        return cell;
    }
    scratch.road_cell_stamps[idx] = cell_stamp;
    cell = overmap_road_cell_scratch{};
    const oter_id id = om.ter( tripoint_om_omt( pt, z ) );
    const bool is_bridge = id->has_flag( oter_flags::bridge );
    if( protect_highway && !is_bridge &&
        om.cached_controlled_highway( origin + pt.raw(), city_streets ) ) {
        cell.state = 1;
        return cell;
    }
    const overmap_connection::subtype *subtype = connection.pick_subtype_for( id );
    if( !subtype ) {
        cell.state = 1;
        return cell;
    }
    const bool existing_connection = connection.has( id );
    const bool is_water = id->is_river() || id->is_water();
    if( avoid_wet_shore && !existing_connection && pt != source && pt != dest &&
        !id->is_water() && !is_bridge &&
        !north_america::dry_road_site( om.world(), origin + pt.raw() ) ) {
        cell.state = 1;
        return cell;
    }
    if( must_be_unexplored && !existing_connection &&
        om.is_omt_generated( tripoint_om_omt( pt, z ) ) ) {
        cell.state = 1;
        return cell;
    }
    cell.state = 2;
    cell.existing_connection = existing_connection;
    cell.is_water = is_water;
    cell.is_bridge = is_bridge;
    cell.subtype = subtype;
    cell.id = id;
    return cell;
}

bool road_dest_reachable_bfs(
    const overmap &om, const overmap_connection &connection,
    const point_abs_omt &origin, const point_om_omt &source, const point_om_omt &dest,
    int z, bool protect_highway, bool city_streets, bool avoid_wet_shore,
    bool must_be_unexplored, overmap_gen_scratch &scratch, std::uint32_t cell_stamp )
{
    if( fetch_road_cell( om, connection, origin, source, dest, source, z, protect_highway,
                         city_streets, avoid_wet_shore, must_be_unexplored, scratch, cell_stamp ).state != 2 ||
        fetch_road_cell( om, connection, origin, source, dest, dest, z, protect_highway,
                         city_streets, avoid_wet_shore, must_be_unexplored, scratch, cell_stamp ).state != 2 ) {
        return false;
    }
    if( scratch.bfs_visited_stamps.empty() ) {
        scratch.bfs_visited_stamps.assign( OMAPX * OMAPY, 0 );
    }
    if( ++scratch.bfs_visited_stamp == 0 ) {
        std::fill( scratch.bfs_visited_stamps.begin(), scratch.bfs_visited_stamps.end(), 0 );
        scratch.bfs_visited_stamp = 1;
    }
    const std::uint32_t vis_stamp = scratch.bfs_visited_stamp;
    std::vector<point_om_omt> &queue = scratch.bfs_queue;
    queue.clear();
    queue.push_back( source );
    scratch.bfs_visited_stamps[source.y() * OMAPX + source.x()] = vis_stamp;
    for( std::size_t head = 0; head < queue.size(); ++head ) {
        const point_om_omt cur = queue[head];
        if( cur == dest ) {
            return true;
        }
        for( const point &delta : four_adjacent_offsets ) {
            const point_om_omt nb = cur + delta;
            if( !overmap::inbounds( nb ) ) {
                continue;
            }
            const int idx = nb.y() * OMAPX + nb.x();
            if( scratch.bfs_visited_stamps[idx] == vis_stamp ) {
                continue;
            }
            scratch.bfs_visited_stamps[idx] = vis_stamp;
            if( fetch_road_cell( om, connection, origin, source, dest, nb, z, protect_highway,
                                 city_streets, avoid_wet_shore, must_be_unexplored, scratch,
                                 cell_stamp ).state == 2 ) {
                queue.push_back( nb );
            }
        }
    }
    return false;
}

int compute_atlas_road_step_cost(
    const overmap &om, const overmap_connection::subtype *subtype,
    const point_om_omt &cur_pos, const point_om_omt &prev_pos,
    bool has_prev, bool existing_connection,
    bool cur_water, bool cur_bridge, bool prev_water, bool prev_bridge,
    bool grade_roads, double max_grade, bool enforce_grade, bool &grade_blocked )
{
    int step_cost = existing_connection ? 6 : 18 + subtype->basic_cost * 3;
    if( !grade_roads || !has_prev ) {
        return step_cost;
    }
    const bool bridge_tile = cur_bridge || prev_bridge;
    if( !cur_water && !prev_water && !bridge_tile ) {
        const double grade = om.cached_cardinal_edge_grade( prev_pos, cur_pos );
        if( enforce_grade && grade > max_grade && !existing_connection ) {
            grade_blocked = true;
            return -1;
        }
        step_cost += static_cast<int>( std::lround( std::min( 120000.0, grade * grade * 30000.0 ) ) );
    } else if( !bridge_tile && cur_water != prev_water && !existing_connection ) {
        const point_om_omt &dry_pos = cur_water ? prev_pos : cur_pos;
        const point_om_omt &water_pos = cur_water ? cur_pos : prev_pos;
        const double water_z = om.cached_surface_elevation_center( water_pos );
        const double bank_drop = std::abs( om.cached_surface_elevation_center( dry_pos ) - water_z );
        if( bank_drop > 2.5 ) {
            const double excess = bank_drop - 2.5;
            step_cost += static_cast<int>( std::lround( std::min( 4000.0,
                                           excess * excess * 120.0 ) ) );
        }
    }
    return step_cost;
}

pf::directed_path<point_om_omt> lay_out_connection_pass(
    const overmap &om, const overmap_connection &connection, const point_abs_omt &origin,
    const point_om_omt &source, const point_om_omt &dest, int z,
    bool must_be_unexplored, bool protect_highway, bool city_streets,
    bool is_road_connection, bool grade_roads, bool avoid_wet_shore,
    const point &chord, long long chord_len, double max_grade, bool enforce_grade,
    bool &grade_blocked, overmap_gen_scratch &scratch, std::uint32_t cell_stamp )
{
    const pf::two_node_scoring_fn<point_om_omt> estimate =
    [&]( pf::directed_node<point_om_omt> cur, std::optional<pf::directed_node<point_om_omt >> prev ) {
        oter_id id;
        const overmap_connection::subtype *subtype = nullptr;
        bool existing_connection = false;
        bool cur_water = false;
        bool cur_bridge = false;
        if( is_road_connection ) {
            const overmap_road_cell_scratch &cell = fetch_road_cell(
                    om, connection, origin, source, dest, cur.pos, z,
                    protect_highway, city_streets, avoid_wet_shore,
                    must_be_unexplored, scratch, cell_stamp );
            if( cell.state != 2 ) {
                return pf::node_score::rejected;
            }
            id = cell.id;
            subtype = cell.subtype;
            existing_connection = cell.existing_connection;
            cur_water = cell.is_water;
            cur_bridge = cell.is_bridge;
        } else {
            id = om.ter( tripoint_om_omt( cur.pos, z ) );
            if( protect_highway && !id->has_flag( oter_flags::bridge ) &&
                om.cached_controlled_highway( origin + cur.pos.raw(), city_streets ) ) {
                return pf::node_score::rejected;
            }
            subtype = connection.pick_subtype_for( id );
            if( !subtype ) {
                return pf::node_score::rejected;
            }
            existing_connection = connection.has( id );
            if( avoid_wet_shore && !existing_connection && cur.pos != source && cur.pos != dest &&
                !id->is_water() && !id->has_flag( oter_flags::bridge ) &&
                !north_america::dry_road_site( om.world(), origin + cur.pos.raw() ) ) {
                return pf::node_score::rejected;
            }
            if( must_be_unexplored && !existing_connection &&
                om.is_omt_generated( tripoint_om_omt( cur.pos, z ) ) ) {
                return pf::node_score::rejected;
            }
        }
        if( subtype->is_perpendicular_crossing() &&
            !ccb::internal::overmap_connections::allows_perpendicular_crossing(
                id, cur.dir, existing_connection ) ) {
            return pf::node_score::rejected;
        }
        if( existing_connection && id->is_rotatable() && cur.dir != om_direction::type::invalid &&
            !ccb::internal::overmap_connections::rotatable_connection_dir_matches(
                connection, id, cur.dir ) ) {
            return pf::node_score::rejected;
        }
        if( prev && prev->dir != om_direction::type::invalid && prev->dir != cur.dir ) {
            const overmap_connection::subtype *prev_subtype = is_road_connection ?
                    fetch_road_cell( om, connection, origin, source, dest, prev->pos, z,
                                     protect_highway, city_streets, avoid_wet_shore,
                                     must_be_unexplored, scratch, cell_stamp ).subtype :
                    connection.pick_subtype_for( om.ter( tripoint_om_omt( prev->pos, z ) ) );
            if( !prev_subtype || !prev_subtype->allows_turns() ) {
                return pf::node_score::rejected;
            }
        }
        if( is_road_connection ) {
            bool prev_water = false;
            bool prev_bridge = false;
            if( prev ) {
                const overmap_road_cell_scratch &pc = fetch_road_cell(
                        om, connection, origin, source, dest, prev->pos, z,
                        protect_highway, city_streets, avoid_wet_shore,
                        must_be_unexplored, scratch, cell_stamp );
                prev_water = pc.is_water;
                prev_bridge = pc.is_bridge;
            }
            const int step_cost = compute_atlas_road_step_cost(
                                      om, subtype, cur.pos, prev ? prev->pos : point_om_omt(),
                                      prev.has_value(), existing_connection, cur_water, cur_bridge,
                                      prev_water, prev_bridge, grade_roads, max_grade,
                                      enforce_grade, grade_blocked );
            if( step_cost < 0 ) {
                return pf::node_score::rejected;
            }
            const point offset = cur.pos.raw() - source.raw();
            const long long cross = static_cast<long long>( chord.x ) * offset.y -
                                    static_cast<long long>( chord.y ) * offset.x;
            const long long abs_cross = cross < 0 ? -cross : cross;
            const int chord_offset = static_cast<int>( ( abs_cross * 6 ) / chord_len );
            const int h = 34 * manhattan_dist( dest, cur.pos ) + chord_offset;
            return pf::node_score( step_cost, h );
        }
        const int dist = subtype->is_orthogonal() ?
                         manhattan_dist( dest, cur.pos ) : trig_dist( dest, cur.pos );
        const int existency_mult = existing_connection ? 1 : 5;
        return pf::node_score( subtype->basic_cost, existency_mult * dist );
    };
    return is_road_connection ?
           pf::astar_path( source, dest, point_om_omt( OMAPX, OMAPY ), estimate ) :
           pf::greedy_path( source, dest, point_om_omt( OMAPX, OMAPY ), estimate );
}

} // namespace

point_om_omt overmap::get_fallback_road_connection_point() const
{
    if( fallback_road_connection_point ) {
        return *fallback_road_connection_point;
    } else {
        return point_om_omt( ccb::sim::random::range( world(),  OMAPX / 4, ( 3 * OMAPX ) / 4 ),
                             ccb::sim::random::range( world(),  OMAPY / 4, ( 3 * OMAPY ) / 4 ) );
    }
}

void overmap::place_roads( const std::vector<const overmap *> &neighbor_overmaps,
                           const std::vector<north_america::road_cell> &atlas_streets )
{
    int op_city_size = settings->get_settings_city().city_size;
    if( op_city_size <= 0 ) {
        return;
    }
    const overmap_connection_id &overmap_connection_inter_city_road =
        settings->overmap_connection.inter_city_road_connection;
    std::vector<tripoint_om_omt> &roads_out = connections_out[overmap_connection_inter_city_road];

    if( north_america::active( world() ) ) {
        place_atlas_intercity_roads( atlas_streets );
        return;
    }

    // At least 3 exit points, to guarantee road continuity across overmaps
    if( !north_america::active( world() ) && roads_out.size() < 3 ) {
        for( const om_direction::type dir : om_direction::all ) {
            // only potentially add a new random connection toward ungenerated overmaps
            if( spec_ctx_ != nullptr ?
                ( ( spec_ctx_->neighbor_mask & ( 1U << static_cast<int>( dir ) ) ) != 0 ) :
                ( neighbor_overmaps[static_cast<int>( dir )] != nullptr ) ) {
                continue;
            }
            // all the points on an edge except the 10 on each corner
            std::vector<tripoint_om_omt> border = get_border( dir, 0, 10 );
            std::shuffle( border.begin(), border.end(), ccb::sim::random::engine( world() ) );
            for( const tripoint_om_omt &p : border ) {
                // Make sure these points don't conflict with rivers.
                const point_rel_omt right_off( four_adjacent_offsets[static_cast<int>( om_direction::turn_right(
                                                                     dir ) )] );
                const point_rel_omt left_off( four_adjacent_offsets[static_cast<int>( om_direction::turn_left(
                                                                    dir ) )] );
                if( !is_river( ter( p ) ) && !is_river( ter( p + right_off ) ) &&
                    !is_river( ter( p + left_off ) ) ) {
                    roads_out.push_back( p );
                    break;
                }
            }
            if( roads_out.size() == 3 ) {
                break;
            }
        }
    }

    std::vector<point_om_omt> road_points; // cities and roads_out together
    // Compile our master list of roads; it's less messy if roads_out is first
    road_points.reserve( roads_out.size() + std::max( 1, static_cast<int>( cities.size() ) ) );
    for( const auto &elem : roads_out ) {
        road_points.emplace_back( elem.xy() );
    }
    if( cities.empty() ) {
        // If there's no cities in the overmap chose a random central point that special's road connections should path to
        fallback_road_connection_point = point_om_omt( ccb::sim::random::range( world(),  OMAPX / 4,
                                         ( 3 * OMAPX ) / 4 ),
                                         ccb::sim::random::range( world(),  OMAPY / 4, ( 3 * OMAPY ) / 4 ) );
        road_points.emplace_back( *fallback_road_connection_point );
    } else {
        for( const city &elem : cities ) {
            road_points.emplace_back( elem.pos );
        }
    }

    // And finally connect them via roads.
    connect_closest_points( road_points, 0, *overmap_connection_inter_city_road );
}

void overmap::place_railroads( const std::vector<const overmap *> &neighbor_overmaps )
{
    // no railroads if there are no cities
    int op_city_size = settings->get_settings_city().city_size;
    if( op_city_size <= 0 ) {
        return;
    }
    const overmap_connection_id &overmap_connection_local_railroad =
        settings->overmap_connection.rail_connection;
    if( !overmap_connection_local_railroad.is_valid() ) {
        return;
    }
    std::vector<tripoint_om_omt> &railroads_out = connections_out[overmap_connection_local_railroad];

    // At least 3 exit points, to guarantee railroad continuity across overmaps
    if( railroads_out.size() < 3 ) {

        // x and y coordinates for a point on the edge in each direction
        // -1 represents a variable one dimensional coordinate along that edge
        // east == point( OMAPX - 1, n ); north == point( n, 0 );
        static constexpr std::array<int, 4> edge_coords_x = {OMAPX - 1, -1, 0, -1};
        static constexpr std::array<int, 4> edge_coords_y = {-1, OMAPY - 1, -1, 0};

        // all the points on an edge except the 10 on each end
        std::array < int, OMAPX - 20 > omap_num;
        for( int i = 0; i < OMAPX - 20; i++ ) {
            omap_num[i] = i + 10;
        }

        std::array < std::size_t, 4 > dirs = {0, 1, 2, 3};
        std::shuffle( dirs.begin(), dirs.end(), ccb::sim::random::engine( world() ) );

        for( std::size_t dir : dirs ) {
            // only potentially add a new random connection toward ungenerated overmaps
            if( spec_ctx_ != nullptr ?
                ( ( spec_ctx_->neighbor_mask & ( 1U << dir ) ) != 0 ) :
                ( neighbor_overmaps[dir] != nullptr ) ) {
                continue;
            }
            std::shuffle( omap_num.begin(), omap_num.end(), ccb::sim::random::engine( world() ) );
            for( const int &i : omap_num ) {
                const tripoint_om_omt tmp(
                    edge_coords_x[dir] >= 0 ? edge_coords_x[dir] : i,
                    edge_coords_y[dir] >= 0 ? edge_coords_y[dir] : i,
                    0 );
                // Make sure these points don't conflict with rivers.
                const point_rel_omt side1( four_adjacent_offsets[( dir + 1 ) % 4] );
                const point_rel_omt side3( four_adjacent_offsets[( dir + 3 ) % 4] );
                if( !is_river( ter( tmp ) ) && !is_river( ter( tmp + side1 ) ) &&
                    !is_river( ter( tmp + side3 ) ) ) {
                    railroads_out.push_back( tmp );
                    break;
                }
            }
            if( railroads_out.size() == 3 ) {
                break;
            }
        }
    }

    std::vector<point_om_omt> railroad_points; // cities and railroads_out together
    // Compile our master list of railroads; it's less messy if railroads_out is first
    railroad_points.reserve( railroads_out.size() + cities.size() );
    for( const auto &elem : railroads_out ) {
        railroad_points.emplace_back( elem.xy() );
    }
    for( const city &elem : cities ) {
        // place railroads in random point around the center of the city
        railroad_points.emplace_back(
            ccb::internal::overmap_connections::pick_city_railroad_point(
                world(), *this, elem, cities ) );
    }

    // City buildings are placed before the regional network.  Include one
    // point from each existing component so their rail entrances are not isolated.
    std::unordered_set<point_om_omt> visited;
    const auto is_railroad = [&]( const point_om_omt & p ) {
        return inbounds( p ) && overmap_connection_local_railroad->has( ter( tripoint_om_omt( p, 0 ) ) );
    };
    for( int x = 0; x < OMAPX; ++x ) {
        for( int y = 0; y < OMAPY; ++y ) {
            const point_om_omt p( x, y );
            if( visited.count( p ) || !is_railroad( p ) ) {
                continue;
            }
            const auto component = ff::point_flood_fill_4_connected<std::vector>( p, visited,
                                   is_railroad );
            if( !component.empty() ) {
                railroad_points.push_back( p );
            }
        }
    }

    // And finally connect them via railroads.
    connect_closest_points( railroad_points, 0, *overmap_connection_local_railroad );
}

pf::directed_path<point_om_omt> overmap::lay_out_connection(
    const overmap_connection &connection, const point_om_omt &source, const point_om_omt &dest,
    int z, const bool must_be_unexplored ) const
{
    const bool atlas_active = north_america::active( world() );
    const bool protect_highway = atlas_active && z == 0 &&
                                 connection.id == overmap_connection_local_road &&
                                 ( settings->place_roads || settings->overmap_highway.has_value() );
    const bool city_streets = settings->city_spec && settings->get_settings_city().city_size > 0;
    const point_abs_omt origin = project_to<coords::omt>( pos() );
    if( !inbounds( source ) || !inbounds( dest ) ) {
        return {};
    }
    const oter_id dest_id = ter( tripoint_om_omt( dest, z ) );
    if( ( protect_highway && !dest_id->has_flag( oter_flags::bridge ) &&
          cached_controlled_highway( origin + dest.raw(), city_streets ) ) ||
        !connection.pick_subtype_for( dest_id ) ||
        ( must_be_unexplored && !connection.has( dest_id ) &&
          is_omt_generated( tripoint_om_omt( dest, z ) ) ) ) {
        return {};
    }
    const bool is_road_connection = z == 0 && connection.id == overmap_connection_local_road;
    const bool grade_roads = is_road_connection && north_america::elevation_active( world() );
    const bool avoid_wet_shore = is_road_connection && atlas_active;
    const point chord = dest.raw() - source.raw();
    const long long chord_len = std::max<long long>( 1, static_cast<long long>( std::lround(
                                    std::hypot( static_cast<double>( chord.x ),
                                            static_cast<double>( chord.y ) ) ) ) );
    std::optional<overmap_gen_scratch> local_scratch;
    overmap_gen_scratch &scratch = gen_scratch() != nullptr ?
                                   *gen_scratch() : local_scratch.emplace();
    std::uint32_t cell_stamp = 0;
    if( is_road_connection ) {
        if( scratch.road_cell_stamps.empty() ) {
            scratch.road_cell_stamps.assign( OMAPX * OMAPY, 0 );
            scratch.road_cells.resize( OMAPX * OMAPY );
        }
        if( ++scratch.road_cell_stamp == 0 ) {
            std::fill( scratch.road_cell_stamps.begin(), scratch.road_cell_stamps.end(), 0 );
            scratch.road_cell_stamp = 1;
        }
        cell_stamp = scratch.road_cell_stamp;
    }
    if( grade_roads ) {
        bool grade_blocked = false;
        if( pf::directed_path<point_om_omt> gentle = lay_out_connection_pass(
                    *this, connection, origin, source, dest, z, must_be_unexplored,
                    protect_highway, city_streets, is_road_connection, grade_roads,
                    avoid_wet_shore, chord, chord_len, 0.12, true, grade_blocked,
                    scratch, cell_stamp ); !gentle.nodes.empty() ) {
            return gentle;
        }
        if( !grade_blocked ||
            !road_dest_reachable_bfs( *this, connection, origin, source, dest, z, protect_highway,
                                      city_streets, avoid_wet_shore, must_be_unexplored,
                                      scratch, cell_stamp ) ) {
            return {};
        }
        grade_blocked = false;
        if( pf::directed_path<point_om_omt> mountain = lay_out_connection_pass(
                    *this, connection, origin, source, dest, z, must_be_unexplored,
                    protect_highway, city_streets, is_road_connection, grade_roads,
                    avoid_wet_shore, chord, chord_len, 0.24, true, grade_blocked,
                    scratch, cell_stamp ); !mountain.nodes.empty() ) {
            return mountain;
        }
        if( !grade_blocked ) {
            return {};
        }
    }
    bool unused_blocked = false;
    return lay_out_connection_pass( *this, connection, origin, source, dest, z,
                                    must_be_unexplored, protect_highway, city_streets,
                                    is_road_connection, grade_roads, avoid_wet_shore,
                                    chord, chord_len, 10.0, false, unused_blocked, scratch, cell_stamp );
}

namespace
{
bool apply_linear_connection_tile( overmap &om, const overmap_connection &connection,
                                   const pf::directed_node<point_om_omt> &node,
                                   om_direction::type prev_dir, const point_om_omt &start_pos,
                                   const point_om_omt &end_pos, int z,
                                   const overmap_connection::subtype &subtype,
                                   std::vector<tripoint_om_omt> &outs )
{
    const tripoint_om_omt pos( node.pos, z );
    const oter_id &ter_id = om.ter( pos );
    const om_direction::type new_dir = node.dir;
    std::size_t new_line = connection.has( ter_id ) ? ter_id->get_line() : 0;

    if( new_dir != om_direction::type::invalid ) {
        new_line = om_lines::set_segment( new_line, new_dir );
    }
    if( prev_dir != om_direction::type::invalid ) {
        new_line = om_lines::set_segment( new_line, om_direction::opposite( prev_dir ) );
    }

    for( const om_direction::type dir : om_direction::all ) {
        const tripoint_om_omt np( pos + om_direction::displace( dir ) );
        if( !overmap::inbounds( np ) ) {
            if( ( pos.xy() == start_pos || pos.xy() == end_pos ) &&
                std::find( outs.begin(), outs.end(), pos ) == outs.end() ) {
                new_line = om_lines::set_segment( new_line, dir );
                outs.emplace_back( pos );
            } else if( pos.xy() == start_pos || pos.xy() == end_pos ) {
                new_line = om_lines::set_segment( new_line, dir );
            }
            continue;
        }
        const oter_id &near_id = om.ter( np );
        if( !connection.has( near_id ) ) {
            continue;
        }
        if( near_id->is_linear() ) {
            const bool is_endpoint = pos.xy() == start_pos || pos.xy() == end_pos;
            const bool along_path = dir == new_dir ||
                                    ( prev_dir != om_direction::type::invalid &&
                                      dir == om_direction::opposite( prev_dir ) );
            // Avoid stitching perpendicular ladder rungs into existing roads passed in parallel.
            if( is_endpoint || along_path ) {
                const std::size_t near_line = near_id->get_line();
                if( om_lines::is_straight( near_line ) || om_lines::has_segment( near_line, new_dir ) ) {
                    const std::size_t new_near_line = om_lines::set_segment( near_line, om_direction::opposite( dir ) );
                    om.ter_set( np, near_id->get_type_id()->get_linear( new_near_line ) );
                    new_line = om_lines::set_segment( new_line, dir );
                }
            }
        } else if( near_id->is_rotatable() &&
                   ccb::internal::overmap_connections::rotatable_connection_dir_matches(
                       connection, near_id, dir ) ) {
            new_line = om_lines::set_segment( new_line, dir );
        }
    }

    if( new_line == om_lines::invalid ) {
        debugmsg( "Invalid path for connection \"%s\".", connection.id.c_str() );
        return false;
    }

    om.ter_set( pos, subtype.terrain->get_linear( new_line ) );
    return true;
}
} // namespace

void overmap::build_connection(
    const overmap_connection &connection, const pf::directed_path<point_om_omt> &path, int z,
    const cube_direction initial_dir )
{
    if( path.nodes.empty() ) {
        return;
    }

    om_direction::type prev_dir =
        om_direction::from_cube( initial_dir, "Up and down connections not yet supported" );

    const pf::directed_node<point_om_omt> start = path.nodes.front();
    const pf::directed_node<point_om_omt> end = path.nodes.back();

    for( const auto &node : path.nodes ) {
        const tripoint_om_omt pos( node.pos, z );
        const oter_id &ter_id = ter( pos );
        const om_direction::type new_dir = node.dir;
        const overmap_connection::subtype *subtype = connection.pick_subtype_for( ter_id );

        if( !subtype ) {
            debugmsg( "No suitable subtype of connection \"%s\" found for \"%s\".", connection.id.c_str(),
                      ter_id.id().c_str() );
            return;
        }

        if( subtype->terrain->is_linear() ) {
            if( !apply_linear_connection_tile( *this, connection, node, prev_dir, start.pos,
                                               end.pos, z, *subtype,
                                               connections_out[connection.id] ) ) {
                return;
            }
        } else if( ccb::internal::overmap_connections::is_road_rail_crossing_subtype(
                       connection, *subtype ) ) {
            const om_direction::type cross_dir =
                new_dir != om_direction::type::invalid ? new_dir : prev_dir;
            if( !ter_id->type_is( subtype->terrain ) && cross_dir != om_direction::type::invalid ) {
                ter_set( pos, subtype->terrain->get_rotated( om_direction::turn_right( cross_dir ) ) );
            }
        } else if( new_dir != om_direction::type::invalid ) {
            ter_set( pos, subtype->terrain->get_rotated( new_dir ) );
        }

        prev_dir = new_dir;
    }
}

void overmap::build_connection(
    const point_om_omt &source, const point_om_omt &dest, int z,
    const overmap_connection &connection, const bool must_be_unexplored,
    const cube_direction initial_dir )
{
    build_connection(
        connection, lay_out_connection( connection, source, dest, z, must_be_unexplored ),
        z, initial_dir );
}

void overmap::build_special_connection( const point_om_omt &target,
                                        const tripoint_om_omt &entrance,
                                        const overmap_connection &connection,
                                        const bool must_be_unexplored,
                                        const cube_direction initial_dir )
{
    const bool protect_highway = north_america::active( world() ) && entrance.z() == 0 &&
                                 connection.id == overmap_connection_local_road &&
                                 ( settings->place_roads || settings->overmap_highway.has_value() );
    const bool city_streets = settings->city_spec && settings->get_settings_city().city_size > 0;
    const point_abs_omt origin = project_to<coords::omt>( pos() );
    const point_abs_omt absolute = origin + entrance.xy().raw();
    if( protect_highway &&
        ( north_america::highway_service_connection_at( world(), absolute, city_streets ) ||
          ( !ter( entrance )->has_flag( oter_flags::bridge ) &&
            cached_controlled_highway( absolute, city_streets ) ) ) ) {
        return;
    }
    if( build_atlas_rural_special_connection( entrance, connection, must_be_unexplored,
            initial_dir ) ) {
        return;
    }
    if( ccb::internal::overmap_connections::connect_atlas_urban_special(
            *this, entrance, connection, must_be_unexplored, initial_dir ) ) {
        return;
    }
    if( connection.id != settings->overmap_connection.rail_connection ) {
        build_connection( target, entrance.xy(), entrance.z(), connection, must_be_unexplored,
                          initial_dir );
        return;
    }

    if( !inbounds( entrance ) || ( must_be_unexplored &&
                                   !connection.has( ter( entrance ) ) && is_omt_generated( entrance ) ) ) {
        return;
    }

    // Only actual rails are targets, not any terrain on which rails could be built.
    std::vector<point_om_omt> candidates;
    for( int x = 0; x < OMAPX; ++x ) {
        for( int y = 0; y < OMAPY; ++y ) {
            const point_om_omt p( x, y );
            if( p != entrance.xy() && connection.has( ter( tripoint_om_omt( p, entrance.z() ) ) ) ) {
                candidates.push_back( p );
            }
        }
    }
    std::stable_sort( candidates.begin(), candidates.end(), [&]( const point_om_omt & a,
    const point_om_omt & b ) {
        return square_dist( entrance.xy(), a ) < square_dist( entrance.xy(), b );
    } );
    for( const point_om_omt &candidate : candidates ) {
        const auto path = lay_out_connection( connection, candidate, entrance.xy(), entrance.z(),
                                              must_be_unexplored );
        if( !path.nodes.empty() ) {
            build_connection( connection, path, entrance.z(), initial_dir );
            return;
        }
    }

    // No network yet (city generation), or no reachable track: retain the
    // entrance facing the station.  place_railroads includes it when building the network.
    const auto *subtype = connection.pick_subtype_for( ter( entrance ) );
    if( subtype && subtype->terrain->is_linear() && initial_dir != cube_direction::last ) {
        const om_direction::type direction = om_direction::from_cube( initial_dir,
                                             "Up and down connections not yet supported" );
        const std::size_t existing_line = connection.has( ter( entrance ) ) ? ter(
                                              entrance )->get_line() : 0;
        const std::size_t line = om_lines::set_segment( existing_line,
                                 om_direction::opposite( direction ) );
        ter_set( entrance, subtype->terrain->get_linear( line ) );
    }
}

// connect the points to each other using a minimum spanning tree
// plus rare extra connections to make loops
void overmap::connect_closest_points( const std::vector<point_om_omt> &points, int z,
                                      const overmap_connection &connection )
{
    // { weight, {i, j} }
    using edge = std::pair<float, std::pair<std::size_t, std::size_t>>;

    if( points.size() < 2 ) {
        return;
    }

    if( z == 0 && connection.id == overmap_connection_local_road &&
        north_america::active( world() ) ) {
        connect_atlas_closest_points( points, z, connection );
        return;
    }

    std::vector<edge> edges;

    // enumerate every possible connection between the points
    edges.reserve( points.size() * ( points.size() - 1 ) / 2 );
    for( std::size_t i = 0; i < points.size() - 1; ++i ) {
        for( std::size_t j = i + 1; j < points.size(); j++ ) {
            const float distance = trig_dist( points[i], points[j] );
            edges.push_back( {distance, {i, j}} );
        }
    }

    // sort from shortest to longest
    sort( edges.begin(), edges.end() );

    // track which subgraph each point belongs to
    std::vector<int> subgraphs( points.size(), -1 );

    for( const edge &candidate : edges ) {
        const std::size_t i = candidate.second.first;
        const std::size_t j = candidate.second.second;
        bool connect = false;
        if( subgraphs[i] < 0 && subgraphs[j] < 0 ) {
            // neither point of this connection has been connected yet
            // identify them each as the root of a new subgraph
            subgraphs[i] = i;
            subgraphs[j] = j;
            // and connect them
            connect = true;
        } else if( subgraphs[i] < 0 ) {
            // j is already connected to something
            // add i to j's subgraph
            subgraphs[i] = subgraphs[j];
            // and connect them
            connect = true;
        } else if( subgraphs[j] < 0 ) {
            // i is already connected to something
            // add j to i's subgraph
            subgraphs[j] = subgraphs[i];
            // and connect them
            connect = true;
        } else if( subgraphs[i] != subgraphs[j] ) {
            // i and j are both connected to different subgraphs
            // join the subgraphs
            int dead_subtree = subgraphs[j];
            for( std::size_t k = 0; k < points.size(); k++ ) {
                if( subgraphs[k] == dead_subtree ) {
                    subgraphs[k] = subgraphs[i];
                }
            }
            // and connect them
            connect = true;
        } else if( ccb::sim::random::chance( world(),  10 ) ) {
            // the remaining case is that i and j are already in the same subgraph
            // making this connection creates a loop
            connect = true;
        }

        if( connect ) {
            build_connection( points[i], points[j], z, connection, false );
        }
    }
}
