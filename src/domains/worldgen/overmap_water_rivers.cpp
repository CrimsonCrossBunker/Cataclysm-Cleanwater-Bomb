#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/messages.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"

static const oter_str_id oter_forest_water( "forest_water" );
static const oter_str_id oter_river_c_not_ne( "river_c_not_ne" );
static const oter_str_id oter_river_c_not_nw( "river_c_not_nw" );
static const oter_str_id oter_river_c_not_se( "river_c_not_se" );
static const oter_str_id oter_river_c_not_sw( "river_c_not_sw" );
static const oter_str_id oter_river_center( "river_center" );
static const oter_str_id oter_river_east( "river_east" );
static const oter_str_id oter_river_ne( "river_ne" );
static const oter_str_id oter_river_north( "river_north" );
static const oter_str_id oter_river_nw( "river_nw" );
static const oter_str_id oter_river_se( "river_se" );
static const oter_str_id oter_river_south( "river_south" );
static const oter_str_id oter_river_sw( "river_sw" );
static const oter_str_id oter_river_west( "river_west" );

namespace
{

bool build_river_bezier_curve( const overmap &om, const overmap_river_node &initial_points,
                               point_om_omt &control_p1, point_om_omt &control_p2,
                               point_om_omt &river_end, std::vector<point_om_omt> &segmented_curve,
                               int &curve_size )
{
    const int OMAPX_edge = OMAPX - 1;
    const int OMAPY_edge = OMAPY - 1;
    const point_om_omt &river_start = initial_points.river_start;
    river_end = initial_points.river_end;
    const int distance = rl_dist( river_start, river_end );
    const int amplitude = distance / 2;
    const point_rel_omt one_third(
        ( river_end.x() - river_start.x() ) * ( 1.0 / 3.0 ),
        ( river_end.y() - river_start.y() ) * ( 1.0 / 3.0 ) );
    const int river_z = 0;

    control_p1 = initial_points.control_p1;
    if( control_p1.is_invalid() ) {
        const point_om_omt one_third_point( river_start.x() + one_third.x(),
                                            river_start.y() + one_third.y() );
        control_p1 = point_om_omt( std::clamp( one_third_point.x() + ccb::sim::random::range( om.world(),
                                               amplitude, 0 ), 0, OMAPX_edge ),
                                   std::clamp( one_third_point.y() + ccb::sim::random::range( om.world(),  amplitude, 0 ), 0,
                                               OMAPY_edge ) );
    }
    control_p2 = initial_points.control_p2;
    if( control_p2.is_invalid() ) {
        const point_om_omt two_third_point( river_start.x() + one_third.x() * 2,
                                            river_start.y() + one_third.y() * 2 );
        control_p2 = point_om_omt(
                         std::clamp( two_third_point.x() + ccb::sim::random::range( om.world(),  0, -amplitude ), 0,
                                     OMAPX_edge ),
                         std::clamp( two_third_point.y() + ccb::sim::random::range( om.world(),  0, -amplitude ), 0,
                                     OMAPY_edge ) );
    }
    const int n_segs = distance / 2;
    if( n_segs < 4 ) {
        return false;
    }

    segmented_curve = cubic_bezier( river_start, control_p1, control_p2, river_end, n_segs );
    auto iter = std::unique( segmented_curve.begin(), segmented_curve.end() );
    segmented_curve.erase( iter, segmented_curve.end() );
    segmented_curve.emplace( segmented_curve.begin(), river_start );

    curve_size = segmented_curve.size() - 1;
    int river_check_index = 0;
    for( river_check_index = 0; river_check_index < curve_size / 3; river_check_index++ ) {
        const point_om_omt &segment_start = segmented_curve.at( river_check_index );
        if( !is_water_body_not_shore( om.ter( tripoint_om_omt( segment_start.x(), segment_start.y(),
                                              river_z ) ) ) ) {
            break;
        }
    }
    if( river_check_index == curve_size / 3 ) {
        return false;
    }

    for( int i = river_check_index; i < curve_size; i++ ) {
        const point_om_omt segment_start = segmented_curve.at( i );
        const tripoint_om_omt segment_start_tri( segment_start.x(), segment_start.y(), river_z );
        if( is_water_body_not_shore( om.ter( segment_start_tri ) ) ) {
            river_end = segment_start;
            curve_size = i;
            break;
        }
    }
    return true;
}

size_t draw_river_curve_tiles( overmap &om, const std::vector<point_om_omt> &segmented_curve,
                               const int curve_size, const point_om_omt &river_end,
                               const int river_scale,
                               const std::vector<std::vector<tripoint_om_omt>> &border_points_by_dir )
{
    size_t size = 0;
    std::vector<point_om_omt> bezier_segment;
    const auto draw_river = [&size, &om]( const tripoint_om_omt & pt ) {
        size++;
        om.ter_set( pt, oter_river_center );
    };

    const auto is_border_river = [&border_points_by_dir]( const tripoint_om_omt & pt ) {
        for( const std::vector<tripoint_om_omt> &dir_points : border_points_by_dir ) {
            if( !dir_points.empty() &&
                std::find( dir_points.begin(), dir_points.end(), pt ) != dir_points.end() ) {
                return true;
            }
        }
        return false;
    };

    for( int i = 0; i < curve_size; i++ ) {
        bezier_segment = line_to( segmented_curve.at( i ), segmented_curve.at( i + 1 ), 0 );
        for( const point_om_omt &bezier_point : bezier_segment ) {
            tripoint_om_omt meandered_point( bezier_point, RIVER_Z );
            if( !( i == 0 || i == curve_size - 1 ) ) {
                om.river_meander( river_end, meandered_point, river_scale );
            }
            for( const tripoint_om_omt &pt : points_in_radius_circ( meandered_point, river_scale ) ) {
                if( is_water_body_not_shore( om.ter( pt ) ) || !overmap::inbounds( pt ) ) {
                    continue;
                }
                if( overmap::inbounds( pt, 1 ) || is_border_river( pt ) ) {
                    draw_river( pt );
                }
            }
        }
    }
    return size;
}


point_om_omt bound_river_control_point( const point_om_omt &p, const point_rel_omt &init_diff )
{
    point_rel_omt diff = init_diff;
    point_om_omt continue_line = p + diff;
    while( !overmap::inbounds( continue_line ) ) {
        diff = point_rel_omt( diff.x() * 0.5, diff.y() * 0.5 );
        continue_line = p + diff;
    }
    return continue_line;
}

void collect_adjacent_river_endpoints(
    const std::array<overmap_river_border, 4> &river_borders,
    const int directions,
    std::array<point_om_omt, 2> &river_start,
    std::array<point_om_omt, 2> &river_end,
    std::array<point_om_omt, 2> &control_start,
    std::array<point_om_omt, 2> &control_end,
    std::array<bool, 4> &node_present,
    int &preset_start_nodes,
    int &preset_end_nodes )
{
    const std::array<bool, 4> is_start = { true, false, false, true };
    for( int i = 0; i < directions; i++ ) {
        const overmap_river_border &river_border = river_borders[i];
        if( river_border.border_river_nodes.empty() ) {
            continue;
        }
        //take the first node (major river) only
        point_om_omt p = river_border.border_river_nodes_omt.front();
        const overmap_river_node *river_node = river_border.border_river_nodes.front();
        if( is_start[i] ) {
            river_start[preset_start_nodes] = p;
            point_rel_omt diff = river_node->river_end - ( river_node->control_p2.is_invalid() ?
                                 river_node->river_end : river_node->control_p2 );
            control_start[preset_start_nodes] = bound_river_control_point( p, diff );
        } else {
            river_end[preset_end_nodes] = p;
            point_rel_omt diff = river_node->river_start - ( river_node->control_p1.is_invalid() ?
                                 river_node->river_start : river_node->control_p1 );
            control_end[preset_end_nodes] = bound_river_control_point( p, diff );
        }
        node_present[i] = true;
        is_start[i] ? preset_start_nodes++ : preset_end_nodes++;
    }
}

point_om_omt generate_river_node_point( ccb::sim::WorldRuntime *world, int dir, int river_border )
{
    const int OMAPX_edge = OMAPX - 1;
    const int OMAPY_edge = OMAPY - 1;
    switch( dir ) {
        case 0:
            return point_om_omt( ccb::sim::random::range( world, river_border, OMAPX_edge - river_border ),
                                 0 );
        case 1:
            return point_om_omt( OMAPX_edge, ccb::sim::random::range( world, river_border,
                                 OMAPY_edge - river_border ) );
        case 2:
            return point_om_omt( ccb::sim::random::range( world, river_border, OMAPX_edge - river_border ),
                                 OMAPY_edge );
        case 3:
            return point_om_omt( 0, ccb::sim::random::range( world, river_border,
                                 OMAPY_edge - river_border ) );
        default:
            return point_om_omt( ccb::sim::random::range( world, river_border, OMAPX_edge - river_border ),
                                 ccb::sim::random::range( world, river_border,
                                         OMAPY_edge - river_border ) );
    }
}

void populate_missing_river_endpoints(
    ccb::sim::WorldRuntime *world,
    const bool lock_rivers,
    const int river_border,
    const std::array<bool, 4> &node_present,
    std::array<point_om_omt, 2> &river_start,
    std::array<point_om_omt, 2> &river_end )
{
    // generate brand-new river nodes
    // generate two rivers if locking
    if( lock_rivers ) {
        if( river_start[0].is_invalid() ) {
            river_start[0] = generate_river_node_point( world, 0, river_border );
        }
        if( river_start[1].is_invalid() ) {
            river_start[1] = generate_river_node_point( world, 3, river_border );
        }
        if( river_end[0].is_invalid() ) {
            river_end[0] = generate_river_node_point( world, 1, river_border );
        }
        if( river_end[1].is_invalid() ) {
            river_end[1] = generate_river_node_point( world, 2, river_border );
        }
        return;
    }
    // if no river nodes were present, generate one river based on existing adjacent overmaps
    if( river_start[0].is_invalid() ) {
        if( node_present[0] && ( !node_present[3] || ccb::sim::random::chance( world, 2 ) ) ) {
            river_start[0] = generate_river_node_point( world, 0, river_border );
        } else if( node_present[3] ) {
            river_start[0] = generate_river_node_point( world, 3, river_border );
        } else {
            river_start[0] = generate_river_node_point( world, -1, river_border );
        }
    }
    if( river_end[0].is_invalid() ) {
        if( node_present[2] && ( !node_present[1] || ccb::sim::random::chance( world, 2 ) ) ) {
            river_end[0] = generate_river_node_point( world, 2, river_border );
        } else if( node_present[1] ) {
            river_end[0] = generate_river_node_point( world, 1, river_border );
        } else {
            river_end[0] = generate_river_node_point( world, -1, river_border );
        }
    }
}

} // namespace

