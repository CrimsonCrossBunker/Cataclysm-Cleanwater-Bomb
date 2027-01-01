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

#include "domains/creatures/creature_tracker.h"
#include "domains/map/map.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/mapdata.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_types.h"
#include "domains/vehicles/vpart_position.h"
#include "sim/world/world_runtime.h"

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

struct deck_collision_data {
    int mount_level = 0;
    int precalc_z = 0;
    std::vector<int> hull_parts;
    std::vector<int> struct_parts;
};

int part_collision_score( const vehicle &veh, const int part_idx )
{
    const vehicle_part &vp = veh.parts.at( part_idx );
    return veh.effective_part_hardness( part_idx ) +
           ( veh.part_with_feature( part_idx, VPFLAG_ARMOR, true ) >= 0 ? 500 : 0 ) +
           ( vp.info().has_flag( "PROTRUSION" ) ? 200 : 0 );
}

std::optional<ccb::domains::vehicles::subtile::obb_2d> compute_deck_hull_obb(
    const vehicle &veh, const int idir, const tripoint_rel_ms &dp, const int mount_level )
{
    const double inv_scale = 1.0 / std::max( 1, veh.grid_scale );
    double min_x = HUGE_VAL;
    double max_x = -HUGE_VAL;
    double min_y = HUGE_VAL;
    double max_y = -HUGE_VAL;
    bool found = false;
    for( const vehicle_part &vp : veh.parts ) {
        if( vp.removed || vp.is_fake || vp.mount_level != mount_level ||
            vp.info().has_flag( VPFLAG_ROTOR ) ) {
            continue;
        }
        const point eff_sz = veh.effective_sub_size( vp );
        const double cx = static_cast<double>( vp.mount.x() ) * inv_scale;
        const double cy = static_cast<double>( vp.mount.y() ) * inv_scale;
        const double hx = 0.5 * std::max( 1, eff_sz.x ) * inv_scale;
        const double hy = 0.5 * std::max( 1, eff_sz.y ) * inv_scale;
        min_x = std::min( min_x, cx - hx );
        max_x = std::max( max_x, cx + hx );
        min_y = std::min( min_y, cy - hy );
        max_y = std::max( max_y, cy + hy );
        found = true;
    }
    if( !found ) {
        return std::nullopt;
    }
    const double local_cx = 0.5 * ( min_x + max_x ) -
                            static_cast<double>( veh.pivot_anchor[idir].x() ) * inv_scale;
    const double local_cy = 0.5 * ( min_y + max_y ) -
                            static_cast<double>( veh.pivot_anchor[idir].y() ) * inv_scale;
    const double cos_a = units::cos( veh.pivot_rotation[idir] );
    const double sin_a = units::sin( veh.pivot_rotation[idir] );
    return ccb::domains::vehicles::subtile::obb_2d {
        static_cast<double>( veh.pos_abs().x() + dp.x() ) + local_cx *cos_a - local_cy * sin_a,
        static_cast<double>( veh.pos_abs().y() + dp.y() ) + local_cx *sin_a + local_cy * cos_a,
        cos_a, sin_a, -sin_a, cos_a,
        0.5 * ( max_x - min_x ),
        0.5 * ( max_y - min_y )
    };
}

int choose_nearest_part( const vehicle &veh, const std::vector<int> &candidates,
                         const int idir, const tripoint_rel_ms &dp,
                         const double target_x, const double target_y )
{
    const double base_x = static_cast<double>( veh.pos_abs().x() + dp.x() );
    const double base_y = static_cast<double>( veh.pos_abs().y() + dp.y() );
    int best_idx = candidates.front();
    double best_dist_sq = HUGE_VAL;
    int best_score = -1;
    for( const int idx : candidates ) {
        const vehicle_part &vp = veh.parts.at( idx );
        const double dx = base_x + vp.world_offset[idir].x - target_x;
        const double dy = base_y + vp.world_offset[idir].y - target_y;
        const double dist_sq = dx * dx + dy * dy;
        const int score = part_collision_score( veh, idx );
        if( dist_sq + 0.05 < best_dist_sq ||
            ( std::abs( dist_sq - best_dist_sq ) <= 0.05 && score > best_score ) ) {
            best_dist_sq = dist_sq;
            best_score = score;
            best_idx = idx;
        }
    }
    return best_idx;
}

