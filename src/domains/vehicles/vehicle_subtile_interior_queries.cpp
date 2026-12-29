#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_subtile_ray_internal.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/map/level_cache.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle_part_location.h"

namespace
{

const fault_id fault_broken_window( "fault_broken_window" );

struct ray_obstacle_result {
    bool solid = false;
    int door_blocker = -1;
};

ray_obstacle_result trace_move_ray( const vehicle &veh, int skip_from, int skip_cand,
                                    int level, double fx, double fy, double tx, double ty,
                                    double scale, bool treat_boardable_as_clear,
                                    double legacy_pad, int initial_door, double initial_t )
{
    using namespace ccb::internal::vehicle_subtile;

    ray_obstacle_result res;
    res.door_blocker = initial_door;
    double closest_t = initial_t;
    for( int obs_idx = 0; obs_idx < static_cast<int>( veh.parts.size() ); ++obs_idx ) {
        if( obs_idx == skip_cand ) {
            continue;
        }
        const vehicle_part &ovp = veh.parts[obs_idx];
        if( ovp.removed || ovp.is_fake || ovp.is_broken() || ovp.mount_level != level ) {
            continue;
        }
        const vpart_info &ovpi = ovp.info();
        const bool is_door = ccb::domains::vehicles::subtile::is_openable_door_part( ovpi );
        const bool is_wall = ovpi.has_flag( VPFLAG_OBSTACLE );
        if( ( treat_boardable_as_clear && !is_wall ) ||
            ( !treat_boardable_as_clear && !is_door && !is_wall ) ) {
            continue;
        }
        if( is_door && ovp.open ) {
            continue;
        }
        if( treat_boardable_as_clear && ovpi.has_flag( VPFLAG_BOARDABLE ) && !is_door &&
            ( ovp.mount == veh.parts[skip_from].mount ||
              ovp.mount == veh.parts[skip_cand].mount ) ) {
            continue;
        }
        const double ox = static_cast<double>( ovp.mount.x() ) / scale;
        const double oy = static_cast<double>( ovp.mount.y() ) / scale;
        const point osz = veh.effective_sub_size( ovp );
        const double hx = osz.x / ( 2.0 * scale );
        const double hy = osz.y / ( 2.0 * scale );
        const double clearance = interior_walk_clearance( fx, fy, tx, ty, ox, oy, hx, hy );
        const double ohx = veh.is_subtile() ? hx + clearance : legacy_pad;
        const double ohy = veh.is_subtile() ? hy + clearance : legacy_pad;
        double t_hit = 0.0;
        if( !segment_hits_subtile_box( fx, fy, tx, ty, ox, oy, ohx, ohy, t_hit, 0.0, 1.0 ) ) {
            continue;
        }
        if( is_door ) {
            if( t_hit < closest_t ) {
                closest_t = t_hit;
                res.door_blocker = obs_idx;
            }
        } else if( treat_boardable_as_clear || !ovpi.has_flag( VPFLAG_BOARDABLE ) ) {
            res.solid = true;
            if( treat_boardable_as_clear ) {
                return res;
            }
        }
    }
    return res;
}

} // namespace

