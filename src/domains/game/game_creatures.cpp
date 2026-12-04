#include "domains/game/game_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "avatar_action.h"
#include "basecamp.h"
#include "bionics.h"
#include "butchery.h"
#include "cata_utility.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "climbing.h"
#include "clzones.h"
#include "computer.h"
#include "condition.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "enums.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "flag.h"
#include "flexbuffer_json-inl.h"
#include "gates.h"
#include "iexamine.h"
#include "inventory.h"
#include "item_activation.h"
#include "item_category.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_search.h"
#include "item_stack.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "level_cache.h"
#include "sim/scripting/domain_script_port.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "messages.h"
#include "mission.h"
#include "monexamine.h"
#include "mongroup.h"
#include "monster.h"
#include "monstergenerator.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "north_america.h"
#include "npc_lifetime.h"
#include "npctrade.h"
#include "overmap.h"
#include "game.h"
#include "overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "pathfinding.h"
#include "pickup.h"
#include "player_activity.h"
#include "power_network.h"
#include "profession.h"
#include "recipe.h"
#include "rng.h"
#include "scent_map.h"
#include "sounds.h"
#include "start_location.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "uistate.h"
#include "veh_appliance.h"
#include "veh_type.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "walking.h"
#include "weakpoint.h"
#include "weather.h"
#include "zzip.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/game/sim_world.h"

static const efftype_id effect_downed( "downed" );
static const string_id<npc_template> npc_template_cyborg_rescued( "cyborg_rescued" );

template<typename T>
shared_ptr_fast<T> game::shared_from( const T &critter )
{
    if( static_cast<const Creature *>( &critter ) == static_cast<const Creature *>( &sim_world().u ) ) {
        // u is not stored in a shared_ptr, but it won't go out of scope anyway
        return std::dynamic_pointer_cast<T>( sim_world().u_shared_ptr );
    }
    if( const shared_ptr_fast<monster> mon_ptr = sim_world().critter_tracker->find( critter.pos_abs() ) ) {
        if( static_cast<const Creature *>( mon_ptr.get() ) == static_cast<const Creature *>( &critter ) ) {
            return std::dynamic_pointer_cast<T>( mon_ptr );
        }
    }
    for( auto &cur_npc : sim_world().critter_tracker->active_npc ) {
        if( static_cast<const Creature *>( cur_npc.get() ) == static_cast<const Creature *>( &critter ) ) {
            return std::dynamic_pointer_cast<T>( cur_npc );
        }
    }
    return nullptr;
}

template shared_ptr_fast<Creature> game::shared_from<Creature>( const Creature & );
template shared_ptr_fast<Character> game::shared_from<Character>( const Character & );
template shared_ptr_fast<avatar> game::shared_from<avatar>( const avatar & );
template shared_ptr_fast<monster> game::shared_from<monster>( const monster & );
template shared_ptr_fast<npc> game::shared_from<npc>( const npc & );

template<typename T>
T *game::critter_by_id( const character_id &id )
{
    if( id == sim_world().u.getID() ) {
        // player is always alive, therefore no is-dead check
        if constexpr( std::is_convertible_v<avatar *, T *> ) {
            return &sim_world().u;
        } else {
            return nullptr;
        }
    }
    return find_npc( id );
}

