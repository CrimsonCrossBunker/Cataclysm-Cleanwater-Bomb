#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <queue>
#include <unordered_set>
#include <utility>

#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle_topology_ops.h"

namespace
{

bool subtile_boxes_touch_2x( const point_rel_ms &ma, const point &sa, const int za,
                             const point_rel_ms &mb, const point &sb, const int zb )
{
    if( std::abs( za - zb ) > 1 ) {
        return false;
    }
    const int ax1 = 2 * ma.x() - sa.x;
    const int ax2 = 2 * ma.x() + sa.x;
    const int ay1 = 2 * ma.y() - sa.y;
    const int ay2 = 2 * ma.y() + sa.y;
    const int bx1 = 2 * mb.x() - sb.x;
    const int bx2 = 2 * mb.x() + sb.x;
    const int by1 = 2 * mb.y() - sb.y;
    const int by2 = 2 * mb.y() + sb.y;
    const point overlap( std::min( ax2, bx2 ) - std::max( ax1, bx1 ),
                         std::min( ay2, by2 ) - std::max( ay1, by1 ) );
    if( za != zb ) {
        return overlap.x > 0 && overlap.y > 0;
    }
    return ( overlap.x > 0 && overlap.y >= -1 ) || ( overlap.y > 0 && overlap.x >= -1 );
}

bool part_overlaps_other_vehicle( const vehicle &self, const vehicle_part &va,
                                   const ccb::domains::vehicles::subtile::obb_2d &box_a,
                                   const int za, const vehicle &other,
                                   const double cos_b, const double sin_b,
                                   const double base_bx, const double base_by )
{
    ( void )self;
    ( void )va;
    for( const vehicle_part &vb : other.parts ) {
        if( vb.removed || vb.is_fake ) {
            continue;
        }
        const vpart_info &vb_info = vb.info();
        if( vb_info.location != ccb::internal::vehicle_split::vpart_location_structure &&
            !vb_info.has_flag( VPFLAG_ROTOR ) ) {
            continue;
        }
        if( other.pos_abs().z() + vb.precalc[0].z() != za ) {
            continue;
        }
        const point eff_b = other.effective_sub_size( vb );
        const double hxb = other.is_subtile() ? std::max( 0.0625, eff_b.x / 16.0 ) : 0.49;
        const double hyb = other.is_subtile() ? std::max( 0.0625, eff_b.y / 16.0 ) : 0.49;
        const double cbx = base_bx + vb.world_offset[0].x;
        const double cby = base_by + vb.world_offset[0].y;
        if( std::abs( box_a.cx - cbx ) > 1.5 || std::abs( box_a.cy - cby ) > 1.5 ) {
            continue;
        }
        const ccb::domains::vehicles::subtile::obb_2d box_b {
            cbx, cby, cos_b, sin_b, -sin_b, cos_b, hxb, hyb
        };
        if( ccb::domains::vehicles::subtile::obbs_overlap( box_a, box_b ) ) {
            return true;
        }
    }
    return false;
}

} // namespace

