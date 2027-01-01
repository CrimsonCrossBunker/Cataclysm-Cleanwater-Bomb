#include "domains/map/map_cache_vehicle_overlay.h"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "domains/map/map_internal.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"

namespace
{

using VehicleOverlayCacheEntry = ccb::domains::maps::MapCacheState::VehicleOverlayCacheEntry;

void vehicle_caching_internal( level_cache &zch, const vpart_reference &vp, vehicle &v,
                               const tripoint_bub_ms &part_pos )
{
    auto &outside_cache = zch.outside_cache;
    auto &transparency_cache = zch.transparency_cache;
    auto &floor_cache = zch.floor_cache;

    const size_t part = vp.part_index();

    bool vehicle_is_opaque = vp.has_feature( VPFLAG_OPAQUE ) && !vp.part().is_broken();

    if( vehicle_is_opaque ) {
        const int dpart = v.part_with_feature( part, VPFLAG_OPENABLE, true );
        if( dpart < 0 || !v.part( dpart ).open ) {
            transparency_cache[part_pos.x()][part_pos.y()] = LIGHT_TRANSPARENCY_SOLID;
        } else {
            vehicle_is_opaque = false;
        }
    }

    if( vehicle_is_opaque || vp.is_inside() ) {
        outside_cache[part_pos.x()][part_pos.y()] = false;
    }

    if( ( vp.has_feature( VPFLAG_BOARDABLE ) && !vp.part().is_broken() ) ||
        ( v.is_subtile() && v.can_stand_on_part( static_cast<int>( vp.part_index() ) ) ) ) {
        if( v.is_subtile() ) {
            zch.vehicle_roof_cache[part_pos.x()][part_pos.y()] = true;
        } else {
            floor_cache[part_pos.x()][part_pos.y()] = true;
        }
    }
}

void cache_vehicle_part_with_bounds(
    map &map_self, const vpart_reference &vp, vehicle &v, const tripoint_bub_ms &part_pos,
    const int base_z, const int map_sz, VehicleOverlayCacheEntry &entry )
{
    vehicle_caching_internal( map_self.get_cache( part_pos.z() ), vp, v, part_pos );
    if( part_pos.z() < map_self.max_z() &&
        ( vp.has_feature( VPFLAG_ROOF ) || vp.has_feature( VPFLAG_OPAQUE ) ) ) {
        level_cache &above = map_self.get_cache( part_pos.z() + 1 );
        if( v.is_subtile() ) {
            above.vehicle_roof_cache[part_pos.x()][part_pos.y()] = true;
        } else {
            above.floor_cache[part_pos.x()][part_pos.y()] = true;
        }
    }
    if( part_pos.z() > base_z ) {
        entry.spans_above = true;
    }
    const std::uint8_t smx =
        static_cast<std::uint8_t>( std::clamp( part_pos.x() / SEEX, 0, map_sz - 1 ) );
    const std::uint8_t smy =
        static_cast<std::uint8_t>( std::clamp( part_pos.y() / SEEY, 0, map_sz - 1 ) );
    entry.min_smx = std::min( entry.min_smx, smx );
    entry.max_smx = std::max( entry.max_smx, smx );
    entry.min_smy = std::min( entry.min_smy, smy );
    entry.max_smy = std::max( entry.max_smy, smy );
}

void apply_subtile_cell_overlay(
    map &map_self, vehicle &v,
    const ccb::domains::vehicles::subtile::subtile_world_tile_cell &cell,
    const tripoint_bub_ms &tile_pos, const bool write_above )
{
    if( cell.tier != ccb::domains::vehicles::subtile::tile_occupancy_tier::core ) {
        return;
    }
    level_cache &zch = map_self.get_cache( tile_pos.z() );
    if( cell.opaque_sealed ) {
        zch.transparency_cache[tile_pos.x()][tile_pos.y()] = LIGHT_TRANSPARENCY_SOLID;
        zch.outside_cache[tile_pos.x()][tile_pos.y()] = false;
    }
    bool is_inside_tile = cell.roof_covered;
    if( !is_inside_tile && cell.has_standing_part ) {
        for( const int idx : cell.part_indices ) {
            if( idx >= 0 && idx < v.part_count() && v.part( idx ).inside &&
                v.can_stand_on_part( idx ) ) {
                is_inside_tile = true;
                break;
            }
        }
    }
    if( is_inside_tile ) {
        zch.outside_cache[tile_pos.x()][tile_pos.y()] = false;
    }
    if( cell.has_standing_part ) {
        zch.vehicle_roof_cache[tile_pos.x()][tile_pos.y()] = true;
    }
    if( write_above && tile_pos.z() < map_self.max_z() &&
        ( cell.roof_covered || cell.opaque_sealed ) ) {
        level_cache &above = map_self.get_cache( tile_pos.z() + 1 );
        above.vehicle_roof_cache[tile_pos.x()][tile_pos.y()] = true;
    }
}

void ensure_subtile_cells_ready( vehicle &v )
{
    if( v.world_tile_cells.empty() && !v.parts.empty() ) {
        v.rebuild_world_tile_parts();
    }
    v.refresh_insides();
}

void cache_subtile_vehicle_tracked(
    map &map_self, vehicle &v, const int z, const int map_sz, VehicleOverlayCacheEntry &entry )
{
    ensure_subtile_cells_ready( v );
    const tripoint_bub_ms origin_bub = v.pos_bub( map_self );
    for( const auto &[rel, cell] : v.world_tile_cells ) {
        if( cell.tier != ccb::domains::vehicles::subtile::tile_occupancy_tier::core ) {
            continue;
        }
        const tripoint_bub_ms tile_pos = origin_bub + rel;
        if( !map_self.inbounds( tile_pos ) ) {
            continue;
        }
        apply_subtile_cell_overlay( map_self, v, cell, tile_pos, true );
        if( tile_pos.z() > z ) {
            entry.spans_above = true;
        }
        const std::uint8_t smx =
            static_cast<std::uint8_t>( std::clamp( tile_pos.x() / SEEX, 0, map_sz - 1 ) );
        const std::uint8_t smy =
            static_cast<std::uint8_t>( std::clamp( tile_pos.y() / SEEY, 0, map_sz - 1 ) );
        entry.min_smx = std::min( entry.min_smx, smx );
        entry.max_smx = std::max( entry.max_smx, smx );
        entry.min_smy = std::min( entry.min_smy, smy );
        entry.max_smy = std::max( entry.max_smy, smy );
    }
}

void cache_subtile_vehicle_dirty_submaps(
    map &map_self, vehicle &v,
    const std::array<std::bitset<MAPSIZE *MAPSIZE>, OVERMAP_LAYERS> &dirty_transp_sm )
{
    ensure_subtile_cells_ready( v );
    const tripoint_bub_ms origin_bub = v.pos_bub( map_self );
    for( const auto &[rel, cell] : v.world_tile_cells ) {
        if( cell.tier != ccb::domains::vehicles::subtile::tile_occupancy_tier::core ) {
            continue;
        }
        const tripoint_bub_ms tile_pos = origin_bub + rel;
        if( !map_self.inbounds( tile_pos ) ) {
            continue;
        }
        const int part_layer = map_self.layer_for_z( tile_pos.z() );
        if( part_layer < 0 || part_layer >= OVERMAP_LAYERS ) {
            continue;
        }
        const int smx = tile_pos.x() / SEEX;
        const int smy = tile_pos.y() / SEEY;
        if( dirty_transp_sm[part_layer].test( smx * MAPSIZE + smy ) ) {
            apply_subtile_cell_overlay( map_self, v, cell, tile_pos, false );
        }
    }
}

void cache_subtile_vehicle_full( map &map_self, vehicle &v )
{
    ensure_subtile_cells_ready( v );
    const tripoint_bub_ms origin_bub = v.pos_bub( map_self );
    for( const auto &[rel, cell] : v.world_tile_cells ) {
        if( cell.tier != ccb::domains::vehicles::subtile::tile_occupancy_tier::core ) {
            continue;
        }
        const tripoint_bub_ms tile_pos = origin_bub + rel;
        if( map_self.inbounds( tile_pos ) ) {
            apply_subtile_cell_overlay( map_self, v, cell, tile_pos, true );
        }
    }
}

void do_vehicle_caching_tracked(
    map &map_self, const int z, std::vector<VehicleOverlayCacheEntry> &entries )
{
    level_cache *const ch = map_self.get_cache_lazy( z );
    entries.clear();
    if( !ch ) {
        return;
    }
    const int map_sz = std::max( 1, map_self.getmapsize() );
    entries.reserve( ch->vehicle_list.size() );
    for( vehicle *const v : ch->vehicle_list ) {
        VehicleOverlayCacheEntry entry{
            v, v->map_cache_revision,
            static_cast<std::uint8_t>( map_sz ), 0,
            static_cast<std::uint8_t>( map_sz ), 0, false
        };
        if( v->is_subtile() ) {
            cache_subtile_vehicle_tracked( map_self, *v, z, map_sz, entry );
        } else {
            for( const vpart_reference &vp : v->get_all_parts_with_fakes() ) {
                const tripoint_bub_ms part_pos = v->bub_part_pos( map_self, vp.part() );
                if( !map_self.inbounds( part_pos.xy() ) ) {
                    continue;
                }
                cache_vehicle_part_with_bounds( map_self, vp, *v, part_pos, z, map_sz, entry );
            }
        }
        if( entry.min_smx > entry.max_smx ) {
            entry.min_smx = 1;
            entry.max_smx = 0;
            entry.min_smy = 1;
            entry.max_smy = 0;
        }
        entries.push_back( entry );
    }
}

void do_vehicle_caching_dirty_submaps(
    map &map_self, const int z,
    const std::array<std::bitset<MAPSIZE *MAPSIZE>, OVERMAP_LAYERS> &dirty_transp_sm,
    const std::vector<VehicleOverlayCacheEntry> &entries )
{
    const int layer = map_self.layer_for_z( z );
    const auto &layer_dirty = dirty_transp_sm[layer];
    const bool has_above_dirty = layer + 1 < OVERMAP_LAYERS && dirty_transp_sm[layer + 1].any();
    const int map_sz = std::min( MAPSIZE, map_self.getmapsize() );
    for( const VehicleOverlayCacheEntry &entry : entries ) {
        bool overlaps_dirty = false;
        for( int smx = entry.min_smx; smx <= entry.max_smx && smx < map_sz && !overlaps_dirty; ++smx ) {
            for( int smy = entry.min_smy; smy <= entry.max_smy && smy < map_sz; ++smy ) {
                const int bit = smx * MAPSIZE + smy;
                if( layer_dirty.test( bit ) ||
                    ( entry.spans_above && has_above_dirty && dirty_transp_sm[layer + 1].test( bit ) ) ) {
                    overlaps_dirty = true;
                    break;
                }
            }
        }
        if( !overlaps_dirty ) {
            continue;
        }
        vehicle *const v = const_cast<vehicle *>( entry.veh );
        if( v->is_subtile() ) {
            cache_subtile_vehicle_dirty_submaps( map_self, *v, dirty_transp_sm );
            continue;
        }
        for( const vpart_reference &vp : v->get_all_parts_with_fakes() ) {
            const tripoint_bub_ms part_pos = v->bub_part_pos( map_self, vp.part() );
            if( !map_self.inbounds( part_pos.xy() ) ) {
                continue;
            }
            const int part_layer = map_self.layer_for_z( part_pos.z() );
            if( part_layer < 0 || part_layer >= OVERMAP_LAYERS ) {
                continue;
            }
            const int smx = part_pos.x() / SEEX;
            const int smy = part_pos.y() / SEEY;
            if( dirty_transp_sm[part_layer].test( smx * MAPSIZE + smy ) ) {
                vehicle_caching_internal( map_self.get_cache( part_pos.z() ), vp, *v, part_pos );
            }
        }
    }
}

bool collect_vehicle_overlay_z_dirty(
    map &map_self, const int z, const std::vector<VehicleOverlayCacheEntry> &prev_entries )
{
    const level_cache *const cache = map_self.get_cache_lazy( z );
    if( !cache ) {
        return !prev_entries.empty();
    }
    if( cache->vehicle_list.size() != prev_entries.size() ) {
        return true;
    }
    std::size_t idx = 0;
    for( const vehicle *const veh : cache->vehicle_list ) {
        const VehicleOverlayCacheEntry &prev = prev_entries[idx++];
        if( prev.veh != veh || prev.revision != veh->map_cache_revision ||
            veh->map_cache_revision == UINT64_MAX ) {
            return true;
        }
    }
    return false;
}

} // namespace