void overmap::place_river( const std::vector<const overmap *> &neighbor_overmaps,
                           const overmap_river_node &initial_points, int river_scale, bool major_river )
{
    const region_settings_river &settings_river = settings->get_settings_river();
    const int directions = 4;
    if( river_scale <= 0 ) {
        return;
    }

    std::vector<std::vector<tripoint_om_omt>> border_points_by_dir;
    for( int i = 0; i < directions; i++ ) {
        const point_rel_om &p = point_rel_om( four_adjacent_offsets[i] );
        std::vector<tripoint_om_omt> border_points;
        if( neighbor_overmaps[i] == nullptr ) {
            border_points = get_border( p, RIVER_Z, RIVER_BORDER );
        }
        border_points_by_dir.emplace_back( border_points );
    }

    point_om_omt control_p1;
    point_om_omt control_p2;
    point_om_omt river_end;
    std::vector<point_om_omt> segmented_curve;
    int curve_size = 0;
    if( !build_river_bezier_curve( *this, initial_points, control_p1, control_p2, river_end,
                                   segmented_curve, curve_size ) ) {
        return;
    }

    const size_t size = draw_river_curve_tiles( *this, segmented_curve, curve_size, river_end,
                        river_scale, border_points_by_dir );

    // create river branches
    const int branch_ahead_points = std::max( 2, curve_size / 5 );
    int branch_last_end = 0;
    for( int i = 0; i < curve_size; i++ ) {
        const point_om_omt &bezier_point = segmented_curve.at( i );
        if( inbounds( bezier_point, river_scale + 1 ) &&
            ccb::sim::random::chance( world(),  settings_river.river_branch_chance ) ) {
            point_om_omt branch_end_point = point_om_omt::invalid;
            if( i > branch_last_end ) {
                if( ccb::sim::random::chance( world(),  settings_river.river_branch_remerge_chance ) ) {
                    const int end_branch_node = ccb::sim::random::range( world(),  i + branch_ahead_points,
                                                i + branch_ahead_points * 2 );
                    if( end_branch_node < curve_size ) {
                        branch_end_point = segmented_curve.at( end_branch_node );
                        branch_last_end = end_branch_node;
                    }
                } else {
                    const int rad = 64;
                    branch_end_point = point_om_omt(
                                           ccb::sim::random::range( world(),  bezier_point.x() + rad / 2, bezier_point.x() + rad ),
                                           ccb::sim::random::range( world(),  bezier_point.y() + rad / 2, bezier_point.y() + rad ) );
                }
            }
            if( !branch_end_point.is_invalid() && inbounds( branch_end_point ) ) {
                place_river( neighbor_overmaps, overmap_river_node{ bezier_point, branch_end_point },
                             river_scale - settings_river.river_branch_scale_decrease );
            }
        }
    }

    add_msg_debug( debugmode::DF_OVERMAP,
                   "for overmap %s, drew river at: start = %s, control points: %s, %s, end = %s",
                   loc.to_string_writable(), initial_points.river_start.to_string_writable(),
                   control_p1.to_string_writable(), control_p2.to_string_writable(),
                   river_end.to_string_writable() );

    const overmap_river_node new_node = {
        initial_points.river_start, river_end, control_p1, control_p2, size, major_river
    };
    rivers.push_back( new_node );
}