std::vector<deck_collision_data> collect_hull_decks( const vehicle &veh, const int idir,
        std::vector<int> *rotor_parts, bool &empty )
{
    std::map<int, deck_collision_data> by_level;
    for( int p = 0; p < veh.part_count(); ++p ) {
        const vehicle_part &vp = veh.parts.at( p );
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        empty = false;
        const vpart_info &info = vp.info();
        if( info.has_flag( VPFLAG_ROTOR ) ) {
            if( rotor_parts != nullptr ) {
                rotor_parts->push_back( p );
            }
            continue;
        }
        deck_collision_data &deck = by_level[vp.mount_level];
        if( deck.hull_parts.empty() ) {
            deck.mount_level = vp.mount_level;
            deck.precalc_z = vp.precalc[idir].z();
        }
        deck.hull_parts.push_back( p );
        if( info.location == ccb::internal::vehicle_split::vpart_location_structure ) {
            deck.struct_parts.push_back( p );
        }
    }
    std::vector<deck_collision_data> decks;
    decks.reserve( by_level.size() );
    for( auto &[level, data] : by_level ) {
        ( void )level;
        decks.push_back( std::move( data ) );
    }
    return decks;
}

struct part_obb_entry {
    int part_idx = -1;
    bool is_structure = false;
    ccb::domains::vehicles::subtile::obb_2d obb;
};

std::vector<part_obb_entry> build_deck_part_obbs( const vehicle &veh, const int idir,
        const tripoint_rel_ms &dp, const deck_collision_data &deck )
{
    std::vector<part_obb_entry> result;
    result.reserve( deck.hull_parts.size() );
    const double inv_scale = 1.0 / std::max( 1, veh.grid_scale );
    const double cos_a = units::cos( veh.pivot_rotation[idir] );
    const double sin_a = units::sin( veh.pivot_rotation[idir] );
    const double base_x = static_cast<double>( veh.pos_abs().x() + dp.x() );
    const double base_y = static_cast<double>( veh.pos_abs().y() + dp.y() );
    for( const int p : deck.hull_parts ) {
        const vehicle_part &vp = veh.parts.at( p );
        const point eff_sz = veh.effective_sub_size( vp );
        const double hx = std::max( 0.0625, 0.5 * std::max( 1, eff_sz.x ) * inv_scale );
        const double hy = std::max( 0.0625, 0.5 * std::max( 1, eff_sz.y ) * inv_scale );
        const bool is_struct =
            vp.info().location == ccb::internal::vehicle_split::vpart_location_structure;
        result.push_back( part_obb_entry{ p, is_struct, {
                base_x + vp.world_offset[idir].x, base_y + vp.world_offset[idir].y,
                cos_a, sin_a, -sin_a, cos_a, hx, hy
            }
        } );
    }
    return result;
}

bool deck_parts_overlap_other( const ccb::domains::vehicles::subtile::obb_2d &box_a,
                               const ccb::domains::vehicles::subtile::obb_2d &box_b,
                               const std::vector<part_obb_entry> &other_parts,
                               const std::vector<part_obb_entry> *self_part_obbs )
{
    if( self_part_obbs == nullptr || self_part_obbs->empty() ) {
        for( const part_obb_entry &eb : other_parts ) {
            if( ccb::domains::vehicles::subtile::obbs_overlap( box_a, eb.obb ) ) {
                return true;
            }
        }
        return false;
    }
    for( const part_obb_entry &ea : *self_part_obbs ) {
        if( !ccb::domains::vehicles::subtile::obbs_overlap( ea.obb, box_b ) ) {
            continue;
        }
        for( const part_obb_entry &eb : other_parts ) {
            if( ccb::domains::vehicles::subtile::obbs_overlap( ea.obb, eb.obb ) ) {
                return true;
            }
        }
    }
    return false;
}