void ccb::domains::maps::do_vehicle_caching( map &map_self, const int z )
{
    level_cache *const ch = map_self.get_cache_lazy( z );
    if( !ch ) {
        return;
    }
    for( vehicle *const v : ch->vehicle_list ) {
        if( v->is_subtile() ) {
            cache_subtile_vehicle_full( map_self, *v );
            continue;
        }
        for( const vpart_reference &vp : v->get_all_parts_with_fakes() ) {
            const tripoint_bub_ms part_pos = v->bub_part_pos( map_self, vp.part() );
            if( !map_self.inbounds( part_pos.xy() ) ) {
                continue;
            }
            vehicle_caching_internal( map_self.get_cache( part_pos.z() ), vp, *v, part_pos );
            if( part_pos.z() < map_self.max_z() &&
                ( vp.has_feature( VPFLAG_ROOF ) || vp.has_feature( VPFLAG_OPAQUE ) ) ) {
                level_cache &above = map_self.get_cache( part_pos.z() + 1 );
                if( v->is_subtile() ) {
                    above.vehicle_roof_cache[part_pos.x()][part_pos.y()] = true;
                } else {
                    above.floor_cache[part_pos.x()][part_pos.y()] = true;
                }
            }
        }
    }
}

bool ccb::internal::map_split::update_vehicle_overlays_for_cache(
    map &map_self, const int minz, const int maxz,
    const std::array<std::bitset<MAPSIZE *MAPSIZE>, OVERMAP_LAYERS> &dirty_transp_sm,
    const std::array<bool, OVERMAP_LAYERS> &pre_veh_ov_dirty,
    const std::array<bool, OVERMAP_LAYERS> &pre_outside_dirty,
    const std::array<bool, OVERMAP_LAYERS> &floor_was_dirty )
{
    auto &versions_by_z = map_self.cache_state().vehicle_overlay_versions_by_z_;
    std::array<bool, OVERMAP_LAYERS> full_z{};
    std::array<bool, OVERMAP_LAYERS> clear_roof_z{};
    bool any_ver_changed = false;
    for( int z = minz; z <= maxz; z++ ) {
        const int layer = map_self.layer_for_z( z );
        if( layer < 0 || layer >= OVERMAP_LAYERS ) {
            continue;
        }
        const bool ver_changed = collect_vehicle_overlay_z_dirty(
                                     map_self, z, versions_by_z[layer] );
        any_ver_changed |= ver_changed;
        if( ver_changed || pre_veh_ov_dirty[layer] || pre_outside_dirty[layer] ||
            dirty_transp_sm[layer].all() ) {
            full_z[layer] = true;
            clear_roof_z[layer] = true;
            if( z < maxz && layer + 1 < OVERMAP_LAYERS ) {
                clear_roof_z[layer + 1] = true;
            }
        }
        if( floor_was_dirty[layer] ) {
            full_z[layer] = true;
            if( z > minz && layer > 0 ) {
                full_z[layer - 1] = true;
            }
        }
    }
    for( int z = minz; z <= maxz; z++ ) {
        const int layer = map_self.layer_for_z( z );
        if( layer >= 0 && layer < OVERMAP_LAYERS && clear_roof_z[layer] ) {
            map_self.get_cache( z ).vehicle_roof_cache.fill( false );
            full_z[layer] = true;
            if( z > minz && layer > 0 ) {
                full_z[layer - 1] = true;
            }
        }
    }
    for( int z = minz; z <= maxz; z++ ) {
        const int layer = map_self.layer_for_z( z );
        if( layer < 0 || layer >= OVERMAP_LAYERS ) {
            continue;
        }
        if( full_z[layer] ) {
            do_vehicle_caching_tracked( map_self, z, versions_by_z[layer] );
        } else {
            const bool need_partial = dirty_transp_sm[layer].any() ||
                                      ( z < maxz && layer + 1 < OVERMAP_LAYERS &&
                                        dirty_transp_sm[layer + 1].any() );
            if( need_partial && !versions_by_z[layer].empty() ) {
                do_vehicle_caching_dirty_submaps( map_self, z, dirty_transp_sm, versions_by_z[layer] );
            }
        }
        if( level_cache *const ch = map_self.get_cache_lazy( z ) ) {
            ch->vehicle_overlay_dirty = false;
        }
    }
    return any_ver_changed;
}
