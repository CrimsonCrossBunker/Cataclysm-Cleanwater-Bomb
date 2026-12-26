#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionics.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/movement/climbing.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/map/level_cache.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/level_cache.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monexamine.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/map/power_network.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/game/sim_world.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"

static const efftype_id effect_downed( "downed" );
static const string_id<npc_template> npc_template_cyborg_rescued( "cyborg_rescued" );

namespace ccb::domains::game
{

template<typename T>
shared_ptr_fast<T> shared_from( ccb::sim::WorldRuntime &wr, const T &critter )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( static_cast<const Creature *>( &critter ) == static_cast<const Creature *>( &sw.u ) ) {
        // u is not stored in a shared_ptr, but it won't go out of scope anyway
        return std::dynamic_pointer_cast<T>( sw.u_shared_ptr );
    }
    if( const shared_ptr_fast<monster> mon_ptr = sw.critter_tracker->find( critter.pos_abs() ) ) {
        if( static_cast<const Creature *>( mon_ptr.get() ) == static_cast<const Creature *>( &critter ) ) {
            return std::dynamic_pointer_cast<T>( mon_ptr );
        }
    }
    for( auto &cur_npc : sw.critter_tracker->active_npc ) {
        if( static_cast<const Creature *>( cur_npc.get() ) == static_cast<const Creature *>( &critter ) ) {
            return std::dynamic_pointer_cast<T>( cur_npc );
        }
    }
    return nullptr;
}

template shared_ptr_fast<Creature> shared_from<Creature>( ccb::sim::WorldRuntime &,
        const Creature & );
template shared_ptr_fast<Character> shared_from<Character>( ccb::sim::WorldRuntime &,
        const Character & );
template shared_ptr_fast<monster> shared_from<monster>( ccb::sim::WorldRuntime &,
        const monster & );
template shared_ptr_fast<npc> shared_from<npc>( ccb::sim::WorldRuntime &, const npc & );

template<typename T>
T *critter_by_id( ccb::sim::WorldRuntime &wr, const character_id &id )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( id == sw.u.getID() ) {
        // player is always alive, therefore no is-dead check
        if constexpr( std::is_convertible_v<Character *, T *> ) {
            return &sw.u;
        } else {
            return nullptr;
        }
    }
    return find_npc( wr, id );
}

// monsters don't have ids
template Character *critter_by_id<Character>( ccb::sim::WorldRuntime &, const character_id & );
template npc *critter_by_id<npc>( ccb::sim::WorldRuntime &, const character_id & );
template Creature *critter_by_id<Creature>( ccb::sim::WorldRuntime &, const character_id & );

