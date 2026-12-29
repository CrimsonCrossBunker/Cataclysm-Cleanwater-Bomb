#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/map/map.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vpart_position.h"

namespace
{

const fault_id fault_broken_window( "fault_broken_window" );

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
                               double &t_hit, double min_t = 0.05, double max_t = 0.95 )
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

bool is_openable_door_part( const vpart_info &vpi )
{
    return vpi.has_flag( VPFLAG_OPENABLE ) && !vpi.has_flag( "CABIN_WINDOW" ) &&
           !vpi.has_flag( "ENGINE_HOOD" );
}

constexpr double subtile_walk_clearance = 0.125;

double interior_walk_clearance( double fx, double fy, double tx, double ty,
                                double ox, double oy, double hx, double hy )
{
    const auto gap = [&]( double x, double y ) {
        return std::max( { std::abs( x - ox ) - hx, std::abs( y - oy ) - hy, 0.0 } );
    };
    return std::max( 0.0, std::min( { subtile_walk_clearance, gap( fx, fy ), gap( tx, ty ) } ) - 1e-6 );
}

struct ray_obstacle_result {
    bool solid = false;
    int solid_blocker = -1;
    double solid_t = 1e9;
    int door_blocker = -1;
    double door_t = 1e9;
};

ray_obstacle_result trace_move_ray( const vehicle &veh, int skip_from, int skip_cand,
                                    int level, double fx, double fy, double tx, double ty,
                                    double scale, bool treat_boardable_as_clear,
                                    double legacy_pad, int initial_door, double initial_t )
{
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
        const bool is_door = is_openable_door_part( ovpi );
        const bool is_wall = ovpi.has_flag( VPFLAG_OBSTACLE );
        if( ( treat_boardable_as_clear && !is_wall ) || ( !treat_boardable_as_clear && !is_door &&
                !is_wall ) ) {
            continue;
        }
        if( is_door && ovp.open ) {
            continue;
        }
        if( treat_boardable_as_clear && ovpi.has_flag( VPFLAG_BOARDABLE ) && !is_door &&
            ( ovp.mount == veh.parts[skip_from].mount || ovp.mount == veh.parts[skip_cand].mount ) ) {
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
                res.door_t = t_hit;
            }
        } else if( treat_boardable_as_clear || !ovpi.has_flag( VPFLAG_BOARDABLE ) ) {
            res.solid = true;
            if( t_hit < res.solid_t ) {
                res.solid_t = t_hit;
                res.solid_blocker = obs_idx;
            }
            if( treat_boardable_as_clear ) {
                return res;
            }
        }
    }
    return res;
}

int find_vehicle_blocker_one_way( const vehicle &veh, const map &here,
                                  const tripoint_bub_ms &from, const tripoint_bub_ms &to,
                                  const Creature *target, tripoint_bub_ms &out_blocker_pos )
{
    const tripoint_bub_ms origin_bub = veh.pos_bub( here );
    const tripoint_rel_ms to_rel = to - origin_bub;
    if( !veh.is_subtile() ) {
        for( const int idx : veh.parts_at_relative( to_rel, true, false ) ) {
            const vehicle_part &vp = veh.parts[idx];
            if( vp.removed || vp.is_fake || vp.is_broken() ||
                !vp.info().has_flag( VPFLAG_OBSTACLE ) ) {
                continue;
            }
            const bool blocked_door = is_openable_door_part( vp.info() ) && !vp.open &&
                                      !ccb::domains::vehicles::subtile::door_allows_melee_reach_through( veh, idx );
            if( blocked_door || ( !is_openable_door_part( vp.info() ) &&
                                  !vp.info().has_flag( VPFLAG_BOARDABLE ) ) ) {
                out_blocker_pos = to;
                return idx;
            }
        }
        return -1;
    }
    const double scale = static_cast<double>( std::max( 1, veh.grid_scale ) );
    const double ax = static_cast<double>( veh.pivot_anchor[0].x() ) / scale;
    const double ay = static_cast<double>( veh.pivot_anchor[0].y() ) / scale;
    const auto [fx, fy] = world_dir_to_local( veh.pivot_rotation[0], from.xy() - origin_bub.xy() );
    const Character *const ch = target != nullptr ? target->as_character() : nullptr;
    const int seat = ch != nullptr ? veh.find_passenger_part( *ch ) : -1;
    const auto [tx, ty] = world_dir_to_local( veh.pivot_rotation[0], to.xy() - origin_bub.xy() );
    const bool use_seat = seat >= 0 && veh.parts[seat].precalc[0] == to_rel;
    const double to_lx = use_seat ? veh.parts[seat].mount.x() / scale : tx + ax;
    const double to_ly = use_seat ? veh.parts[seat].mount.y() / scale : ty + ay;
    const ray_obstacle_result ray = trace_move_ray( veh, -1, -1, to_rel.z(), fx + ax, fy + ay,
                                    to_lx, to_ly, scale, false, 0.53, -1, 1e9 );
    int hit = -1;
    if( ray.door_blocker >= 0 &&
        !ccb::domains::vehicles::subtile::door_allows_melee_reach_through( veh, ray.door_blocker ) &&
        ( !ray.solid || ray.door_t <= ray.solid_t ) ) {
        hit = ray.door_blocker;
    } else if( ray.solid ) {
        hit = ray.solid_blocker;
    }
    if( hit >= 0 ) {
        out_blocker_pos = veh.bub_part_pos( here, hit );
    }
    return hit;
}

