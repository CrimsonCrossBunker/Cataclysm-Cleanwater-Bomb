#include "activities/activity_actor.h"
#include "domains/movement/grab.h"
#include "domains/creatures/mounted_charge.h"
#include "activities/tool_activity_target.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include "domains/game/action.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_study_loot.h"
#include "activities/activity_item_handling.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_repair.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/npc/npctalk.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/systems/safecracking.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/combat/ranged.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/crafting/shearing.h"
#include "domains/systems/sounds.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}
} // namespace

static const bionic_id bio_lockpick( "bio_lockpick" );
static const furn_str_id furn_f_gunsafe_mj( "f_gunsafe_mj" );
static const furn_str_id furn_f_gunsafe_ml( "f_gunsafe_ml" );
static const itype_id itype_pseudo_bio_picklock( "pseudo_bio_picklock" );
static const proficiency_id proficiency_prof_lockpicking( "prof_lockpicking" );
static const proficiency_id proficiency_prof_lockpicking_expert( "prof_lockpicking_expert" );
static const quality_id qual_LOCKPICK( "LOCKPICK" );
static const skill_id skill_mechanics( "mechanics" );
static const skill_id skill_traps( "traps" );
static const ter_str_id ter_t_door_c( "t_door_c" );
static const ter_str_id ter_t_door_locked_alarm( "t_door_locked_alarm" );

static void tool_out_of_charges( Character &who, const std::string &tool_name )
{
    if( who.world() != nullptr && who.world()->controls() != nullptr ?
        who.world()->controls()->controlled( who ) : who.has_native_player_control() ) {
        who.add_msg_if_player( m_bad, _( "Your %1$s ran out of charges." ), tool_name );
    } else { // who.is_npc()
        add_msg_if_player_sees( who.world(), who.pos_bub(), _( "%1$s %2$s ran out of charges." ),
                                who.disp_name( false, true ), tool_name );
    }
    who.cancel_activity();
}

void boltcutting_activity_actor::start( player_activity &act, Character &who )
{
    if( !continue_metal_cutting_work( act, who, tool, target, owned_target,
                                      adjacent_tool_action::boltcut ) ) {
        return;
    }

    const map &here = target_map( who );

    if( here.has_furn( target ) ) {
        const furn_id &furn_type = here.furn( target );
        if( !furn_type->boltcut->valid() ) {
            if( !testing ) {
                debugmsg( "%s boltcut is invalid", furn_type.id().str() );
            }
            act.set_to_null();
            return;
        }

        act.moves_total = to_moves<int>( furn_type->boltcut->duration() );
    } else if( const ter_id &ter_type = here.ter( target ); !ter_type->is_null() ) {
        if( !ter_type->boltcut->valid() ) {
            if( !testing ) {
                debugmsg( "%s boltcut is invalid", ter_type.id().str() );
            }
            act.set_to_null();
            return;
        }
        act.moves_total = to_moves<int>( ter_type->boltcut->duration() );
    } else {
        if( !testing ) {
            debugmsg( "boltcut activity called on invalid terrain" );
        }
        act.set_to_null();
        return;
    }

    add_msg_debug( debugmode::DF_ACTIVITY, "%s moves_total: %d", act.id().str(), act.moves_total );
    act.moves_left = act.moves_total;
}

void boltcutting_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !continue_metal_cutting_work( act, who, tool, target, owned_target,
                                      adjacent_tool_action::boltcut ) ) {
        return;
    }

    map &here = target_map( who );

    if( ccb::domains::items::ammo_sufficient( *( tool ),  &who ) ) {
        ccb::domains::items::consume_tool_uses( *( tool ),  1, here, tool.pos_bub( here ), &who );
    } else {
        tool_out_of_charges( who, tool->tname() );
    }
}