namespace ccb::domains::vehicles::subtile
{

int find_subtile_roof_index( const vehicle &self, const vehicle_part &vp )
{
    const point vp_sz = self.effective_sub_size( vp );
    const int vx1 = 2 * vp.mount.x() - vp_sz.x;
    const int vx2 = 2 * vp.mount.x() + vp_sz.x;
    const int vy1 = 2 * vp.mount.y() - vp_sz.y;
    const int vy2 = 2 * vp.mount.y() + vp_sz.y;
    for( int cand_idx = 0; cand_idx < static_cast<int>( self.parts.size() ); ++cand_idx ) {
        const vehicle_part &cand = self.parts[cand_idx];
        if( cand.removed || cand.is_fake || cand.mount_level != vp.mount_level ||
            !cand.is_available() || !cand.info().has_flag( "ROOF" ) ) {
            continue;
        }
        const point rf_sz = self.effective_sub_size( cand );
        const int rx1 = 2 * cand.mount.x() - rf_sz.x;
        const int rx2 = 2 * cand.mount.x() + rf_sz.x;
        const int ry1 = 2 * cand.mount.y() - rf_sz.y;
        const int ry2 = 2 * cand.mount.y() + rf_sz.y;
        if( std::min( vx2, rx2 ) > std::max( vx1, rx1 ) &&
            std::min( vy2, ry2 ) > std::max( vy1, ry1 ) ) {
            return cand_idx;
        }
    }
    return -1;
}

bool has_subtile_side_cover( const vehicle &self, const vehicle_part &vp,
                             const vehicle_part &roof_vp )
{
    const point vp_s = self.effective_sub_size( vp );
    const point rf_s = self.effective_sub_size( roof_vp );
    const int ax1 = std::min( 2 * vp.mount.x() - vp_s.x, 2 * roof_vp.mount.x() - rf_s.x );
    const int ax2 = std::max( 2 * vp.mount.x() + vp_s.x, 2 * roof_vp.mount.x() + rf_s.x );
    const int ay1 = std::min( 2 * vp.mount.y() - vp_s.y, 2 * roof_vp.mount.y() - rf_s.y );
    const int ay2 = std::max( 2 * vp.mount.y() + vp_s.y, 2 * roof_vp.mount.y() + rf_s.y );

    for( const point &offset : four_adjacent_offsets ) {
        bool cover = false;
        for( const vehicle_part &vp_near : self.parts ) {
            if( vp_near.removed || vp_near.is_fake || vp_near.mount_level != vp.mount_level ||
                !vp_near.is_available() || vp_near.mount == vp.mount ) {
                continue;
            }
            const vpart_info &vpi_near = vp_near.info();
            const bool is_roof = vpi_near.has_flag( "ROOF" );
            const bool is_obs = vpi_near.has_flag( "OBSTACLE" );
            if( !is_roof && !is_obs ) {
                continue;
            }
            const int d_proj = ( vp_near.mount.x() - vp.mount.x() ) * offset.x +
                               ( vp_near.mount.y() - vp.mount.y() ) * offset.y;
            if( d_proj <= 0 ) {
                continue;
            }
            const point ns = self.effective_sub_size( vp_near );
            const int bx1 = 2 * vp_near.mount.x() - ns.x;
            const int bx2 = 2 * vp_near.mount.x() + ns.x;
            const int by1 = 2 * vp_near.mount.y() - ns.y;
            const int by2 = 2 * vp_near.mount.y() + ns.y;
            const bool span_ok = offset.x != 0
                                 ? ( std::min( ay2, by2 ) > std::max( ay1, by1 ) &&
                                     ( offset.x > 0 ? ( bx1 - ax2 ) : ( ax1 - bx2 ) ) <= 5 )
                                 : ( std::min( ax2, bx2 ) > std::max( ax1, bx1 ) &&
                                     ( offset.y > 0 ? ( by1 - ay2 ) : ( ay1 - by2 ) ) <= 5 );
            if( !span_ok ) {
                continue;
            }
            if( is_roof || !vpi_near.has_flag( "OPENABLE" ) ||
                vpi_near.has_flag( "ENGINE_HOOD" ) || !vp_near.open ) {
                cover = true;
                break;
            }
        }
        if( !cover ) {
            return false;
        }
    }
    return true;
}

} // namespace ccb::domains::vehicles::subtile

point_rel_ms vehicle::world_subtile_to_mount( const map &here, const tripoint_bub_ms &tile,
        const point sub ) const
{
    const tripoint_bub_ms origin_bub = pos_bub( here );
    const double wx = static_cast<double>( tile.x() - origin_bub.x() ) +
                      ( static_cast<double>( sub.x ) - 3.5 ) / 8.0;
    const double wy = static_cast<double>( tile.y() - origin_bub.y() ) +
                      ( static_cast<double>( sub.y ) - 3.5 ) / 8.0;
    const units::angle dir = face.dir();
    const double c = units::cos( dir );
    const double s = units::sin( dir );
    const double lx = wx * c + wy * s;
    const double ly = -wx * s + wy * c;
    const int scale = std::max( 1, grid_scale );
    return pivot_anchor[0] + point(
               static_cast<int>( std::lround( lx * scale ) ),
               static_cast<int>( std::lround( ly * scale ) ) );
}