bool is_corner_solid_for_melee( const map &here, const tripoint_bub_ms &p )
{
    if( const optional_vpart_position vp = here.veh_at( p ) ) {
        if( const std::optional<vpart_reference> obs = vp.obstacle_at_part() ) {
            if( !is_openable_door_part( obs->info() ) ) {
                return true;
            }
            return !ccb::domains::vehicles::subtile::door_allows_melee_reach_through(
                       vp->vehicle(), obs->part_index() );
        }
    }
    return !here.passable_ter_furn( p ) && !here.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE, p );
}

} // namespace

namespace ccb::domains::vehicles::subtile
{

int find_vehicle_melee_blocker( const map &here, const tripoint_bub_ms &from,
                                const tripoint_bub_ms &to, const Creature *target,
                                tripoint_bub_ms &out_blocker_pos )
{
    out_blocker_pos = to;
    if( from == to || from.z() != to.z() ) {
        return -1;
    }
    const optional_vpart_position vp_to = here.veh_at( to );
    const optional_vpart_position vp_from = here.veh_at( from );
    if( vp_to ) {
        const int hit = find_vehicle_blocker_one_way( vp_to->vehicle(), here, from, to,
                        target, out_blocker_pos );
        if( hit >= 0 ) {
            return hit;
        }
    }
    if( vp_from && ( !vp_to || &vp_from->vehicle() != &vp_to->vehicle() ) ) {
        const int hit = find_vehicle_blocker_one_way( vp_from->vehicle(), here, to, from,
                        nullptr, out_blocker_pos );
        if( hit >= 0 ) {
            return hit;
        }
    }
    if( std::abs( from.x() - to.x() ) == 1 && std::abs( from.y() - to.y() ) == 1 ) {
        const tripoint_bub_ms c1( to.x(), from.y(), from.z() );
        const tripoint_bub_ms c2( from.x(), to.y(), from.z() );
        if( ( here.veh_at( c1 ) || here.veh_at( c2 ) ) &&
            is_corner_solid_for_melee( here, c1 ) && is_corner_solid_for_melee( here, c2 ) ) {
            out_blocker_pos = here.veh_at( c1 ) ? c1 : c2;
            return 0;
        }
    }
    return -1;
}

bool is_melee_blocked_by_vehicle( const map &here, const tripoint_bub_ms &from,
                                  const tripoint_bub_ms &to, const Creature *target )
{
    tripoint_bub_ms blocker_pos;
    return find_vehicle_melee_blocker( here, from, to, target, blocker_pos ) >= 0;
}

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
            !vp.info().has_flag( "WINDOW" ) ) {
            continue;
        }
        bool door_open = false;
        for( int at : parts_at_relative( vp.mount_pos3(), true, false ) ) {
            const vehicle_part &door = parts[at];
            if( door.info().has_flag( "DOOR" ) && !door.info().has_flag( "CABIN_WINDOW" ) && door.open ) {
                door_open = true;
                break;
            }
        }
        if( door_open ) {
            continue;
        }
        const point size = effective_sub_size( vp );
        double at = 0;
        if( segment_hits_subtile_box( fx, fy, tx, ty,
                                      vp.mount.x() / scale, vp.mount.y() / scale,
                                      is_subtile() ? std::max( 0.03, size.x / ( 2.0 * scale ) ) : 0.45,
                                      is_subtile() ? std::max( 0.03, size.y / ( 2.0 * scale ) ) : 0.45,
                                      at, 0.0, 1.0 ) ) {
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
        const bool is_door = is_openable_door_part( vpi );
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
        const ray_obstacle_result ray = trace_move_ray(
                                            *this, from_part, idx, from_vp.mount_level, fx, fy, sx, sy, scale, true,
                                            0.45, cand_closed_door ? idx : -1, cand_closed_door ? 1.0 : 1e9 );
        if( ray.solid ) {
            continue;
        }
        double score = dot - 0.35 * dist - ( cand.has_flag( vp_flag::passenger_flag ) ? 0.12 : 0.0 );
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
    blocked_solid = false;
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
    const double fx = static_cast<double>( from_vp.mount.x() ) / scale;
    const double fy = static_cast<double>( from_vp.mount.y() ) / scale;
    const double tx = fx + ( lx_raw / dir_len ) * 1.4;
    const double ty = fy + ( ly_raw / dir_len ) * 1.4;

    int closest_closed_door = -1;
    double closest_closed_t = 1e9;
    bool hit_solid_wall = false;
    double solid_t = 1e9;
    for( int idx = 0; idx < static_cast<int>( parts.size() ); ++idx ) {
        const vehicle_part &vp = parts[idx];
        if( vp.removed || vp.is_fake || vp.is_broken() || vp.mount_level != from_vp.mount_level ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        const bool is_door = is_openable_door_part( vpi );
        const bool is_wall = vpi.has_flag( VPFLAG_OBSTACLE );
        if( ( !is_door && !is_wall ) || ( is_door && vp.open ) ) {
            continue;
        }
        const double ox = static_cast<double>( vp.mount.x() ) / scale;
        const double oy = static_cast<double>( vp.mount.y() ) / scale;
        const point eff_sz = effective_sub_size( vp );
        const double hx = eff_sz.x / ( 2.0 * scale );
        const double hy = eff_sz.y / ( 2.0 * scale );
        const double clearance = interior_walk_clearance( fx, fy, tx, ty, ox, oy, hx, hy );
        const double ohx = is_subtile() ? hx + clearance : 0.53;
        const double ohy = is_subtile() ? hy + clearance : 0.53;
        double t_hit = 0.0;
        if( !segment_hits_subtile_box( fx, fy, tx, ty, ox, oy, ohx, ohy, t_hit, 0.0, 1.0 ) ) {
            continue;
        }
        if( is_door && t_hit < closest_closed_t ) {
            closest_closed_t = t_hit;
            closest_closed_door = idx;
        } else if( !is_door && !vpi.has_flag( VPFLAG_BOARDABLE ) && t_hit < solid_t ) {
            solid_t = t_hit;
            hit_solid_wall = true;
        }
    }
    if( closest_closed_door >= 0 && closest_closed_t <= solid_t ) {
        return closest_closed_door;
    }
    blocked_solid = hit_solid_wall;
    return -1;
}

int vehicle::find_entry_seat_and_door( const tripoint_bub_ms &from_outside, const map &here,
                                       const tripoint_bub_ms &target_tile,
                                       int &blocking_door_part, bool &blocked_solid ) const
{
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
        const bool is_door = is_openable_door_part( vpi );
        const bool cand_closed_door = vpi.has_flag( VPFLAG_OBSTACLE ) && is_door && !cand.open;
        if( vpi.has_flag( VPFLAG_OBSTACLE ) && !is_door ) {
            continue;
        }
        const double sx = static_cast<double>( cand.mount.x() ) / scale;
        const double sy = static_cast<double>( cand.mount.y() ) / scale;
        const double dist_from = std::hypot( sx - from_lx, sy - from_ly );
        const ray_obstacle_result ray = trace_move_ray(
                                            *this, -1, idx, target_level, from_lx, from_ly, sx, sy, scale, false,
                                            0.53, cand_closed_door ? idx : -1, cand_closed_door ? 1.0 : 1e9 );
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
    const double scale = static_cast<double>( std::max( 1, grid_scale ) );
    const int passenger_part = find_passenger_part( who );
    const auto [lx_raw, ly_raw] = world_dir_to_local( pivot_rotation[0], world_dir );
    const double dir_len = std::hypot( lx_raw, ly_raw );

    double ref_x = 0.0;
    double ref_y = 0.0;
    int ref_level = 0;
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
    }

    int best_part = -1;
    double best_score = -1e9;
    const double max_dist = passenger_part >= 0 ? 1.35 : 1.45;
    for( int idx = 0; idx < static_cast<int>( parts.size() ); ++idx ) {
        const vehicle_part &vp = parts[idx];
        if( vp.removed || vp.is_fake || !vp.is_available() || vp.mount_level != ref_level ||
            !is_openable_door_part( vp.info() ) ||
            ( want_open ? ( vp.open != 0 ) : ( vp.open == 0 ) ) ) {
            continue;
        }
        const double dx = static_cast<double>( vp.mount.x() ) / scale - ref_x;
        const double dy = static_cast<double>( vp.mount.y() ) / scale - ref_y;
        const double dist = std::hypot( dx, dy );
        if( dist > max_dist ) {
            continue;
        }
        double score = -dist;
        if( dir_len >= 1e-4 && dist >= 0.05 ) {
            const double dot = ( dx * ( lx_raw / dir_len ) + dy * ( ly_raw / dir_len ) ) / dist;
            if( dot < ( passenger_part >= 0 ? 0.60 : 0.55 ) ) {
                continue;
            }
            score += dot * 2.0;
        }
        if( score > best_score ) {
            best_score = score;
            best_part = idx;
        }
    }
    return best_part;
}
