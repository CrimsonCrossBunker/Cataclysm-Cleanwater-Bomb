#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_subtile_ray_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"

namespace
{

const fault_id fault_broken_window( "fault_broken_window" );

struct open_door_box {
    double ox = 0.0;
    double oy = 0.0;
    double hx = 0.0;
    double hy = 0.0;
};

struct segment_endpoints {
    double fx = 0.0;
    double fy = 0.0;
    double tx = 0.0;
    double ty = 0.0;
};

std::vector<open_door_box> collect_crossed_open_doors( const vehicle &veh, const int level,
        const segment_endpoints &seg )
{
    using ccb::internal::vehicle_subtile::segment_hits_subtile_box;
    std::vector<open_door_box> doors;
    const double scale = static_cast<double>( std::max( 1, veh.grid_scale ) );
    for( const vehicle_part &vp : veh.parts ) {
        if( vp.removed || vp.is_fake || vp.is_broken() ||
            vp.mount_level != level || vp.open == 0 ) {
            continue;
        }
        if( !ccb::domains::vehicles::subtile::is_openable_door_part( vp.info() ) ) {
            continue;
        }
        const double ox = static_cast<double>( vp.mount.x() ) / scale;
        const double oy = static_cast<double>( vp.mount.y() ) / scale;
        const point esz = veh.effective_sub_size( vp );
        const double hx = std::max( 0.0625, static_cast<double>( esz.x ) / ( 2.0 * scale ) );
        const double hy = std::max( 0.0625, static_cast<double>( esz.y ) / ( 2.0 * scale ) );
        double t_hit = 0.0;
        if( segment_hits_subtile_box( seg.fx, seg.fy, seg.tx, seg.ty, ox, oy,
                                      hx + 0.125, hy + 0.125, t_hit, 0.0, 1.0 ) ) {
            doors.push_back( open_door_box{ ox, oy, hx, hy } );
        }
    }
    return doors;
}

bool point_inside_open_door_channel( const std::vector<open_door_box> &doors,
                                     const double px, const double py )
{
    for( const open_door_box &d : doors ) {
        if( std::abs( px - d.ox ) <= d.hx + 0.125 &&
            std::abs( py - d.oy ) <= d.hy + 0.125 ) {
            return true;
        }
    }
    return false;
}

bool is_open_door_or_window_obstacle( const vehicle_part &vp )
{
    const vpart_info &vpi = vp.info();
    return vpi.has_flag( VPFLAG_OPENABLE ) && !vpi.has_flag( "ENGINE_HOOD" ) &&
           ( vpi.has_flag( "DOOR" ) || vpi.has_flag( VPFLAG_BOARDABLE ) ||
             vpi.has_flag( "CABIN_WINDOW" ) ) &&
           vp.open != 0;
}

bool is_unbroken_window_guard_part( const vehicle_part &vp )
{
    const vpart_info &vpi = vp.info();
    return !vp.removed && !vp.is_fake && !vp.is_broken() &&
           vpi.has_flag( "NEEDS_WINDOW" ) && vpi.has_flag( VPFLAG_ARMOR );
}

ccb::domains::vehicles::subtile::step_verdict classify_movement_verdict(
    const vehicle &veh, const vehicle_part &vp, const int idx,
    const int skip_from, const int skip_to )
{
    using ccb::domains::vehicles::subtile::has_unbroken_window_guard_for_part;
    using ccb::domains::vehicles::subtile::step_verdict;
    using ccb::internal::vehicle_subtile::is_intact_closed_window;
    using ccb::internal::vehicle_subtile::mount_has_open_door_local;

    const vpart_info &vpi = vp.info();
    if( ccb::domains::vehicles::subtile::is_openable_door_part( vpi ) ) {
        return vp.open != 0 ? step_verdict::clear : step_verdict::blocked_door;
    }
    const bool open_door_here = mount_has_open_door_local( veh, vp.mount, vp.mount_level );
    if( is_unbroken_window_guard_part( vp ) ) {
        return open_door_here ? step_verdict::clear : step_verdict::blocked_solid;
    }
    if( vpi.has_flag( VPFLAG_WINDOW ) && !open_door_here &&
        has_unbroken_window_guard_for_part( veh, idx ) ) {
        return step_verdict::blocked_solid;
    }
    if( is_intact_closed_window( veh, vp ) ) {
        return step_verdict::blocked_window;
    }
    if( !vpi.has_flag( VPFLAG_OBSTACLE ) || is_open_door_or_window_obstacle( vp ) ) {
        return step_verdict::clear;
    }
    if( vpi.has_flag( VPFLAG_WINDOW ) && open_door_here ) {
        return step_verdict::clear;
    }
    if( vpi.has_flag( VPFLAG_BOARDABLE ) ) {
        if( !veh.is_subtile() ) {
            return step_verdict::clear;
        }
        if( ( skip_from >= 0 && vp.mount == veh.parts[skip_from].mount ) ||
            ( skip_to >= 0 && vp.mount == veh.parts[skip_to].mount ) ) {
            return step_verdict::clear;
        }
    }
    return step_verdict::blocked_solid;
}

ccb::domains::vehicles::subtile::step_verdict classify_melee_verdict(
    const vehicle &veh, const vehicle_part &vp, const int idx )
{
    using ccb::domains::vehicles::subtile::door_allows_melee_reach_through;
    using ccb::domains::vehicles::subtile::has_unbroken_window_guard_for_part;
    using ccb::domains::vehicles::subtile::step_verdict;
    using ccb::internal::vehicle_subtile::is_intact_closed_window;
    using ccb::internal::vehicle_subtile::mount_has_open_door_local;

    const vpart_info &vpi = vp.info();
    if( ccb::domains::vehicles::subtile::is_openable_door_part( vpi ) ) {
        if( vp.open != 0 || door_allows_melee_reach_through( veh, idx ) ) {
            return step_verdict::clear;
        }
        return step_verdict::blocked_door;
    }
    const bool open_door_here = mount_has_open_door_local( veh, vp.mount, vp.mount_level );
    if( is_unbroken_window_guard_part( vp ) ) {
        return open_door_here ? step_verdict::clear : step_verdict::blocked_solid;
    }
    if( vpi.has_flag( VPFLAG_WINDOW ) && !open_door_here &&
        has_unbroken_window_guard_for_part( veh, idx ) ) {
        return step_verdict::blocked_solid;
    }
    if( is_intact_closed_window( veh, vp ) ) {
        return step_verdict::blocked_window;
    }
    if( !vpi.has_flag( VPFLAG_OBSTACLE ) || is_open_door_or_window_obstacle( vp ) ) {
        return step_verdict::clear;
    }
    if( vpi.has_flag( VPFLAG_WINDOW ) ) {
        return step_verdict::clear;
    }
    if( vpi.has_flag( "HALF_BOARD" ) || vpi.has_flag( VPFLAG_CURTAIN ) ||
        vpi.has_flag( VPFLAG_BOARDABLE ) ) {
        return step_verdict::clear;
    }
    return step_verdict::blocked_solid;
}

ccb::domains::vehicles::subtile::step_verdict classify_opaque_verdict(
    const vehicle &veh, const vehicle_part &vp )
{
    using ccb::domains::vehicles::subtile::step_verdict;
    using ccb::internal::vehicle_subtile::mount_has_open_door_local;

    const vpart_info &vpi = vp.info();
    if( !vpi.has_flag( VPFLAG_OPAQUE ) ) {
        return step_verdict::clear;
    }
    if( ( vpi.has_flag( VPFLAG_OPENABLE ) && vp.open != 0 ) ||
        mount_has_open_door_local( veh, vp.mount, vp.mount_level ) ) {
        return step_verdict::clear;
    }
    return step_verdict::blocked_solid;
}

bool should_relax_open_door_bevel( const segment_endpoints &seg, const double ox, const double oy,
                                   const double box_hx, const double box_hy, const double out_t,
                                   const std::vector<open_door_box> &open_doors )
{
    using ccb::internal::vehicle_subtile::segment_hits_subtile_box;
    const double hit_x = seg.fx + ( seg.tx - seg.fx ) * out_t;
    const double hit_y = seg.fy + ( seg.ty - seg.fy ) * out_t;
    if( !point_inside_open_door_channel( open_doors, hit_x, hit_y ) ) {
        return false;
    }
    double core_t = 0.0;
    if( !segment_hits_subtile_box( seg.fx, seg.fy, seg.tx, seg.ty, ox, oy,
                                   box_hx, box_hy, core_t, 0.0, 1.0 ) ) {
        return true;
    }
    const double shrunk_hx = box_hx > 0.125 ? ( box_hx - 0.09375 ) : box_hx;
    const double shrunk_hy = box_hy > 0.125 ? ( box_hy - 0.09375 ) : box_hy;
    double shrunk_t = 0.0;
    if( ( shrunk_hx < box_hx - 1e-6 || shrunk_hy < box_hy - 1e-6 ) &&
        !segment_hits_subtile_box( seg.fx, seg.fy, seg.tx, seg.ty, ox, oy,
                                   shrunk_hx, shrunk_hy, shrunk_t, 0.0, 1.0 ) ) {
        const double core_x = seg.fx + ( seg.tx - seg.fx ) * core_t;
        const double core_y = seg.fy + ( seg.ty - seg.fy ) * core_t;
        return point_inside_open_door_channel( open_doors, core_x, core_y );
    }
    return false;
}

bool test_subtile_segment_box_hit(
    const vehicle &veh, const segment_endpoints &seg, const double ox, const double oy,
    const double box_hx, const double box_hy, const int raw_x, const int raw_y,
    const double tangent_pad, const ccb::internal::vehicle_subtile::segment_query_mode mode,
    const ccb::domains::vehicles::subtile::step_verdict part_verdict,
    const std::vector<open_door_box> &open_doors, double &out_t )
{
    using ccb::domains::vehicles::subtile::step_verdict;
    using namespace ccb::internal::vehicle_subtile;

    double pad_x = 0.0;
    double pad_y = 0.0;
    if( veh.is_subtile() ) {
        const double clear_cap = ( std::min( raw_x, raw_y ) <= 2 )
                                 ? subtile_walk_clearance
                                 : subtile_furniture_clearance;
        const double norm_clear = ( mode == segment_query_mode::movement )
                                  ? interior_walk_clearance( seg.fx, seg.fy, seg.tx, seg.ty,
                                          ox, oy, box_hx, box_hy, clear_cap )
                                  : 0.0;
        const auto axis_gap = [&]( const double p_a, const double p_b,
                                   const double center, const double half ) {
            const double g_a = std::max( 0.0, std::abs( p_a - center ) - half );
            const double g_b = std::max( 0.0, std::abs( p_b - center ) - half );
            return std::max( 0.0, std::min( g_a, g_b ) - 1e-6 );
        };
        const double safe_tx = std::min( tangent_pad, axis_gap( seg.fx, seg.tx, ox, box_hx ) );
        const double safe_ty = std::min( tangent_pad, axis_gap( seg.fy, seg.ty, oy, box_hy ) );
        if( raw_x > raw_y && raw_y <= 2 ) {
            pad_x = std::max( norm_clear, safe_tx );
            pad_y = norm_clear;
        } else if( raw_y > raw_x && raw_x <= 2 ) {
            pad_x = norm_clear;
            pad_y = std::max( norm_clear, safe_ty );
        } else {
            pad_x = norm_clear;
            pad_y = norm_clear;
        }
    }

    if( !segment_hits_subtile_box( seg.fx, seg.fy, seg.tx, seg.ty, ox, oy,
                                   box_hx + pad_x, box_hy + pad_y, out_t, 0.0, 1.0 ) ) {
        return false;
    }
    if( !open_doors.empty() && part_verdict != step_verdict::blocked_door &&
        should_relax_open_door_bevel( seg, ox, oy, box_hx, box_hy, out_t, open_doors ) ) {
        return false;
    }
    return true;
}

bool is_corner_arm_variant( const std::string &variant )
{
    std::string_view vbase = variant;
    if( vbase.size() > 5 && vbase.substr( 0, 5 ) == "full_" ) {
        vbase.remove_prefix( 5 );
    }
    return vbase == "nw" || vbase == "ne" || vbase == "sw" || vbase == "se";
}

bool part_blocks_exterior_door_surface( const vehicle &veh, const vehicle_part &vp )
{
    const vpart_info &vpi = vp.info();
    const bool is_door = ccb::domains::vehicles::subtile::is_openable_door_part( vpi );
    if( is_door ) {
        return vp.open == 0;
    }
    if( ccb::internal::vehicle_subtile::is_intact_closed_window( veh, vp ) ) {
        return true;
    }
    return vpi.has_flag( VPFLAG_OBSTACLE ) && !is_open_door_or_window_obstacle( vp );
}

std::pair<double, double> resolve_barrier_endpoint( const map &here, const vehicle &v,
        const tripoint_bub_ms &pos, const Character *ch, int &part_out )
{
    using namespace ccb::internal::vehicle_subtile;
    part_out = -1;
    if( ch != nullptr ) {
        part_out = v.find_passenger_part( *ch );
        if( part_out >= 0 ) {
            return part_local_m( v, part_out );
        }
    } else if( const optional_vpart_position vp = here.veh_at( pos );
               vp && &vp->vehicle() == &v ) {
        const tripoint_rel_ms rel = pos - v.pos_bub( here );
        part_out = find_best_standing_part_at_tile( v, rel, rel.z() );
        if( part_out >= 0 ) {
            return part_local_m( v, part_out );
        }
    }
    return world_tile_to_local_m( v, here, pos, true );
}

bool has_subtile_segment_barrier( const map &here, const tripoint_bub_ms &from,
                                  const tripoint_bub_ms &to, const Character *from_ch,
                                  const Character *to_ch,
                                  const ccb::internal::vehicle_subtile::segment_query_mode mode )
{
    using ccb::domains::vehicles::subtile::step_verdict;
    using namespace ccb::internal::vehicle_subtile;
    if( from.z() != to.z() ) {
        return false;
    }
    const std::vector<const vehicle *> nearby = collect_nearby_subtile_vehicles( here, from, to );
    for( const vehicle *const v : nearby ) {
        int from_part = -1;
        int to_part = -1;
        const auto [fx, fy] = resolve_barrier_endpoint( here, *v, from, from_ch, from_part );
        const auto [tx, ty] = resolve_barrier_endpoint( here, *v, to, to_ch, to_part );
        if( std::hypot( tx - fx, ty - fy ) < 1e-4 ) {
            continue;
        }
        const int fallback_level =
            to_part >= 0 ? v->parts[to_part].mount_level : ( from.z() - v->pos_bub( here ).z() );
        const int level = from_part >= 0 ? v->parts[from_part].mount_level : fallback_level;
        const segment_hit_result hit = trace_segment_obstacles(
                                           *v, level, fx, fy, tx, ty, from_part, to_part, mode );
        if( hit.verdict != step_verdict::clear ) {
            return true;
        }
    }
    return false;
}

} // namespace

