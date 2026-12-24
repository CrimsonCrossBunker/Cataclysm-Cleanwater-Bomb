#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/creature_tracker_internal.h"

#include "domains/creatures/ai_reachability.h"
#include "domains/creatures/ai_reachability_fwd.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/safe_reference.h"
#include <algorithm>
#include <chrono>
#include <limits>
#include <map>
#include <new>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/creatures/ai_reachability_owner.h"
#include "domains/systems/cata_compiler_support.h"
#include "domains/creatures/creature_reachability_filter.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/flood_fill.h"
#include "domains/map/level_cache.h"
#include "domains/map/mapdata.h"
#include "domains/map/maptile_fwd.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monster_ai_tier.h"
#include "domains/systems/options.h"
#include "domains/systems/profiling.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"
#include "domains/map/submap.h" // IWYU pragma: keep
#include "domains/systems/type_id.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

void creature_tracker::invalidate_reachability_preparation()
{
    if( reachability_state_ && reachability_state_->preparation ) {
        reachability_state_->preparation->invalidate();
    }
}
void creature_tracker::invalidate_reachability_cache()
{
    dirty_ = true;
    invalidate_reachability_preparation();
}

const ai_reachability::output *creature_tracker::prepare_reachability_geometry()
{
    const int workers = options_manager::get_option<int>(
                            world() != nullptr ? world()->options() : nullptr, "AI_REACHABILITY_WORKERS" );
    const bool session_active = world() != nullptr && world()->mp_hooks() != nullptr &&
                                world()->mp_hooks()->is_session_active( *world() );
    if( workers == 0 || session_active || ccb::sim::is_worker_thread() ) {
        return nullptr;
    }
    if( reachability_state_ && reachability_state_->preparation ) {
        if( const ai_reachability::output *ready = reachability_state_->preparation->result() ) {
            // A local owner view validates each input block before its first use
            // during this flood; tiny zones need not scan the entire bubble.
            return ready;
        }
    }
    if( !ai_reachability::should_prepare( monsters_list.size(),
                                          std::max( reachability_flood_cost_ms_, reachability_bitmap_cost_ms_ ), true ) ) {
        return nullptr;
    }
    try {
        if( !reachability_state_ ) {
            reachability_state_ = std::make_unique<reachability_state>();
        }
        if( !reachability_state_->preparation ) {
            reachability_state_->preparation.emplace( workers == 1 ? 0 : workers );
        }
        ai_reachability::frame &preparation = *reachability_state_->preparation;
        ai_reachability::frame::lease request = preparation.try_acquire();
        if( !request ) {
            return nullptr;
        }
        {
            CATA_PROFILE_SCOPE_NAMED( "ai.reachability.capture" );
            if( !ai_reachability::capture_geometry( creature_tracker_map( *this ), preparation.capture() ) ) {
                return nullptr;
            }
        }
        if( preparation.prepare( request ) ) {
            const ai_reachability::snapshot *values = preparation.captured();
            if( values && ai_reachability::geometry_matches( creature_tracker_map( *this ), *values ) ) {
                return preparation.result();
            }
            preparation.invalidate();
        }
    } catch( const std::bad_alloc & ) {
        // No partial result is published; retain the original owner query.
    }
    return nullptr;
}

void creature_tracker::rebuild_passability_bitmap()
{
    CATA_PROFILE_SCOPE_NAMED( "ai.reachability.passability" );
    map &here = creature_tracker_map( *this );
    // Preserve the original dirty-cache publication point. Geometry-only stamps
    // do not track fields or vehicles: a horizontal result must always come
    // from a fresh capture in this owner interval, never a cached ready frame.
    invalidate_reachability_preparation();
    if( const auto *prepared = prepare_reachability_geometry() ) {
        const ai_reachability::snapshot *values = reachability_state_->preparation->captured();
        if( values && ai_reachability::geometry_matches( here, *values ) ) {
            CATA_PROFILE_SCOPE_NAMED( "ai.reachability.publish_bitmap" );
            passability_bitmap_ = prepared->passable;
            return;
        }
        invalidate_reachability_preparation();
    }
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    fill_passability_bitmap( here, passability_bitmap_ );
    // This is a measured serial alternative, not the parallel wait cost. Keep
    // it until a later serial rebuild or world reset; tiny individual floods
    // must not hide the cost of rebuilding the whole passability bitmap.
    reachability_bitmap_cost_ms_ = std::chrono::duration<double, std::milli>(
                                       std::chrono::steady_clock::now() - start ).count();
}