void boltcutting_activity_actor::finish( player_activity &act, Character &who )
{
    if( !continue_metal_cutting_work( act, who, tool, target, owned_target,
                                      adjacent_tool_action::boltcut ) ) {
        return;
    }

    map &here = target_map( who );
    const tripoint_bub_ms position = target;
    const activity_data_common *data;
    const character_action_guard lifetime( who );

    if( here.has_furn( position ) ) {
        const furn_id &furn_type = here.furn( position );
        if( !furn_type->boltcut->valid() ) {
            if( !testing ) {
                debugmsg( "%s boltcut is invalid", furn_type.id().str() );
            }
            act.set_to_null();
            return;
        }

        const furn_str_id new_furn = furn_type->boltcut->result();
        if( !new_furn.is_valid() ) {
            if( !testing ) {
                debugmsg( "boltcut furniture: %s invalid furniture", new_furn.str() );
            }
            act.set_to_null();
            return;
        }

        data = static_cast<const activity_data_common *>( &*furn_type->boltcut );
        act.set_to_null();
        here.furn_set( position, new_furn );
        if( !lifetime ) {
            return;
        }
    } else if( const ter_id &ter_type = here.ter( position ); !ter_type->is_null() ) {
        if( !ter_type->boltcut->valid() ) {
            if( !testing ) {
                debugmsg( "%s boltcut is invalid", ter_type.id().str() );
            }
            act.set_to_null();
            return;
        }

        const ter_str_id new_ter = ter_type->boltcut->result();
        if( !new_ter.is_valid() ) {
            if( !testing ) {
                debugmsg( "boltcut terrain: %s invalid terrain", new_ter.str() );
            }
            act.set_to_null();
            return;
        }

        data = static_cast<const activity_data_common *>( &*ter_type->boltcut );
        act.set_to_null();
        here.ter_set( position, new_ter );
        if( !lifetime ) {
            return;
        }
    } else {
        if( !testing ) {
            debugmsg( "boltcut activity finished on invalid terrain" );
        }
        act.set_to_null();
        return;
    }

    if( data->sound().empty() ) {
        sounds::sound( who.world(), position, 5, sounds::sound_t::combat,
                       _( "Snick, snick, gachunk!" ), true, "tool", "boltcutters" );
    } else {
        sounds::sound( who.world(), position, 5, sounds::sound_t::combat, data->sound().translated(),
                       true, "tool", "boltcutters" );
    }

    for( const activity_byproduct &byproduct : data->byproducts() ) {
        const int amount = byproduct.roll();
        if( byproduct.item->count_by_charges() ) {
            item byproduct_item( byproduct.item, calendar::now( who.world() ), amount );
            here.add_item_or_charges( position, byproduct_item );
            if( !lifetime ) {
                return;
            }
        } else {
            item byproduct_item( byproduct.item, calendar::now( who.world() ) );
            for( int i = 0; i < amount; ++i ) {
                here.add_item_or_charges( position, byproduct_item );
                if( !lifetime ) {
                    return;
                }
            }
        }
    }

    if( !data->message().empty() ) {
        who.add_msg_if_player( m_info, data->message().translated() );
    }

}

void boltcutting_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "target", target );
    jsout.member( "tool", tool );
    jsout.member( "owned_target", owned_target );
    jsout.end_object();
}

std::unique_ptr<activity_actor> boltcutting_activity_actor::deserialize( JsonValue &jsin )
{
    boltcutting_activity_actor actor( {}, {} );
    JsonObject data = jsin.get_object();
    data.read( "target", actor.target );
    data.read( "tool", actor.tool );
    data.read( "owned_target", actor.owned_target );
    return actor.clone();
}

lockpick_activity_actor lockpick_activity_actor::use_item(
    const item_location &lockpick,
    const tripoint_abs_ms &target,
    const Character &who
)
{
    return lockpick_activity_actor {
        lockpicking_moves( lockpick, who ),
        lockpick,
        std::nullopt,
        target
    };
}

lockpick_activity_actor lockpick_activity_actor::use_bionic(
    const tripoint_abs_ms &target, unsigned int bionic_uid
)
{
    lockpick_activity_actor result {
        to_moves<int>( 4_seconds ), std::nullopt, item( itype_pseudo_bio_picklock ), target
    };
    result.bionic_uid = bionic_uid;
    return result;
}

