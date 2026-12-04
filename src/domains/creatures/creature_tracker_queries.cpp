#include "creature_tracker.h"

#include <type_traits>

#include "avatar.h"
#include "character_id.h"
#include "creature.h"
#include "monster.h"
#include "npc.h"
#include "overmapbuffer.h"
#include "sim/world/world_runtime.h"

npc *creature_tracker::find_npc( character_id id ) const
{
    if( world() == nullptr || world()->overmaps() == nullptr ) {
        return nullptr;
    }
    return world()->overmaps()->find_npc( id ).get();
}

npc *creature_tracker::find_npc_by_unique_id( const std::string &unique_id ) const
{
    if( world() == nullptr || world()->overmaps() == nullptr ) {
        return nullptr;
    }
    return world()->overmaps()->find_npc_by_unique_id( unique_id ).get();
}

template<typename T>
shared_ptr_fast<T> creature_tracker::shared_from( const T &critter ) const
{
    if( world() != nullptr &&
        static_cast<const Creature *>( &critter ) ==
        static_cast<const Creature *>( world()->primary_character() ) ) {
        if( primary_character_shared_ ) {
            return std::dynamic_pointer_cast<T>( primary_character_shared_ );
        }
        if( world()->primary_avatar() != nullptr ) {
            return std::dynamic_pointer_cast<T>(
            shared_ptr_fast<Character>( world()->primary_character(), []( Character * ) {} ) );
        }
    }
    if( const shared_ptr_fast<monster> mon_ptr = find( critter.pos_abs() ) ) {
        if( static_cast<const Creature *>( mon_ptr.get() ) == static_cast<const Creature *>( &critter ) ) {
            return std::dynamic_pointer_cast<T>( mon_ptr );
        }
    }
    for( const shared_ptr_fast<npc> &cur_npc : active_npc ) {
        if( static_cast<const Creature *>( cur_npc.get() ) == static_cast<const Creature *>( &critter ) ) {
            return std::dynamic_pointer_cast<T>( cur_npc );
        }
    }
    return nullptr;
}

template shared_ptr_fast<Creature> creature_tracker::shared_from<Creature>
( const Creature & ) const;
template shared_ptr_fast<Character> creature_tracker::shared_from<Character>(
    const Character & ) const;
template shared_ptr_fast<avatar> creature_tracker::shared_from<avatar>( const avatar & ) const;
template shared_ptr_fast<monster> creature_tracker::shared_from<monster>( const monster & ) const;
template shared_ptr_fast<npc> creature_tracker::shared_from<npc>( const npc & ) const;

template<typename T>
T *creature_tracker::critter_by_id( const character_id &id ) const
{
    if( world() != nullptr && world()->primary_character() != nullptr &&
        id == world()->player().getID() ) {
        if constexpr( std::is_convertible_v<avatar *, T *> ) {
            return world()->primary_avatar();
        } else {
            return nullptr;
        }
    }
    return find_npc( id );
}

template Character *creature_tracker::critter_by_id<Character>( const character_id & ) const;
template npc *creature_tracker::critter_by_id<npc>( const character_id & ) const;
template Creature *creature_tracker::critter_by_id<Creature>( const character_id & ) const;

template<>
bool tracker_non_dead_range<monster>::iterator::valid()
{
    current = iter->lock();
    return current && !current->is_dead();
}

template<>
bool tracker_non_dead_range<npc>::iterator::valid()
{
    current = iter->lock();
    return current && !current->is_dead();
}

template<>
bool tracker_non_dead_range<Creature>::iterator::valid()
{
    current = iter->lock();
    return current && current->is_alive_in_range();
}

tracker_monster_range::tracker_monster_range( const creature_tracker &ct )
{
    const auto &monsters = ct.get_monsters_list();
    items.insert( items.end(), monsters.begin(), monsters.end() );
}

tracker_npc_range::tracker_npc_range( const creature_tracker &ct )
{
    items.insert( items.end(), ct.active_npc.begin(), ct.active_npc.end() );
}

tracker_creature_range::tracker_creature_range( const creature_tracker &ct )
{
    if( ct.primary_character_shared_ ) {
        u = ct.primary_character_shared_;
    } else if( ct.world() != nullptr && ct.world()->primary_character() != nullptr ) {
        u = shared_ptr_fast<Character>( ct.world()->primary_character(), []( Character * ) {} );
    }
    const auto &monsters = ct.get_monsters_list();
    items.insert( items.end(), monsters.begin(), monsters.end() );
    items.insert( items.end(), ct.active_npc.begin(), ct.active_npc.end() );
    if( u ) {
        items.emplace_back( u );
    }
}

tracker_creature_range creature_tracker::all_creatures() const
{
    return tracker_creature_range( *this );
}

tracker_monster_range creature_tracker::all_monsters() const
{
    return tracker_monster_range( *this );
}

tracker_npc_range creature_tracker::all_npcs() const
{
    return tracker_npc_range( *this );
}

std::vector<Creature *> creature_tracker::get_creatures_if(
    const std::function<bool( const Creature & )> &pred ) const
{
    std::vector<Creature *> result;
    for( Creature &critter : all_creatures() ) {
        if( pred( critter ) ) {
            result.push_back( &critter );
        }
    }
    return result;
}

std::vector<Character *> creature_tracker::get_characters_if(
    const std::function<bool( const Character & )> &pred ) const
{
    std::vector<Character *> result;
    if( world() != nullptr && world()->primary_character() != nullptr && pred( world()->player() ) ) {
        result.push_back( world()->primary_character() );
    }
    for( npc &guy : all_npcs() ) {
        if( pred( guy ) ) {
            result.push_back( &guy );
        }
    }
    return result;
}

std::vector<npc *> creature_tracker::get_npcs_if(
    const std::function<bool( const npc & )> &pred ) const
{
    std::vector<npc *> result;
    for( npc &guy : all_npcs() ) {
        if( pred( guy ) ) {
            result.push_back( &guy );
        }
    }
    return result;
}

Creature *creature_tracker::get_creature_if(
    const std::function<bool( const Creature & )> &pred ) const
{
    for( Creature &critter : all_creatures() ) {
        if( pred( critter ) ) {
            return &critter;
        }
    }
    return nullptr;
}