void overmap::river_meander( const point_om_omt &river_end, tripoint_om_omt &current_point,
                             int river_scale )
{
    const auto random_uniform = [this]( int i ) -> bool {
        return ccb::sim::random::range( world(),  0, static_cast<int>( OMAPX * 1.2 ) - 1 ) < i;
    };
    const auto random_close = [this]( int i ) -> bool {
        return ccb::sim::random::range( world(),  0, static_cast<int>( OMAPX * 0.2 ) - 1 ) > i;
    };

    point_rel_omt abs_distances( abs( river_end.x() - current_point.x() ),
                                 abs( river_end.y() - current_point.y() ) );

    //as distance to river end decreases, meander closer to the river end
    if( current_point.x() != river_end.x() && ( random_uniform( abs_distances.x() ) ||
            ( random_close( abs_distances.x() ) &&
              random_close( abs_distances.y() ) ) ) ) {
        current_point += river_end.x() > current_point.x() ? tripoint::east : tripoint::west;
    }
    if( current_point.y() != river_end.y() && ( random_uniform( abs_distances.y() ) ||
            ( random_close( abs_distances.y() ) &&
              random_close( abs_distances.x() ) ) ) ) {
        current_point += river_end.y() > current_point.y() ? tripoint::south : tripoint::north;
    }
    //meander randomly, but not for rivers of size 1 (would exceed above meander)
    if( river_scale > 1 ) {
        current_point += tripoint_rel_omt( ccb::sim::random::range( world(),  -1, 1 ),
                                           ccb::sim::random::range( world(),  -1, 1 ), 0 );
    }
}