int lockpick_activity_actor::lockpicking_moves(
    const item_location &lockpick_location,
    const Character &who
)
{
    const item *lockpick = lockpick_location.get_item();
    int qual;
    if( !lockpick ) {
        debugmsg( "Lost lockpick item for lockpicking activity." );
        qual = 1;
    } else {
        qual = ccb::domains::items::get_quality( *( lockpick ),  qual_LOCKPICK );
    }
    if( qual < 1 ) {
        debugmsg( "Item %s with 'PICK_LOCK' use action requires LOCKPICK quality of at least 1.",
                  lockpick->typeId().c_str() );
        qual = 1;
    }

    /** @EFFECT_LOCKPICK speeds up door lock picking */
    int duration_proficiency_factor = 1;
    if( !who.has_proficiency( proficiency_prof_lockpicking ) ) {
        duration_proficiency_factor *= proficiency_prof_lockpicking->default_time_multiplier();
    }
    if( !who.has_proficiency( proficiency_prof_lockpicking_expert ) ) {
        duration_proficiency_factor *= proficiency_prof_lockpicking_expert->default_time_multiplier();
    }

    // Weighting of skills that matches success calculations in finish()
    const float weighted_skill_average = ( 3.0f * who.get_skill_level(
            skill_traps ) + who.get_skill_level( skill_mechanics ) ) / 4.0f;

    if( lockpick->has_flag( flag_PERFECT_LOCKPICK ) ) {
        return to_moves<int>( 5_seconds );
    } else {
        /** @EFFECT_DEX speeds up door lock picking */
        return to_moves<int>(
                   std::max( 30_seconds,
                             ( 10_minutes - time_duration::from_minutes( qual + static_cast<float>( who.get_dex() ) / 4.0f +
                                     weighted_skill_average ) ) * duration_proficiency_factor ) );
    }
}

bool lockpick_activity_actor::check_bionic( player_activity &act, Character &who ) const
{
    if( act.execution() != activity_execution::authoritative || lockpick ) {
        return true;
    }
    const auto bio = who.find_bionic_by_uid( bionic_uid );
    if( !bio || ( *bio )->id != bio_lockpick ||
        ( *bio )->incapacitated_time > 0_turns ) {
        act.set_to_null();
        return false;
    }
    return true;
}

bool boltcutting_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character &who ) const
{
    const boltcutting_activity_actor &next = static_cast<const boltcutting_activity_actor &>( other );
    if( owned_target && owned_target->tool_source ) {
        const auto &path = owned_target->tool_source->path;
        if( !next.tool || path.empty() || next.tool->uid().get_value() != path.back() ) {
            return false;
        }
    } else if( tool != next.tool ) {
        return false;
    }

    return owned_target ? owned_target->matches( target_map( who ) ) && next.owned_target &&
           owned_target->position == next.owned_target->position : target == next.target;
}

void boltcutting_activity_actor::set_resume_values_internal( const activity_actor &other,
        const Character & )
{
    const boltcutting_activity_actor &next = static_cast<const boltcutting_activity_actor &>( other );
    target = next.target;
    tool = next.tool;
    owned_target = next.owned_target;
}

void lockpick_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_left = moves_total;
    act.moves_total = moves_total;

    if( !check_bionic( act, who ) ) {
        return;
    }
    start_owned_tool_activity( act, who, lockpick, target, owned_target );
    const time_duration lockpicking_time = time_duration::from_moves( moves_total );
    add_msg_debug( debugmode::DF_ACT_LOCKPICK, "lockpicking time = %s",
                   to_string_writable( lockpicking_time ) );
}

void lockpick_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( check_bionic( act, who ) ) {
        continue_owned_tool_activity( act, who, lockpick, owned_target );
    }
}