// monsters don't have ids
template Character *game::critter_by_id<Character>( const character_id & );
template npc *game::critter_by_id<npc>( const character_id & );
template Creature *game::critter_by_id<Creature>( const character_id & );
bool game::swap_critters( Creature &a, Creature &b )
{
    map &here = runtime().current_map();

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
    creature_tracker &creatures = *runtime().creatures();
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

        sim_world().critter_tracker->swap_positions( *static_cast<monster *>( lhs ),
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
        if( lhs == &sim_world().u ) {
            walk_move( rhs_cached_pos ); // Does vehicle boarding! Do not double board! DON'T DO IT! >:(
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

    if( lhs == &sim_world().u ) {
        if( here.veh_at( lhs_cached_pos ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
            ccb::domains::maps::board_vehicle( here,  lhs_cached_pos, rhs_as_char ); // sets position!
        }
        rhs->setpos( here, lhs_cached_pos ); // If board vehicle didn't move us, harmless otherwise.
        walk_move( rhs_cached_pos ); // boards if needed!
        return true;
    } else if( rhs == &sim_world().u ) {
        if( here.veh_at( rhs_cached_pos ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
            ccb::domains::maps::board_vehicle( here,  rhs_cached_pos, lhs_as_char );
        }
        lhs->setpos( here, rhs_cached_pos );
        walk_move( lhs_cached_pos );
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
bool game::revive_corpse( const tripoint_bub_ms &p, item &it )
{
    return revive_corpse( p, it, 1 );
}

bool game::revive_corpse( const tripoint_bub_ms &p, item &it, int radius )
{
    if( !it.is_corpse() ) {
        debugmsg( "Tried to revive a non-corpse." );
        return false;
    }
    // If this is not here, the game may attempt to spawn a monster before the map exists,
    // leading to it querying for furniture, and crashing.
    if( sim_world().new_game || sim_world().swapping_dimensions ) {
        return false;
    }
    if( it.has_flag( flag_FIELD_DRESS ) || it.has_flag( flag_FIELD_DRESS_FAILED ) ||
        it.has_flag( flag_QUARTERED ) ) {
        // Failed reanimation due to corpse being butchered
        return false;
    }

    assign_revive_form( it, p );

    shared_ptr_fast<monster> newmon_ptr;
    if( it.has_var( "zombie_form" ) ) {
        // the monster was not a zombie but turns into one when its corpse is revived
        newmon_ptr = make_shared_fast<monster>( mtype_id( it.get_var( "zombie_form" ) ) );
    } else {
        newmon_ptr = make_shared_fast<monster>( ccb::domains::items::get_mtype( it )->id );
    }
    monster &critter = *newmon_ptr;
    critter.bind_world( &runtime() );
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

    return place_critter_around( newmon_ptr, tripoint_bub_ms( p ), radius );
}

void game::assign_revive_form( item &it, tripoint_bub_ms p )
{
    const mtype *montype = ccb::domains::items::get_mtype( it );
    if( montype == nullptr ) {
        return;
    }
    dialogue d( nullptr, nullptr );
    write_var_value( var_type::context, "loc", &d, runtime().current_map().get_abs( p ) );
    write_var_value( var_type::context, "corpse_damage", &d, it.damage() );
    for( const revive_type &rev_type : montype->revive_types ) {
        if( rev_type.condition( d ) ) {
            if( !rev_type.revive_mon.is_null() ) {
                it.set_var( "zombie_form", rev_type.revive_mon.str() );
                return;
            }
            if( !rev_type.revive_monster_group.is_null() ) {
                mtype_id mon = MonsterGroupManager::GetRandomMonsterFromGroup( rev_type.revive_monster_group,
                               &runtime() );
                it.set_var( "zombie_form", mon.str() );
            }
        }
    }
}

void game::save_cyborg( item *cyborg, const tripoint_bub_ms &couch_pos, Character &installer )
{
    map &here = runtime().current_map();

    int damage = cyborg->damage();
    int dmg_lvl = cyborg->damage_level();
    int difficulty = 12;

    if( damage != 0 ) {
        const std::string warn_msg = string_format(
                                         _( "WARNING: Patient's body is damaged.  Difficulty of the procedure is increased by %s." ),
                                         dmg_lvl );
        if( ccb::sim::prompts::notify_gameplay_popup( "game::save_cyborg_damage", warn_msg ) ) {
            ccb::sim::messages::push( here.world(),  m_warning, "%s", warn_msg );
        }

        // Damage of the cyborg increases difficulty
        difficulty += dmg_lvl;
    }

    int chance_of_success = bionic_success_chance( true, -1, difficulty, installer );
    int success = chance_of_success - ccb::sim::random::range( here.world(),  1, 100 );

    if( !ccb::sim::prompts::confirm_gameplay_yn(
            "game::save_cyborg",
            string_format(
                _( "WARNING: %i percent chance of SEVERE damage to all body parts!  Continue anyway?" ),
                100 - static_cast<int>( chance_of_success ) ) ) ) {
        return;
    }

    if( success > 0 ) {
        ccb::sim::messages::push( here.world(),  m_good,
                                  _( "Successfully removed Personality override." ) );
        ccb::sim::messages::push( here.world(),  m_bad,
                                  _( "Autodoc immediately destroys the CBM upon removal." ) );

        here.i_rem( couch_pos, cyborg );

        shared_ptr_fast<npc> tmp = make_shared_fast<npc>();
        tmp->bind_world( &runtime() );
        tmp->normalize();
        tmp->load_npc_template( npc_template_cyborg_rescued );
        tmp->spawn_at_precise( here.get_abs( couch_pos ) );
        runtime().overmaps()->insert_npc( tmp );
        tmp->hurtall( dmg_lvl * 10, nullptr );
        tmp->add_effect( effect_downed, ccb::sim::random::range( here.world(),  1_turns, 4_turns ), false,
                         0, true );
        load_npcs();
        ccb::sim::scripting::domain_script_port( &runtime() ).dispatch_native_npc_spawn(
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
                ccb::domains::items::mod_damage( *(cyborg),  1000 );
                break;
            case 3:
            case 4:
                ccb::sim::messages::push( here.world(),  m_info, _( "The removal fails badly." ) );
                ccb::sim::messages::push( here.world(),  m_bad, _( "The body is badly damaged!" ) );
                ccb::domains::items::mod_damage( *(cyborg),  2000 );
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
std::vector<npc *> game::allies()
{
    return get_npcs_if( [&]( const npc & guy ) {
        if( !guy.is_hallucination() ) {
            return guy.is_ally( sim_world().u );
        } else {
            return false;
        }
    } );
}

std::vector<Creature *> game::get_creatures_if( const std::function<bool( const Creature & )>
        &pred )
{
    std::vector<Creature *> result;
    for( Creature &critter : all_creatures() ) {
        if( pred( critter ) ) {
            result.push_back( &critter );
        }
    }
    return result;
}

std::vector<Character *> game::get_characters_if( const std::function<bool( const Character & )>
        &pred )
{
    std::vector<Character *> result;
    avatar &a = runtime().u();
    if( pred( a ) ) {
        result.push_back( &a );
    }
    for( npc &guy : all_npcs() ) {
        if( pred( guy ) ) {
            result.push_back( &guy );
        }
    }
    return result;
}

std::vector<npc *> game::get_npcs_if( const std::function<bool( const npc & )> &pred )
{
    std::vector<npc *> result;
    for( npc &guy : all_npcs() ) {
        if( pred( guy ) ) {
            result.push_back( &guy );
        }
    }
    return result;
}

std::vector<vehicle *> game::get_vehicles_if( const std::function<bool( const vehicle & )> &pred )
{
    std::vector<vehicle *> result;
    for( wrapped_vehicle &veh : runtime().current_map().get_vehicles() ) {
        if( pred( *veh.v ) ) {
            result.push_back( veh.v );
        }
    }
    return result;
}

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

game_monster_range::game_monster_range( game &game_ref )
{
    const auto &monsters = game_ref.sim_world().critter_tracker->get_monsters_list();
    items.insert( items.end(), monsters.begin(), monsters.end() );
}

game_creature_range::game_creature_range( game &game_ref ) :
    u( &game_ref.sim_world().u, []( Character * ) { } )
{
    const auto &monsters = game_ref.sim_world().critter_tracker->get_monsters_list();
    items.insert( items.end(), monsters.begin(), monsters.end() );
    items.insert( items.end(), game_ref.sim_world().critter_tracker->active_npc.begin(),
                  game_ref.sim_world().critter_tracker->active_npc.end() );
    items.emplace_back( u );
}

game_npc_range::game_npc_range( game &game_ref )
{
    items.insert( items.end(), game_ref.sim_world().critter_tracker->active_npc.begin(),
                  game_ref.sim_world().critter_tracker->active_npc.end() );
}

game::Creature_range game::all_creatures()
{
    return Creature_range( *this );
}

game::monster_range game::all_monsters()
{
    return monster_range( *this );
}

game::npc_range game::all_npcs()
{
    return npc_range( *this );
}

Creature *game::get_creature_if( const std::function<bool( const Creature & )> &pred )
{
    for( Creature &critter : all_creatures() ) {
        if( pred( critter ) ) {
            return &critter;
        }
    }
    return nullptr;
}
