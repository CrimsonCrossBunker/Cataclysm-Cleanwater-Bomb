#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <utility>

#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"

namespace
{

constexpr std::uint64_t kCore2x2Mask =
    ( 1ULL << ( 3 * 8 + 3 ) ) | ( 1ULL << ( 3 * 8 + 4 ) ) |
    ( 1ULL << ( 4 * 8 + 3 ) ) | ( 1ULL << ( 4 * 8 + 4 ) );
constexpr std::uint64_t kTopRowMask    = 0x00000000000000FFULL;
constexpr std::uint64_t kBottomRowMask = 0xFF00000000000000ULL;
constexpr std::uint64_t kLeftColMask   = 0x0101010101010101ULL;
constexpr std::uint64_t kRightColMask  = 0x8080808080808080ULL;

struct cell_projection_aux {
    std::uint64_t opaque_supercover_mask = 0;
    std::uint64_t open_door_mask = 0;
    std::uint64_t any_real_mask = 0;
    bool has_anchored_functional_part = false;
};

struct part_projection_flags {
    bool is_open_door = false;
    bool is_closed_door = false;
    bool is_solid = false;
    bool is_walkable = false;
    bool is_opaque = false;
    bool is_roof = false;
    bool is_nonblocking_overhead_or_decor = false;
};

int popcount64( std::uint64_t mask )
{
    int count = 0;
    while( mask != 0 ) {
        mask &= ( mask - 1 );
        ++count;
    }
    return count;
}

bool is_4connected_separated( const std::uint64_t blocked, const std::uint64_t seed_edge,
                              const std::uint64_t target_edge )
{
    const std::uint64_t pass = ~blocked;
    std::uint64_t reach = seed_edge & pass;
    const std::uint64_t goal = target_edge & pass;
    if( reach == 0 || goal == 0 ) {
        return true;
    }
    while( true ) {
        if( ( reach & goal ) != 0 ) {
            return false;
        }
        const std::uint64_t next =
            ( reach |
              ( reach << 8 ) |
              ( reach >> 8 ) |
              ( ( reach & ~kRightColMask ) << 1 ) |
              ( ( reach & ~kLeftColMask ) >> 1 ) ) & pass;
        if( next == reach ) {
            return true;
        }
        reach = next;
    }
}

bool mount_has_open_door( const vehicle &veh, const point_rel_ms &mount, const int mount_level )
{
    const auto it = veh.relative_parts.find( mount );
    if( it == veh.relative_parts.end() ) {
        return false;
    }
    for( const int idx : it->second ) {
        if( idx < 0 || idx >= static_cast<int>( veh.parts.size() ) ) {
            continue;
        }
        const vehicle_part &ovp = veh.parts[idx];
        if( ovp.removed || ovp.is_fake || ovp.is_broken() || ovp.mount_level != mount_level ) {
            continue;
        }
        if( ccb::domains::vehicles::subtile::is_openable_door_part( ovp.info() ) &&
            ovp.open != 0 ) {
            return true;
        }
    }
    return false;
}

std::uint8_t compute_blocked_dirs_mask( const std::uint64_t solid_mask )
{
    std::uint8_t dirs = 0;
    if( popcount64( solid_mask & kTopRowMask ) >= 4 ) {
        dirs |= ( 1U << 0 ); // N
    }
    constexpr std::uint64_t ne_corner_mask =
        ( 1ULL << 6 ) | ( 1ULL << 7 ) | ( 1ULL << 14 ) | ( 1ULL << 15 );
    if( ( solid_mask & ( ( 1ULL << 6 ) | ( 1ULL << 7 ) | ( 1ULL << 15 ) ) ) != 0 &&
        popcount64( solid_mask & ne_corner_mask ) >= 2 ) {
        dirs |= ( 1U << 1 ); // NE
    }
    if( popcount64( solid_mask & kRightColMask ) >= 4 ) {
        dirs |= ( 1U << 2 ); // E
    }
    if( popcount64( solid_mask & ( ( 1ULL << 54 ) | ( 1ULL << 55 ) | ( 1ULL << 62 ) |
                                   ( 1ULL << 63 ) ) ) >= 2 ) {
        dirs |= ( 1U << 3 ); // SE
    }
    if( popcount64( solid_mask & kBottomRowMask ) >= 4 ) {
        dirs |= ( 1U << 4 ); // S
    }
    if( popcount64( solid_mask & ( ( 1ULL << 48 ) | ( 1ULL << 49 ) | ( 1ULL << 56 ) |
                                   ( 1ULL << 57 ) ) ) >= 2 ) {
        dirs |= ( 1U << 5 ); // SW
    }
    if( popcount64( solid_mask & kLeftColMask ) >= 4 ) {
        dirs |= ( 1U << 6 ); // W
    }
    if( popcount64( solid_mask & ( ( 1ULL << 0 ) | ( 1ULL << 1 ) | ( 1ULL << 8 ) |
                                   ( 1ULL << 9 ) ) ) >= 2 ) {
        dirs |= ( 1U << 7 ); // NW
    }
    return dirs;
}

part_projection_flags classify_part_projection_flags( const vehicle &veh, const int part_idx )
{
    const vehicle_part &vp = veh.parts[part_idx];
    const vpart_info &vpi = vp.info();
    const bool broken = vp.is_broken();
    const bool is_door = !broken && ccb::domains::vehicles::subtile::is_openable_door_part( vpi );
    const bool open_at_mount = !broken && mount_has_open_door( veh, vp.mount, vp.mount_level );
    const bool is_open_cabin_window =
        !broken && vpi.has_flag( "CABIN_WINDOW" ) && ( vp.open != 0 || open_at_mount );

    part_projection_flags flags;
    flags.is_open_door = is_door && vp.open != 0;
    flags.is_closed_door = is_door && vp.open == 0;
    flags.is_solid =
        !broken && vpi.has_flag( VPFLAG_OBSTACLE ) &&
        !flags.is_open_door && !is_open_cabin_window &&
        !( vpi.has_flag( VPFLAG_OPENABLE ) && !vpi.has_flag( "ENGINE_HOOD" ) &&
           ( vpi.has_flag( "DOOR" ) || vpi.has_flag( VPFLAG_BOARDABLE ) ||
             vpi.has_flag( "CABIN_WINDOW" ) ) &&
           vp.open != 0 );
    flags.is_walkable = veh.can_stand_on_part( part_idx );

    bool is_opaque = !broken && vpi.has_flag( VPFLAG_OPAQUE ) && !flags.is_open_door &&
                     !open_at_mount;
    if( is_opaque && vpi.has_flag( VPFLAG_OPENABLE ) && vp.open != 0 ) {
        is_opaque = false;
    }
    flags.is_opaque = is_opaque;
    flags.is_roof = !broken && ( vpi.has_flag( VPFLAG_ROOF ) || vpi.has_flag( VPFLAG_SHELL ) );
    flags.is_nonblocking_overhead_or_decor =
        vpi.has_flag( VPFLAG_ROTOR ) ||
        ( !vpi.has_flag( VPFLAG_OBSTACLE ) &&
          !vpi.has_flag( VPFLAG_BOARDABLE ) &&
          !vpi.has_flag( VPFLAG_OPENABLE ) &&
          !vpi.has_flag( "MOUNTABLE" ) &&
          !vpi.has_flag( VPFLAG_CARGO ) &&
          !vpi.has_flag( "APPLIANCE" ) );
    return flags;
}

std::pair<std::uint64_t, std::uint64_t> sample_part_8x8_tile_masks(
    const int tx, const int ty, const double cx, const double cy,
    const double cos_a, const double sin_a, const double hx, const double hy,
    const double supercover_pad, const bool is_opaque )
{
    std::uint64_t hit_mask = 0;
    std::uint64_t sc_mask = 0;
    for( int sy = 0; sy < 8; ++sy ) {
        const double py = static_cast<double>( ty ) + ( static_cast<double>( sy ) - 3.5 ) / 8.0;
        const double dy = py - cy;
        for( int sx = 0; sx < 8; ++sx ) {
            const double px = static_cast<double>( tx ) + ( static_cast<double>( sx ) - 3.5 ) / 8.0;
            const double dx = px - cx;
            const double lx = dx * cos_a + dy * sin_a;
            const double ly = -dx * sin_a + dy * cos_a;
            const std::uint64_t bit = 1ULL << ( sy * 8 + sx );
            if( std::abs( lx ) <= hx + 1e-6 && std::abs( ly ) <= hy + 1e-6 ) {
                hit_mask |= bit;
                if( is_opaque ) {
                    sc_mask |= bit;
                }
            } else if( is_opaque &&
                       std::abs( lx ) <= hx + supercover_pad + 1e-6 &&
                       std::abs( ly ) <= hy + supercover_pad + 1e-6 ) {
                sc_mask |= bit;
            }
        }
    }
    return { hit_mask, sc_mask };
}

void merge_part_sample_into_cell(
    ccb::domains::vehicles::subtile::subtile_world_tile_cell &cell,
    cell_projection_aux &aux, const part_projection_flags &flags,
    const std::uint64_t hit_mask, const std::uint64_t sc_mask, const bool is_anchor_tile )
{
    if( hit_mask != 0 ) {
        if( !flags.is_nonblocking_overhead_or_decor ) {
            aux.any_real_mask |= hit_mask;
        }
        if( flags.is_solid ) {
            cell.solid_mask |= hit_mask;
        }
        if( flags.is_closed_door ) {
            cell.closed_door_mask |= hit_mask;
        }
        if( flags.is_open_door ) {
            aux.open_door_mask |= hit_mask;
        }
        if( flags.is_walkable ) {
            cell.walkable_mask |= hit_mask;
        }
        if( flags.is_opaque ) {
            cell.opaque_mask |= hit_mask;
        }
        if( flags.is_roof ) {
            cell.roof_mask |= hit_mask;
        }
    }
    if( sc_mask != 0 && flags.is_opaque ) {
        aux.opaque_supercover_mask |= sc_mask;
    }
    if( is_anchor_tile ) {
        if( !flags.is_nonblocking_overhead_or_decor ) {
            aux.has_anchored_functional_part = true;
        }
        if( flags.is_closed_door ) {
            cell.has_closed_door = true;
        }
        if( flags.is_open_door ) {
            cell.has_open_door = true;
        }
        if( flags.is_walkable ) {
            cell.has_standing_part = true;
        }
    }
}

void project_part_onto_tile_cells(
    vehicle &veh, const int part_idx, const double scale,
    const double cos_a, const double sin_a, const double supercover_pad,
    std::unordered_map<tripoint_rel_ms, cell_projection_aux> &aux_by_tile )
{
    const vehicle_part &vp = veh.parts[part_idx];
    const part_projection_flags flags = classify_part_projection_flags( veh, part_idx );
    const point eff_sz = veh.effective_sub_size( vp );
    const double cx = vp.world_offset[0].x;
    const double cy = vp.world_offset[0].y;
    const double hx = std::max( 0.0625, static_cast<double>( eff_sz.x ) / ( 2.0 * scale ) );
    const double hy = std::max( 0.0625, static_cast<double>( eff_sz.y ) / ( 2.0 * scale ) );
    const double pad_hx = hx + ( flags.is_opaque ? supercover_pad : 0.0 );
    const double pad_hy = hy + ( flags.is_opaque ? supercover_pad : 0.0 );
    const double ext_x = std::abs( cos_a ) * pad_hx + std::abs( sin_a ) * pad_hy;
    const double ext_y = std::abs( sin_a ) * pad_hx + std::abs( cos_a ) * pad_hy;
    const int tx_min = static_cast<int>( std::floor( cx - ext_x + 0.5 ) );
    const int tx_max = static_cast<int>( std::floor( cx + ext_x + 0.5 ) );
    const int ty_min = static_cast<int>( std::floor( cy - ext_y + 0.5 ) );
    const int ty_max = static_cast<int>( std::floor( cy + ext_y + 0.5 ) );
    const int tz = vp.precalc[0].z();

    for( int ty = ty_min; ty <= ty_max; ++ty ) {
        for( int tx = tx_min; tx <= tx_max; ++tx ) {
            const auto [hit_mask, sc_mask] = sample_part_8x8_tile_masks(
                                                 tx, ty, cx, cy, cos_a, sin_a, hx, hy,
                                                 supercover_pad, flags.is_opaque );
            const tripoint_rel_ms tile_rel( tx, ty, tz );
            const bool is_anchor_tile = ( tile_rel == vp.precalc[0] );
            if( hit_mask == 0 && sc_mask == 0 && !is_anchor_tile ) {
                continue;
            }
            merge_part_sample_into_cell(
                veh.world_tile_cells[tile_rel], aux_by_tile[tile_rel],
                flags, hit_mask, sc_mask, is_anchor_tile );
        }
    }
}

void compute_cell_fringe_nudge( ccb::domains::vehicles::subtile::subtile_world_tile_cell &cell )
{
    cell.nudge_x_100 = 0;
    cell.nudge_y_100 = 0;
    if( cell.tier != ccb::domains::vehicles::subtile::tile_occupancy_tier::fringe ||
        cell.solid_mask == 0 ) {
        return;
    }
    const std::uint64_t free_mask = ~cell.solid_mask;
    if( free_mask == 0 ) {
        return;
    }
    double sum_x = 0.0;
    double sum_y = 0.0;
    int free_cnt = 0;
    for( int sy = 0; sy < 8; ++sy ) {
        for( int sx = 0; sx < 8; ++sx ) {
            if( ( free_mask & ( 1ULL << ( sy * 8 + sx ) ) ) != 0 ) {
                sum_x += ( static_cast<double>( sx ) - 3.5 ) / 8.0;
                sum_y += ( static_cast<double>( sy ) - 3.5 ) / 8.0;
                ++free_cnt;
            }
        }
    }
    if( free_cnt > 0 ) {
        const int nx = static_cast<int>( std::lround( ( sum_x / free_cnt ) * 100.0 ) );
        const int ny = static_cast<int>( std::lround( ( sum_y / free_cnt ) * 100.0 ) );
        cell.nudge_x_100 = static_cast<std::int8_t>( std::clamp( nx, -28, 28 ) );
        cell.nudge_y_100 = static_cast<std::int8_t>( std::clamp( ny, -28, 28 ) );
    }
}

void finalize_subtile_tile_cell( ccb::domains::vehicles::subtile::subtile_world_tile_cell &cell,
                                 const cell_projection_aux &aux )
{
    using ccb::domains::vehicles::subtile::tile_occupancy_tier;

    const int solid_cnt = popcount64( cell.solid_mask );
    const bool solid_hits_core =
        ( ( cell.solid_mask & kCore2x2Mask ) != 0 && solid_cnt >= 12 ) || solid_cnt >= 24;
    const bool real_hits_core =
        aux.any_real_mask != 0 && ( aux.any_real_mask & kCore2x2Mask ) != 0;

    if( cell.has_standing_part || cell.has_open_door || cell.has_closed_door ||
        solid_hits_core ) {
        cell.tier = tile_occupancy_tier::core;
    } else if( cell.solid_mask != 0 ) {
        cell.tier = tile_occupancy_tier::fringe;
    } else if( !cell.part_indices.empty() &&
               ( real_hits_core || aux.has_anchored_functional_part ) ) {
        cell.tier = tile_occupancy_tier::core;
    } else if( cell.opaque_mask != 0 || cell.roof_mask != 0 || aux.any_real_mask != 0 ||
               !cell.part_indices.empty() ) {
        cell.tier = tile_occupancy_tier::fringe;
    } else {
        cell.tier = tile_occupancy_tier::empty;
    }

    cell.blocked_dirs = compute_blocked_dirs_mask( cell.solid_mask );

    // 4-connected Supercover opaque sealing: open doors break seal unless fully covered.
    if( cell.tier != tile_occupancy_tier::core || aux.opaque_supercover_mask == 0 ) {
        cell.opaque_sealed = false;
    } else if( cell.has_open_door &&
               ( aux.open_door_mask == 0 || ( aux.open_door_mask & ~cell.opaque_mask ) != 0 ) ) {
        cell.opaque_sealed = false;
    } else {
        const std::uint64_t sc = aux.opaque_supercover_mask;
        const bool high_cov = popcount64( cell.opaque_mask ) >= 24;
        const bool core_sealed = ( sc & kCore2x2Mask ) != 0 && popcount64( sc ) >= 12;
        const bool ns_sep = is_4connected_separated( sc, kTopRowMask, kBottomRowMask );
        const bool ew_sep = is_4connected_separated( sc, kLeftColMask, kRightColMask );
        cell.opaque_sealed = high_cov || core_sealed || ns_sep || ew_sep;
    }

    // Roof/interior coverage: strictly core tiles with >=50% roof or covered standing floor.
    if( cell.tier != tile_occupancy_tier::core ) {
        cell.roof_covered = false;
    } else {
        const int roof_cnt = popcount64( cell.roof_mask );
        const bool standing_roofed =
            cell.has_standing_part && ( cell.roof_mask & cell.walkable_mask ) != 0;
        cell.roof_covered = roof_cnt >= 32 || standing_roofed ||
                            ( cell.opaque_sealed && popcount64( cell.opaque_mask ) >= 32 );
    }

    compute_cell_fringe_nudge( cell );
}

} // namespace