bool swap_critters( ccb::sim::WorldRuntime &wr, Creature &a, Creature &b )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    Creature *lhs = &a;
    Creature *rhs = &b;

    if( rhs->is_swap_character_priority() && !lhs->is_swap_character_priority() ) {
        std::swap( lhs, rhs ); // LHS will always be a character if either is a character
    }

    // Possible options:
    // LHS and RHS are both monsters
    // LHS is character, RHS is monster
    // LHS is character, RHS is character
    // This is simply to make it easier to follow the code.

    const tripoint_bub_ms lhs_cached_pos = lhs->pos_bub( );
    const tripoint_bub_ms rhs_cached_pos = rhs->pos_bub( );

    if( lhs == rhs ) {
        // No need to do anything, but print a debugmsg anyway
        debugmsg( "Tried to swap %s with itself", lhs->disp_name() );
        return true;
    }
    creature_tracker &creatures = *wr.creatures();
    if( creatures.creature_at( lhs_cached_pos ) != &a ) {
        if( creatures.creature_at( lhs_cached_pos ) == nullptr ) {
            debugmsg( "Tried to swap %s and %s when the latter isn't present at its own location %s.",
                      rhs->disp_name(), lhs->disp_name(), lhs_cached_pos.to_string() );
        } else {
            debugmsg( "Tried to swap when it would cause a collision between %s and %s.",
                      rhs->disp_name(), creatures.creature_at( lhs_cached_pos )->disp_name() );
        }
        return false;
    }
    if( creatures.creature_at( rhs_cached_pos ) != &b ) {
        if( creatures.creature_at( rhs_cached_pos ) == nullptr ) {
            debugmsg( "Tried to swap %s and %s when the latter isn't present at its own location %s.",
                      lhs->disp_name(), rhs->disp_name(), rhs_cached_pos.to_string() );
        } else {
            debugmsg( "Tried to swap when it would cause a collision between %s and %s.",
                      lhs->disp_name(), creatures.creature_at( rhs_cached_pos )->disp_name() );
        }
        return false;
    }

    if( !lhs->is_swap_character_priority() ) { // then we have two monsters.
        if( rhs->is_swap_character_priority() || lhs == rhs ) {
            debugmsg( "Couldn't swap two monsters" );
            return false;
        }

        sw.critter_tracker->swap_positions( *static_cast<monster *>( lhs ),
                                            *static_cast<monster *>( rhs ) );
        return true;
    }

    // If we've reached here, LHS must be a character. RHS *might* be a character.
    Character *lhs_as_char = static_cast< Character * >( lhs );

    // Case: character swaps with monster.
    if( !rhs->is_swap_character_priority() ) {
        if( lhs_as_char->body_state().in_vehicle ) { // unboard lhs always...
            ccb::domains::maps::unboard_vehicle( here,  lhs_cached_pos );
        }
        // Go ahead and move rhs, so the destination is clear
        rhs->setpos( here, lhs_cached_pos );
        if( lhs == &sw.u ) {
            walk_move( wr, rhs_cached_pos ); // Does vehicle boarding! Do not double board! DON'T DO IT! >:(
            return true;
        } else {
            if( here.veh_at( rhs_cached_pos ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
                ccb::domains::maps::board_vehicle( here,  rhs_cached_pos, lhs_as_char );
            }
            lhs->setpos( here, rhs_cached_pos );
            return true;
        }
    }

    // If we've reached here, both LHS and RHS are characters. So we need to do some real juggling...
    Character *rhs_as_char = static_cast< Character * >( rhs );

    // Make sure we're both unboarded.
    if( lhs_as_char->body_state().in_vehicle ) {
        ccb::domains::maps::unboard_vehicle( here,  lhs_cached_pos );
    }
    if( rhs_as_char->body_state().in_vehicle ) {
        ccb::domains::maps::unboard_vehicle( here,  rhs_cached_pos );
    }

    if( lhs == &sw.u ) {
        if( here.veh_at( lhs_cached_pos ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
            ccb::domains::maps::board_vehicle( here,  lhs_cached_pos, rhs_as_char ); // sets position!
        }
        rhs->setpos( here, lhs_cached_pos ); // If board vehicle didn't move us, harmless otherwise.
        walk_move( wr, rhs_cached_pos ); // boards if needed!
        return true;
    } else if( rhs == &sw.u ) {
        if( here.veh_at( rhs_cached_pos ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
            ccb::domains::maps::board_vehicle( here,  rhs_cached_pos, lhs_as_char );
        }
        lhs->setpos( here, rhs_cached_pos );
        walk_move( wr, lhs_cached_pos );
        return true;
    }
    // Two NPCs, oh boy! no walk_move() here.
    if( here.veh_at( rhs_cached_pos ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
        ccb::domains::maps::board_vehicle( here,  rhs_cached_pos, lhs_as_char );
    }
    if( here.veh_at( lhs_cached_pos ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
        ccb::domains::maps::board_vehicle( here,  lhs_cached_pos, rhs_as_char );
    }
    lhs->setpos( here, rhs_cached_pos );
    rhs->setpos( here, lhs_cached_pos );
    return true;
}

bool revive_corpse( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p, item &it )
{
    return revive_corpse( wr, p, it, 1 );
}

bool revive_corpse( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p, item &it, int radius )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( !it.is_corpse() ) {
        debugmsg( "Tried to revive a non-corpse." );
        return false;
    }
    // If this is not here, the game may attempt to spawn a monster before the map exists,
    // leading to it querying for furniture, and crashing.
    if( sw.new_game || sw.swapping_dimensions ) {
        return false;
    }
    if( it.has_flag( flag_FIELD_DRESS ) || it.has_flag( flag_FIELD_DRESS_FAILED ) ||
        it.has_flag( flag_QUARTERED ) ) {
        // Failed reanimation due to corpse being butchered
        return false;
    }

    if( ccb::domains::items::has_temperature( it ) &&
        ccb::domains::items::process_temperature_rot( it, 1.0f, p, wr.current_map(), nullptr ) ) {
        return false;
    }
    assign_revive_form( wr, it, p );

    shared_ptr_fast<monster> newmon_ptr;
    if( it.has_var( "zombie_form" ) ) {
        // the monster was not a zombie but turns into one when its corpse is revived
        newmon_ptr = make_shared_fast<monster>( mtype_id( it.get_var( "zombie_form" ) ) );
    } else {
        newmon_ptr = make_shared_fast<monster>( ccb::domains::items::get_mtype( it )->id );
    }
    monster &critter = *newmon_ptr;
    critter.bind_world( &wr );
    critter.init_from_item( it );
    if( critter.get_hp() < 1 ) {
        // Failed reanimation due to corpse being too burned
        return false;
    }

    critter.no_extra_death_drops = true;
    critter.add_effect( effect_downed, 5_turns, true );

    if( it.get_var( "no_ammo" ) == "no_ammo" ) {
        for( auto &ammo : critter.ammo ) {
            ammo.second = 0;
        }
    }

    if( it.get_var( "times_combatted", 0.0 ) > 0.0 ) {
        critter.times_combatted_player = it.get_var( "times_combatted", 0.0 );
    }

    return place_critter_around( wr, newmon_ptr, tripoint_bub_ms( p ), radius );
}

void assign_revive_form( ccb::sim::WorldRuntime &wr, item &it, tripoint_bub_ms p )
{
    const mtype *montype = ccb::domains::items::get_mtype( it );
    if( montype == nullptr ) {
        return;
    }
    dialogue d( nullptr, nullptr );
    write_var_value( var_type::context, "loc", &d, wr.current_map().get_abs( p ) );
    write_var_value( var_type::context, "corpse_damage", &d, it.damage() );
    for( const revive_type &rev_type : montype->revive_types ) {
        if( rev_type.condition( d ) ) {
            if( !rev_type.revive_mon.is_null() ) {
                it.set_var( "zombie_form", rev_type.revive_mon.str() );
                return;
            }
            if( !rev_type.revive_monster_group.is_null() ) {
                mtype_id mon = MonsterGroupManager::GetRandomMonsterFromGroup( rev_type.revive_monster_group,
                               &wr );
                it.set_var( "zombie_form", mon.str() );
            }
        }
    }
}

void save_cyborg( ccb::sim::WorldRuntime &wr, item *cyborg, const tripoint_bub_ms &couch_pos,
                  Character &installer )
{
    map &here = wr.current_map();

    int damage = cyborg->damage();
    int dmg_lvl = cyborg->damage_level();
    int difficulty = 12 + ( damage != 0 ? dmg_lvl : 0 );
    int chance_of_success = bionic_success_chance( true, -1, difficulty, installer );

    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                &wr,
                ccb::protocol::ChoiceSpec::confirm(
                    "game::save_cyborg",
                    string_format(
                        _( "WARNING: %i percent chance of SEVERE damage to all body parts!  Continue anyway?" ),
                        100 - static_cast<int>( chance_of_success ) ),
                    false ) );
    if( ans == nullptr || ans->cancelled || !ans->confirmed ) {
        return;
    }

    if( damage != 0 ) {
        const std::string warn_msg = string_format(
                                         _( "WARNING: Patient's body is damaged.  Difficulty of the procedure is increased by %s." ),
                                         dmg_lvl );
        ccb::sim::messages::push( here.world(),  m_warning, "%s", warn_msg );
    }

    int success = chance_of_success - ccb::sim::random::range( here.world(),  1, 100 );

    if( success > 0 ) {
        ccb::sim::messages::push( here.world(),  m_good,
                                  _( "Successfully removed Personality override." ) );
        ccb::sim::messages::push( here.world(),  m_bad,
                                  _( "Autodoc immediately destroys the CBM upon removal." ) );

        here.i_rem( couch_pos, cyborg );

        shared_ptr_fast<npc> tmp = make_shared_fast<npc>();
        tmp->bind_world( &wr );
        tmp->normalize();
        tmp->load_npc_template( npc_template_cyborg_rescued );
        tmp->spawn_at_precise( here.get_abs( couch_pos ) );
        wr.overmaps()->insert_npc( tmp );
        tmp->hurtall( dmg_lvl * 10, nullptr );
        tmp->add_effect( effect_downed, ccb::sim::random::range( here.world(),  1_turns, 4_turns ), false,
                         0, true );
        load_npcs( wr );
        ccb::sim::scripting::domain_script_port( &wr ).dispatch_native_npc_spawn(
            *tmp, "cyborg" );

    } else {
        const int failure_level = static_cast<int>( std::sqrt( std::abs( success ) * 4.0 * difficulty /
                                  ccb::domains::character::bionics_adjusted_skill( installer,  true, 12 ) ) );
        const int fail_type = std::min( 5, failure_level );
        switch( fail_type ) {
            case 1:
            case 2:
                ccb::sim::messages::push( here.world(),  m_info, _( "The removal fails." ) );
                ccb::sim::messages::push( here.world(),  m_bad, _( "The body is damaged." ) );
                ccb::domains::items::mod_damage( *( cyborg ),  1000 );
                break;
            case 3:
            case 4:
                ccb::sim::messages::push( here.world(),  m_info, _( "The removal fails badly." ) );
                ccb::sim::messages::push( here.world(),  m_bad, _( "The body is badly damaged!" ) );
                ccb::domains::items::mod_damage( *( cyborg ),  2000 );
                break;
            case 5:
                ccb::sim::messages::push( here.world(),  m_info, _( "The removal is a catastrophe." ) );
                ccb::sim::messages::push( here.world(),  m_bad, _( "The body is destroyed!" ) );
                here.i_rem( couch_pos, cyborg );
                break;
            default:
                break;
        }

    }

}

std::vector<npc *> allies( ccb::sim::WorldRuntime &wr )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    return get_npcs_if( wr, [&]( const npc & guy ) {
        if( !guy.is_hallucination() ) {
            return guy.is_ally( sw.u );
        } else {
            return false;
        }
    } );
}

std::vector<Creature *> get_creatures_if( ccb::sim::WorldRuntime &wr,
        const std::function<bool( const Creature & )> &pred )
{
    std::vector<Creature *> result;
    for( Creature &critter : all_creatures( wr ) ) {
        if( pred( critter ) ) {
            result.push_back( &critter );
        }
    }
    return result;
}

std::vector<Character *> get_characters_if( ccb::sim::WorldRuntime &wr,
        const std::function<bool( const Character & )> &pred )
{
    std::vector<Character *> result;
    Character &a = wr.u();
    if( pred( a ) ) {
        result.push_back( &a );
    }
    for( npc &guy : all_npcs( wr ) ) {
        if( pred( guy ) ) {
            result.push_back( &guy );
        }
    }
    return result;
}

std::vector<npc *> get_npcs_if( ccb::sim::WorldRuntime &wr,
                                const std::function<bool( const npc & )> &pred )
{
    std::vector<npc *> result;
    for( npc &guy : all_npcs( wr ) ) {
        if( pred( guy ) ) {
            result.push_back( &guy );
        }
    }
    return result;
}

std::vector<vehicle *> get_vehicles_if( ccb::sim::WorldRuntime &wr,
                                        const std::function<bool( const vehicle & )> &pred )
{
    std::vector<vehicle *> result;
    const map &here = wr.current_map();
    const int minz = here.supports_zlevels() ? here.min_z() : here.abs_sub.z();
    const int maxz = here.supports_zlevels() ? here.max_z() : here.abs_sub.z();
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        const level_cache *const lc = here.get_cache_lazy( zlev );
        if( lc == nullptr || lc->vehicle_list.empty() ) {
            continue;
        }
        for( vehicle *const veh : lc->vehicle_list ) {
            if( veh != nullptr && pred( *veh ) ) {
                result.push_back( veh );
            }
        }
    }
    return result;
}

} // namespace ccb::domains::game