std::vector<int> vehicle::parts_at_subtile_world( const map &here, const tripoint_bub_ms &tile,
        const point sub, const std::optional<int> deck_filter ) const
{
    std::vector<int> hits;
    const tripoint_bub_ms origin_bub = pos_bub( here );
    const double cx = static_cast<double>( tile.x() - origin_bub.x() ) +
                      ( static_cast<double>( sub.x ) - 3.5 ) / 8.0;
    const double cy = static_cast<double>( tile.y() - origin_bub.y() ) +
                      ( static_cast<double>( sub.y ) - 3.5 ) / 8.0;
    const double cos_a = units::cos( pivot_rotation[0] );
    const double sin_a = units::sin( pivot_rotation[0] );

    for( int i = 0; i < static_cast<int>( parts.size() ); ++i ) {
        const vehicle_part &vp = parts[i];
        if( vp.removed || ( vp.is_fake && !vp.is_active_fake ) ||
            origin_bub.z() + vp.precalc[0].z() != tile.z() ||
            ( deck_filter && vp.mount_level != *deck_filter ) ) {
            continue;
        }
        if( !is_subtile() ) {
            if( origin_bub.xy() + vp.precalc[0].xy() == tile.xy() ) {
                hits.push_back( i );
            }
            continue;
        }
        const point eff_sz = effective_sub_size( vp );
        const ccb::domains::vehicles::subtile::obb_2d box_a {
            vp.world_offset[0].x, vp.world_offset[0].y, cos_a, sin_a, -sin_a, cos_a,
            std::max( 0.0625, static_cast<double>( eff_sz.x ) / 16.0 ),
            std::max( 0.0625, static_cast<double>( eff_sz.y ) / 16.0 )
        };
        const ccb::domains::vehicles::subtile::obb_2d box_b {
            cx, cy, 1.0, 0.0, 0.0, 1.0, 0.065, 0.065
        };
        if( ccb::domains::vehicles::subtile::obbs_overlap( box_a, box_b ) ) {
            hits.push_back( i );
        }
    }

    std::stable_sort( hits.begin(), hits.end(), [&]( const int a, const int b ) {
        const vehicle_part &pa = parts[a];
        const vehicle_part &pb = parts[b];
        const double da = std::hypot( pa.world_offset[0].x - cx, pa.world_offset[0].y - cy );
        const double db = std::hypot( pb.world_offset[0].x - cx, pb.world_offset[0].y - cy );
        if( std::abs( da - db ) > 0.02 ) {
            return da < db;
        }
        return pa.info().location->list_order > pb.info().location->list_order;
    } );
    return hits;
}

bool vehicle::can_stand_on_part( const int part_idx ) const
{
    if( part_idx < 0 || part_idx >= static_cast<int>( parts.size() ) ) {
        return false;
    }
    const vehicle_part &vp = parts[part_idx];
    if( vp.removed || vp.is_fake || !vp.is_available() ) {
        return false;
    }
    const vpart_info &vpi = vp.info();
    if( vpi.has_flag( VPFLAG_BOARDABLE ) ) {
        return true;
    }
    if( !is_subtile() ||
        vpi.location != ccb::internal::vehicle_split::vpart_location_structure ||
        !vpi.has_flag( "MOUNTABLE" ) || vpi.has_flag( "PROTRUSION" ) ||
        vpi.has_flag( VPFLAG_OBSTACLE ) ) {
        return false;
    }
    // Thin perimeter sill frames (e.g. frame_narrow 6x2 / 2x6) are wall/door rails, not floors.
    const point frame_sz = effective_sub_size( vp );
    if( std::min( frame_sz.x, frame_sz.y ) < 4 ) {
        return false;
    }
    for( int idx = 0; idx < static_cast<int>( parts.size() ); ++idx ) {
        if( idx == part_idx ) {
            continue;
        }
        const vehicle_part &other = parts[idx];
        if( other.removed || other.is_fake || !other.is_available() ||
            other.mount_level != vp.mount_level ) {
            continue;
        }
        const vpart_info &opi = other.info();
        if( other.mount == vp.mount && opi.has_flag( VPFLAG_BOARDABLE ) ) {
            return false;
        }
        if( !opi.has_flag( VPFLAG_OBSTACLE ) ||
            ( opi.has_flag( VPFLAG_OPENABLE ) && other.open && !opi.has_flag( "ENGINE_HOOD" ) ) ) {
            continue;
        }
        const point size = effective_sub_size( other );
        if( 2 * std::abs( other.mount.x() - vp.mount.x() ) <= size.x &&
            2 * std::abs( other.mount.y() - vp.mount.y() ) <= size.y ) {
            return false;
        }
    }
    return true;
}