namespace ccb::domains::vehicles::subtile
{

void refresh_subtile_tile_cells( vehicle &veh )
{
    veh.world_tile_cells.clear();
    for( const auto &[tile, indices] : veh.world_tile_parts ) {
        subtile_world_tile_cell &cell = veh.world_tile_cells[tile];
        cell.part_indices = indices;
    }

    if( !veh.is_subtile() ) {
        for( auto &[tile, cell] : veh.world_tile_cells ) {
            ( void )tile;
            if( !cell.part_indices.empty() ) {
                cell.tier = tile_occupancy_tier::core;
            }
        }
        return;
    }

    std::unordered_map<tripoint_rel_ms, cell_projection_aux> aux_by_tile;
    const double scale = static_cast<double>( std::max( 1, veh.grid_scale ) );
    const double cos_a = units::cos( veh.pivot_rotation[0] );
    const double sin_a = units::sin( veh.pivot_rotation[0] );
    const double supercover_pad = 0.0625 * ( std::abs( cos_a ) + std::abs( sin_a ) );

    for( int i = 0; i < static_cast<int>( veh.parts.size() ); ++i ) {
        const vehicle_part &vp = veh.parts[i];
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        project_part_onto_tile_cells( veh, i, scale, cos_a, sin_a, supercover_pad, aux_by_tile );
    }

    for( auto &[tile, cell] : veh.world_tile_cells ) {
        finalize_subtile_tile_cell( cell, aux_by_tile[tile] );
    }
}

} // namespace ccb::domains::vehicles::subtile

void vehicle::refresh_subtile_tile_cells()
{
    ccb::domains::vehicles::subtile::refresh_subtile_tile_cells( *this );
}

const ccb::domains::vehicles::subtile::subtile_world_tile_cell *vehicle::find_world_tile_cell(
    const tripoint_rel_ms &precalc_pos ) const
{
    const auto it = world_tile_cells.find( precalc_pos );
    return it != world_tile_cells.end() ? &it->second : nullptr;
}

bool vehicle::is_world_tile_core( const tripoint_rel_ms &precalc_pos ) const
{
    const auto *cell = find_world_tile_cell( precalc_pos );
    return cell != nullptr &&
           cell->tier == ccb::domains::vehicles::subtile::tile_occupancy_tier::core;
}

bool vehicle::is_world_tile_fringe( const tripoint_rel_ms &precalc_pos ) const
{
    const auto *cell = find_world_tile_cell( precalc_pos );
    return cell != nullptr &&
           cell->tier == ccb::domains::vehicles::subtile::tile_occupancy_tier::fringe;
}