void creature_tracker::fill_passability_bitmap( const map &terrain, passability_grid &bitmap )
{
    for( int z = terrain.min_z(); z <= terrain.max_z(); z++ ) {
        const level_cache &cache = terrain.get_cache_ref( z );
        const auto &transparent_wo_fields = cache.transparent_cache_wo_fields;
        auto &layer = bitmap[terrain.layer_for_z( z )];
        const bool no_vehicles_on_z = cache.vehicle_list.empty();
        for( int sx = 0; sx < MAPSIZE; ++sx ) {
            const int x0 = sx * SEEX;
            for( int sy = 0; sy < MAPSIZE; ++sy ) {
                const int y0 = sy * SEEY;
                const submap *const sm = terrain.get_submap_at_grid( tripoint_rel_sm{ sx, sy, z } );
                if( sm != nullptr && sm->is_uniform() && sm->field_count == 0 && no_vehicles_on_z ) {
                    const bool uniform_pass = terrain.passable( tripoint_bub_ms( x0, y0, z ) );
                    for( int dx = 0; dx < SEEX; ++dx ) {
                        const int x = x0 + dx;
                        for( int dy = 0; dy < SEEY; ++dy ) {
                            const int y = y0 + dy;
                            layer[x][y] = transparent_wo_fields[x][y] || uniform_pass;
                        }
                    }
                    continue;
                }
                for( int dx = 0; dx < SEEX; ++dx ) {
                    const int x = x0 + dx;
                    for( int dy = 0; dy < SEEY; ++dy ) {
                        const int y = y0 + dy;
                        layer[x][y] = transparent_wo_fields[x][y] ||
                                      terrain.passable( tripoint_bub_ms( x, y, z ) );
                    }
                }
            }
        }
    }
}

void creature_tracker::reset_reachability_zones()
{
    reachability_character_factions_.clear();
    creatures_by_zone_and_faction_.clear();
    if( reachability_state_ ) {
        reachability_state_->regions.clear();
    }
    zone_tick_ = -zone_tick_;
    zone_number_ = 1;
}

creature_tracker::reachability_zones &creature_tracker::zones_for( map &terrain )
{
    if( !reachability_state_ ) {
        reachability_state_ = std::make_unique<reachability_state>();
    }
    auto &zones = reachability_state_->regions[&terrain];
    if( !zones || zones->window.get() != &terrain ) {
        zones = std::make_unique<reachability_zones>();
        zones->window = terrain.get_context_reference();
        ccb::domains::maps::build_map_cache( terrain,  terrain.get_abs_sub().z(), true );
        fill_passability_bitmap( terrain, zones->passable );
    }
    return *zones;
}

creature_tracker::reachable_factions *creature_tracker::reachable_creatures(
    const Creature &origin )
{
    if( reachability_faction_revision_ != faction_revision_ ) {
        invalidate_reachability_cache();
        reachability_faction_revision_ = faction_revision_;
    }
    const bool has_regions = world() != nullptr && world()->mp_hooks() != nullptr &&
                             world()->mp_hooks()->has_regions( *world() );
    if( has_regions ) {
        map &terrain = creature_tracker_map( *this );
        if( !terrain.has_loaded_submap( origin.pos_abs_sm() ) || origin.is_dead_state() ) {
            return nullptr;
        }
        if( dirty_ ) {
            reset_reachability_zones();
            dirty_ = false;
        }
        reachability_zones &zones = zones_for( terrain );
        flood_fill_zone( origin, terrain, zones.passable, &zones, nullptr );
        const auto assigned = zones.assignments.find( &origin );
        return assigned == zones.assignments.end() ? nullptr : &zones.members.at( assigned->second );
    }
    if( reachability_state_ && !reachability_state_->regions.empty() ) {
        invalidate_reachability_cache();
    }
    flood_fill_zone( origin );
    const auto zone = creatures_by_zone_and_faction_.find( origin.get_reachable_zone() );
    return zone == creatures_by_zone_and_faction_.end() ? nullptr : &zone->second;
}

/** This is lazily evaluated on demand. Each creature in a zone is visited
 * as it flood fills, then the zone number is incremented. At the end all creatures in
 * the same zone will have the same zone number assigned, which can be used to have creatures in
 * different zones ignore each other very cheaply.
 */