bool box_overlaps_other_vehicle( const ccb::domains::vehicles::subtile::obb_2d &box_a,
                                 const int za, const vehicle &other,
                                 const std::vector<part_obb_entry> *self_part_obbs = nullptr )
{
    if( other.is_subtile() ) {
        bool other_empty = true;
        const std::vector<deck_collision_data> other_decks = collect_hull_decks( other, 0, nullptr,
                other_empty );
        for( const deck_collision_data &deck_b : other_decks ) {
            if( other.pos_abs().z() + deck_b.precalc_z != za ) {
                continue;
            }
            const auto box_b = compute_deck_hull_obb( other, 0, tripoint_rel_ms::zero, deck_b.mount_level );
            if( !box_b || !ccb::domains::vehicles::subtile::obbs_overlap( box_a, *box_b ) ) {
                continue;
            }
            const std::vector<part_obb_entry> other_parts =
                build_deck_part_obbs( other, 0, tripoint_rel_ms::zero, deck_b );
            if( deck_parts_overlap_other( box_a, *box_b, other_parts, self_part_obbs ) ) {
                return true;
            }
        }
        return false;
    }
    const double base_bx = static_cast<double>( other.pos_abs().x() );
    const double base_by = static_cast<double>( other.pos_abs().y() );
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
        const ccb::domains::vehicles::subtile::obb_2d box_b {
            base_bx + vb.world_offset[0].x,
            base_by + vb.world_offset[0].y,
            1.0, 0.0, 0.0, 1.0, 0.48, 0.48
        };
        if( ccb::domains::vehicles::subtile::obbs_overlap( box_a, box_b ) ) {
            return true;
        }
    }
    return false;
}

bool rotors_overlap_other_vehicle( const vehicle &self, const tripoint_rel_ms &dp_this,
                                   const vehicle &other )
{
    const double cos_a = units::cos( self.pivot_rotation[1] );
    const double sin_a = units::sin( self.pivot_rotation[1] );
    const double base_ax = static_cast<double>( self.pos_abs().x() + dp_this.x() );
    const double base_ay = static_cast<double>( self.pos_abs().y() + dp_this.y() );
    for( const vehicle_part &va : self.parts ) {
        if( va.removed || va.is_fake || !va.info().has_flag( VPFLAG_ROTOR ) ) {
            continue;
        }
        const point eff_a = self.effective_sub_size( va );
        const ccb::domains::vehicles::subtile::obb_2d box_a {
            base_ax + va.world_offset[1].x,
            base_ay + va.world_offset[1].y,
            cos_a, sin_a, -sin_a, cos_a,
            self.is_subtile() ? std::max( 0.0625, eff_a.x / 16.0 ) : 0.48,
            self.is_subtile() ? std::max( 0.0625, eff_a.y / 16.0 ) : 0.48
        };
        const int za = self.pos_abs().z() + dp_this.z() + va.precalc[1].z();
        if( box_overlaps_other_vehicle( box_a, za, other ) ) {
            return true;
        }
    }
    return false;
}

int choose_other_vehicle_part( const vehicle &other, const int world_z,
                               const double target_x, const double target_y )
{
    if( other.is_subtile() ) {
        bool other_empty = true;
        for( const deck_collision_data &deck : collect_hull_decks( other, 0, nullptr, other_empty ) ) {
            if( other.pos_abs().z() + deck.precalc_z != world_z ) {
                continue;
            }
            const auto &cands = deck.struct_parts.empty() ? deck.hull_parts : deck.struct_parts;
            return choose_nearest_part( other, cands, 0, tripoint_rel_ms::zero, target_x, target_y );
        }
    }
    std::vector<int> fallback;
    for( int p = 0; p < other.part_count(); ++p ) {
        const vehicle_part &vp = other.parts.at( p );
        if( !vp.removed && !vp.is_fake && other.pos_abs().z() + vp.precalc[0].z() == world_z ) {
            fallback.push_back( p );
        }
    }
    return fallback.empty() ? 0 :
           choose_nearest_part( other, fallback, 0, tripoint_rel_ms::zero, target_x, target_y );
}

