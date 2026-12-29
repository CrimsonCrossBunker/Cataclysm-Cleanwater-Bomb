#include "item.h"
// CTLG #26/#58 by fairyarmadillo (worm-girl), adapted under CC-BY-SA-3.0.
#include "domains/movement/grappling.h"

#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/effect_source.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/items/flag.h"
#include "domains/map/map.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/npc/npc.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::grappling
{
static const json_character_flag json_flag_CANNOT_GAIN_EFFECTS( "CANNOT_GAIN_EFFECTS" );
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );

namespace
{
bool hostile_grab( const Creature &victim )
{
    const npc *person = victim.as_npc();
    return person && !person->is_player_ally() && !person->is_enemy();
}
} // namespace

void capture_target( grab_selection &choice, Creature &target )
{
    choice.position = target.pos_abs();
    if( monster *mon = target.as_monster() ) {
        mon->ensure_uid();
        choice.monster_id = mon->uid().get_value();
    } else if( Character *ch = target.as_character() ) {
        choice.character_id = ch->getID().get_value();
    }
}

Creature *selected_target( Character &who, const grab_selection &choice )
{
    if( !who.world() || !who.world()->creatures() ) {
        return nullptr;
    }
    Creature *target = who.world()->creatures()->creature_at( choice.position );
    if( !target || target == &who || target->is_dead_state() || target->is_hallucination() ) {
        return nullptr;
    }
    if( monster *mon = target->as_monster() ) {
        return choice.monster_id != 0 && choice.character_id == -1 &&
               mon->uid().get_value() == choice.monster_id ? target : nullptr;
    }
    const Character *ch = target->as_character();
    return ch && choice.monster_id == 0 && choice.character_id == ch->getID().get_value() ?
           target : nullptr;
}

bool can_grab( Character &who, Creature &victim )
{
    if( !who.world() || who.is_dead_state() || victim.is_dead_state() ||
        who.pos_abs().z() != victim.pos_abs().z() || rl_dist( who.pos_abs(), victim.pos_abs() ) != 1 ||
        !ccb::domains::maps::valid_move( who.active_map(), who.pos_bub(), victim.pos_bub(),
                                         false, false ) ) {
        return false;
    }
    const monster *mon = victim.as_monster();
    if( who.is_armed() || ccb::domains::character::get_working_arm_count( who ) < 1 ||
        who.has_effect_with_flag( flag_id( "NO_GRAB" ) ) || who.get_stamina() < 400 ||
        who.get_grab_type() != object_type::NONE || who.is_mounted() || holding( who ) ||
        who.has_effect( efftype_id( "incorporeal" ) ) || victim.is_hallucination() ||
        victim.has_effect( efftype_id( "grappled" ) ) ||
        victim.has_effect( efftype_id( "incorporeal" ) ) ||
        ( mon && ( mon->has_flag( mon_flag_id( "GRAB_IMMUNE" ) ) ||
                   mon->has_flag( mon_flag_IMMOBILE ) || mon->has_flag( json_flag_CANNOT_MOVE ) ||
                   mon->has_flag( json_flag_CANNOT_GAIN_EFFECTS ) || mon->has_flag( mon_flag_PLASTIC ) ) ) ) {
        return false;
    }
    const Character *ch = victim.as_character();
    return !ch || ( !ch->is_mounted() && !ch->body_state().in_vehicle );
}

