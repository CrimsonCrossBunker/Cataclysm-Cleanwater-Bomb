#include "domains/creatures/creature_tracker.h"

#include "domains/creatures/ai_reachability_fwd.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster_uid.h"
#include <algorithm>
#include <new>
#include <optional>
#include <ostream>
#include <system_error>
#include <type_traits>
#include <utility>

#include "domains/creatures/creature_tracker_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monster_motion_profile.h"
#include "domains/creatures/monster_target_candidates.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"  // IWYU pragma: keep
#include "domains/systems/type_id.h"
#include "domains/map/map_vision_ops.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

class Character;

static const efftype_id effect_ridden( "ridden" );

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

map &creature_tracker_map( const creature_tracker &ct )
{
    cata_assert( ct.world() != nullptr && ct.world()->active_map_context() != nullptr );
    return ct.world()->current_map();
}

bool creature_tracker::nearby_monster_targets( const tripoint_abs_ms &origin,
        std::vector<shared_ptr_fast<monster>> &out )
{
    out.clear();
    if( monsters_list.size() < 256 ) {
        return false;
    }
    try {
        if( !target_candidates_ || target_candidates_->friendliness_revision != friendliness_revision_ ) {
            auto state = std::make_unique<target_candidate_state>();
            state->friendliness_revision = friendliness_revision_;
            for( const auto &mon : monsters_list ) {
                if( mon->friendly == 0 ) {
                    state->slots.emplace( mon.get(), state->members.size() );
                    state->members.push_back( mon );
                    state->table.add( mon->pos_abs().xy().raw() );
                }
            }
            // Membership is rebuilt on zero/nonzero friendliness transitions.
            // Positions and final attitude checks remain live.
            for( const auto &mon : monsters_list ) {
                if( mon->friendly != 0 ) {
                    state->table.warm( mon->pos_abs().xy().raw() );
                }
            }
            target_candidates_ = std::move( state );
        }
        if( target_candidates_->members.empty() ) {
            return true;
        }
        const monster_target_candidates::indices &indices =
            target_candidates_->table.query( origin.xy().raw() );
        out.reserve( indices.size() );
        for( const std::size_t i : indices ) {
            out.push_back( target_candidates_->members[i] );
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

creature_tracker::~creature_tracker()
{
    for( const shared_ptr_fast<monster> &mon : monsters_list ) {
        if( mon ) {
            mon->friendly.bind_revision_sink( nullptr );
            mon->faction.bind_revision_sink( nullptr );
        }
    }
}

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
    map *here = &creature_tracker_map( *this );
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
    critter.friendly.bind_revision_sink( &friendliness_revision_ );
    critter.faction.bind_revision_sink( &faction_revision_ );
    target_candidates_.reset();
    monsters_list.emplace_back( critter_ptr );
    cache_location( critter.pos_abs(), critter_ptr );
    ++monster_revision_;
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
        if( slot != target_candidates_->slots.end() ) {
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
    monster_motion_profile::frame *const profile =
        world() != nullptr ? world()->active_monster_motion_profile() : nullptr;
    monster_motion_profile::scope timing( profile, monster_motion_profile::stage::position );
    map &here = creature_tracker_map( *this );

    if( critter.is_dead() ) {
        // find ignores dead critters anyway, changing their position in the
        // monsters_by_location map is useless.
        remove_from_location_map( critter );
        ++monster_revision_;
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

    const ccb::sim::session::IMpSessionHooks *const mp_hooks =
        world() != nullptr ? world()->mp_hooks() : nullptr;
    if( mp_hooks != nullptr && mp_hooks->has_regions( *world() ) ) {
        map &primary = *world()->primary_map();
        const tripoint_abs_sm old_sm = project_to<coords::sm>( old_pos );
        const tripoint_abs_sm new_sm = project_to<coords::sm>( new_pos );
        if( square_dist( old_pos, new_pos ) > 1 ||
            mp_hooks->loaded_map_at_sm( *world(), primary,
                                        ccb::protocol::world_coord{ old_sm.x(), old_sm.y(), old_sm.z() } ) !=
            mp_hooks->loaded_map_at_sm( *world(), primary,
                                        ccb::protocol::world_coord{ new_sm.x(), new_sm.y(), new_sm.z() } ) ) {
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
        ++monster_revision_;
        return true;
    }

    monster_motion_profile::increment( profile,
                                       monster_motion_profile::counter::position_fallbacks );
    const auto iter = std::find_if( monsters_list.begin(), monsters_list.end(),
    [&]( const shared_ptr_fast<monster> &ptr ) {
        return ptr.get() == &critter;
    } );
    if( iter != monsters_list.end() ) {
        monsters_by_location.erase( old_pos );
        cache_location( new_pos, *iter );
        ++monster_revision_;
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
    ( *iter )->friendly.bind_revision_sink( nullptr );
    ( *iter )->faction.bind_revision_sink( nullptr );
    removed_this_turn_.emplace( *iter );
    target_candidates_.reset();
    monsters_list.erase( iter );
    ++monster_revision_;
}

void creature_tracker::clear()
{
    for( const shared_ptr_fast<monster> &mon : monsters_list ) {
        if( mon ) {
            mon->friendly.bind_revision_sink( nullptr );
            mon->faction.bind_revision_sink( nullptr );
        }
    }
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
    ++monster_revision_;
    ++npc_revision_;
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
    ++monster_revision_;
}

bool creature_tracker::kill_marked_for_death()
{
    map &here = creature_tracker_map( *this );
    const ccb::sim::session::IMpSessionHooks *const mp_hooks =
        world() != nullptr ? world()->mp_hooks() : nullptr;
    const bool regional = mp_hooks != nullptr && mp_hooks->has_regions( *world() );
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
            const tripoint_abs_sm mon_sm = critter.pos_abs_sm();
            map &owner = mp_hooks->map_for_sm(
                             *world(), *world()->primary_map(),
                             ccb::protocol::world_coord{ mon_sm.x(), mon_sm.y(), mon_sm.z() } );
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
            ++monster_revision_;
        } else {
            ++iter;
        }
    }
    removed_this_turn_.clear();
}

template<typename T>
T *creature_tracker::creature_at( const tripoint_bub_ms &p, bool allow_hallucination )
{
    return creature_at<T>( creature_tracker_map( *this ).get_abs( p ), allow_hallucination );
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
        Character &you = world()->u();
        if( p == you.pos_abs() ) {
            if constexpr( std::is_convertible_v<Character *, T *> ) {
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

template<typename T>
const T *creature_tracker::creature_at( const tripoint_bub_ms &p, bool allow_hallucination ) const
{
    return creature_at<T>( creature_tracker_map( *this ).get_abs( p ), allow_hallucination );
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