namespace ccb::domains::vehicles::subtile
{

part_subtile_box local_part_box( const vehicle &veh, const vehicle_part &vp )
{
    const double inv_scale = 1.0 / std::max( 1, veh.grid_scale );
    const point sz = veh.effective_sub_size( vp );
    const double cx = static_cast<double>( vp.mount.x() ) * inv_scale;
    const double cy = static_cast<double>( vp.mount.y() ) * inv_scale;
    const double hx = veh.is_subtile() ? std::max( 0.0625, sz.x / 16.0 ) : 0.5;
    const double hy = veh.is_subtile() ? std::max( 0.0625, sz.y / 16.0 ) : 0.5;
    return part_subtile_box{ cx - hx, cx + hx, cy - hy, cy + hy };
}

obb_2d part_world_obb( const vehicle &veh, const map &/*here*/, const vehicle_part &vp,
                       const tripoint_rel_ms &dp_veh )
{
    const double cos_a = units::cos( veh.pivot_rotation[1] );
    const double sin_a = units::sin( veh.pivot_rotation[1] );
    const point eff_sz = veh.effective_sub_size( vp );
    return obb_2d{
        static_cast<double>( veh.pos_abs().x() + dp_veh.x() ) + vp.world_offset[1].x,
        static_cast<double>( veh.pos_abs().y() + dp_veh.y() ) + vp.world_offset[1].y,
        cos_a, sin_a, -sin_a, cos_a,
        std::max( 0.0625, static_cast<double>( eff_sz.x ) / 16.0 ),
        std::max( 0.0625, static_cast<double>( eff_sz.y ) / 16.0 )
    };
}

bool obbs_overlap( const obb_2d &a, const obb_2d &b )
{
    const double dx = b.cx - a.cx;
    const double dy = b.cy - a.cy;
    const std::array<std::pair<double, double>, 4> axes = { {
            { a.ux, a.uy }, { a.vx, a.vy }, { b.ux, b.uy }, { b.vx, b.vy }
        }
    };
    for( const auto &[ax, ay] : axes ) {
        const double dist = std::abs( dx * ax + dy * ay );
        const double ra = a.hx * std::abs( a.ux * ax + a.uy * ay ) +
                          a.hy * std::abs( a.vx * ax + a.vy * ay );
        const double rb = b.hx * std::abs( b.ux * ax + b.uy * ay ) +
                          b.hy * std::abs( b.vx * ax + b.vy * ay );
        if( dist > ra + rb ) {
            return false;
        }
    }
    return true;
}

bool obb_overlaps_tile( const obb_2d &box, const tripoint_abs_ms &tile )
{
    const obb_2d tile_box {
        static_cast<double>( tile.x() ), static_cast<double>( tile.y() ),
        1.0, 0.0, 0.0, 1.0, 0.48, 0.48
    };
    return obbs_overlap( box, tile_box );
}

bool subtile_overlaps_vehicle( const vehicle &self, const vehicle &other,
                               const tripoint_rel_ms &dp_this, const map &here )
{
    return self.subtile_overlaps_vehicle( other, dp_this, here );
}

bool subtile_overlaps_point( const vehicle &self, const tripoint_abs_ms &world_tile,
                             const tripoint_rel_ms &dp_this, int part_idx )
{
    return self.subtile_overlaps_point( world_tile, dp_this, part_idx );
}

void collect_collision_candidates( const vehicle &self, std::vector<int> &coll_candidates,
                                   bool &empty )
{
    coll_candidates.clear();
    if( !self.is_subtile() ) {
        for( int p = 0; p < self.part_count(); p++ ) {
            const vehicle_part &vp = self.parts.at( p );
            if( vp.removed || !vp.is_real_or_active_fake() ) {
                continue;
            }
            const vpart_info &info = vp.info();
            if( !vp.is_fake &&
                info.location != ccb::internal::vehicle_split::vpart_location_structure &&
                !info.has_flag( VPFLAG_ROTOR ) ) {
                continue;
            }
            empty = false;
            coll_candidates.push_back( p );
        }
        return;
    }

    std::map<tripoint_abs_ms, int> best_per_tile;
    for( int p = 0; p < self.part_count(); p++ ) {
        const vehicle_part &vp = self.parts.at( p );
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        const vpart_info &info = vp.info();
        if( info.location != ccb::internal::vehicle_split::vpart_location_structure &&
            !info.has_flag( VPFLAG_ROTOR ) ) {
            continue;
        }
        empty = false;
        const tripoint_abs_ms dsp = vp.next_pos;
        if( info.has_flag( VPFLAG_ROTOR ) ) {
            coll_candidates.push_back( p );
            continue;
        }
        const tripoint_rel_ms dp = dsp - self.pos_abs() - vp.precalc[1];
        if( !self.subtile_overlaps_point( dsp, dp, p ) ) {
            continue;
        }
        const auto it = best_per_tile.find( dsp );
        if( it == best_per_tile.end() ) {
            best_per_tile.emplace( dsp, p );
            continue;
        }
        const int prev_p = it->second;
        const int cur_score = self.effective_part_hardness( p ) +
                              ( self.part_with_feature( p, VPFLAG_ARMOR, true ) >= 0 ? 500 : 0 ) +
                              ( info.has_flag( "PROTRUSION" ) ? 200 : 0 );
        const int prev_score = self.effective_part_hardness( prev_p ) +
                               ( self.part_with_feature( prev_p, VPFLAG_ARMOR, true ) >= 0 ? 500 : 0 ) +
                               ( self.parts.at( prev_p ).info().has_flag( "PROTRUSION" ) ? 200 : 0 );
        if( cur_score > prev_score ) {
            it->second = p;
        }
    }
    for( const auto &[dsp, idx] : best_per_tile ) {
        ( void )dsp;
        coll_candidates.push_back( idx );
    }
}

} // namespace ccb::domains::vehicles::subtile

