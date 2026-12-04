#include "creature_tracker.h"

#include <ai_reachability.h>
#include <ai_reachability_fwd.h>
#include <coordinates.h>
#include <creature.h>
#include <map_scale_constants.h>
#include <memory_fast.h>
#include <monster_uid.h>
#include <safe_reference.h>
#include <algorithm>
#include <chrono>
#include <limits>
#include <map>
#include <new>
#include <optional>
#include <ostream>
#include <ratio>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>

#include "ai_reachability_owner.h"
#include "avatar.h"
#include "cata_assert.h"
#include "cata_compiler_support.h"
#include "character_id.h"
#include "creature_reachability_filter.h"
#include "current_map.h"
#include "debug.h"
#include "flood_fill.h"
#include "level_cache.h"
#include "map.h"
#include "mapdata.h"
#include "maptile_fwd.h"
#include "mongroup.h"
#include "monster.h"
#include "monster_target_candidates.h"
#include "mp_gamestate.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "npc.h"
#include "options.h"
#include "overmapbuffer.h"
#include "point.h"
#include "profiling.h"
#include "sim/world/world_runtime.h"
#include "string_formatter.h"
#include "submap.h"  // IWYU pragma: keep
#include "thread_pool.h"
#include "type_id.h"
#include "domains/map/map_vision_ops.h"

class Character;

static const efftype_id effect_ridden( "ridden" );

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

namespace
{

map &tracker_map( const creature_tracker &ct )
{
    cata_assert( ct.world() != nullptr && ct.world()->active_map_context() != nullptr );
    return ct.world()->current_map();
}

} // namespace

struct creature_tracker::reachability_zones {
    safe_reference<map> window;
    passability_grid passable;
    // An actor may belong to different zones in two overlapping windows.
    std::unordered_map<const Creature *, int> assignments;
    std::map<int, reachable_factions> members;
    int next_zone = 1;
};

struct creature_tracker::reachability_state {
    // Scratch has no world references. Destroy preparation (and drain workers)
    // before releasing the owner's reusable traversal buffers.
    ff::flood_fill_10_workspace flood;
    std::optional<ai_reachability::frame> preparation;
    std::unordered_map<map *, std::unique_ptr<reachability_zones>> regions;
};

struct creature_tracker::target_candidate_state {
    monster_target_candidates table{ MAX_VIEW_DISTANCE };
    std::unordered_map<const monster *, std::size_t> slots;
};

bool creature_tracker::nearby_monster_targets( const tripoint_abs_ms &origin,
        std::vector<shared_ptr_fast<monster>> &out )
{
    out.clear();
    if( monsters_list.size() < 256 || monsters_list.size() > 4096 ) {
        return false;
    }
    try {
        if( !target_candidates_ ) {
            auto state = std::make_unique<target_candidate_state>();
            for( const auto &mon : monsters_list ) {
                state->slots.emplace( mon.get(), state->slots.size() );
                state->table.add( mon->pos_abs().xy().raw() );
            }
            // Share each coarse window across its observers, regardless of
            // later friendliness changes. Workers see only copied cell values.
            for( const auto &mon : monsters_list ) {
                if( mon->friendly != 0 ) {
                    state->table.warm( mon->pos_abs().xy().raw() );
                }
            }
            target_candidates_ = std::move( state );
        }
        const monster_target_candidates::indices &indices =
            target_candidates_->table.query( origin.xy().raw(), get_thread_pool() );
        out.reserve( indices.size() );
        for( const std::size_t i : indices ) {
            out.push_back( monsters_list[i] );
        }
        return true;
    } catch( const std::bad_alloc & ) {
        target_candidates_.reset();
    } catch( const std::system_error & ) {
        target_candidates_.reset();
    }
    out.clear();
    return false;
}

creature_tracker::creature_tracker() = default;

creature_tracker::~creature_tracker() = default;

shared_ptr_fast<monster> creature_tracker::find( const tripoint_abs_ms &pos ) const
{
    // For small populations, the container's direct lookup is already cheap.
    // The conservative filter only rejects locations that cannot be registered.
    if( monsters_by_location.size() >= 64 && !location_filter_.test( location_bucket( pos ) ) ) {
        return nullptr;
    }
    const auto iter = monsters_by_location.find( pos );
    if( iter != monsters_by_location.end() ) {
        const shared_ptr_fast<monster> &mon_ptr = iter->second;
        if( !mon_ptr->is_dead() ) {
            return mon_ptr;
        }
    }
    return nullptr;
}