template<>
bool game_non_dead_range<monster>::iterator::valid()
{
    current = iter->lock();
    return current && !current->is_dead();
}

template<>
bool game_non_dead_range<npc>::iterator::valid()
{
    current = iter->lock();
    return current && !current->is_dead();
}

template<>
bool game_non_dead_range<Creature>::iterator::valid()
{
    current = iter->lock();
    // There is no Creature::is_dead function, so we can't write
    // return current && !current->is_dead();
    if( !current ) {
        return false;
    }
    return current->is_alive_in_range();
}

bool monster::is_alive_in_range() const
{
    return !is_dead();
}

game_monster_range::game_monster_range( ccb::sim::WorldRuntime &wr )
{
    const auto &monsters =
        ccb::internal::game_split::sim_world_ref( wr ).critter_tracker->get_monsters_list();
    items.insert( items.end(), monsters.begin(), monsters.end() );
}

game_creature_range::game_creature_range( ccb::sim::WorldRuntime &wr ) :
    u( &ccb::internal::game_split::sim_world_ref( wr ).u, []( Character * ) { } )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const auto &monsters = sw.critter_tracker->get_monsters_list();
    items.insert( items.end(), monsters.begin(), monsters.end() );
    items.insert( items.end(), sw.critter_tracker->active_npc.begin(),
                  sw.critter_tracker->active_npc.end() );
    items.emplace_back( u );
}

game_npc_range::game_npc_range( ccb::sim::WorldRuntime &wr )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    items.insert( items.end(), sw.critter_tracker->active_npc.begin(),
                  sw.critter_tracker->active_npc.end() );
}

namespace ccb::domains::game
{

game_creature_range all_creatures( ccb::sim::WorldRuntime &wr )
{
    return game_creature_range( wr );
}

game_monster_range all_monsters( ccb::sim::WorldRuntime &wr )
{
    return game_monster_range( wr );
}

game_npc_range all_npcs( ccb::sim::WorldRuntime &wr )
{
    return game_npc_range( wr );
}

Creature *get_creature_if( ccb::sim::WorldRuntime &wr,
                           const std::function<bool( const Creature & )> &pred )
{
    for( Creature &critter : all_creatures( wr ) ) {
        if( pred( critter ) ) {
            return &critter;
        }
    }
    return nullptr;
}

} // namespace ccb::domains::game
