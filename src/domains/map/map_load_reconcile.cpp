#include "map_internal.h"

#include <chrono>
#include <cstdlib>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/items/item_crafting_ops.h"
#include "domains/map/tinymap.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/vehicles/vehicle.h"
#include "sim/world/world_runtime.h"

namespace
{

void reconcile_loaded_craft_location( item_location &loc,
                                      ccb::sim::WorldRuntime *const wr,
                                      craft_reservation_index *const index,
                                      std::vector<int64_t> &seen )
{
    item *const it = loc.get_item();
    if( it == nullptr || !it->is_craft() ) {
        return;
    }
    const bool live = ccb::domains::items::get_passive_started_at( *it ) !=
                      calendar::before_time_starts;
    const int64_t token = ccb::domains::items::peek_reservation_owner_token( *it );
    if( !live && token == 0 ) {
        return;
    }
    if( live && token == 0 &&
        ccb::domains::items::get_env_check_at( *it ) == calendar::before_time_starts ) {
        ccb::domains::items::set_env_check_at( *it, calendar::now( wr ) );
    }
    if( index != nullptr ) {
        index->rebuild_for_craft( loc );
    }
    const int64_t updated_token = ccb::domains::items::peek_reservation_owner_token( *it );
    if( updated_token != 0 ) {
        seen.push_back( updated_token );
    }
}

double slow_turn_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}

struct LoadedItemReconciler {
    ccb::sim::WorldRuntime *wr = nullptr;
    item_wakeup_manager *wakeups = nullptr;
    craft_reservation_index *index = nullptr;
    std::vector<int64_t> seen;

    explicit LoadedItemReconciler( map &m, const bool full_rebuild = false )
        : wr( m.world() ),
          wakeups( wr != nullptr ? wr->item_wakeups() : nullptr ),
          index( wr != nullptr ? & get_craft_reservations( *wr ) : nullptr ) {
        if( full_rebuild && index != nullptr ) {
            index->clear();
        }
    }

    void walk_item( item_location loc ) {
        if( !loc || loc.get_item() == nullptr ) {
            return;
        }
        reconcile_loaded_craft_location( loc, wr, index, seen );
        if( wakeups != nullptr ) {
            wakeups->rebuild_for_item( loc );
        }
        for( item *child : loc.get_item()->all_items_top() ) {
            walk_item( item_location( loc, child ) );
        }
    }

    void walk_submap_ground( map &m, submap &sm, const tripoint_rel_sm &grid ) {
        if( sm.is_uniform() ) {
            return;
        }
        for( int sx = 0; sx < SEEX; ++sx ) {
            for( int sy = 0; sy < SEEY; ++sy ) {
                // Check const get_items() first so empty tiles never dirty clean loaded submaps.
                if( std::as_const( sm ).get_items( { sx, sy } ).empty() ) {
                    continue;
                }
                for( item &it : sm.get_items( { sx, sy } ) ) {
                    const tripoint_bub_ms p( sx + grid.x() * SEEX,
                                             sy + grid.y() * SEEY, grid.z() );
                    walk_item( item_location( map_cursor( m, m.get_abs( p ) ), &it ) );
                }
            }
        }
    }

    void walk_grid_xy( map &m, const int gridx, const int gridy,
                       const int zmin, const int zmax ) {
        for( int gridz = zmin; gridz <= zmax; ++gridz ) {
            const tripoint_rel_sm grid{ gridx, gridy, gridz };
            if( submap *const sm = m.get_submap_at_grid( grid ) ) {
                walk_submap_ground( m, *sm, grid );
            }
        }
    }

    void walk_vehicle( vehicle &veh ) {
        for( const vpart_reference &vpr : veh.get_all_parts() ) {
            vehicle_part &vp = veh.part( vpr.part_index() );
            for( item &it : veh.get_items( vp ) ) {
                walk_item( item_location( vehicle_cursor( veh, vpr.part_index() ), &it ) );
            }
        }
    }

    void walk_character( Character &c ) {
        for( item_location &loc : c.all_items_loc() ) {
            if( loc && loc.get_item() != nullptr ) {
                reconcile_loaded_craft_location( loc, wr, index, seen );
                if( wakeups != nullptr ) {
                    wakeups->rebuild_for_item( loc );
                }
            }
        }
    }

    void finish() const {
        if( index == nullptr ) {
            return;
        }
        for( const int64_t token : seen ) {
            const craft_reservation_index::record *rec = index->find( token );
            if( rec != nullptr && rec->empty() ) {
                index->erase( token );
            }
        }
    }
};

} // namespace