shared_ptr_fast<monster> creature_tracker::find_by_uid( const int64_t uid ) const
{
    if( uid <= 0 ) {
        return nullptr;
    }

    const auto iter = std::find_if( monsters_list.begin(), monsters_list.end(),
    [uid]( const shared_ptr_fast<monster> &ptr ) {
        return !ptr->is_dead() && ptr->uid().is_valid() && ptr->uid().get_value() == uid;
    } );
    return iter == monsters_list.end() ? nullptr : *iter;
}

int creature_tracker::temporary_id( const monster &critter ) const
{
    const auto iter = std::find_if( monsters_list.begin(), monsters_list.end(),
    [&]( const shared_ptr_fast<monster> &ptr ) {
        return ptr.get() == &critter;
    } );
    if( iter == monsters_list.end() ) {
        return -1;
    }
    return iter - monsters_list.begin();
}

shared_ptr_fast<monster> creature_tracker::from_temporary_id( const int id )
{
    if( static_cast<size_t>( id ) < monsters_list.size() ) {
        return monsters_list[id];
    } else {
        return nullptr;
    }
}

bool creature_tracker::add( const shared_ptr_fast<monster> &critter_ptr )
{
    cata_assert( critter_ptr );
    map *here = &tracker_map( *this );
    monster &critter = *critter_ptr;

    if( critter.type->id.is_null() ) { // Don't want to spawn null monsters o.O
        return false;
    }

    if( const shared_ptr_fast<monster> existing_mon_ptr = find( critter.pos_abs() ) ) {
        // We can spawn stuff on hallucinations, but we need to kill them first
        if( existing_mon_ptr->is_hallucination() ) {
            existing_mon_ptr->die( here, nullptr );
            // But don't remove - that would change the monster order and could segfault
        } else if( critter.is_hallucination() ) {
            return false;
        } else {
            debugmsg( "there's already a monster at %s", critter.pos_abs().to_string_writable() );
            return false;
        }
    }

    if( MonsterGroupManager::monster_is_blacklisted( critter.type->id ) ) {
        return false;
    }

    critter.ensure_uid();
    if( !critter.uid().is_valid() ) {
        return false;
    }

    const int64_t uid = critter.uid().get_value();
    const auto duplicate = std::find_if( monsters_list.begin(), monsters_list.end(),
    [uid]( const shared_ptr_fast<monster> &ptr ) {
        return ptr->uid().is_valid() && ptr->uid().get_value() == uid;
    } );
    if( duplicate != monsters_list.end() ) {
        return false;
    }

    if( world() != nullptr ) {
        critter.bind_world( world() );
    }
    target_candidates_.reset();
    monsters_list.emplace_back( critter_ptr );
    cache_location( critter.pos_abs(), critter_ptr );
    return true;
}

size_t creature_tracker::location_bucket( const tripoint_abs_ms &pos ) const
{
    return std::hash<tripoint_abs_ms> {}( pos ) % location_filter_.size();
}

void creature_tracker::rebuild_location_filter()
{
    // Publish a complete replacement.  Stale set bits are harmless, but a
    // registered location must never have a clear bit, including after failure.
    decltype( location_filter_ ) rebuilt;
    for( const auto &entry : monsters_by_location ) {
        rebuilt.set( location_bucket( entry.first ) );
    }
    location_filter_ = rebuilt;
    location_filter_updates_ = 0;
}

void creature_tracker::cache_location( const tripoint_abs_ms &pos,
                                       const shared_ptr_fast<monster> &critter )
{
    // Set the bit before the authoritative insertion.  A failed allocation
    // can leave a false positive, never a false negative for an existing entry.
    location_filter_.set( location_bucket( pos ) );
    monsters_by_location[pos] = critter;
    if( target_candidates_ ) {
        const auto slot = target_candidates_->slots.find( critter.get() );
        if( slot == target_candidates_->slots.end() ) {
            target_candidates_.reset();
        } else {
            target_candidates_->table.move( slot->second, pos.xy().raw() );
        }
    }
    if( ++location_filter_updates_ >= std::max<size_t>( 1024, monsters_by_location.size() * 4 ) ) {
        rebuild_location_filter();
    }
}

size_t creature_tracker::size() const
{
    return monsters_list.size();
}