namespace
{

struct lockpick_target_info {
    int locked_part = -1;
    ter_id new_ter_type;
    furn_id new_furn_type;
    std::string open_message = _( "The lock opens…" );
};

bool resolve_lockpick_target( map &here, Character &who, const tripoint_bub_ms &target,
                              const ter_id &ter_type, const furn_id &furn_type,
                              const optional_vpart_position &veh, lockpick_target_info &info )
{
    if( veh ) {
        std::vector<vehicle_part *> parts_at_target = veh->vehicle().get_parts_at(
                    &here, target, "LOCKABLE_DOOR", part_status_flag::available );
        if( !parts_at_target.empty() ) {
            info.locked_part = ccb::domains::vehicles::interaction::next_part_to_unlock( veh->vehicle(),
                               veh->vehicle().index_of_part( parts_at_target.front() ) );
        }
    }

    if( here.has_furn( target ) ) {
        if( furn_type->lockpick_result.is_null() ) {
            who.add_msg_if_player( m_bad, _( "You can't open this lock." ) );
            return false;
        }
        info.new_furn_type = furn_type->lockpick_result;
        if( !furn_type->lockpick_message.empty() ) {
            info.open_message = furn_type->lockpick_message.translated();
        }
    } else if( info.locked_part >= 0 ) {
        // no-op.
    } else {
        if( ter_type->lockpick_result.is_null() ) {
            who.add_msg_if_player( m_bad, _( "You can't open this lock." ) );
            return false;
        }
        info.new_ter_type = ter_type->lockpick_result;
        if( !ter_type->lockpick_message.empty() ) {
            info.open_message = ter_type->lockpick_message.translated();
        }
    }
    return true;
}

void resolve_lockpick_outcome( map &here, Character &who, const tripoint_bub_ms &target,
                               const furn_id &furn_type, const optional_vpart_position &veh,
                               const lockpick_target_info &info, item &it, bool perfect,
                               int pick_roll, int lock_roll, int &xp_gain, bool &destroy )
{
    if( perfect || ( pick_roll >= lock_roll ) ) {
        if( !perfect ) {
            // Increase your XP if you successfully pick the lock, unless you were using a Perfect Lockpick.
            xp_gain = xp_gain * 2;
        }
        if( here.has_furn( target ) ) {
            here.furn_set( target, info.new_furn_type );
        } else if( info.locked_part >= 0 ) {
            ccb::domains::vehicles::interaction::unlock( veh->vehicle(), info.locked_part );
        } else {
            here.ter_set( target, info.new_ter_type );
        }
        sounds::sound( who.world(), target, 5, sounds::sound_t::combat, _( "Click!" ),
                       true, "tool", "lockpick_success" );
        who.add_msg_if_player( m_good, info.open_message );
    } else if( furn_type == furn_f_gunsafe_ml && lock_roll > ( 3 * pick_roll ) ) {
        who.add_msg_if_player( m_bad, _( "Your clumsy attempt jams the lock!" ) );
        here.furn_set( target, furn_f_gunsafe_mj );
    } else if( lock_roll > ( 1.5 * pick_roll ) ) {
        if( ccb::domains::items::inc_damage( it ) ) {
            sounds::sound( who.world(), target, 5, sounds::sound_t::combat, _( "Snap!" ),
                           true, "tool", "lockpick_break" );
            who.add_msg_if_player( m_bad,
                                   _( "The lock stumps your efforts to pick it, and you destroy your tool." ) );
            destroy = true;
        } else {
            sounds::sound( who.world(), target, 5, sounds::sound_t::combat, _( "Crrk!" ),
                           true, "tool", "lockpick_damage" );
            who.add_msg_if_player( m_bad,
                                   _( "The lock stumps your efforts to pick it, and you damage your tool." ) );
        }
    } else {
        who.add_msg_if_player( m_bad, _( "The lock stumps your efforts to pick it." ) );
    }
}

} // namespace