void overmap::place_rivers( const std::vector<const overmap *> &neighbor_overmaps )
{
    const int directions = neighbor_overmaps.size();
    const int max_rivers = 2;
    const region_settings_river &settings_river = settings->get_settings_river();
    int river_scale = settings_river.river_scale;
    if( river_scale == 0 ) {
        return;
    }
    river_scale = 1 + std::max( 1, river_scale );
    // North/West endpoints of rivers (2 major rivers max per overmap)
    std::array<point_om_omt, max_rivers> river_start = { point_om_omt::invalid, point_om_omt::invalid };
    // East/South endpoints of rivers
    std::array<point_om_omt, max_rivers> river_end = { point_om_omt::invalid, point_om_omt::invalid };
    // forced river bezier curve control points (closer to start point)
    std::array<point_om_omt, max_rivers> control_start = { point_om_omt::invalid, point_om_omt::invalid };
    // ..closer to end point
    std::array<point_om_omt, max_rivers> control_end = { point_om_omt::invalid, point_om_omt::invalid };

    std::array<bool, 4> node_present;
    std::array<overmap_river_border, 4> river_borders;
    for( int i = 0; i < directions; i++ ) {
        node_present[i] = neighbor_overmaps[i] == nullptr;
        river_borders[i] = setup_adjacent_river( point_rel_om( four_adjacent_offsets[i] ), RIVER_BORDER );
    }

    int preset_start_nodes = 0;
    int preset_end_nodes = 0;
    collect_adjacent_river_endpoints( river_borders, directions, river_start, river_end,
                                      control_start, control_end, node_present,
                                      preset_start_nodes, preset_end_nodes );

    //if there wasn't an neighboring river, 1 / (river frequency ^ rivers generated) chance to continue
    const bool no_neighboring_rivers = preset_start_nodes == 0 && preset_end_nodes == 0;
    if( no_neighboring_rivers && world() != nullptr && world()->overmaps() != nullptr ) {
        overmapbuffer &omb = *world()->overmaps();
        if( !ccb::sim::random::ratio( omb.world(), 1.0, std::pow( settings_river.river_frequency,
                                      omb.get_major_river_count() ) ) ) {
            return;
        }
    }

    // if there are two river start/ends from neighbor overmaps,
    // they must flow N->E, W->S to avoid intersecting
    const bool lock_rivers = preset_start_nodes == max_rivers || preset_end_nodes == max_rivers;
    populate_missing_river_endpoints( world(), lock_rivers, RIVER_BORDER, node_present, river_start,
                                      river_end );

    //Finally, place rivers from start point to end point
    for( size_t i = 0; i < max_rivers; i++ ) {
        point_om_omt pa = river_start.at( i );
        point_om_omt pb = river_end.at( i );
        if( !pa.is_invalid() && !pb.is_invalid() ) {
            overmap_river_node temp_node{ pa, pb, control_start.at( i ), control_end.at( i ) };
            place_river( neighbor_overmaps, temp_node, river_scale, true );
            if( no_neighboring_rivers && world() != nullptr && world()->overmaps() != nullptr ) {
                world()->overmaps()->inc_major_river_count();
            }
        }
    }
}