bool creature_tracker::update_pos( const monster &critter, const tripoint_abs_ms &old_pos,
                                   const tripoint_abs_ms &new_pos )
{
    map &here = tracker_map( *this );

    if( critter.is_dead() ) {
        // find ignores dead critters anyway, changing their position in the
        // monsters_by_location map is useless.
        remove_from_location_map( critter );
        return true;
    }

    if( const shared_ptr_fast<monster> new_critter_ptr = find( new_pos ) ) {
        auto &othermon = *new_critter_ptr;
        if( othermon.is_hallucination() ) {
            othermon.die( &here, nullptr );
        } else {
            debugmsg( "update_zombie_pos: wanted to move %s to %s, but new location already has %s",
                      critter.disp_name(), new_pos.to_string_writable(), othermon.disp_name() );
            return false;
        }
    }

    const cata_mp::world_session *const session =
        world() != nullptr ? world()->multiplayer_session() : nullptr;
    if( session != nullptr && session->has_regions() ) {
        map &primary = *world()->primary_map();
        if( square_dist( old_pos, new_pos ) > 1 ||
            session->loaded_map_at( primary, project_to<coords::sm>( old_pos ) ) !=
            session->loaded_map_at( primary, project_to<coords::sm>( new_pos ) ) ) {
            invalidate_reachability_cache();
        }
    }

    // The location index already owns the tracked pointer. Keep the list scan
    // below for missing/mismatched old entries, not for every normal step.
    const auto old = monsters_by_location.find( old_pos );
    if( old != monsters_by_location.end() && old->second.get() == &critter ) {
        const shared_ptr_fast<monster> tracked = old->second;
        monsters_by_location.erase( old );
        cache_location( new_pos, tracked );
        return true;
    }

    const auto iter = std::find_if( monsters_list.begin(), monsters_list.end(),
    [&]( const shared_ptr_fast<monster> &ptr ) {
        return ptr.get() == &critter;
    } );
    if( iter != monsters_list.end() ) {
        monsters_by_location.erase( old_pos );
        cache_location( new_pos, *iter );
        return true;
    } else {
        // We're changing the x/y/z coordinates of a zombie that hasn't been added
        // to the game yet. `add` will update monsters_by_location for us.
        debugmsg( "update_zombie_pos: no %s at %s (moving to %s)",
                  critter.disp_name(), old_pos.to_string_writable(), new_pos.to_string_writable() );
        // Rebuild cache in case the monster actually IS in the game, just bugged
        rebuild_cache();
        return false;
    }
}

void creature_tracker::remove_from_location_map( const monster &critter )
{
    const auto pos_iter = monsters_by_location.find( critter.pos_abs() );
    if( pos_iter != monsters_by_location.end() && pos_iter->second.get() == &critter ) {
        monsters_by_location.erase( pos_iter );
        return;
    }

    // When it's not in the map at its current location, it might still be there under,
    // another location, so look for it.
    const auto iter = std::find_if( monsters_by_location.begin(), monsters_by_location.end(),
    [&]( const decltype( monsters_by_location )::value_type & v ) {
        return v.second.get() == &critter;
    } );
    if( iter != monsters_by_location.end() ) {
        monsters_by_location.erase( iter );
    }
}

void creature_tracker::remove( const monster &critter )
{
    const auto iter = std::find_if( monsters_list.begin(), monsters_list.end(),
    [&]( const shared_ptr_fast<monster> &ptr ) {
        return ptr.get() == &critter;
    } );
    if( iter == monsters_list.end() ) {
        debugmsg( "Tried to remove invalid monster %s", critter.name() );
        return;
    }

    remove_from_location_map( critter );
    removed_this_turn_.emplace( *iter );
    target_candidates_.reset();
    monsters_list.erase( iter );
}

void creature_tracker::clear()
{
    target_candidates_.reset();
    monsters_list.clear();
    monsters_by_location.clear();
    location_filter_.reset();
    location_filter_updates_ = 0;
    removed_this_turn_.clear();
    reachability_flood_cost_ms_ = 0.0;
    reachability_bitmap_cost_ms_ = 0.0;
    reachability_state_.reset();
    creatures_by_zone_and_faction_.clear();
    invalidate_reachability_cache();
}

void creature_tracker::rebuild_cache()
{
    target_candidates_.reset();
    monsters_by_location.clear();
    for( const shared_ptr_fast<monster> &mon_ptr : monsters_list ) {
        cache_location( mon_ptr->pos_abs(), mon_ptr );
    }
    rebuild_location_filter();
}

