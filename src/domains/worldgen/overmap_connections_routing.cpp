#include "domains/worldgen/overmap_connections_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/coordinates.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_connection.h"

namespace ccb::internal::overmap_connections
{
namespace
{

constexpr int existing_road_step_cost = 6;
constexpr int parallel_road_adjacent_penalty = 400;

struct candidate_cell {
    oter_id id;
    const overmap_connection::subtype *subtype = nullptr;
    bool existing_connection = false;
    bool is_water = false;
    bool is_bridge = false;
};

const road_cell_info &fetch_road_cell(
    const connection_pass_params &params, const point_om_omt &pt,
    std::vector<road_cell_info> &road_cells )
{
    road_cell_info &cell = road_cells[pt.y() * OMAPX + pt.x()];
    if( cell.state != 0 ) {
        return cell;
    }
    const oter_id id = params.om.ter( tripoint_om_omt( pt, params.z ) );
    const bool is_bridge = id->has_flag( oter_flags::bridge );
    if( params.protect_highway && !is_bridge &&
        north_america::controlled_highway_at( params.om.world(), params.origin + pt.raw(),
                params.city_streets ) ) {
        cell.state = 1;
        return cell;
    }
    const overmap_connection::subtype *subtype = params.connection.pick_subtype_for( id );
    if( !subtype ) {
        cell.state = 1;
        return cell;
    }
    const bool existing_connection = params.connection.has( id );
    const bool is_water = id->is_river() || id->is_water();
    if( params.avoid_wet_shore && !existing_connection && pt != params.source && pt != params.dest &&
        !id->is_water() && !is_bridge &&
        !north_america::dry_road_site( params.om.world(), params.origin + pt.raw() ) ) {
        cell.state = 1;
        return cell;
    }
    if( params.must_be_unexplored && !existing_connection &&
        params.om.is_omt_generated( tripoint_om_omt( pt, params.z ) ) ) {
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

bool resolve_candidate_cell(
    const connection_pass_params &params, const point_om_omt &pt,
    std::vector<road_cell_info> &road_cells, candidate_cell &out )
{
    if( params.is_road_connection ) {
        const road_cell_info &cell = fetch_road_cell( params, pt, road_cells );
        if( cell.state != 2 ) {
            return false;
        }
        out = { cell.id, cell.subtype, cell.existing_connection, cell.is_water, cell.is_bridge };
        return true;
    }
    const oter_id id = params.om.ter( tripoint_om_omt( pt, params.z ) );
    if( params.protect_highway && !id->has_flag( oter_flags::bridge ) &&
        north_america::controlled_highway_at( params.om.world(), params.origin + pt.raw(),
                params.city_streets ) ) {
        return false;
    }
    const overmap_connection::subtype *subtype = params.connection.pick_subtype_for( id );
    if( !subtype ) {
        return false;
    }
    const bool existing_connection = params.connection.has( id );
    if( params.avoid_wet_shore && !existing_connection && pt != params.source && pt != params.dest &&
        !id->is_water() && !id->has_flag( oter_flags::bridge ) &&
        !north_america::dry_road_site( params.om.world(), params.origin + pt.raw() ) ) {
        return false;
    }
    if( params.must_be_unexplored && !existing_connection &&
        params.om.is_omt_generated( tripoint_om_omt( pt, params.z ) ) ) {
        return false;
    }
    out = { id, subtype, existing_connection, false, false };
    return true;
}

bool direction_allows_step(
    const connection_pass_params &params, const candidate_cell &cand,
    const pf::directed_node<point_om_omt> &cur,
    const std::optional<pf::directed_node<point_om_omt>> &prev,
    std::vector<road_cell_info> &road_cells )
{
    if( cand.subtype->is_perpendicular_crossing() && cand.id->is_rotatable() &&
        om_direction::are_parallel( cur.dir, cand.id->get_dir() ) ) {
        return false;
    }
    if( cand.existing_connection && cand.id->is_rotatable() &&
        cur.dir != om_direction::type::invalid &&
        !om_direction::are_parallel( cand.id->get_dir(), cur.dir ) ) {
        return false;
    }
    if( prev && prev->dir != om_direction::type::invalid && prev->dir != cur.dir ) {
        const overmap_connection::subtype *prev_subtype = params.is_road_connection ?
                fetch_road_cell( params, prev->pos, road_cells ).subtype :
                params.connection.pick_subtype_for( params.om.ter( tripoint_om_omt( prev->pos, params.z ) ) );
        if( !prev_subtype || !prev_subtype->allows_turns() ) {
            return false;
        }
    }
    return true;
}

bool has_parallel_adjacent_road(
    const overmap &om, const overmap_connection &connection,
    const point_om_omt &cur_pos, om_direction::type cur_dir, int z )
{
    if( cur_dir == om_direction::type::invalid ) {
        return false;
    }
    const om_direction::type opp_dir = om_direction::opposite( cur_dir );
    const std::array<om_direction::type, 2> sides{
        om_direction::turn_left( cur_dir ),
        om_direction::turn_right( cur_dir )
    };
    for( const om_direction::type side : sides ) {
        const point_om_omt nb = cur_pos + om_direction::displace( side ).raw();
        if( !overmap::inbounds( nb ) ) {
            continue;
        }
        const oter_id nid = om.ter( tripoint_om_omt( nb, z ) );
        if( !connection.has( nid ) || !nid->is_linear() || nid->has_flag( oter_flags::bridge ) ) {
            continue;
        }
        const std::size_t line = nid->get_line();
        if( om_lines::has_segment( line, cur_dir ) && om_lines::has_segment( line, opp_dir ) ) {
            return true;
        }
    }
    return false;
}

int compute_atlas_road_step_cost(
    const connection_pass_params &params, const candidate_cell &cand,
    const pf::directed_node<point_om_omt> &cur,
    const std::optional<pf::directed_node<point_om_omt>> &prev,
    std::vector<road_cell_info> &road_cells, bool &grade_blocked )
{
    int step_cost = cand.existing_connection ?
                    existing_road_step_cost : 18 + cand.subtype->basic_cost * 3;
    if( !prev ) {
        return step_cost;
    }
    // Strongly prefer snapping onto an existing parallel street over widening it into a double band.
    if( !cand.existing_connection && !cand.is_water && !cand.is_bridge &&
        cur.pos != params.source && cur.pos != params.dest &&
        has_parallel_adjacent_road( params.om, params.connection, cur.pos, cur.dir, params.z ) ) {
        step_cost += parallel_road_adjacent_penalty;
    }
    if( !params.grade_roads ) {
        return step_cost;
    }
    const road_cell_info &pc = fetch_road_cell( params, prev->pos, road_cells );
    const bool bridge_tile = cand.is_bridge || pc.is_bridge;
    if( !cand.is_water && !pc.is_water && !bridge_tile ) {
        const double grade = north_america::road_edge_grade(
                                 params.om.world(), params.origin + prev->pos.raw(),
                                 params.origin + cur.pos.raw() );
        if( params.enforce_grade && grade > params.max_grade && !cand.existing_connection ) {
            grade_blocked = true;
            return -1;
        }
        step_cost += static_cast<int>( std::lround( std::min( 120000.0, grade * grade * 30000.0 ) ) );
    } else if( !bridge_tile && cand.is_water != pc.is_water && !cand.existing_connection ) {
        const point_om_omt &dry_pos = cand.is_water ? prev->pos : cur.pos;
        const point_om_omt &water_pos = cand.is_water ? cur.pos : prev->pos;
        const point_abs_ms dry_ms = project_to<coords::ms>( params.origin + dry_pos.raw() ) +
                                    point( SEEX, SEEY );
        const point_abs_ms water_ms = project_to<coords::ms>( params.origin + water_pos.raw() ) +
                                      point( SEEX, SEEY );
        const double water_z = north_america::surface_elevation( params.om.world(), water_ms );
        const double bank_drop = std::abs( north_america::surface_elevation( params.om.world(), dry_ms ) -
                                           water_z );
        if( bank_drop > 2.5 ) {
            const double excess = bank_drop - 2.5;
            step_cost += static_cast<int>( std::lround( std::min( 4000.0,
                                           excess * excess * 120.0 ) ) );
        }
    }
    return step_cost;
}

} // namespace

bool road_dest_reachable_bfs(
    const connection_pass_params &params, std::vector<road_cell_info> &road_cells )
{
    if( fetch_road_cell( params, params.source, road_cells ).state != 2 ||
        fetch_road_cell( params, params.dest, road_cells ).state != 2 ) {
        return false;
    }
    std::vector<std::uint8_t> visited( OMAPX * OMAPY, 0 );
    std::vector<point_om_omt> queue;
    queue.push_back( params.source );
    visited[params.source.y() * OMAPX + params.source.x()] = 1;
    for( std::size_t head = 0; head < queue.size(); ++head ) {
        const point_om_omt cur = queue[head];
        if( cur == params.dest ) {
            return true;
        }
        for( const point &delta : four_adjacent_offsets ) {
            const point_om_omt nb = cur + delta;
            if( !overmap::inbounds( nb ) ) {
                continue;
            }
            const int idx = nb.y() * OMAPX + nb.x();
            if( visited[idx] ) {
                continue;
            }
            visited[idx] = 1;
            if( fetch_road_cell( params, nb, road_cells ).state == 2 ) {
                queue.push_back( nb );
            }
        }
    }
    return false;
}

pf::directed_path<point_om_omt> lay_out_connection_pass(
    const connection_pass_params &params, bool &grade_blocked,
    std::vector<road_cell_info> &road_cells )
{
    const pf::two_node_scoring_fn<point_om_omt> estimate =
    [&]( pf::directed_node<point_om_omt> cur, std::optional<pf::directed_node<point_om_omt>> prev ) {
        candidate_cell cand;
        if( !resolve_candidate_cell( params, cur.pos, road_cells, cand ) ||
            !direction_allows_step( params, cand, cur, prev, road_cells ) ) {
            return pf::node_score::rejected;
        }
        if( params.is_road_connection ) {
            const int step_cost = compute_atlas_road_step_cost(
                                      params, cand, cur, prev, road_cells, grade_blocked );
            if( step_cost < 0 ) {
                return pf::node_score::rejected;
            }
            // Admissible lower bound matching existing_road_step_cost so A* prefers snapping onto existing streets.
            const int h = existing_road_step_cost * manhattan_dist( params.dest, cur.pos );
            return pf::node_score( step_cost, h );
        }
        const int dist = cand.subtype->is_orthogonal() ?
                         manhattan_dist( params.dest, cur.pos ) : trig_dist( params.dest, cur.pos );
        const int existency_mult = cand.existing_connection ? 1 : 5;
        return pf::node_score( cand.subtype->basic_cost, existency_mult * dist );
    };
    return params.is_road_connection ?
           pf::astar_path( params.source, params.dest, point_om_omt( OMAPX, OMAPY ), estimate ) :
           pf::greedy_path( params.source, params.dest, point_om_omt( OMAPX, OMAPY ), estimate );
}

} // namespace ccb::internal::overmap_connections