overmap_river_border overmap::setup_adjacent_river( const point_rel_om &adjacent_om, int border )
{
    overmap_river_border adjacent_border;
    std::vector<point_om_omt> &border_river_omt = adjacent_border.border_river_omt;
    std::vector<point_om_omt> &border_river_nodes_omt = adjacent_border.border_river_nodes_omt;
    std::vector<const overmap_river_node *> &border_river_nodes = adjacent_border.border_river_nodes;
    if( world() == nullptr || world()->overmaps() == nullptr ) {
        return adjacent_border;
    }
    const overmap *adjacent_overmap = world()->overmaps()->get_existing( pos() + adjacent_om );

    //if overmap doesn't exist yet, no need to check it
    if( adjacent_overmap == nullptr ) {
        return adjacent_border;
    }

    const int river_z = 0;
    std::vector<tripoint_om_omt> neighbor_border = get_neighbor_border( adjacent_om, river_z, border );
    std::vector<tripoint_om_omt> overmap_border = get_border( adjacent_om, river_z, border );
    const int neighbor_border_size = neighbor_border.size();

    for( int i = 0; i < neighbor_border_size; i++ ) {
        const tripoint_om_omt &neighbor_pt = neighbor_border[i];
        const tripoint_om_omt &current_pt = overmap_border[i];
        const point_om_omt p_neighbor_point = neighbor_pt.xy();
        const point_om_omt p_current_point = current_pt.xy();

        if( is_river( adjacent_overmap->ter( neighbor_pt ) ) ) {
            //if the neighbor overmap has an adjacent river tile, set to river
            //this guarantees that an out-of-bounds point adjacent to a river is always a river
            ter_set( current_pt, oter_river_center );
            border_river_omt.emplace_back( p_current_point );
            if( adjacent_overmap->is_river_node( p_neighbor_point ) ) {
                border_river_nodes_omt.emplace_back( p_current_point );
                border_river_nodes.emplace_back( adjacent_overmap->get_river_node_at( p_neighbor_point ) );
            }
        }
    }
    return adjacent_border;
}