bool creature_tracker::is_present( const Creature *creature ) const
{
    if( !creature ) {
        return false;
    }
    if( world() != nullptr && creature == world()->primary_character() ) {
        return true;
    }
    if( creature->monster_type_id().has_value() ) {
        if( const auto iter = monsters_by_location.find( creature->pos_abs() );
            iter != monsters_by_location.end() ) {
            if( static_cast<const Creature *>( iter->second.get() ) == creature ) {
                return !iter->second->is_dead();
            }
        }
        return false;
    }
    for( const shared_ptr_fast<npc> &cur_npc : active_npc ) {
        if( static_cast<const Creature *>( cur_npc.get() ) == creature ) {
            return !cur_npc->is_dead();
        }
    }
    return false;
}

void creature_tracker::swap_positions( monster &first, monster &second )
{
    if( first.pos_abs() == second.pos_abs() ) {
        return;
    }

    if( first.get_reachable_zone() != second.get_reachable_zone() ) {
        invalidate_reachability_cache();
    }

    // Either of them may be invalid!
    const auto first_iter = monsters_by_location.find( first.pos_abs() );
    const auto second_iter = monsters_by_location.find( second.pos_abs() );
    // implied: first_iter != second_iter

    shared_ptr_fast<monster> first_ptr;
    if( first_iter != monsters_by_location.end() ) {
        first_ptr = first_iter->second;
        monsters_by_location.erase( first_iter );
    }

    shared_ptr_fast<monster> second_ptr;
    if( second_iter != monsters_by_location.end() ) {
        second_ptr = second_iter->second;
        monsters_by_location.erase( second_iter );
    }
    // implied: (first_ptr != second_ptr) or (first_ptr == nullptr && second_ptr == nullptr)

    const tripoint_abs_ms temp = second.pos_abs();
    second.spawn( first.pos_abs() );
    first.spawn( temp );

    // If the pointers have been taken out of the list, put them back in.
    if( first_ptr ) {
        cache_location( first.pos_abs(), first_ptr );
    }
    if( second_ptr ) {
        cache_location( second.pos_abs(), second_ptr );
    }
}

bool creature_tracker::kill_marked_for_death()
{
    map &here = tracker_map( *this );
    const cata_mp::world_session *const session =
        world() != nullptr ? world()->multiplayer_session() : nullptr;
    const bool regional = session != nullptr && session->has_regions();
    // Important: `Creature::die` must not be called after creature objects (NPCs, monsters) have
    // been removed, the dying creature could still have a pointer (the killer) to another creature.
    bool monster_is_dead = false;
    // Copy the list so we can iterate the copy safely *and* add new monsters from within monster::die
    // This happens for example with blob monsters (they split into two smaller monsters).
    const auto copy = monsters_list;
    for( const shared_ptr_fast<monster> &mon_ptr : copy ) {
        cata_assert( mon_ptr );
        monster &critter = *mon_ptr;
        if( !critter.is_dead() ) {
            continue;
        }
        dbg( D_INFO ) << string_format( "cleanup_dead: critter at %s hp:%d %s",
                                        critter.pos_abs().to_string_writable(),
                                        critter.get_hp(), critter.name() );
        if( regional ) {
            map &owner = session->map_for( *world()->primary_map(), critter.pos_abs_sm() );
            const swap_map context( owner );
            critter.die( &owner, nullptr );
        } else {
            critter.die( &here, nullptr );
        }
        monster_is_dead = true;
    }

    return monster_is_dead;
}

void creature_tracker::remove_dead()
{
    // Can't use game::all_monsters() as it would not contain *dead* monsters.
    for( auto iter = monsters_list.begin(); iter != monsters_list.end(); ) {
        monster *const critter = iter->get();
        if( critter->is_dead() ) {
            remove_from_location_map( *critter );
            target_candidates_.reset();
            iter = monsters_list.erase( iter );
        } else {
            ++iter;
        }
    }
    removed_this_turn_.clear();
}

template<typename T>
T *creature_tracker::creature_at( const tripoint_bub_ms &p, bool allow_hallucination )
{
    return creature_at<T>( tracker_map( *this ).get_abs( p ), allow_hallucination );
}

