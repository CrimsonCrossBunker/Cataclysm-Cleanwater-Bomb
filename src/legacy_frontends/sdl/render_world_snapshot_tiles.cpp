#if defined(TILES)

#include "legacy_frontends/sdl/render_world_snapshot_tiles.h"

#include <cstddef>
#include <map>
#include <optional>
#include <utility>

#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_render_view.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/map.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/point.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/tile_layer_capture.h"

namespace ccb::legacy_frontends::sdl_snapshot
{

bool has_vehicle_ladders_on_z( const map &here, const int zlevel ) noexcept
{
    for( const auto &entry : here.cached_veh_ladders ) {
        if( entry.first.z() == zlevel ) {
            return true;
        }
    }
    return false;
}

void capture_above_shadow_for_tile( map &here, Character &you, const tripoint_bub_ms &p,
                                    const int observer_z, const int observer_z_range,
                                    const creature_tracker &creatures,
                                    render_world_snapshot &snap )
{
    tripoint_bub_ms scan_p( p + tripoint::above );
    const Creature *pcritter = nullptr;
    while( pcritter == nullptr && scan_p.z() <= here.max_z() &&
           !ccb::domains::maps::dont_draw_lower_floor( here, scan_p ) &&
           scan_p.z() - observer_z <= observer_z_range ) {
        pcritter = creatures.creature_at( scan_p, true );
        scan_p.z()++;
    }
    if( pcritter == nullptr ) {
        return;
    }
    render_above_shadow entry;
    entry.has_shadow = true;
    if( scan_p.z() - 1 > observer_z && you.sees( here, *pcritter ) ) {
        entry.disposition = capture_creature_disposition( here, you, *pcritter );
    }
    snap.above_shadows.emplace_back( p, std::move( entry ) );
}

void capture_tile_override_layers( map &here, const Character &you, const tile_render_info &tri,
                                   const tile_render_info::sprite &var,
                                   const render_snapshot_capture_request &req,
                                   const bool legacy_no_fog, const bool nv_active,
                                   const bool has_veh_ladders_on_z,
                                   render_world_snapshot &snap )
{
    const tripoint_bub_ms &pos = tri.view.pos;
    const bool has_ter_ov = req.terrain_override != nullptr && !req.terrain_override->empty();
    const bool has_furn_ov = req.furniture_override != nullptr && !req.furniture_override->empty();
    const bool has_trap_ov = req.trap_override != nullptr && !req.trap_override->empty();
    const bool has_graf_ov = req.graffiti_override != nullptr && !req.graffiti_override->empty();
    const bool need_furn_ladder_check = has_veh_ladders_on_z && !var.invisible[0];

    if( !has_ter_ov && !has_furn_ov && !has_trap_ov && !has_graf_ov && !need_furn_ladder_check ) {
        return;
    }
    const auto neighborhood_has = [&]( const auto & m ) {
        if( m.find( pos ) != m.end() ) {
            return true;
        }
        for( const point &d : neighborhood ) {
            if( m.find( pos + d ) != m.end() ) {
                return true;
            }
        }
        return false;
    };

    const bool ter_hit = has_ter_ov && neighborhood_has( *req.terrain_override );
    bool furn_hit = has_furn_ov && neighborhood_has( *req.furniture_override );
    if( !furn_hit && need_furn_ladder_check ) {
        furn_hit = ccb::domains::maps::vehicle_ladder_furniture_at( here, pos ).has_value();
        if( !furn_hit ) {
            for( std::size_t i = 0; i < neighborhood.size(); ++i ) {
                if( !var.invisible[i + 1] &&
                    ccb::domains::maps::vehicle_ladder_furniture_at( here, pos + neighborhood[i] ).has_value() ) {
                    furn_hit = true;
                    break;
                }
            }
        }
    }
    const bool trap_hit = has_trap_ov && neighborhood_has( *req.trap_override );
    const bool graf_hit = has_graf_ov &&
                          req.graffiti_override->find( pos ) != req.graffiti_override->end();
    if( !ter_hit && !furn_hit && !trap_hit && !graf_hit ) {
        return;
    }

    render_tile_override_views views;
    const tile_layer_capture_input input{ pos, var.ll, var.invisible, var, nv_active, legacy_no_fog };
    if( ter_hit ) {
        static const std::map<tripoint_bub_ms, ter_id> empty_ter_ov;
        views.terrain = capture_terrain_layer(
                            here, you, input,
                            req.terrain_override != nullptr ? *req.terrain_override : empty_ter_ov );
    }
    if( furn_hit ) {
        static const std::map<tripoint_bub_ms, furn_id> empty_furn_ov;
        views.furniture = capture_furniture_layer(
                              here, you, input,
                              req.furniture_override != nullptr ? *req.furniture_override : empty_furn_ov );
    }
    if( trap_hit ) {
        static const std::map<tripoint_bub_ms, trap_id> empty_trap_ov;
        views.trap = capture_trap_layer(
                         here, you, input,
                         req.trap_override != nullptr ? *req.trap_override : empty_trap_ov );
    }
    if( graf_hit && req.graffiti_override != nullptr ) {
        const auto git = req.graffiti_override->find( pos );
        if( git != req.graffiti_override->end() && git->second ) {
            views.has_graffiti_override = true;
            views.graffiti_text = ccb::domains::maps::graffiti_at( here, pos );
            views.graffiti_rotation = here.passable( pos ) ? 1 : 0;
        }
    }
    snap.override_views.emplace_back( pos, std::move( views ) );
}

void compute_view_snapshot_populated_z_mask(
    view_snapshot &cache, const int draw_min_z, const int max_z,
    const int min_row, const int max_row )
{
    cache.populated_z_mask.reset();
    cache.populated_min_z = max_z + 1;
    for( int zlevel = draw_min_z; zlevel <= max_z; ++zlevel ) {
        const int layer_idx = zlevel + OVERMAP_DEPTH;
        if( layer_idx < 0 || layer_idx >= OVERMAP_LAYERS ) {
            continue;
        }
        bool has_tiles = false;
        for( int row = min_row; row < max_row; ++row ) {
            if( const auto *const pts = cache.tiles[zlevel].find( row );
                pts != nullptr && pts->size() > 0 ) {
                has_tiles = true;
                break;
            }
        }
        if( has_tiles ) {
            cache.populated_z_mask.set( layer_idx );
            cache.populated_min_z = std::min( cache.populated_min_z, zlevel );
        }
    }
    cache.has_populated_z_mask = true;
}

} // namespace ccb::legacy_frontends::sdl_snapshot

#endif // TILES