bool ccb::internal::map_split::omt_submaps_complete(
    mapbuffer &mb, const tripoint_abs_sm &grid_sm_base )
{
    for( int gridx = 0; gridx <= 1; gridx++ ) {
        for( int gridy = 0; gridy <= 1; gridy++ ) {
            for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
                const tripoint grid_pos( gridx, gridy, gridz );
                if( !mb.submap_exists( grid_sm_base.xy() + grid_pos ) ) {
                    return false;
                }
            }
        }
    }
    return true;
}

bool ccb::internal::map_split::generate_incomplete_omt(
    map &here, mapbuffer &mb, const tripoint_abs_omt &grid_abs_omt,
    const bool main_inbounds, bool &main_requires_cleanup,
    const std::optional<int> lazy_focus_z )
{
    smallmap tmp_map( here.world() );
    swap_map swap( *tmp_map.cast_to_map() );
    tmp_map.main_cleanup_override( false );
    const tripoint_abs_omt generation_point( grid_abs_omt.xy(),
            std::clamp( grid_abs_omt.z(), -OVERMAP_DEPTH, OVERMAP_HEIGHT ) );
    const double slow_ms = slow_turn_threshold_ms();
    const auto gen_t0 = slow_ms > 0.0 ? std::chrono::steady_clock::now()
                        : std::chrono::steady_clock::time_point{};
    tmp_map.cast_to_map()->generate(
        generation_point, calendar::now( here.world() ), true, true, lazy_focus_z );
    if( slow_ms > 0.0 ) {
        const double gen_ms = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - gen_t0 ).count();
        if( gen_ms >= 5.0 ) {
            DebugLog( D_WARNING, D_MAIN )
                    << "slow loadn_gen: omt=" << generation_point.to_string()
                    << " ter=" << here.overmaps().ter_existing( generation_point ).id().str()
                    << " ms=" << gen_ms;
        }
    }
    main_requires_cleanup |= main_inbounds && tmp_map.is_main_cleanup_queued();

    const tripoint_abs_sm grid_sm_base = project_to<coords::sm>( grid_abs_omt );
    for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
        const tripoint_abs_sm pos = { grid_sm_base.xy(), gridz };
        if( !mb.submap_exists( pos ) ) {
            dbg( D_ERROR ) << "failed to generate a submap at " << pos;
            debugmsg( "failed to generate a submap at %s", pos.to_string() );
            return false;
        }
    }
    return true;
}

void ccb::internal::map_split::reconcile_loaded_submaps(
    map &map_self, const std::vector<tripoint_rel_sm> &loaded_grids )
{
    LoadedItemReconciler reconciler( map_self, /*full_rebuild=*/false );
    for( const tripoint_rel_sm &grid : loaded_grids ) {
        submap *const sm = map_self.get_submap_at_grid( grid );
        if( sm == nullptr ) {
            continue;
        }
        reconciler.walk_submap_ground( map_self, *sm, grid );
        for( const std::unique_ptr<vehicle> &veh_ptr : sm->vehicles ) {
            if( veh_ptr != nullptr ) {
                reconciler.walk_vehicle( *veh_ptr );
            }
        }
    }
    reconciler.finish();
}

void map::reconcile_loaded_items( const reconcile_scope scope )
{
    LoadedItemReconciler reconciler( *this, scope == reconcile_scope::full_rebuild );

    const int zmin = grid_view_.zlevels() ? min_z() : abs_sub.z();
    const int zmax = grid_view_.zlevels() ? max_z() : abs_sub.z();
    for( int gridx = 0; gridx < grid_view_.mapsize(); gridx++ ) {
        for( int gridy = 0; gridy < grid_view_.mapsize(); gridy++ ) {
            reconciler.walk_grid_xy( *this, gridx, gridy, zmin, zmax );
        }
    }

    for( wrapped_vehicle &wv : get_vehicles() ) {
        if( wv.v != nullptr ) {
            reconciler.walk_vehicle( *wv.v );
        }
    }

    if( world() != nullptr ) {
        if( Character *const u = world()->primary_avatar() ) {
            reconciler.walk_character( *u );
        }
        if( creature_tracker *const creatures = world()->creatures() ) {
            for( npc &n : creatures->all_npcs() ) {
                reconciler.walk_character( n );
            }
        }
    }

    reconciler.finish();
}