void creature_tracker::flood_fill_zone( const Creature &origin,
                                        const creature_reachability_filter *occupancy )
{
    if( dirty_ ) {
        reset_reachability_zones();
        rebuild_passability_bitmap();
        dirty_ = false;
    }
    flood_fill_zone( origin, creature_tracker_map( *this ), passability_bitmap_, nullptr, occupancy );
}

namespace
{
template<typename PassabilityGrid>
struct reachability_predicate {
    const PassabilityGrid &bitmap;
    map &here;
    const ai_reachability::output *prepared;
    std::optional<ai_reachability::geometry_view> &geometry;

    CATA_FORCEINLINE bool operator()( const tripoint_bub_ms &loc, int direction ) const {
        if( direction == 0 ) {
            return here.inbounds_z( loc.z() ) &&
                   loc.y() >= 0 && loc.y() < MAPSIZE_Y &&
                   loc.x() >= 0 && loc.x() < MAPSIZE_X &&
                   bitmap[here.layer_for_z( loc.z() )][loc.x()][loc.y()];
        }
        if( prepared && geometry->matches_at( loc, direction ) ) {
            const int layer = here.layer_for_z( loc.z() );
            return direction == 1 ? prepared->up[layer][loc.x()][loc.y()] :
                   prepared->down[layer][loc.x()][loc.y()];
        }
        const auto check_passable_down = [loc, this]( const maptile & mt, const ter_t & ter ) {
            return ( ( ter.movecost != 0 && mt.get_furn_t().movecost >= 0 ) ||
                     ccb::domains::maps::is_transparent_wo_fields( here, loc ) ) &&
                   ( ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ||
                     ter.has_flag( ter_furn_flag::TFLAG_GOES_DOWN ) );
        };
        if( direction == 1 ) {
            const maptile &up = here.maptile_at( loc );
            const ter_t &up_ter = up.get_ter_t();
            return !up_ter.id.is_null() && check_passable_down( up, up_ter );
        }
        if( direction == -1 ) {
            const maptile &up = here.maptile_at( loc + tripoint::above );
            const ter_t &up_ter = up.get_ter_t();
            if( up_ter.id.is_null() ) {
                return false;
            }
            const maptile &down = here.maptile_at( loc );
            const ter_t &down_ter = up.get_ter_t();
            return !down_ter.id.is_null() && check_passable_down( down, down_ter );
        }
        return false;
    }
};
} // namespace

void creature_tracker::flood_fill_zone( const Creature &origin, map &here,
                                        const passability_grid &bitmap, reachability_zones *regional,
                                        const creature_reachability_filter *occupancy )
{
    if( regional ) {
        const auto assigned = regional->assignments.find( &origin );
        if( assigned != regional->assignments.end() ) {
            return;
        }
    } else if( origin.get_reachable_zone() * zone_tick_ > 0 ) {
        return;
    }
    const tripoint_bub_ms start_position = origin.pos_bub( here );
    if( !here.has_loaded_submap( start_position ) ) {
        return;
    }

    CATA_PROFILE_SCOPE_NAMED( "ai.reachability.flood" );
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    if( !reachability_state_ ) {
        try {
            reachability_state_ = std::make_unique<reachability_state>();
        } catch( const std::bad_alloc & ) {
            // Scratch allocation is optional; the original local algorithm is
            // still available. Do not catch exceptions from the flood itself.
        }
    }
    const ai_reachability::output *prepared = regional || here.z_origin() != 0 ?
            nullptr : prepare_reachability_geometry();
    std::optional<ai_reachability::geometry_view> geometry;
    if( prepared ) {
        geometry.emplace( here, *reachability_state_->preparation->captured() );
    }
    const reachability_predicate<passability_grid> passable{ bitmap, here, prepared, geometry };
    std::optional<creature_reachability_filter> local_occupancy;
    if( !occupancy ) {
        local_occupancy.emplace( creature_locations_for_flood() );
        occupancy = &*local_occupancy;
    }
    const int zone = regional ? regional->next_zone : zone_number_ * zone_tick_;
    const auto visit = [this, occupancy, &here, regional, zone]( const tripoint_bub_ms & loc ) {
        const tripoint_abs_ms position = here.get_abs( loc );
        if( !occupancy->may_contain( position ) || ( regional && !here.has_loaded_submap( loc ) ) ) {
            return;
        }
        if( Creature *creature = this->creature_at<Creature>( position, true ) ) {
            if( shared_ptr_fast<Creature> ptr = this->shared_from( *creature ) ) {
                if( !creature->monster_type_id().has_value() ) {
                    reachability_character_factions_.insert( creature->get_monster_faction() );
                }
                if( regional ) {
                    regional->assignments.insert_or_assign( creature, zone );
                    regional->members[zone][creature->get_monster_faction()].emplace_back( std::move( ptr ) );
                } else {
                    creatures_by_zone_and_faction_[zone][creature->get_monster_faction()].emplace_back(
                        std::move( ptr ) );
                    creature->set_reachable_zone( zone );
                }
            }
        }
    };
    if( reachability_state_ ) {
        ff::flood_fill_visit_10_connected( start_position, passable, visit, reachability_state_->flood,
                                           here.z_origin() );
    } else {
        ff::flood_fill_visit_10_connected( start_position, passable, visit, here.z_origin() );
    }
    if( regional ) {
        ++regional->next_zone;
        return;
    }
    if( geometry && geometry->stale() ) {
        // Reads already fell back cell-by-cell, so no partial zone rollback is
        // needed. Rebuild the value preparation before its next admitted use.
        reachability_state_->preparation->invalidate();
    }
    reachability_flood_cost_ms_ = std::max( reachability_flood_cost_ms_ * 0.9,
                                            std::chrono::duration<double, std::milli>(
                                                    std::chrono::steady_clock::now() - start ).count() );
    if( zone_number_ == std::numeric_limits<int>::max() ) {
        zone_number_ = 1;
    } else {
        zone_number_++;
    }
}