template<typename T>
T *creature_tracker::creature_at( const tripoint_abs_ms &p, bool allow_hallucination )
{
    if( const shared_ptr_fast<monster> mon_ptr = find( p ) ) {
        if( !allow_hallucination && mon_ptr->is_hallucination() ) {
            return nullptr;
        }
        // if we wanted to check for an NPC / player / avatar,
        // there is sometimes a monster AND an NPC/player there at the same time.
        // because the NPC/player etc may be riding that monster.
        // so only return the monster if we were actually looking for a monster.
        // otherwise, keep looking for the rider.
        // creature_at<creature> or creature_at() with no template will still default to returning monster first,
        // which is ok for the occasions where that happens.
        if( !mon_ptr->has_effect( effect_ridden ) || ( std::is_same_v<T, monster> ||
                std::is_same_v<T, Creature> || std::is_same_v<T, const monster> ||
                std::is_same_v<T, const Creature> ) ) {
            if constexpr( std::is_convertible_v<monster *, T *> ) {
                return mon_ptr.get();
            }
            return nullptr;
        }
    }
    constexpr bool is_npc = std::is_same_v<T, npc> || std::is_same_v<T, const npc>;
    if( !is_npc && world() != nullptr && world()->primary_avatar() != nullptr ) {
        avatar &you = world()->u();
        if( p == you.pos_abs() ) {
            if constexpr( std::is_convertible_v<avatar *, T *> ) {
                return &you;
            }
            return nullptr;
        }
    }
    for( auto &cur_npc : active_npc ) {
        if( cur_npc->pos_abs() == p && !cur_npc->is_dead() ) {
            if constexpr( std::is_convertible_v<npc *, T *> ) {
                return cur_npc.get();
            }
            return nullptr;
        }
    }
    return nullptr;
}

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
    const bool session_active = world() != nullptr && world()->multiplayer_session() != nullptr &&
                                cata_mp::is_session_active( *world()->multiplayer_session() );
    if( workers == 0 || session_active || is_pool_worker_thread() ) {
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
            if( !ai_reachability::capture_geometry( tracker_map( *this ), preparation.capture() ) ) {
                return nullptr;
            }
        }
        if( preparation.prepare( request ) ) {
            const ai_reachability::snapshot *values = preparation.captured();
            if( values && ai_reachability::geometry_matches( tracker_map( *this ), *values ) ) {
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
    map &here = tracker_map( *this );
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
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; z++ ) {
        const level_cache &cache = terrain.get_cache_ref( z );
        const auto &transparent_wo_fields = cache.transparent_cache_wo_fields;
        auto &layer = bitmap[z + OVERMAP_DEPTH];
        for( int x = 0; x < MAPSIZE_X; x++ ) {
            for( int y = 0; y < MAPSIZE_Y; y++ ) {
                tripoint_bub_ms loc( x, y, z );
                layer[x][y] = transparent_wo_fields[x][y] || terrain.passable( loc );
            }
        }
    }
}