int vehicle::find_passenger_part( const Character &who ) const
{
    if( !who.body_state().in_vehicle ) {
        return -1;
    }
    for( int i = 0; i < static_cast<int>( parts.size() ); ++i ) {
        const vehicle_part &vp = parts[i];
        if( !vp.removed && !vp.is_fake && vp.has_flag( vp_flag::passenger_flag ) &&
            vp.passenger_id == who.getID() ) {
            return i;
        }
    }
    const tripoint_abs_ms who_pos = who.pos_abs();
    int frame = -1;
    for( int i = 0; i < static_cast<int>( parts.size() ); ++i ) {
        const vehicle_part &vp = parts[i];
        if( can_stand_on_part( i ) && abs_part_pos( vp ) == who_pos &&
            ( !vp.has_flag( vp_flag::passenger_flag ) || vp.passenger_id == who.getID() ) ) {
            if( vp.info().has_flag( VPFLAG_BOARDABLE ) ) {
                return i;
            }
            if( frame < 0 ) {
                frame = i;
            }
        }
    }
    return frame;
}

std::vector<int> vehicle::cabin_windows_on_ray( const map &here, const Character &who,
        const tripoint_bub_ms &target ) const
{
    using namespace ccb::internal::vehicle_subtile;

    const int seat = find_passenger_part( who );
    if( seat < 0 || target.z() != who.pos_bub( here ).z() ) {
        return {};
    }
    const vehicle_part &from = parts[seat];
    const double scale = std::max( 1, grid_scale );
    const double fx = from.mount.x() / scale;
    const double fy = from.mount.y() / scale;
    const auto [target_x, target_y] = world_dir_to_local( pivot_rotation[0],
                                      point_rel_ms( target.xy() - pos_bub( here ).xy() ) );
    const double tx = target_x + pivot_anchor[0].x() / scale;
    const double ty = target_y + pivot_anchor[0].y() / scale;
    std::vector<std::pair<double, int>> hits;
    for( int i = 0; i < part_count(); ++i ) {
        const vehicle_part &vp = parts[i];
        if( vp.removed || vp.is_fake || !vp.is_available() || vp.open ||
            vp.mount_level != from.mount_level || vp.has_fault( fault_broken_window ) ||
            !vp.info().has_flag( VPFLAG_WINDOW ) || vp.info().has_flag( VPFLAG_CURTAIN ) ) {
            continue;
        }
        if( mount_has_open_door_local( *this, vp.mount, vp.mount_level ) ) {
            continue;
        }
        const point size = effective_sub_size( vp );
        double at = 0;
        const double hx = is_subtile() ? std::max( 0.03, size.x / ( 2.0 * scale ) ) : 0.45;
        const double hy = is_subtile() ? std::max( 0.03, size.y / ( 2.0 * scale ) ) : 0.45;
        if( segment_hits_subtile_box( fx, fy, tx, ty, vp.mount.x() / scale, vp.mount.y() / scale,
                                      hx, hy, at, 0.0, 1.0 ) ) {
            hits.emplace_back( at, i );
        }
    }
    std::sort( hits.begin(), hits.end() );
    std::vector<int> result;
    result.reserve( hits.size() );
    for( const auto &hit : hits ) {
        result.push_back( hit.second );
    }
    return result;
}