creature_reachability_filter creature_tracker::creature_locations_for_flood() const
{
    // Traversal coverage is coarser than the point-query index. Keep it local
    // to this synchronous pass, and use canonical keys rather than current actor positions.
    creature_reachability_filter result;
    for( const auto &entry : monsters_by_location ) {
        result.mark( entry.first );
    }
    for( const auto &person : active_npc ) {
        result.mark( person->pos_abs() );
    }
    if( world() != nullptr && world()->primary_avatar() != nullptr ) {
        result.mark( world()->u().pos_abs() );
    }
    return result;
}

void creature_tracker::precompute_all_zones()
{
    CATA_PROFILE_SCOPE_NAMED( "ai.reachability.precompute" );
    const bool has_regions = world() != nullptr && world()->mp_hooks() != nullptr &&
                             world()->mp_hooks()->has_regions( *world() );
    if( has_regions ) {
        reset_reachability_zones();
        dirty_ = false;
        return;
    }
    if( dirty_ ) {
        reset_reachability_zones();
        rebuild_passability_bitmap();
        dirty_ = false;
    }
    // Snapshot the original order, as before. No worker reads a live creature,
    // runs a flood visitor or assigns zones; later origins observe prior floods.
    std::optional<ccb::domains::creatures::MonsterTierTurnContext> tier_ctx;
    map *tier_map = nullptr;
    if( world() != nullptr && world()->primary_character() != nullptr ) {
        tier_map = &creature_tracker_map( *this );
        tier_ctx.emplace( ccb::domains::creatures::build_monster_tier_context(
                              *world(), *world()->primary_character(), *tier_map ) );
    }
    std::vector<Creature *> needs_zone;
    for( const auto &m : monsters_list ) {
        if( m && !m->is_dead() && !( m->get_reachable_zone() * zone_tick_ > 0 ) ) {
            if( tier_ctx.has_value() && tier_map != nullptr ) {
                const auto tier = ccb::domains::creatures::classify_monster_ai_tier(
                                      *tier_ctx, *world(), *tier_map, *m );
                if( !ccb::domains::creatures::should_run_ai_this_turn( *tier_ctx, *m, tier ) ) {
                    continue;
                }
            }
            needs_zone.push_back( m.get() );
        }
    }
    for( const auto &n : active_npc ) {
        if( n && !n->is_dead() && !( n->get_reachable_zone() * zone_tick_ > 0 ) ) {
            needs_zone.push_back( n.get() );
        }
    }
    if( needs_zone.empty() ) {
        return;
    }
    const creature_reachability_filter occupancy = creature_locations_for_flood();
    // These floods only assign zones; their predicates and visitors invoke no
    // gameplay callbacks or movement. The captured filter ends with this pass.
    // Later lazy floods take a new snapshot, including any intervening movement.
    for( Creature *creature : needs_zone ) {
        flood_fill_zone( *creature, &occupancy );
    }
}