bool vehicle::sub_footprints_touch( const vehicle_part &a, const vehicle_part &b ) const
{
    if( !is_subtile() ) {
        return std::abs( a.mount.x() - b.mount.x() ) +
               std::abs( a.mount.y() - b.mount.y() ) +
               std::abs( a.mount_level - b.mount_level ) <= 1;
    }
    return subtile_boxes_touch_2x( a.mount, effective_sub_size( a ), a.mount_level,
                                   b.mount, effective_sub_size( b ), b.mount_level );
}

bool vehicle::has_adjacent_structure( const tripoint_rel_ms &dp, const vpart_info &vpi ) const
{
    if( !is_subtile() ) {
        if( ccb::domains::vehicles::topology::has_structural_part( *this, dp ) ) {
            return true;
        }
        for( const tripoint &offset : ccb::internal::vehicle_split::vehicle_structure_neighbors ) {
            if( ccb::domains::vehicles::topology::has_structural_part( *this, dp + offset ) ) {
                return true;
            }
        }
        return false;
    }
    const point target_sz = effective_sub_size( dp.xy(), vpi, std::string{}, dp.z() );
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake || vp.has_flag( vp_flag::carried_flag ) ||
            vp.info().location != ccb::internal::vehicle_split::vpart_location_structure ||
            vp.info().has_flag( "PROTRUSION" ) ) {
            continue;
        }
        if( subtile_boxes_touch_2x( dp.xy(), target_sz, dp.z(),
                                    vp.mount, effective_sub_size( vp ), vp.mount_level ) ) {
            return true;
        }
    }
    return false;
}

bool vehicle::subtile_overlaps_point( const tripoint_abs_ms &world_tile,
                                      const tripoint_rel_ms &dp_this, int part_idx ) const
{
    if( !is_subtile() ) {
        return true;
    }
    if( part_idx < 0 || part_idx >= static_cast<int>( parts.size() ) ) {
        return false;
    }
    const vehicle_part &vp = parts[part_idx];
    if( vp.removed || pos_abs().z() + dp_this.z() + vp.precalc[1].z() != world_tile.z() ) {
        return false;
    }
    const double cos_a = units::cos( pivot_rotation[1] );
    const double sin_a = units::sin( pivot_rotation[1] );
    const point eff_sz = effective_sub_size( vp );
    const ccb::domains::vehicles::subtile::obb_2d box {
        static_cast<double>( pos_abs().x() + dp_this.x() ) + vp.world_offset[1].x,
        static_cast<double>( pos_abs().y() + dp_this.y() ) + vp.world_offset[1].y,
        cos_a, sin_a, -sin_a, cos_a,
        std::max( 0.0625, static_cast<double>( eff_sz.x ) / 16.0 ),
        std::max( 0.0625, static_cast<double>( eff_sz.y ) / 16.0 )
    };
    return ccb::domains::vehicles::subtile::obb_overlaps_tile( box, world_tile );
}

bool vehicle::subtile_overlaps_vehicle( const vehicle &other, const tripoint_rel_ms &dp_this,
                                        const map &/*here*/ ) const
{
    if( !is_subtile() && !other.is_subtile() ) {
        return true;
    }
    const double cos_a = units::cos( pivot_rotation[1] );
    const double sin_a = units::sin( pivot_rotation[1] );
    const double cos_b = units::cos( other.pivot_rotation[0] );
    const double sin_b = units::sin( other.pivot_rotation[0] );
    const double base_ax = static_cast<double>( pos_abs().x() + dp_this.x() );
    const double base_ay = static_cast<double>( pos_abs().y() + dp_this.y() );
    const double base_bx = static_cast<double>( other.pos_abs().x() );
    const double base_by = static_cast<double>( other.pos_abs().y() );

    for( const vehicle_part &va : parts ) {
        if( va.removed || va.is_fake ) {
            continue;
        }
        const vpart_info &va_info = va.info();
        if( va_info.location != ccb::internal::vehicle_split::vpart_location_structure &&
            !va_info.has_flag( VPFLAG_ROTOR ) ) {
            continue;
        }
        const point eff_a = effective_sub_size( va );
        const ccb::domains::vehicles::subtile::obb_2d box_a {
            base_ax + va.world_offset[1].x,
            base_ay + va.world_offset[1].y,
            cos_a, sin_a, -sin_a, cos_a,
            is_subtile() ? std::max( 0.0625, eff_a.x / 16.0 ) : 0.49,
            is_subtile() ? std::max( 0.0625, eff_a.y / 16.0 ) : 0.49
        };
        const int za = pos_abs().z() + dp_this.z() + va.precalc[1].z();
        if( part_overlaps_other_vehicle( *this, va, box_a, za, other, cos_b, sin_b, base_bx, base_by ) ) {
            return true;
        }
    }
    return false;
}