int vehicle::find_interior_move_target( int from_part, const point_rel_ms &world_dir,
                                        int &blocking_door_part ) const
{
    using namespace ccb::internal::vehicle_subtile;

    blocking_door_part = -1;
    if( from_part < 0 || from_part >= static_cast<int>( parts.size() ) ) {
        return -1;
    }
    const double scale = static_cast<double>( std::max( 1, grid_scale ) );
    const vehicle_part &from_vp = parts[from_part];
    const auto [lx_raw, ly_raw] = world_dir_to_local( pivot_rotation[0], world_dir );
    const double dir_len = std::hypot( lx_raw, ly_raw );
    if( dir_len < 1e-4 ) {
        return -1;
    }
    const double ulx = lx_raw / dir_len;
    const double uly = ly_raw / dir_len;
    const double fx = static_cast<double>( from_vp.mount.x() ) / scale;
    const double fy = static_cast<double>( from_vp.mount.y() ) / scale;

    int best_target = -1;
    double best_score = -1e9;
    int best_blocked_door = -1;
    double best_blocked_score = -1e9;

    for( int idx = 0; idx < static_cast<int>( parts.size() ); ++idx ) {
        if( idx == from_part ) {
            continue;
        }
        const vehicle_part &cand = parts[idx];
        if( cand.removed || cand.is_fake || !cand.is_available() ||
            cand.mount_level != from_vp.mount_level || !can_stand_on_part( idx ) ) {
            continue;
        }
        const vpart_info &vpi = cand.info();
        const bool is_door = ccb::domains::vehicles::subtile::is_openable_door_part( vpi );
        const bool cand_closed_door = vpi.has_flag( VPFLAG_OBSTACLE ) && is_door && !cand.open;
        if( vpi.has_flag( VPFLAG_OBSTACLE ) && !is_door ) {
            continue;
        }
        const double sx = static_cast<double>( cand.mount.x() ) / scale;
        const double sy = static_cast<double>( cand.mount.y() ) / scale;
        const double dist = std::hypot( sx - fx, sy - fy );
        if( dist < 0.08 || dist > 1.65 ) {
            continue;
        }
        const double dot = ( ( sx - fx ) * ulx + ( sy - fy ) * uly ) / dist;
        if( dot < 0.42 ) {
            continue;
        }
        const ray_obstacle_result ray =
            trace_move_ray( *this, from_part, idx, from_vp.mount_level, fx, fy, sx, sy, scale,
                            true, 0.45, cand_closed_door ? idx : -1,
                            cand_closed_door ? 1.0 : 1e9 );
        if( ray.solid ) {
            continue;
        }
        const double passenger_pen = cand.has_flag( vp_flag::passenger_flag ) ? 0.12 : 0.0;
        const double score = dot - 0.35 * dist - passenger_pen;
        if( ray.door_blocker >= 0 ) {
            if( score > best_blocked_score ) {
                best_blocked_score = score;
                best_blocked_door = ray.door_blocker;
            }
            continue;
        }
        if( score > best_score ) {
            best_score = score;
            best_target = idx;
        }
    }
    if( best_target < 0 ) {
        blocking_door_part = best_blocked_door;
    }
    return best_target;
}

int vehicle::find_exit_door_or_blocker( int from_part, const point_rel_ms &world_dir,
                                        bool &blocked_solid ) const
{
    using namespace ccb::internal::vehicle_subtile;

    blocked_solid = false;
    if( from_part < 0 || from_part >= static_cast<int>( parts.size() ) ||
        world_dir == point_rel_ms::zero ) {
        return -1;
    }
    const double scale = static_cast<double>( std::max( 1, grid_scale ) );
    const vehicle_part &from_vp = parts[from_part];
    const double fx = static_cast<double>( from_vp.mount.x() ) / scale;
    const double fy = static_cast<double>( from_vp.mount.y() ) / scale;
    const point_rel_ms target_tile_rel = from_vp.precalc[0].xy() + world_dir;
    const auto [target_lx, target_ly] = world_dir_to_local( pivot_rotation[0], target_tile_rel );
    const double tx = target_lx + static_cast<double>( pivot_anchor[0].x() ) / scale;
    const double ty = target_ly + static_cast<double>( pivot_anchor[0].y() ) / scale;

    const segment_hit_result hit = trace_segment_obstacles(
                                       *this, from_vp.mount_level, fx, fy, tx, ty,
                                       from_part, -1, segment_query_mode::movement );
    if( hit.verdict == ccb::domains::vehicles::subtile::step_verdict::blocked_door ) {
        return hit.blocker_idx;
    }
    blocked_solid = ( hit.verdict != ccb::domains::vehicles::subtile::step_verdict::clear );
    return -1;
}