void overmap::build_river_shores( const std::vector<const overmap *> &neighbor_overmaps,
                                  const tripoint_om_omt &p )
{
    const int neighbor_overmap_size = neighbor_overmaps.size();
    // TODO: Change this to the flag (or an else that sets a different bool?) and add handling for bridge maps to get overwritten by the correct tile then replaced
    if( !is_ot_match( "river", ter( p ), ot_match_type::prefix ) ) {
        return;
    }
    // Find and assign shores where they need to be.
    int mask = 0;
    int multiplier = 1;
    auto mask_add = [&multiplier, &mask]() {
        mask += ( 1 * multiplier );
    };
    const point_om_omt as_point( p.x(), p.y() );
    // TODO: Expand to eight_horizontal_neighbors dealing with corners here instead of afterwards?
    for( int i = 0; i < neighbor_overmap_size; i++ ) {
        const tripoint_om_omt p_offset = p + point_rel_omt( four_adjacent_offsets[i] );

        if( !inbounds( p_offset ) ) {
            const overmapbuffer *omb = world() != nullptr ? world()->overmaps() : nullptr;
            const overmap_with_local_coords nbr = omb != nullptr
                                                  ? const_cast<overmapbuffer *>( omb )->get_existing_om_global(
                                                          tripoint_abs_omt( global_base_point() + p_offset.xy().raw(), p_offset.z() ) )
                                                  : overmap_with_local_coords{};
            if( !nbr || is_water_body( nbr.om->ter( nbr.local ) ) ) {
                mask_add();
            }
        } else if( is_water_body( ter( p_offset ) ) ) {
            mask_add();
        }
        multiplier *= 2;
    }

    auto river_ter = [&]() {
        const std::array<oter_str_id, 16> river_ters = {
            oter_forest_water, // 0 = no adjacent rivers.
            oter_river_south, // 1 = N adjacent river
            oter_river_west, // 2 = E adjacent river
            oter_river_sw, // 3 = 1+2 = N+E adjacent rivers
            oter_river_north, // 4 = S adjacent river
            oter_forest_water, // 5 = 1+4 = N+S adjacent rivers, no map though
            oter_river_nw, // 6 = 2+4 = E+S adjacent rivers
            oter_river_west, // 7 = 1+2+4 = N+E+S adjacent rivers
            oter_river_east, // 8 = W adjacent river
            oter_river_se, // 9 = 1+8 = N+W adjacent rivers
            oter_forest_water, // 10 = 2+8 = E+W adjacent rivers, no map though
            oter_river_south, // 11 = 1+2+8 = N+E+W adjacent rivers
            oter_river_ne, // 12 = 4+8 = S+W adjacent rivers
            oter_river_east, // 13 = 1+4+8 = N+S+W adjacent rivers
            oter_river_north, // 14 = 2+4+8 = E+S+W adjacent rivers
            oter_river_center // 15 = 1+2+4+8 = N+E+S+W adjacent rivers.
        };

        if( mask == 15 ) {
            // Trim corners if necessary
            // We assume if corner are not inbounds then we are placed because of neighbouring overmap river
            const std::array<oter_str_id, 4> trimmed_corner_ters = { oter_river_c_not_ne, oter_river_c_not_se, oter_river_c_not_sw, oter_river_c_not_nw };
            for( int i = 0; i < 4; i++ ) {
                const tripoint_om_omt &corner = p + point_rel_omt( four_ordinal_directions[i] );
                if( inbounds( corner ) && !is_water_body( ter( corner ) ) ) {
                    return trimmed_corner_ters[i];
                }
            }
        }
        return river_ters[mask];
    };
    ter_set( p, river_ter() );
}