bool execute_creature_grab( Character &who, map &here, const grab_selection &choice )
{
    Creature *victim = selected_target( who, choice );
    if( !victim || who.get_moves() <= 0 || !can_grab( who, *victim ) || who.mind().activity ||
        rl_dist( who.pos_abs(), choice.position ) != 1 ||
        who.pos_abs().z() != choice.position.z() ||
        !ccb::domains::maps::valid_move( here, who.pos_bub(), victim->pos_bub(), false, false ) ||
        ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
            here, who.pos_bub(), victim->pos_bub(), victim, &who ) ||
        ( hostile_grab( *victim ) && !choice.attack ) ) {
        return false;
    }
    const character_action_guard lifetime( who );
    const float weary = ccb::domains::character::exertion_adjusted_move_multiplier( who,
                        EXTRA_EXERCISE );
    who.mod_moves( -100 - who.attack_speed( null_item_reference() ) / weary );
    ccb::domains::character::burn_energy_arms( who, -250 );
    ccb::domains::character::set_activity_level( who, EXTRA_EXERCISE );
    const npc *person = victim->as_npc();
    const bool cooperative = person && person->is_player_ally();
    const std::string name = victim->disp_name();
    if( !cooperative && victim->deal_melee_attack( &who, who.hit_roll() ) < 0 ) {
        if( lifetime ) {
            who.add_msg_if_player( _( "You reach for %s, but fail to make contact!" ), name );
        }
        return true;
    }
    if( !lifetime || !( victim = selected_target( who, choice ) ) ) {
        return true;
    }
    if( monster *mon = victim->as_monster(); mon &&
        ccb::sim::random::range( who.world(), 0, 100 ) <= static_cast<int>( mon->type->def_chance ) ) {
        mon->type->sp_defense( *mon, &who, nullptr );
    }
    if( !lifetime || !( victim = selected_target( who, choice ) ) || !can_grab( who, *victim ) ) {
        return true;
    }
    if( !cooperative ) {
        victim->on_attacked( who );
    }
    if( !lifetime || !( victim = selected_target( who, choice ) ) || !can_grab( who, *victim ) ) {
        return true;
    }
    const int strength = 1 + ccb::domains::character::get_arm_str( who ) +
                         who.get_skill_level( skill_id( "unarmed" ) );
    victim->add_effect( effect_source( &who ), efftype_id( "grappled" ), 1_days,
                        bodypart_id(), true, strength );
    who.add_effect( effect_source( &who ), efftype_id( "grappling" ), 1_days,
                    bodypart_id(), true );
    who.add_msg_if_player( _( "You grab %s." ), name );
    return true;
}
} // namespace ccb::domains::grappling

std::optional<grab_selection> query_grab( Character &who, map &here,
        const tripoint_bub_ms &target )
{
    namespace grapple = ccb::domains::grappling;
    if( grapple::holding( who ) ) {
        grab_selection choice;
        choice.release = true;
        choice.position = who.pos_abs();
        return choice;
    }
    Creature *victim = who.world() && who.world()->creatures() ?
                       who.world()->creatures()->creature_at( target ) : nullptr;
    if( !victim || victim == &who || victim->is_hallucination() ) {
        return query_object_grab( who, here, target );
    }
    if( rl_dist( who.pos_bub(), target ) != 1 || who.pos_bub().z() != target.z() ||
        !ccb::domains::maps::valid_move( here, who.pos_bub(), target, false, false ) ||
        !grapple::can_grab( who, *victim ) ) {
        who.add_msg_if_player( _( "You can't grapple that target in your current condition." ) );
        return std::nullopt;
    }
    grab_selection choice;
    grapple::capture_target( choice, *victim );
    const character_action_guard lifetime( who );
    if( const npc *person = victim->as_npc(); person &&
        !person->is_player_ally() && !person->is_enemy() ) {
        const auto answer = ccb::sim::ChoiceSession::consume_active( who.world(),
                            ccb::protocol::ChoiceSpec::confirm( "grapple::attack",
                                    string_format( _( "Really attack %s?" ), victim->disp_name() ) ) );
        if( !lifetime || !answer || answer->cancelled || !answer->confirmed ) {
            return std::nullopt;
        }
        choice.attack = true;
    }
    return choice;
}

bool execute_grab( Character &who, map &here, const grab_selection &choice )
{
    namespace grapple = ccb::domains::grappling;
    if( choice.release && grapple::holding( who ) ) {
        if( const Creature *victim = grapple::held_creature( who ) ) {
            who.add_msg_if_player( _( "You release %s." ), victim->disp_name() );
        }
        grapple::release( who );
        return true;
    }
    if( choice.throw_target ) {
        return grapple::execute_throw( who, here, choice );
    }
    if( choice.monster_id != 0 || choice.character_id != -1 ) {
        return grapple::execute_creature_grab( who, here, choice );
    }
    if( grapple::holding( who ) ) {
        return false;
    }
    return execute_object_grab( who, here, choice );
}