int vehicle::find_entry_seat_and_door( const tripoint_bub_ms &from_outside, const map &here,
                                       const tripoint_bub_ms &target_tile,
                                       int &blocking_door_part, bool &blocked_solid ) const
{
    using namespace ccb::internal::vehicle_subtile;

    blocking_door_part = -1;
    blocked_solid = false;
    const double scale = static_cast<double>( std::max( 1, grid_scale ) );
    const tripoint_bub_ms origin_bub = pos_bub( here );
    const auto [fx, fy] = world_dir_to_local( pivot_rotation[0],
                          from_outside.xy() - origin_bub.xy() );
    const double from_lx = fx + static_cast<double>( pivot_anchor[0].x() ) / scale;
    const double from_ly = fy + static_cast<double>( pivot_anchor[0].y() ) / scale;
    const int target_level = target_tile.z() - origin_bub.z();
    const tripoint_rel_ms target_rel = target_tile - origin_bub;

    int best_seat = -1;
    double best_score = -1e9;
    int best_door_blocker = -1;
    double best_door_score = -1e9;
    bool best_was_solid = false;

    for( int idx = 0; idx < static_cast<int>( parts.size() ); ++idx ) {
        const vehicle_part &cand = parts[idx];
        if( cand.removed || cand.is_fake || !cand.is_available() ||
            cand.mount_level != target_level || cand.precalc[0] != target_rel ||
            !can_stand_on_part( idx ) ) {
            continue;
        }
        const vpart_info &vpi = cand.info();
        const bool is_door = ccb::domains::vehicles::subtile::is_openable_door_part( vpi );
        const bool cand_closed_door = vpi.has_flag( VPFLAG_OBSTACLE ) && is_door && !cand.open;
        if( vpi.has_flag( VPFLAG_OBSTACLE ) && !is_door ) {
            continue;
        }
        const double sx = static_cast<double>( cand.mount.x() ) / scale;
        const double sy = static_cast<double>( cand.mount.y() ) / scale;
        const double dist_from = std::hypot( sx - from_lx, sy - from_ly );
        const ray_obstacle_result ray =
            trace_move_ray( *this, -1, idx, target_level, from_lx, from_ly, sx, sy, scale,
                            false, 0.53, cand_closed_door ? idx : -1,
                            cand_closed_door ? 1.0 : 1e9 );
        if( ray.solid ) {
            best_was_solid = true;
            continue;
        }
        if( ray.door_blocker >= 0 ) {
            if( best_door_blocker < 0 || -dist_from > best_door_score ) {
                best_door_score = -dist_from;
                best_door_blocker = ray.door_blocker;
            }
            continue;
        }
        const double score = -dist_from - ( cand.has_flag( vp_flag::passenger_flag ) ? 0.8 : 0.0 );
        if( score > best_score ) {
            best_score = score;
            best_seat = idx;
        }
    }
    if( best_seat < 0 ) {
        blocking_door_part = best_door_blocker;
        blocked_solid = best_door_blocker < 0 && best_was_solid;
    }
    return best_seat;
}