namespace
{

bool is_subtile_struct_node( const vehicle_part &vp )
{
    return !vp.removed && !vp.is_fake &&
           !vp.has_flag( vp_flag::carried_flag ) &&
           vp.info().location == ccb::internal::vehicle_split::vpart_location_structure &&
           !vp.info().has_flag( "PROTRUSION" );
}

std::vector<int> trace_subtile_component( const vehicle &self, const int root_part,
        const std::set<int> &exclude, std::unordered_set<int> &checked_parts )
{
    std::queue<int> pending;
    std::set<tripoint_rel_ms> queued_mounts;
    std::vector<int> component;
    queued_mounts.insert( self.parts[root_part].mount_pos3() );
    pending.push( root_part );
    while( !pending.empty() ) {
        const int cur = pending.front();
        pending.pop();
        for( const int p : self.parts_at_relative( self.parts[cur].mount_pos3(), true ) ) {
            if( !self.parts[p].removed && exclude.count( p ) == 0 && checked_parts.count( p ) == 0 ) {
                checked_parts.insert( p );
                component.push_back( p );
            }
        }
        checked_parts.insert( cur );
        for( int p = 0; p < static_cast<int>( self.parts.size() ); ++p ) {
            const vehicle_part &vp_n = self.parts[p];
            if( exclude.count( p ) > 0 || checked_parts.count( p ) > 0 || !is_subtile_struct_node( vp_n ) ) {
                continue;
            }
            const tripoint_rel_ms dp = vp_n.mount_pos3();
            if( queued_mounts.count( dp ) == 0 && self.sub_footprints_touch( self.parts[cur], vp_n ) ) {
                queued_mounts.insert( dp );
                pending.push( p );
            }
        }
    }
    return component;
}

} // namespace

namespace ccb::domains::vehicles::subtile
{

bool is_subtile_structure_connected( const vehicle &self, const vehicle_part &to,
                                     const vehicle_part &from, const vehicle_part &excluded )
{
    const tripoint_rel_ms excluded_pos = excluded.mount_pos3();
    const tripoint_rel_ms target = to.mount_pos3();
    std::vector<const vehicle_part *> structs;
    for( const vehicle_part &vp : self.parts ) {
        if( vp.mount_pos3() != excluded_pos && is_subtile_struct_node( vp ) ) {
            structs.push_back( &vp );
        }
    }
    std::queue<const vehicle_part *> pending;
    std::unordered_set<tripoint_rel_ms> visited;
    pending.push( &from );
    visited.insert( from.mount_pos3() );
    while( !pending.empty() ) {
        const vehicle_part *cur = pending.front();
        pending.pop();
        for( const vehicle_part *cand : structs ) {
            const tripoint_rel_ms next = cand->mount_pos3();
            if( visited.count( next ) > 0 || !self.sub_footprints_touch( *cur, *cand ) ) {
                continue;
            }
            if( next == target ) {
                return true;
            }
            visited.insert( next );
            pending.push( cand );
        }
    }
    return false;
}

std::vector<std::vector<int>> find_subtile_split_components( const vehicle &self,
        const std::set<int> &exclude )
{
    std::vector<std::vector<int>> components;
    std::unordered_set<int> checked_parts;
    for( int i = 0; i < static_cast<int>( self.parts.size() ); ++i ) {
        const vehicle_part &vp = self.parts[i];
        if( vp.removed || vp.is_fake || exclude.count( i ) > 0 || checked_parts.count( i ) > 0 ||
            vp.info().location != ccb::internal::vehicle_split::vpart_location_structure ||
            vp.info().has_flag( "PROTRUSION" ) ) {
            continue;
        }
        std::vector<int> comp = trace_subtile_component( self, i, exclude, checked_parts );
        if( !comp.empty() ) {
            components.push_back( std::move( comp ) );
        }
    }
    if( components.size() <= 1 ) {
        return {};
    }
    // Keep the largest connected component on self; detach only smaller fragments.
    std::size_t keep_idx = 0;
    for( std::size_t i = 1; i < components.size(); ++i ) {
        if( components[i].size() > components[keep_idx].size() ||
            ( components[i].size() == components[keep_idx].size() &&
              components[i].front() < components[keep_idx].front() ) ) {
            keep_idx = i;
        }
    }
    components.erase( components.begin() + static_cast<std::ptrdiff_t>( keep_idx ) );
    return components;
}

} // namespace ccb::domains::vehicles::subtile
