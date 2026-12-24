// CTLG #26/#58 by fairyarmadillo (worm-girl), adapted under CC-BY-SA-3.0.
#include "domains/movement/grappling.h"

#include <algorithm>
#include <cmath>
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/effect.h"
#include "domains/combat/ranged.h"
#include "domains/combat/ranged_target_modes.h"
#include "domains/game/world_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/mapdata.h"
#include "domains/npc/npc.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/translations.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "item.h"

namespace ccb::domains::grappling
{
namespace
{
struct throw_plan {
    float force;
    int range;
    int stamina;
};

throw_plan plan_throw( const Character &who, const Creature &victim, const map &here )
{
    const int own_size = std::max( 1, static_cast<int>( who.get_size() ) );
    const int their_size = static_cast<int>( victim.get_size() );
    const float strength = ccb::domains::character::get_arm_str( who );
    const float unarmed = who.get_skill_level( skill_id( "unarmed" ) );
    const float throwing = who.get_skill_level( skill_id( "throw" ) );
    const float bonus = strength > 10 ? strength / 100.0f : 0.0f;
    float force = 2 * ( strength * ( 1.1f + bonus ) + 2 * unarmed + throwing / 4 +
                        2 * ( their_size - own_size ) - 15 * std::max( 0, their_size - 3 ) );
    if( here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, victim.pos_bub() ) ) {
        force *= 0.25f;
    }
    const int stamina = std::round( std::max( 800.0f,
                                    5000.0f * their_size / own_size - 300 * std::max( 0.5f, throwing ) -
                                    400 * std::max( 0.5f, unarmed ) ) );
    const int range = their_size - own_size > strength / 10 ? 0 :
                      static_cast<int>( force / 10 );
    return { force, range, stamina };
}

bool harmful_throw( const Creature &victim, float force )
{
    const npc *person = victim.as_npc();
    return person && !person->is_enemy() &&
           ( force > 60 || ( force > 24 && !person->is_player_ally() ) );
}

const char *throw_description( float force )
{
    if( force < 30 ) {
        return _( "You shove %s!" );
    }
    if( force < 40 ) {
        return _( "You toss %s!" );
    }
    if( force < 60 ) {
        return _( "You throw %s!" );
    }
    if( force < 70 ) {
        return _( "You hurl %s!" );
    }
    return _( "You launch %s!" );
}
} // namespace

std::optional<grab_selection> query_throw( Character &who, map &here )
{
    Creature *victim = held_creature( who );
    if( !victim ) {
        return std::nullopt;
    }
    const throw_plan plan = plan_throw( who, *victim, here );
    if( plan.range <= 1 || who.get_stamina() < plan.stamina ) {
        who.add_msg_if_player( _( "You can't muster the strength or stamina to throw %s." ),
                               victim->disp_name() );
        return std::nullopt;
    }
    grab_selection choice;
    capture_target( choice, *victim );
    const character_action_guard lifetime( who );
    const auto trajectory = target_handler::mode_select_only( who, plan.range, choice.position );
    if( !lifetime || trajectory.empty() ) {
        return std::nullopt;
    }
    choice.throw_target = here.get_abs( trajectory.back() );
    victim = selected_target( who, choice );
    if( !victim || victim != held_creature( who ) ) {
        return std::nullopt;
    }
    const float distance = rl_dist( choice.position, *choice.throw_target );
    if( distance <= 0 || distance > plan.range ) {
        return std::nullopt;
    }
    if( harmful_throw( *victim, plan.force * distance / plan.range ) ) {
        const auto answer = ccb::sim::ChoiceSession::consume_active( who.world(),
                            ccb::protocol::ChoiceSpec::confirm( "grapple::harmful_throw",
                                    string_format( _( "This will probably make %s angry.  Continue?" ),
                                            victim->disp_name() ) ) );
        if( !lifetime || !answer || answer->cancelled || !answer->confirmed ) {
            return std::nullopt;
        }
        choice.attack = true;
    }
    return choice;
}

bool execute_throw( Character &who, map &here, const grab_selection &choice )
{
    Creature *victim = selected_target( who, choice );
    if( !choice.throw_target || !victim || victim != held_creature( who ) ||
        !who.world() || who.get_moves() <= 0 || who.is_armed() || who.is_mounted() ||
        !here.inbounds( *choice.throw_target ) ||
        choice.throw_target->z() != choice.position.z() ||
        rl_dist( who.pos_abs(), choice.position ) != 1 ||
        ccb::domains::character::get_working_arm_count( who ) < 1 ||
        !ccb::domains::maps::valid_move( here, who.pos_bub(), victim->pos_bub(), false, false ) ||
        who.has_effect( efftype_id( "incorporeal" ) ) ||
        victim->has_effect( efftype_id( "incorporeal" ) ) ) {
        return false;
    }
    const throw_plan plan = plan_throw( who, *victim, here );
    const float distance = rl_dist( choice.position, *choice.throw_target );
    if( plan.range <= 1 || distance <= 0 || distance > plan.range ||
        who.get_stamina() < plan.stamina ) {
        return false;
    }
    const float force = plan.force * distance / plan.range;
    if( harmful_throw( *victim, force ) && !choice.attack ) {
        return false;
    }
    const character_action_guard lifetime( who );
    if( !ccb::domains::character::try_break_relax_gas( who,
            _( "You concentrate mightily, and your body obeys!" ),
            _( "You can't muster the effort to throw anything…" ) ) || !lifetime ) {
        return false;
    }
    if( !ccb::domains::character::try_remove_grab( who, false ) || !lifetime ) {
        return false;
    }
    victim = selected_target( who, choice );
    if( !victim || victim != held_creature( who ) ) {
        return false;
    }
    if( choice.attack || !victim->as_npc() ) {
        victim->on_attacked( who );
    }
    if( !lifetime || !( victim = selected_target( who, choice ) ) ) {
        return true;
    }
    const units::angle angle = coord_to_angle( victim->pos_bub(),
                               here.get_bub( *choice.throw_target ) );
    who.add_msg_if_player( throw_description( force ), victim->disp_name() );
    release( who );
    const float weary = ccb::domains::character::exertion_adjusted_move_multiplier( who,
                        EXPLOSIVE_EXERCISE );
    who.mod_moves( -100 - who.attack_speed( null_item_reference() ) / weary );
    ccb::domains::character::burn_energy_arms( who, -plan.stamina );
    ccb::domains::character::set_activity_level( who, EXPLOSIVE_EXERCISE );
    ccb::domains::game::fling_creature( *who.world(), victim, angle, force, false );
    return true;
}
} // namespace ccb::domains::grappling