int vehicle::find_directional_door_part( const Character &who, const point_rel_ms &world_dir,
        bool want_open ) const
{
    using namespace ccb::internal::vehicle_subtile;

    const double scale = static_cast<double>( std::max( 1, grid_scale ) );
    const int passenger_part = find_passenger_part( who );
    const auto [lx_raw, ly_raw] = world_dir_to_local( pivot_rotation[0], world_dir );
    const double dir_len = std::hypot( lx_raw, ly_raw );
    const double ulx = dir_len >= 1e-4 ? ( lx_raw / dir_len ) : 0.0;
    const double uly = dir_len >= 1e-4 ? ( ly_raw / dir_len ) : 0.0;

    double ref_x = 0.0;
    double ref_y = 0.0;
    int ref_level = 0;
    tripoint_rel_ms target_rel;
    double target_lx = 0.0;
    double target_ly = 0.0;
    if( passenger_part >= 0 ) {
        ref_x = static_cast<double>( parts[passenger_part].mount.x() ) / scale;
        ref_y = static_cast<double>( parts[passenger_part].mount.y() ) / scale;
        ref_level = parts[passenger_part].mount_level;
    } else {
        const tripoint_rel_ms rel_who = who.pos_abs() - pos_abs();
        const auto [wx, wy] = world_dir_to_local( pivot_rotation[0], rel_who.xy() );
        ref_x = wx + static_cast<double>( pivot_anchor[0].x() ) / scale;
        ref_y = wy + static_cast<double>( pivot_anchor[0].y() ) / scale;
        ref_level = rel_who.z();
        target_rel = rel_who + tripoint_rel_ms( world_dir, 0 );
        const auto [twx, twy] = world_dir_to_local( pivot_rotation[0], target_rel.xy() );
        target_lx = twx + static_cast<double>( pivot_anchor[0].x() ) / scale;
        target_ly = twy + static_cast<double>( pivot_anchor[0].y() ) / scale;
    }

    int best_part = -1;
    double best_score = -1e9;
    for( int idx = 0; idx < static_cast<int>( parts.size() ); ++idx ) {
        const vehicle_part &vp = parts[idx];
        if( vp.removed || vp.is_fake || !vp.is_available() || vp.mount_level != ref_level ||
            !ccb::domains::vehicles::subtile::is_openable_door_part( vp.info() ) ||
            ( want_open ? ( vp.open != 0 ) : ( vp.open == 0 ) ) ) {
            continue;
        }
        const double mx = static_cast<double>( vp.mount.x() ) / scale;
        const double my = static_cast<double>( vp.mount.y() ) / scale;
        const double dx = mx - ref_x;
        const double dy = my - ref_y;
        const double dist = std::hypot( dx, dy );
        const point esz = effective_sub_size( vp );
        const double hx = is_subtile() ? std::max( 0.0625, esz.x / ( 2.0 * scale ) ) : 0.5;
        const double hy = is_subtile() ? std::max( 0.0625, esz.y / ( 2.0 * scale ) ) : 0.5;
        const double edge_dist = std::hypot( std::max( 0.0, std::abs( dx ) - hx ),
                                             std::max( 0.0, std::abs( dy ) - hy ) );

        const bool in_range = passenger_part >= 0
                              ? ( dist <= 1.35 || edge_dist <= 1.05 )
                              : ( edge_dist <= 1.35 || dist <= 1.85 );
        if( !in_range ) {
            continue;
        }
        const bool anchored_at_target =
            passenger_part < 0 && dir_len >= 1e-4 && vp.precalc[0].xy() == target_rel.xy();
        double score = -edge_dist - 0.35 * dist;
        if( dir_len >= 1e-4 && dist >= 0.05 ) {
            const double dot = ( dx * ulx + dy * uly ) / dist;
            const double ext_min_dot = anchored_at_target ? 0.35 : 0.45;
            const double min_dot = passenger_part >= 0 ? 0.55 : ext_min_dot;
            if( dot < min_dot ) {
                continue;
            }
            score += dot * 2.0;
        }
        if( anchored_at_target ) {
            score += 1.5;
        }
        if( passenger_part < 0 && dir_len >= 1e-4 ) {
            const double target_dist = std::hypot( mx - target_lx, my - target_ly );
            if( target_dist < 0.75 ) {
                score += ( 0.75 - target_dist ) * 0.6;
            }
        }
        if( score > best_score ) {
            best_score = score;
            best_part = idx;
        }
    }
    return best_part;
}