bool obb_overlaps_circle( const ccb::domains::vehicles::subtile::obb_2d &box,
                          const double cx, const double cy, const double radius )
{
    const double dx = cx - box.cx;
    const double dy = cy - box.cy;
    const double du = dx * box.ux + dy * box.uy;
    const double dv = dx * box.vx + dy * box.vy;
    const double ex = du - std::clamp( du, -box.hx, box.hx );
    const double ey = dv - std::clamp( dv, -box.hy, box.hy );
    return ex * ex + ey * ey <= radius * radius;
}

std::optional<double> layer_circle_radius( const map_data_common_t &data )
{
    if( data.coverage <= 0 || data.coverage >= 85 ||
        data.connect_groups.any() || data.connect_to_groups.any() ||
        data.has_flag( ter_furn_flag::TFLAG_WALL ) ||
        data.has_flag( ter_furn_flag::TFLAG_AUTO_WALL_SYMBOL ) ||
        data.has_flag( ter_furn_flag::TFLAG_DOOR ) ||
        data.has_flag( ter_furn_flag::TFLAG_WINDOW ) ) {
        return std::nullopt;
    }
    return std::clamp( 0.5 * static_cast<double>( data.coverage ) / 100.0, 0.15, 0.45 );
}

bool obb_overlaps_map_tile( const vehicle &self, map *here, const int dp_z,
                            const ccb::domains::vehicles::subtile::obb_2d &box,
                            const tripoint_abs_ms &tile )
{
    if( !ccb::domains::vehicles::subtile::obb_overlaps_tile( box, tile ) ) {
        return false;
    }
    if( here == nullptr || dp_z != 0 ) {
        return true;
    }
    const tripoint_bub_ms pos = here->get_bub( tile );
    if( !here->inbounds( pos ) ) {
        return true;
    }
    const creature_tracker *creatures = here->world() != nullptr ? here->world()->creatures() : nullptr;
    if( ccb::domains::maps::get_impassable_field_at( *here, pos ).has_value() ) {
        return true;
    }
    const bool has_creature =
        creatures != nullptr && creatures->creature_at( tile, true ) != nullptr;
    if( has_creature &&
        obb_overlaps_circle( box, static_cast<double>( tile.x() ),
                             static_cast<double>( tile.y() ), 0.30 ) ) {
        return true;
    }
    if( const optional_vpart_position ovp = here->veh_at( pos ); ovp && &ovp->vehicle() != &self ) {
        return true;
    }
    const ter_t &ter = here->ter( pos ).obj();
    const bool ter_blocks =
        ter.movecost == 0 ||
        ( ter.movecost != 2 && ccb::domains::maps::is_bashable_ter( *here, pos, false ) &&
          !ter.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) &&
          !ter.has_flag( ter_furn_flag::TFLAG_TINY ) );
    const furn_t *furn = here->has_furn( pos ) ? &here->furn( pos ).obj() : nullptr;
    const bool furn_blocks =
        furn != nullptr &&
        ( furn->movecost < 0 ||
          ( ccb::domains::maps::is_bashable_furn( *here, pos ) &&
            !furn->has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) &&
            !furn->has_flag( ter_furn_flag::TFLAG_TINY ) ) );
    if( !ter_blocks && !furn_blocks ) {
        return !has_creature;
    }
    double radius = 0.0;
    if( ter_blocks ) {
        const auto r = layer_circle_radius( ter );
        if( !r ) {
            return true;
        }
        radius = std::max( radius, *r );
    }
    if( furn_blocks ) {
        const auto r = layer_circle_radius( *furn );
        if( !r ) {
            return true;
        }
        radius = std::max( radius, *r );
    }
    return obb_overlaps_circle( box, static_cast<double>( tile.x() ),
                                static_cast<double>( tile.y() ), radius );
}