void lockpick_activity_actor::finish( player_activity &act, Character &who )
{
    if( !check_bionic( act, who ) ||
        !continue_owned_tool_activity( act, who, lockpick, owned_target ) ) {
        return;
    }
    act.set_to_null();

    item *it;
    if( lockpick.has_value() ) {
        it = ( *lockpick ).get_item();
    } else {
        it = &*fake_lockpick;
    }

    if( !it ) {
        debugmsg( "Lost ACT_LOCKPICK item" );
        return;
    }

    map &here = target_map( who );
    const tripoint_bub_ms target = here.get_bub( this->target );
    const ter_id &ter_type = here.ter( target );
    const furn_id &furn_type = here.furn( target );
    optional_vpart_position const veh = here.veh_at( target );
    lockpick_target_info info;
    if( !resolve_lockpick_target( here, who, target, ter_type, furn_type, veh, info ) ) {
        return;
    }

    bool perfect = it->has_flag( flag_PERFECT_LOCKPICK );
    bool destroy = false;

    // Your devices skill is the primary skill that applies to your roll. Your mechanics skill has a little input.
    const float weighted_skill_average = ( 3.0f * who.get_skill_level(
            skill_traps ) + who.get_skill_level( skill_mechanics ) ) / 4.0f;

    // Your dexterity determines most of your stat contribution, but your intelligence and perception combined are about half as much.
    const float weighted_stat_average = ( 6.0f * who.get_dex() + 2.0f * who.get_per() +
                                          who.get_int() ) / 9.0f;

    // Get a bonus from your lockpick quality if the quality is higher than 3, or a penalty if it is lower. For a bobby pin this puts you at -2, for a locksmith kit, +2.
    const float tool_effect = ( ccb::domains::items::get_quality( *it, qual_LOCKPICK ) - 3 ) -
                              ( it->damage() / 2000.0 );

    // With both Proficiencies your skill is effectively 3 levels higher.
    int proficiency_effect = 3;
    int duration_proficiency_factor = 1;
    if( !who.has_proficiency( proficiency_prof_lockpicking ) ) {
        // Without any lockpick proficiency, your skill level is effectively 3 levels lower.
        proficiency_effect -= 3;
        duration_proficiency_factor *= proficiency_prof_lockpicking->default_time_multiplier();
    }
    if( !who.has_proficiency( proficiency_prof_lockpicking_expert ) ) {
        // No bonus or penalty if you have only the basic proficiency.
        proficiency_effect -= 3;
        duration_proficiency_factor *= proficiency_prof_lockpicking_expert->default_time_multiplier();
    }

    // We get our average roll by adding the above factors together. For a person with no skill, average stats, no proficiencies, and an improvised lockpick, mean_roll will be 2.
    const float mean_roll = weighted_skill_average + ( weighted_stat_average / 4 ) + proficiency_effect
                            + tool_effect;

    // A standard deviation of 2 means that about 2/3 of rolls will come within 2 points of your mean_roll. Lockpicking
    int pick_roll = std::round( normal_roll( who.world(),  mean_roll, 2 ) );

    // Lock_roll should be replaced with a flat value defined by the door, soon.
    // In the meantime, let's roll 3d5-3, giving us a range of 0-12.
    int lock_roll = ccb::sim::random::range( who.world(),  0,
                    4 ) + ccb::sim::random::range( who.world(),  0, 4 ) + ccb::sim::random::range( who.world(),  0, 4 );

    add_msg_debug( debugmode::DF_ACT_LOCKPICK, "Rolled %i. Mean_roll %g. Difficulty %i.",
                   pick_roll, mean_roll, lock_roll );

    // Your base skill XP gain is derived from the lock difficulty (which is currently random but shouldn't be).
    int xp_gain = 3 * lock_roll;
    resolve_lockpick_outcome( here, who, target, furn_type, veh, info, *it, perfect, pick_roll,
                              lock_roll, xp_gain, destroy );

    if( who.world() != nullptr && who.world()->controls() != nullptr ?
        who.world()->controls()->controlled( who ) : who.has_native_player_control() ) {
        // Gives another boost to XP, reduced by your skill level.
        // Higher skill levels require more difficult locks to gain a meaningful amount of xp.
        // Again, we're using randomized lock_roll until a defined lock difficulty is implemented.
        if( lock_roll > round( who.get_skill_level( skill_traps ) ) ) {
            xp_gain += lock_roll + ( xp_gain / ( who.get_skill_level( skill_traps ) + 1 ) );
        } else {
            xp_gain += xp_gain / ( who.get_skill_level( skill_traps ) + 1 );
        }
        who.practice( skill_traps, xp_gain );
    }

    if( !perfect && ter_type == ter_t_door_locked_alarm &&
        ( lock_roll + dice( who.world(),  1, 30 ) ) > pick_roll ) {
        sounds::sound( who.world(), who.pos_bub(), 40, sounds::sound_t::alarm,
                       _( "an alarm sound!" ), true, "environment", "alarm" );
    }

    if( destroy && lockpick.has_value() ) {
        ( *lockpick ).remove_item();
    }

    who.practice_proficiency( proficiency_prof_lockpicking,
                              time_duration::from_moves( act.moves_total ) / duration_proficiency_factor );
    who.practice_proficiency( proficiency_prof_lockpicking_expert,
                              time_duration::from_moves( act.moves_total ) / duration_proficiency_factor );
}