namespace ccb::domains::vehicles::subtile
{

bool can_climb_through_subtile_window_part( const vehicle &veh, const int part_index )
{
    if( part_index < 0 || part_index >= veh.part_count() ) {
        return false;
    }
    const vehicle_part &bvp = veh.part( part_index );
    if( bvp.removed || bvp.is_fake || has_unbroken_window_guard_for_part( veh, part_index ) ) {
        return false;
    }
    std::vector<int> candidates = veh.parts_at_relative( bvp.mount_pos3(), true, false );
    if( veh.is_subtile() && bvp.info().has_flag( "DOOR" ) &&
        !bvp.info().has_flag( "CABIN_WINDOW" ) ) {
        for( const int elem : veh.parts_at_world_tile( bvp.precalc[0] ) ) {
            const vehicle_part &vp = veh.part( elem );
            if( !vp.removed && !vp.is_fake && vp.mount_level == bvp.mount_level &&
                rl_dist( tripoint( vp.mount.raw(), 0 ), tripoint( bvp.mount.raw(), 0 ) ) <= 2 ) {
                candidates.push_back( elem );
            }
        }
    }
    bool has_climbable_window = false;
    bool has_obstacle = false;
    for( const int elem : candidates ) {
        if( elem < 0 || elem >= veh.part_count() ) {
            continue;
        }
        const vehicle_part &vp = veh.part( elem );
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        if( vpi.has_flag( "CABIN_WINDOW" ) &&
            ( vp.open != 0 || vp.is_broken() || vp.has_fault( fault_broken_window ) ) &&
            !has_unbroken_window_guard_for_part( veh, elem ) ) {
            has_climbable_window = true;
        } else if( vpi.has_flag( VPFLAG_WINDOW ) && !vpi.has_flag( VPFLAG_CURTAIN ) &&
                   ( vp.is_broken() || vp.has_fault( fault_broken_window ) ) &&
                   !has_unbroken_window_guard_for_part( veh, elem ) ) {
            has_climbable_window = true;
        }
        if( vpi.has_flag( VPFLAG_OBSTACLE ) && vp.is_available() && vp.open == 0 ) {
            has_obstacle = true;
        }
    }
    return has_climbable_window && has_obstacle;
}

std::pair<double, double> compute_fringe_nudge_at( const map &here, const tripoint_bub_ms &pos )
{
    if( !here.inbounds( pos ) || here.veh_at( pos ).has_value() ) {
        return { 0.0, 0.0 };
    }
    double sum_x = 0.0;
    double sum_y = 0.0;
    const int z_min = std::max( -OVERMAP_DEPTH, pos.z() - 1 );
    const int z_max = std::min( OVERMAP_HEIGHT, pos.z() + 1 );
    for( int z = z_min; z <= z_max; ++z ) {
        const level_cache *const ch = here.get_cache_lazy( z );
        if( ch == nullptr ) {
            continue;
        }
        for( const vehicle *const v : ch->vehicle_list ) {
            if( v == nullptr || !v->is_subtile() ||
                ( z != pos.z() && !v->has_multi_z_parts ) ) {
                continue;
            }
            const tripoint_rel_ms rel = pos - v->pos_bub( here );
            const subtile_world_tile_cell *const cell = v->find_world_tile_cell( rel );
            if( cell != nullptr && cell->tier == tile_occupancy_tier::fringe ) {
                sum_x += static_cast<double>( cell->nudge_x_100 ) / 100.0;
                sum_y += static_cast<double>( cell->nudge_y_100 ) / 100.0;
            }
        }
    }
    return { std::clamp( sum_x, -0.28, 0.28 ), std::clamp( sum_y, -0.28, 0.28 ) };
}

bool has_nearby_subtile_boundary( const map &here, const tripoint_bub_ms &from,
                                  const tripoint_bub_ms &to )
{
    if( from.z() != to.z() ) {
        return false;
    }
    const bool is_diag = from.x() != to.x() && from.y() != to.y();
    const std::vector<const vehicle *> nearby =
        ccb::internal::vehicle_subtile::collect_nearby_subtile_vehicles( here, from, to );
    for( const vehicle *const v : nearby ) {
        const tripoint_bub_ms orig = v->pos_bub( here );
        if( v->find_world_tile_cell( from - orig ) != nullptr ||
            v->find_world_tile_cell( to - orig ) != nullptr ) {
            return true;
        }
        if( is_diag ) {
            const tripoint_bub_ms c1( to.x(), from.y(), from.z() );
            const tripoint_bub_ms c2( from.x(), to.y(), from.z() );
            if( v->find_world_tile_cell( c1 - orig ) != nullptr ||
                v->find_world_tile_cell( c2 - orig ) != nullptr ) {
                return true;
            }
        }
    }
    return false;
}

} // namespace ccb::domains::vehicles::subtile