int select_narrow_phase_hit_part( const vehicle &self, map *here, const tripoint_rel_ms &dp,
                                  const std::vector<part_obb_entry> &part_obbs,
                                  const tripoint_abs_ms &tile, std::vector<int> &hit_struct,
                                  std::vector<int> &hit_any )
{
    hit_struct.clear();
    hit_any.clear();
    for( const part_obb_entry &pe : part_obbs ) {
        if( obb_overlaps_map_tile( self, here, dp.z(), pe.obb, tile ) ) {
            hit_any.push_back( pe.part_idx );
            if( pe.is_structure ) {
                hit_struct.push_back( pe.part_idx );
            }
        }
    }
    if( hit_any.empty() ) {
        return -1;
    }
    const auto &hit_pool = hit_struct.empty() ? hit_any : hit_struct;
    return choose_nearest_part( self, hit_pool, 1, dp, tile.x(), tile.y() );
}

void collect_deck_collision_probes(
    const vehicle &self, map *here, const tripoint_rel_ms &dp,
    const deck_collision_data &deck,
    std::vector<ccb::domains::vehicles::subtile::collision_probe> &probes )
{
    const auto box = compute_deck_hull_obb( self, 1, dp, deck.mount_level );
    if( !box ) {
        return;
    }
    const std::vector<part_obb_entry> part_obbs = build_deck_part_obbs( self, 1, dp, deck );
    const double extent_x = std::abs( box->ux ) * box->hx + std::abs( box->vx ) * box->hy;
    const double extent_y = std::abs( box->uy ) * box->hx + std::abs( box->vy ) * box->hy;
    const int tx_min = static_cast<int>( std::floor( box->cx - extent_x - 0.5 ) );
    const int tx_max = static_cast<int>( std::ceil( box->cx + extent_x + 0.5 ) );
    const int ty_min = static_cast<int>( std::floor( box->cy - extent_y - 0.5 ) );
    const int ty_max = static_cast<int>( std::ceil( box->cy + extent_y + 0.5 ) );
    const auto &cands = deck.struct_parts.empty() ? deck.hull_parts : deck.struct_parts;
    std::vector<int> hit_struct;
    std::vector<int> hit_any;
    for( int ty = ty_min; ty <= ty_max; ++ty ) {
        for( int tx = tx_min; tx <= tx_max; ++tx ) {
            if( !ccb::domains::vehicles::subtile::obb_overlaps_tile(
                    *box, tripoint_abs_ms( tx, ty, 0 ) ) ) {
                continue;
            }
            const int approx_rep = choose_nearest_part( self, cands, 1, dp, tx, ty );
            const tripoint_abs_ms rep_dest =
                self.pos_abs() + dp + self.parts.at( approx_rep ).precalc[1];
            int world_z = rep_dest.z();
            if( here != nullptr && dp.z() == 0 &&
                ( tx - rep_dest.x() ) * dp.x() + ( ty - rep_dest.y() ) * dp.y() > 0 ) {
                const tripoint_bub_ms rep_bub = here->get_bub( rep_dest );
                if( here->inbounds( rep_bub ) ) {
                    if( here->has_flag( ter_furn_flag::TFLAG_RAMP_UP, rep_bub ) ) {
                        world_z += 1;
                    } else if( here->has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, rep_bub ) ) {
                        world_z -= 1;
                    }
                }
            }
            const tripoint_abs_ms tile( tx, ty, world_z );
            const int rep = select_narrow_phase_hit_part(
                                self, here, dp, part_obbs, tile, hit_struct, hit_any );
            if( rep >= 0 ) {
                probes.push_back( { rep, tile } );
            }
        }
    }
}

} // namespace