std::optional<tripoint_bub_ms> lockpick_activity_actor::select_location( Character &you )
{
    map &here = target_map( you );

    if( ccb::domains::character::cant_do_mounted( you ) ) {
        return std::nullopt;
    }

    const std::function<bool( const tripoint_bub_ms & )> is_pickable = [&you, &here](
    const tripoint_bub_ms & p ) {
        const optional_vpart_position vpart = here.veh_at( p );
        if( p == you.pos_bub() ) {
            return false;
        }
        return here.has_flag( ter_furn_flag::TFLAG_PICKABLE, p ) ||
               ( vpart &&
                 ccb::domains::vehicles::interaction::next_part_to_unlock( vpart->vehicle(),
                         vpart->part_index() ) >= 0 );
    };

    const std::optional<ccb::protocol::world_coord> target_wc =
        ccb::sim::prompts::choose_adjacent_highlight_pred(
            here, _( "Use your lockpick where?" ), _( "There is nothing to lockpick nearby." ),
    [&is_pickable]( const ccb::protocol::world_coord c ) {
        return is_pickable( tripoint_bub_ms( c.x, c.y, c.z ) );
    },
    false );
    std::optional<tripoint_bub_ms> target = target_wc
                                            ? std::optional<tripoint_bub_ms>( tripoint_bub_ms( target_wc->x, target_wc->y, target_wc->z ) )
                                            : std::nullopt;
    if( !target ) {
        return std::nullopt;
    }

    if( is_pickable( *target ) ) {
        return target;
    }

    const ter_id &terr_type = here.ter( *target );
    if( *target == you.pos_bub() ) {
        you.add_msg_if_player( m_info, _( "You pick your nose and your sinuses swing open." ) );
    } else if( you.world() != nullptr && you.world()->creatures() != nullptr &&
               you.world()->creatures()->creature_at<npc>( *target ) ) {
        you.add_msg_if_player( m_info,
                               _( "You can pick your friends, and you can\npick your nose, but you can't pick\nyour friend's nose." ) );
    } else if( terr_type == ter_t_door_c ) {
        you.add_msg_if_player( m_info, _( "That door isn't locked." ) );
    } else {
        you.add_msg_if_player( m_info, _( "That cannot be picked." ) );
    }
    return std::nullopt;
}

void lockpick_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "moves_total", moves_total );
    jsout.member( "lockpick", lockpick );
    jsout.member( "fake_lockpick", fake_lockpick );
    jsout.member( "bionic_uid", bionic_uid );
    jsout.member( "target", target );
    jsout.member( "owned_target", owned_target );

    jsout.end_object();
}

std::unique_ptr<activity_actor> lockpick_activity_actor::deserialize( JsonValue &jsin )
{
    lockpick_activity_actor actor( 0, std::nullopt, std::nullopt, tripoint_abs_ms::zero );

    JsonObject data = jsin.get_object();

    data.read( "moves_total", actor.moves_total );
    data.read( "lockpick", actor.lockpick );
    data.read( "fake_lockpick", actor.fake_lockpick );
    data.read( "bionic_uid", actor.bionic_uid );
    data.read( "target", actor.target );
    data.read( "owned_target", actor.owned_target );

    return actor.clone();
}