namespace ccb::internal::vehicle_subtile
{

std::pair<double, double> world_dir_to_local( const units::angle &dir,
        const point_rel_ms &world_dir )
{
    const double c = units::cos( dir );
    const double s = units::sin( dir );
    const double wx = static_cast<double>( world_dir.x() );
    const double wy = static_cast<double>( world_dir.y() );
    return { wx *c + wy * s, -wx *s + wy * c };
}

bool segment_hits_subtile_box( const double ax, const double ay,
                               const double bx, const double by,
                               const double cx, const double cy,
                               const double hx, const double hy,
                               double &t_hit, const double min_t, const double max_t )
{
    const double dx = bx - ax;
    const double dy = by - ay;
    double tmin = min_t;
    double tmax = max_t;
    const auto clip_axis = [&]( double origin, double delta, double center, double half ) {
        if( std::abs( delta ) < 1e-6 ) {
            return origin >= center - half && origin <= center + half;
        }
        double t1 = ( center - half - origin ) / delta;
        double t2 = ( center + half - origin ) / delta;
        if( t1 > t2 ) {
            std::swap( t1, t2 );
        }
        tmin = std::max( tmin, t1 );
        tmax = std::min( tmax, t2 );
        return tmin <= tmax;
    };
    if( !clip_axis( ax, dx, cx, hx ) || !clip_axis( ay, dy, cy, hy ) ) {
        return false;
    }
    t_hit = tmin;
    return true;
}

double interior_walk_clearance( const double fx, const double fy, const double tx, const double ty,
                                const double ox, const double oy, const double hx, const double hy,
                                const double max_clear )
{
    const auto gap = [&]( double x, double y ) {
        return std::max( { std::abs( x - ox ) - hx, std::abs( y - oy ) - hy, 0.0 } );
    };
    return std::max( 0.0, std::min( { max_clear, gap( fx, fy ), gap( tx, ty ) } ) - 1e-6 );
}

bool mount_has_door_local( const vehicle &veh, const point_rel_ms &mount, const int level )
{
    const auto it = veh.relative_parts.find( mount );
    if( it == veh.relative_parts.end() ) {
        return false;
    }
    for( const int idx : it->second ) {
        if( idx < 0 || idx >= static_cast<int>( veh.parts.size() ) ) {
            continue;
        }
        const vehicle_part &vp = veh.parts[idx];
        if( !vp.removed && !vp.is_fake && !vp.is_broken() && vp.mount_level == level &&
            ccb::domains::vehicles::subtile::is_openable_door_part( vp.info() ) ) {
            return true;
        }
    }
    return false;
}

bool mount_has_open_door_local( const vehicle &veh, const point_rel_ms &mount, const int level )
{
    const auto it = veh.relative_parts.find( mount );
    if( it == veh.relative_parts.end() ) {
        return false;
    }
    for( const int idx : it->second ) {
        if( idx < 0 || idx >= static_cast<int>( veh.parts.size() ) ) {
            continue;
        }
        const vehicle_part &vp = veh.parts[idx];
        if( !vp.removed && !vp.is_fake && !vp.is_broken() && vp.mount_level == level &&
            ccb::domains::vehicles::subtile::is_openable_door_part( vp.info() ) && vp.open != 0 ) {
            return true;
        }
    }
    return false;
}

bool is_intact_closed_window( const vehicle &veh, const vehicle_part &vp )
{
    const vpart_info &vpi = vp.info();
    if( vp.removed || vp.is_fake || vp.is_broken() || vp.open != 0 ||
        vp.has_fault( fault_broken_window ) ||
        !vpi.has_flag( VPFLAG_WINDOW ) || vpi.has_flag( VPFLAG_CURTAIN ) ) {
        return false;
    }
    return !mount_has_door_local( veh, vp.mount, vp.mount_level );
}

std::pair<double, double> world_tile_to_local_m( const vehicle &veh, const map &here,
        const tripoint_bub_ms &tile, const bool apply_fringe_nudge )
{
    const double scale = static_cast<double>( std::max( 1, veh.grid_scale ) );
    const tripoint_bub_ms origin_bub = veh.pos_bub( here );
    double wx = static_cast<double>( tile.x() - origin_bub.x() );
    double wy = static_cast<double>( tile.y() - origin_bub.y() );
    if( apply_fringe_nudge && veh.is_subtile() ) {
        const tripoint_rel_ms rel = tile - origin_bub;
        if( const auto *cell = veh.find_world_tile_cell( rel );
            cell != nullptr &&
            cell->tier == ccb::domains::vehicles::subtile::tile_occupancy_tier::fringe ) {
            wx += static_cast<double>( cell->nudge_x_100 ) / 100.0;
            wy += static_cast<double>( cell->nudge_y_100 ) / 100.0;
        }
    }
    const double c = units::cos( veh.pivot_rotation[0] );
    const double s = units::sin( veh.pivot_rotation[0] );
    const double lx = wx * c + wy * s + static_cast<double>( veh.pivot_anchor[0].x() ) / scale;
    const double ly = -wx * s + wy * c + static_cast<double>( veh.pivot_anchor[0].y() ) / scale;
    return { lx, ly };
}

std::pair<double, double> part_local_m( const vehicle &veh, const int part_idx )
{
    const double scale = static_cast<double>( std::max( 1, veh.grid_scale ) );
    const vehicle_part &vp = veh.parts[part_idx];
    return {
        static_cast<double>( vp.mount.x() ) / scale,
        static_cast<double>( vp.mount.y() ) / scale
    };
}

segment_hit_result trace_segment_obstacles( const vehicle &veh, const int level,
        const double fx, const double fy, const double tx, const double ty,
        const int skip_from, const int skip_to, const segment_query_mode mode )
{
    using ccb::domains::vehicles::subtile::step_verdict;

    segment_hit_result best;
    const segment_endpoints seg{ fx, fy, tx, ty };
    const double scale = static_cast<double>( std::max( 1, veh.grid_scale ) );
    const double tangent_pad = veh.is_subtile() ? ( subtile_tangent_seal_units / scale ) : 0.0;
    const std::vector<open_door_box> open_doors = collect_crossed_open_doors( veh, level, seg );

    for( int idx = 0; idx < static_cast<int>( veh.parts.size() ); ++idx ) {
        if( idx == skip_from || idx == skip_to ) {
            continue;
        }
        const vehicle_part &vp = veh.parts[idx];
        if( vp.removed || vp.is_fake || vp.is_broken() || vp.mount_level != level ) {
            continue;
        }
        const step_verdict part_verdict =
            mode == segment_query_mode::movement
            ? classify_movement_verdict( veh, vp, idx, skip_from, skip_to ) :
            mode == segment_query_mode::melee
            ? classify_melee_verdict( veh, vp, idx ) :
            classify_opaque_verdict( veh, vp );
        if( part_verdict == step_verdict::clear ) {
            continue;
        }

        const double ox = static_cast<double>( vp.mount.x() ) / scale;
        const double oy = static_cast<double>( vp.mount.y() ) / scale;
        const point esz = veh.effective_sub_size( vp );
        const double hx = veh.is_subtile() ? std::max( 0.03125,
                          static_cast<double>( esz.x ) / ( 2.0 * scale ) ) : 0.45;
        const double hy = veh.is_subtile() ? std::max( 0.03125,
                          static_cast<double>( esz.y ) / ( 2.0 * scale ) ) : 0.45;

        double t_hit = 1e9;
        bool hit_any = test_subtile_segment_box_hit(
                           veh, seg, ox, oy, hx, hy, esz.x, esz.y,
                           tangent_pad, mode, part_verdict, open_doors, t_hit );
        if( veh.is_subtile() && esz.x <= 2 && esz.y >= 5 && is_corner_arm_variant( vp.variant ) ) {
            double corner_t = 0.0;
            if( test_subtile_segment_box_hit( veh, seg, ox, oy, hy, hx, esz.y, esz.x,
                                              tangent_pad, mode, part_verdict, open_doors,
                                              corner_t ) ) {
                t_hit = hit_any ? std::min( t_hit, corner_t ) : corner_t;
                hit_any = true;
            }
        }
        if( !hit_any ) {
            continue;
        }
        if( t_hit + 1e-4 < best.hit_t ||
            ( std::abs( t_hit - best.hit_t ) <= 1e-4 &&
              part_verdict == step_verdict::blocked_door &&
              best.verdict != step_verdict::blocked_door ) ) {
            best = segment_hit_result{ part_verdict, idx, t_hit };
        }
    }
    return best;
}

int find_best_standing_part_at_tile( const vehicle &veh, const tripoint_rel_ms &tile_rel,
                                     const int level )
{
    int best_idx = -1;
    int best_score = -1;
    for( const int idx : veh.parts_at_world_tile( tile_rel ) ) {
        if( idx < 0 || idx >= static_cast<int>( veh.parts.size() ) ) {
            continue;
        }
        const vehicle_part &vp = veh.parts[idx];
        if( vp.mount_level != level || !veh.can_stand_on_part( idx ) ) {
            continue;
        }
        const int score = ( vp.info().has_flag( VPFLAG_BOARDABLE ) ? 2 : 1 ) +
                          ( vp.has_flag( vp_flag::passenger_flag ) ? 0 : 4 );
        if( score > best_score ) {
            best_score = score;
            best_idx = idx;
        }
    }
    return best_idx;
}

int find_open_door_at_tile( const vehicle &veh, const tripoint_rel_ms &tile_rel, const int level )
{
    for( const int idx : veh.parts_at_world_tile( tile_rel ) ) {
        if( idx < 0 || idx >= static_cast<int>( veh.parts.size() ) ) {
            continue;
        }
        const vehicle_part &vp = veh.parts[idx];
        if( !vp.removed && !vp.is_fake && !vp.is_broken() && vp.mount_level == level &&
            ccb::domains::vehicles::subtile::is_openable_door_part( vp.info() ) && vp.open != 0 ) {
            return idx;
        }
    }
    return -1;
}

int find_closed_door_at_tile( const vehicle &veh, const tripoint_rel_ms &tile_rel, const int level )
{
    for( const int idx : veh.parts_at_world_tile( tile_rel ) ) {
        if( idx < 0 || idx >= static_cast<int>( veh.parts.size() ) ) {
            continue;
        }
        const vehicle_part &vp = veh.parts[idx];
        if( !vp.removed && !vp.is_fake && !vp.is_broken() && vp.mount_level == level &&
            ccb::domains::vehicles::subtile::is_openable_door_part( vp.info() ) && vp.open == 0 ) {
            return idx;
        }
    }
    return -1;
}

std::vector<const vehicle *> collect_nearby_subtile_vehicles( const map &here,
        const tripoint_bub_ms &a, const tripoint_bub_ms &b )
{
    std::vector<const vehicle *> result;
    const auto add_unique = [&]( const vehicle *v ) {
        if( v != nullptr && v->is_subtile() &&
            std::find( result.begin(), result.end(), v ) == result.end() ) {
            result.push_back( v );
        }
    };
    if( const optional_vpart_position vp_a = here.veh_at( a ) ) {
        add_unique( &vp_a->vehicle() );
    }
    if( const optional_vpart_position vp_b = here.veh_at( b ) ) {
        add_unique( &vp_b->vehicle() );
    }

    const int z_min = std::max( here.min_z(), std::min( a.z(), b.z() ) - 1 );
    const int z_max = std::min( here.max_z(), std::max( a.z(), b.z() ) + 1 );
    for( int z = z_min; z <= z_max; ++z ) {
        const level_cache *const ch = here.get_cache_lazy( z );
        if( ch == nullptr ) {
            continue;
        }
        for( const vehicle *const v : ch->vehicle_list ) {
            if( v == nullptr || !v->is_subtile() ||
                ( z != a.z() && z != b.z() && !v->has_multi_z_parts ) ) {
                continue;
            }
            const tripoint_bub_ms orig = v->pos_bub( here );
            const int scale = std::max( 1, v->grid_scale );
            const int max_rad = std::max( {
                std::abs( v->mount_min.x() ), std::abs( v->mount_max.x() ),
                std::abs( v->mount_min.y() ), std::abs( v->mount_max.y() )
            } ) / scale + 4;
            const int da = std::max( std::abs( a.x() - orig.x() ), std::abs( a.y() - orig.y() ) );
            const int db = std::max( std::abs( b.x() - orig.x() ), std::abs( b.y() - orig.y() ) );
            if( da <= max_rad || db <= max_rad ) {
                add_unique( v );
            }
        }
    }
    return result;
}

bool is_exterior_door_reachable( const vehicle &veh, const int level,
                                 const double from_lx, const double from_ly, const int door_idx )
{
    using ccb::domains::vehicles::subtile::step_verdict;

    const double scale = static_cast<double>( std::max( 1, veh.grid_scale ) );
    const vehicle_part &door_vp = veh.parts[door_idx];
    const double dx_m = static_cast<double>( door_vp.mount.x() ) / scale;
    const double dy_m = static_cast<double>( door_vp.mount.y() ) / scale;
    const double dist_door = std::hypot( dx_m - from_lx, dy_m - from_ly );
    if( dist_door > 1.85 ) {
        return false;
    }

    const point dsz = veh.effective_sub_size( door_vp );
    const double dhx = veh.is_subtile() ? std::max( 0.03125, dsz.x / ( 2.0 * scale ) ) : 0.45;
    const double dhy = veh.is_subtile() ? std::max( 0.03125, dsz.y / ( 2.0 * scale ) ) : 0.45;
    const double surf_x = std::clamp( from_lx, dx_m - dhx, dx_m + dhx );
    const double surf_y = std::clamp( from_ly, dy_m - dhy, dy_m + dhy );

    const auto hit_allows_door = [&]( const segment_hit_result & h ) {
        return h.verdict == step_verdict::clear ||
               ( h.verdict == step_verdict::blocked_door && h.blocker_idx == door_idx );
    };
    if( hit_allows_door( trace_segment_obstacles( veh, level, from_lx, from_ly, dx_m, dy_m,
                         -1, door_idx, segment_query_mode::movement ) ) ||
        hit_allows_door( trace_segment_obstacles( veh, level, from_lx, from_ly, surf_x, surf_y,
                         -1, door_idx, segment_query_mode::movement ) ) ) {
        return true;
    }

    for( int idx = 0; idx < static_cast<int>( veh.parts.size() ); ++idx ) {
        if( idx == door_idx ) {
            continue;
        }
        const vehicle_part &vp = veh.parts[idx];
        if( vp.removed || vp.is_fake || vp.is_broken() || vp.mount_level != level ||
            !part_blocks_exterior_door_surface( veh, vp ) ) {
            continue;
        }
        const double ox = static_cast<double>( vp.mount.x() ) / scale;
        const double oy = static_cast<double>( vp.mount.y() ) / scale;
        const bool is_door = ccb::domains::vehicles::subtile::is_openable_door_part( vp.info() );
        if( !is_door && std::hypot( ox - from_lx, oy - from_ly ) > dist_door + 0.05 ) {
            continue;
        }
        const point esz = veh.effective_sub_size( vp );
        const double hx = veh.is_subtile() ? std::max( 0.03125, esz.x / ( 2.0 * scale ) ) : 0.45;
        const double hy = veh.is_subtile() ? std::max( 0.03125, esz.y / ( 2.0 * scale ) ) : 0.45;
        double t_hit = 0.0;
        if( segment_hits_subtile_box( from_lx, from_ly, surf_x, surf_y, ox, oy, hx, hy,
                                      t_hit, 0.0, 1.0 ) ) {
            return false;
        }
    }
    return true;
}

std::array<point_rel_ms, 2> side_45_dirs( const point_rel_ms &dir )
{
    static constexpr std::array<point_rel_ms, 8> dirs = { {
            point_rel_ms( 0, -1 ), point_rel_ms( 1, -1 ),
            point_rel_ms( 1, 0 ),  point_rel_ms( 1, 1 ),
            point_rel_ms( 0, 1 ),  point_rel_ms( -1, 1 ),
            point_rel_ms( -1, 0 ), point_rel_ms( -1, -1 )
        }
    };
    for( size_t i = 0; i < dirs.size(); ++i ) {
        if( dirs[i] == dir ) {
            return { dirs[( i + 7 ) % 8], dirs[( i + 1 ) % 8] };
        }
    }
    return { point_rel_ms::zero, point_rel_ms::zero };
}

} // namespace ccb::internal::vehicle_subtile

namespace ccb::domains::vehicles::subtile
{

bool is_openable_door_part( const vpart_info &vpi )
{
    return vpi.has_flag( VPFLAG_OPENABLE ) && vpi.has_flag( VPFLAG_OBSTACLE ) &&
           !vpi.has_flag( VPFLAG_CURTAIN ) && !vpi.has_flag( "CABIN_WINDOW" ) &&
           !vpi.has_flag( "ENGINE_HOOD" ) &&
           ( vpi.has_flag( "DOOR" ) || vpi.has_flag( VPFLAG_BOARDABLE ) );
}

bool has_subtile_melee_barrier(
    const map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to,
    const Character *attacker_ch, const Character *target_ch )
{
    return has_subtile_segment_barrier( here, from, to, attacker_ch, target_ch,
                                        ccb::internal::vehicle_subtile::segment_query_mode::melee );
}

bool has_subtile_opaque_barrier(
    const map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to,
    const Character *viewer_ch, const Character *target_ch )
{
    return has_subtile_segment_barrier(
               here, from, to, viewer_ch, target_ch,
               ccb::internal::vehicle_subtile::segment_query_mode::opaque );
}

} // namespace ccb::domains::vehicles::subtile