void creature_tracker::reset_reachability_zones()
{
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
    const cata_mp::world_session *const session =
        world() != nullptr ? world()->multiplayer_session() : nullptr;
    if( session != nullptr && session->has_regions() ) {
        map &terrain = tracker_map( *this );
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
    flood_fill_zone( origin, tracker_map( *this ), passability_bitmap_, nullptr, occupancy );
}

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
    const ai_reachability::output *prepared = regional ? nullptr : prepare_reachability_geometry();
    std::optional<ai_reachability::geometry_view> geometry;
    if( prepared ) {
        geometry.emplace( here, *reachability_state_->preparation->captured() );
    }
    struct reachability_predicate {
        const passability_grid &bitmap;
        map &here;
        const ai_reachability::output *prepared;
        std::optional<ai_reachability::geometry_view> &geometry;

        // Keep the per-cell check inline even when scratch is passed by reference.
        CATA_FORCEINLINE bool operator()( const tripoint_bub_ms &loc, int direction ) const {
            if( direction == 0 ) {
                return loc.z() >= -OVERMAP_DEPTH && loc.z() <= OVERMAP_HEIGHT &&
                       loc.y() >= 0 && loc.y() < MAPSIZE_Y &&
                       loc.x() >= 0 && loc.x() < MAPSIZE_X &&
                       bitmap[loc.z() + OVERMAP_DEPTH][loc.x()][loc.y()];
            }

            if( prepared && geometry->matches_at( loc, direction ) ) {
                return direction == 1 ? prepared->up[loc.z() + OVERMAP_DEPTH][loc.x()][loc.y()] :
                       prepared->down[loc.z() + OVERMAP_DEPTH][loc.x()][loc.y()];
            }

            auto check_location_passable_down = [loc, this]( const maptile & mt, const ter_t & ter ) {
                return ( ( ter.movecost != 0 && mt.get_furn_t().movecost >= 0 ) ||
                         ccb::domains::maps::is_transparent_wo_fields( here,  loc ) ) &&
                       ( ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ||
                         ter.has_flag( ter_furn_flag::TFLAG_GOES_DOWN ) );
            };

            if( direction == 1 ) {
                const maptile &up = here.maptile_at( loc );
                const ter_t &up_ter = up.get_ter_t();
                if( up_ter.id.is_null() ) {
                    return false;
                }
                if( check_location_passable_down( up, up_ter ) ) {
                    return true;
                }
            }
            if( direction == -1 ) {
                const maptile &up = here.maptile_at( loc + tripoint::above );
                const ter_t &up_ter = up.get_ter_t();
                if( up_ter.id.is_null() ) {
                    return false;
                }
                const maptile &down = here.maptile_at( loc );
                const ter_t &down_ter = up.get_ter_t();
                if( down_ter.id.is_null() ) {
                    return false;
                }
                if( check_location_passable_down( down, down_ter ) ) {
                    return true;
                }
            }
            return false;
        }
    };
    const reachability_predicate passable{ bitmap, here, prepared, geometry };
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
        ff::flood_fill_visit_10_connected( start_position, passable, visit, reachability_state_->flood );
    } else {
        ff::flood_fill_visit_10_connected( start_position, passable, visit );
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
    const cata_mp::world_session *const session =
        world() != nullptr ? world()->multiplayer_session() : nullptr;
    if( session != nullptr && session->has_regions() ) {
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
    std::vector<Creature *> needs_zone;
    for( const auto &m : monsters_list ) {
        if( m && !m->is_dead() && !( m->get_reachable_zone() * zone_tick_ > 0 ) ) {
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

template<typename T>
const T *creature_tracker::creature_at( const tripoint_bub_ms &p, bool allow_hallucination ) const
{
    return creature_at<T>( tracker_map( *this ).get_abs( p ), allow_hallucination );
}

template<typename T>
const T *creature_tracker::creature_at( const tripoint_abs_ms &p, bool allow_hallucination ) const
{
    return const_cast<creature_tracker *>( this )->creature_at<T>( p, allow_hallucination );
}

template const monster *creature_tracker::creature_at<monster>( const tripoint_bub_ms &,
        bool ) const;
template const monster *creature_tracker::creature_at<monster>( const tripoint_abs_ms &,
        bool ) const;
template monster *creature_tracker::creature_at<monster>( const tripoint_bub_ms &, bool );
template monster *creature_tracker::creature_at<monster>( const tripoint_abs_ms &, bool );
template const npc *creature_tracker::creature_at<npc>( const tripoint_bub_ms &, bool ) const;
template const npc *creature_tracker::creature_at<npc>( const tripoint_abs_ms &, bool ) const;
template npc *creature_tracker::creature_at<npc>( const tripoint_bub_ms &, bool );
template npc *creature_tracker::creature_at<npc>( const tripoint_abs_ms &, bool );
template const avatar *creature_tracker::creature_at<avatar>( const tripoint_bub_ms &, bool ) const;
template const avatar *creature_tracker::creature_at<avatar>( const tripoint_abs_ms &, bool ) const;
template avatar *creature_tracker::creature_at<avatar>( const tripoint_bub_ms &, bool );
template avatar *creature_tracker::creature_at<avatar>( const tripoint_abs_ms &, bool );
template const Character *creature_tracker::creature_at<Character>( const tripoint_bub_ms &,
        bool ) const;
template const Character *creature_tracker::creature_at<Character>( const tripoint_abs_ms &,
        bool ) const;
template Character *creature_tracker::creature_at<Character>( const tripoint_bub_ms &, bool );
template Character *creature_tracker::creature_at<Character>( const tripoint_abs_ms &, bool );
template const Creature *creature_tracker::creature_at<Creature>( const tripoint_bub_ms &,
        bool ) const;
template const Creature *creature_tracker::creature_at<Creature>( const tripoint_abs_ms &,
        bool ) const;
template Creature *creature_tracker::creature_at<Creature>( const tripoint_bub_ms &, bool );
template Creature *creature_tracker::creature_at<Creature>( const tripoint_abs_ms &, bool );