namespace ccb::domains::vehicles::subtile
{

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

void collect_collision_probes( const vehicle &self, const tripoint_rel_ms &dp,
                               std::vector<collision_probe> &probes, bool &empty )
{
    probes.clear();
    if( !self.is_subtile() ) {
        for( int p = 0; p < self.part_count(); ++p ) {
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
            probes.push_back( { p, vp.next_pos } );
        }
        return;
    }

    std::vector<int> rotor_parts;
    const std::vector<deck_collision_data> decks = collect_hull_decks( self, 1, &rotor_parts, empty );
    for( const int p : rotor_parts ) {
        probes.push_back( { p, self.parts.at( p ).next_pos } );
    }
    map *const here = ( self.world() != nullptr && self.world()->active_map_context() != nullptr )
                      ? &self.world()->current_map() : nullptr;
    for( const deck_collision_data &deck : decks ) {
        collect_deck_collision_probes( self, here, dp, deck, probes );
    }
}

void collect_subtile_vehicle_collisions( const vehicle &self, map &here,
        const tripoint_rel_ms &dp, std::vector<veh_collision> &colls, const bool just_detect )
{
    if( !self.is_subtile() ) {
        return;
    }
    std::unordered_set<const vehicle *> seen_vehs;
    for( const veh_collision &coll : colls ) {
        if( coll.type == veh_coll_veh && coll.target != nullptr ) {
            seen_vehs.insert( static_cast<const vehicle *>( coll.target ) );
        }
    }
    bool self_empty = true;
    const std::vector<deck_collision_data> self_decks = collect_hull_decks( self, 1, nullptr,
            self_empty );
    if( self_decks.empty() ) {
        return;
    }
    for( const wrapped_vehicle &entry : here.get_vehicles() ) {
        vehicle *const other = entry.v;
        if( other == nullptr || other == &self || seen_vehs.count( other ) > 0 ) {
            continue;
        }
        for( const deck_collision_data &deck_a : self_decks ) {
            const auto box_a = compute_deck_hull_obb( self, 1, dp, deck_a.mount_level );
            const int world_z = self.pos_abs().z() + dp.z() + deck_a.precalc_z;
            if( !box_a ) {
                continue;
            }
            const auto self_parts = build_deck_part_obbs( self, 1, dp, deck_a );
            if( !box_overlaps_other_vehicle( *box_a, world_z, *other, &self_parts ) ) {
                continue;
            }
            const auto &cands = deck_a.struct_parts.empty() ? deck_a.hull_parts : deck_a.struct_parts;
            const int self_part = choose_nearest_part( self, cands, 1, dp, box_a->cx, box_a->cy );
            const int other_part = choose_other_vehicle_part( *other, world_z, box_a->cx, box_a->cy );
            veh_collision coll;
            coll.part = self_part;
            coll.type = veh_coll_veh;
            coll.target = other;
            coll.target_part = other_part;
            coll.target_name = other->disp_name();
            colls.push_back( coll );
            seen_vehs.insert( other );
            if( just_detect ) {
                return;
            }
            break;
        }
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
    if( is_subtile() ) {
        bool self_empty = true;
        const std::vector<deck_collision_data> self_decks = collect_hull_decks( *this, 1, nullptr,
                self_empty );
        for( const deck_collision_data &deck_a : self_decks ) {
            const auto box_a = compute_deck_hull_obb( *this, 1, dp_this, deck_a.mount_level );
            const int za = pos_abs().z() + dp_this.z() + deck_a.precalc_z;
            if( !box_a ) {
                continue;
            }
            const std::vector<part_obb_entry> self_parts =
                build_deck_part_obbs( *this, 1, dp_this, deck_a );
            if( box_overlaps_other_vehicle( *box_a, za, other, &self_parts ) ) {
                return true;
            }
        }
        return rotors_overlap_other_vehicle( *this, dp_this, other );
    }
    const double base_ax = static_cast<double>( pos_abs().x() + dp_this.x() );
    const double base_ay = static_cast<double>( pos_abs().y() + dp_this.y() );
    for( const vehicle_part &va : parts ) {
        if( va.removed || va.is_fake ) {
            continue;
        }
        const vpart_info &va_info = va.info();
        if( va_info.location != ccb::internal::vehicle_split::vpart_location_structure &&
            !va_info.has_flag( VPFLAG_ROTOR ) ) {
            continue;
        }
        const ccb::domains::vehicles::subtile::obb_2d box_a {
            base_ax + va.world_offset[1].x,
            base_ay + va.world_offset[1].y,
            1.0, 0.0, 0.0, 1.0, 0.48, 0.48
        };
        const int za = pos_abs().z() + dp_this.z() + va.precalc[1].z();
        if( box_overlaps_other_vehicle( box_a, za, other ) ) {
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
