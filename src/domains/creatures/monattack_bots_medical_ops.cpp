#include "mon_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"

namespace
{
map &target_map( const Creature *who )
{
    cata_assert( who != nullptr && who->world() != nullptr &&
                 who->world()->active_map_context() != nullptr );
    return who->world()->current_map();
}
} // namespace

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_stab( "stab" );
static const efftype_id effect_assisted( "assisted" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_countdown( "countdown" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_dragging( "dragging" );
static const efftype_id effect_got_checked( "got_checked" );
static const efftype_id effect_grabbed( "grabbed" );
static const efftype_id effect_has_bag( "has_bag" );
static const efftype_id effect_operating( "operating" );
static const efftype_id effect_paid( "paid" );
static const efftype_id effect_pet( "pet" );
static const efftype_id effect_stunned( "stunned" );
static const itype_id itype_anesthetic( "anesthetic" );
static const itype_id itype_badge_doctor( "badge_doctor" );
static const limb_score_id limb_score_grip( "grip" );
static const limb_score_id limb_score_reaction( "reaction" );
static const mtype_id mon_nursebot_defective( "mon_nursebot_defective" );
static const skill_id skill_melee( "melee" );

bool mattack::nurse_check_up( monster *z )
{
    bool found_target = false;
    Creature *target = nullptr;
    tripoint_bub_ms tmp_pos( z->pos_bub() + point( 12, 12 ) );
    map &here = target_map( z );
    for( Creature *critter : ccb::domains::maps::get_creatures_in_radius( here,  z->pos_bub(), 6 ) ) {
        if( critter->has_multi_part_anatomy() && z->sees( here, *critter ) &&
            here.clear_path( z->pos_bub(), critter->pos_bub(), 10, 0,
                             100 ) ) { // no need to scan players we can't reach
            if( rl_dist( z->pos_bub(), critter->pos_bub() ) < rl_dist( z->pos_bub(), tmp_pos ) ) {
                tmp_pos = critter->pos_bub();
                target = critter;
                found_target = true;
            }
        }
    }
    if( found_target ) {

        // First we offer the check up then we wait to the player to come close
        if( !z->has_effect( effect_countdown ) ) {
            sounds::sound( z->world(), z->pos_bub(), 8, sounds::sound_t::electronic_speech,
                           string_format(
                               _( "a soft robotic voice say, \"Come here and stand still for a few minutes, I'll give you a check-up.\"" ) ) );
            z->add_effect( effect_countdown, 30_minutes );
        } else if( rl_dist( target->pos_bub(), z->pos_bub() ) > 1 ) {
            // Giving them some encouragement
            sounds::sound( z->world(), z->pos_bub(), 8, sounds::sound_t::electronic_speech,
                           string_format(
                               _( "a soft robotic voice say, \"Come on.  I don't bite, I promise it won't hurt one bit.\"" ) ) );
        } else {
            sounds::sound( z->world(), z->pos_bub(), 8, sounds::sound_t::electronic_speech,
                           string_format(
                               _( "a soft robotic voice say, \"Here we go.  Just hold still.\"" ) ) );
            target->add_msg_if_player( m_good, _( "You get a medical check-up." ) );
            target->add_effect( effect_got_checked, 10_turns );
            z->remove_effect( effect_countdown );
        }
        return true;
    }
    return false;
}
bool mattack::nurse_assist( monster *z )
{
    const map &here = target_map( z );
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr );

    const viewer &player_view = *rt->player_view();
    const bool u_see = player_view.sees( here, *z );

    if( u_see && ccb::sim::random::chance( here.world(),  100 ) ) {
        ccb::sim::messages::push( here.world(),  m_info, _( "The %s is scanning its surroundings." ),
                                  z->name() );
    }

    bool found_target = false;
    Character *target = nullptr;
    tripoint_bub_ms tmp_pos( z->pos_bub() + point( 12, 12 ) );
    for( Creature *critter : ccb::domains::maps::get_creatures_in_radius( here,  z->pos_bub(), 6 ) ) {
        Character *tmp_player = dynamic_cast<Character *>( critter );
        // No need to scan players we can't reach
        if( tmp_player != nullptr && z->sees( here, *tmp_player ) &&
            here.clear_path( z->pos_bub(), tmp_player->pos_bub(), 10, 0, 100 ) ) {
            if( rl_dist( z->pos_abs(), tmp_player->pos_abs() ) < rl_dist( z->pos_bub(), tmp_pos ) ) {
                tmp_pos = tmp_player->pos_bub();
                target = tmp_player;
                found_target = true;
            }
        }
    }

    if( found_target ) {
        if( target->is_wearing( itype_badge_doctor ) ||
            z->attitude_to( *target ) == Creature::Attitude::FRIENDLY ) {
            sounds::sound( here.world(), z->pos_bub(), 8, sounds::sound_t::electronic_speech,
                           SNIPPET.expand( target->identity().male
                                           ? _( "a soft robotic voice say, \"Welcome doctor <male_full_name>.  I'll be your assistant today.\"" )
                                           : _( "a soft robotic voice say, \"Welcome doctor <female_full_name>.  I'll be your assistant today.\"" ),
                                           ( target != nullptr ? target->world() : nullptr ) ) );
            target->add_effect( effect_assisted, 20_turns, false, 12 );
            return true;
        }
    }
    return false;
}
bool mattack::nurse_operate( monster *z )
{
    const map &here = target_map( z );

    if( z->has_effect( effect_dragging ) || z->has_effect( effect_operating ) ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    const bool u_see = player_character.sees( here, *z );

    if( u_see && ccb::sim::random::chance( player_character.world(),  100 ) ) {
        ccb::sim::messages::push( player_character.world(),  m_info,
                                  _( "The %s is scanning its surroundings." ), z->name() );
    }

    if( ( ( player_character.is_wearing( itype_badge_doctor ) ||
            z->attitude_to( player_character ) == Creature::Attitude::FRIENDLY ) && u_see ) &&
        ccb::sim::random::chance( player_character.world(),  100 ) ) {

        ccb::sim::messages::push( player_character.world(),  m_info,
                                  _( "The %s doesn't seem to register you as a doctor." ), z->name() );
    }

    if( z->ammo[itype_anesthetic] == 0 && u_see ) {
        if( ccb::sim::random::chance( player_character.world(),  100 ) ) {
            ccb::sim::messages::push( player_character.world(),  m_info,
                                      _( "The %s looks at its empty anesthesia kit with a dejected look." ), z->name() );
        }
        return false;
    }

    bool found_target = false;
    Character *target = nullptr;
    tripoint_bub_ms tmp_pos( z->pos_bub() + point( 12, 12 ) );
    for( Creature *critter : ccb::domains::maps::get_creatures_in_radius( here,  z->pos_bub(), 6 ) ) {
        Character *tmp_player = dynamic_cast< Character *>( critter );
        // No need to scan players we can't reach
        if( tmp_player != nullptr && z->sees( here, *tmp_player ) &&
            here.clear_path( z->pos_bub(), tmp_player->pos_bub(), 10, 0, 100 ) ) {
            if( ccb::domains::character::has_any_bionic( *(tmp_player) ) ) {
                if( rl_dist( z->pos_abs(), tmp_player->pos_abs() ) < rl_dist( z->pos_bub(), tmp_pos ) ) {
                    tmp_pos = tmp_player->pos_bub();
                    target = tmp_player;
                    found_target = true;
                }
            }
        }
    }
    if( found_target && z->attitude_to( player_character ) == Creature::Attitude::FRIENDLY ) {
        // 50% chance to not turn hostile again
        if( ccb::sim::random::chance( player_character.world(),  2 ) ) {
            return false;
        }
    }
    if( found_target && u_see ) {
        ccb::sim::messages::push( player_character.world(),  m_info,
                                  _( "The %1$s scans %2$s and seems to detect something." ), z->name(),
                                  target->disp_name() );
    }

    if( found_target ) {

        z->friendly = 0;
        z->anger = 100;
        std::list<tripoint_bub_ms> couch_pos = ccb::domains::maps::find_furnitures_with_flag_in_radius( here,  z->pos_bub(), 10,
            ter_furn_flag::TFLAG_AUTODOC_COUCH );

        if( couch_pos.empty() ) {
            ccb::sim::messages::push( player_character.world(),  m_info,
                                      _( "The %s looks for something but doesn't seem to find it." ), z->name() );
            z->anger = 0;
            return false;
        }
        // Should designate target as the attack_target
        z->set_dest( target->pos_abs() );

        // Check if target is already grabbed by something else
        if( target->has_effect( effect_grabbed ) ) {
            for( Creature *critter : ccb::domains::maps::get_creatures_in_radius( here,  target->pos_bub(), 1 ) ) {
                const std::optional<mtype_id> mon_id = critter->monster_type_id();
                if( mon_id && critter != z ) {
                    if( *mon_id != mon_nursebot_defective ) {
                        sounds::sound( here.world(), z->pos_bub(), 8, sounds::sound_t::electronic_speech,
                                       string_format(
                                           _( "a soft robotic voice say, \"Unhand this patient immediately!  If you keep interfering with the procedure I'll be forced to call law enforcement.\"" ) ) );
                        // Try to push the perpetrator away
                        z->push_to( critter->pos_bub(), 6, 0 );
                    } else {
                        sounds::sound( here.world(), z->pos_bub(), 8, sounds::sound_t::electronic_speech,
                                       string_format(
                                           _( "a soft robotic voice say, \"Greetings kinbot.  Please take good care of this patient.\"" ) ) );
                        z->anger = 0;
                        // Situation is under control no need to intervene;
                        return false;
                    }
                }
            }
        } else {
            z->type->special_attacks.at( "grab" )->call( *z );
            // Check if we successfully grabbed the target
            if( target->has_effect( effect_grabbed ) ) {
                z->dragged_foe_id = target->getID();
                z->add_effect( effect_dragging, 1_turns, true );
                return true;
            }
        }
        return false;
    }
    z->anger = 0;
    return false;
}
bool mattack::check_money_left( monster *z )
{
    if( !z->has_effect( effect_pet ) ) {
        if( z->friendly == -1 &&
            z->has_effect( effect_paid ) ) { // if the pet effect runs out we're no longer friends
            z->friendly = 0;

            if( !z->inv.empty() ) {
                for( const item &it : z->inv ) {
                    if( it.has_var( "DESTROY_ITEM_ON_MON_DEATH" ) ) {
                        continue;
                    }
                    target_map( z ).add_item_or_charges( z->pos_bub(), it );
                }
                z->inv.clear();
                z->remove_effect( effect_has_bag );
                ccb::sim::messages::push( ( z != nullptr ? z->world() : nullptr ),  m_info,
                         _( "The %s dumps the contents of its bag on the ground and drops the bag on top of it." ),
                         z->get_name() );
            }

            const SpeechBubble &speech_no_time = get_speech( "mon_grocerybot_friendship_done",
                                                 ( z != nullptr ? z->world() : nullptr ) );
            sounds::sound( z != nullptr ? z->world() : nullptr, z->pos_bub(),
                           speech_no_time.volume, sounds::sound_t::electronic_speech,
                           speech_no_time.text );
            z->remove_effect( effect_paid );
            return true;
        }
    } else {
        const time_duration time_left = z->get_effect_dur( effect_pet );
        if( time_left < 1_minutes ) {
            if( calendar::once_every( z->world(), 20_seconds ) ) {
                const SpeechBubble &speech_time_low = get_speech( "mon_grocerybot_running_out_of_friendship",
                                                      ( z != nullptr ? z->world() : nullptr ) );
                sounds::sound( z->world(), z->pos_bub(), speech_time_low.volume,
                               sounds::sound_t::electronic_speech, speech_time_low.text );
            }
        }
    }
    if( z->friendly == -1 && !z->has_effect( effect_paid ) ) {
        if( calendar::once_every( z->world(), 3_hours ) ) {
            const SpeechBubble &speech_override_start = get_speech( "mon_grocerybot_hacked",
                    ( z != nullptr ? z->world() : nullptr ) );
            sounds::sound( z->world(), z->pos_bub(), speech_override_start.volume,
                           sounds::sound_t::electronic_speech, speech_override_start.text );
        }
    }
    return false;
}

bool mattack::bio_op_random_biojutsu( monster *z )
{
    const map &here = target_map( z );

    int choice = 0;
    bool redo = false;

    if( !z->can_act() ) {
        return false;
    }

    Creature *target = z->attack_target();
    if( target == nullptr ||
        !z->is_adjacent( target, false ) ||
        !z->sees( here, *target ) ) {
        return false;
    }

    Character *foe = dynamic_cast< Character * >( target );

    do {
        choice = ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  1, 3 );
        redo = false;

        // ignore disarm if the target isn't a "player" or isn't armed
        if( choice == 3 && foe != nullptr && !foe->is_armed() ) {
            redo = true;
        }

    } while( redo );

    switch( choice ) {
        case 1:
            bio_op_takedown( z );
            break;
        case 2:
            bio_op_impale( z );
            break;
        case 3:
            bio_op_disarm( z );
            break;
    }

    return true;
}

bool mattack::bio_op_takedown( monster *z )
{
    map &here = target_map( z );

    if( !z->can_act() ) {
        return false;
    }

    Creature *target = z->attack_target();
    // TODO: Allow drop-takedown form above
    if( target == nullptr ||
        !z->is_adjacent( target, false ) ||
        !z->sees( here, *target ) ) {
        return false;
    }

    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr );
    const viewer &player_view = *rt->player_view();
    bool seen = player_view.sees( here, *z );
    Character *foe = dynamic_cast< Character * >( target );
    if( seen ) {
        ccb::sim::messages::push( ( target != nullptr ? target->world() : nullptr ),
                                  _( "The %1$s mechanically grabs at %2$s!" ), z->name(),
                                  target->disp_name() );
    }
    z->mod_moves( -to_moves<int>( 1_seconds ) );

    // Can we dodge the attack? Uses player dodge function % chance (melee.cpp)
    if( target->dodge_check( z ) ) {
        target->add_msg_player_or_npc( _( "You dodge it!" ),
                                       _( "<npcname> dodges it!" ) );
        target->on_dodge( z, z->type->melee_skill );
        return true;
    }
    int dam = ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  3, 9 );
    if( foe == nullptr ) {
        // Handle mons earlier - less to check for
        dam = ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  6, 18 );
        // Always aim for the torso
        target->deal_damage( z, bodypart_id( "torso" ), damage_instance( damage_bash, dam ) );
        // Two hits - "leg" and torso
        target->deal_damage( z, bodypart_id( "torso" ), damage_instance( damage_bash, dam ) );
        target->add_effect( effect_downed, 3_turns );
        if( seen ) {
            ccb::sim::messages::push( ( target != nullptr ? target->world() : nullptr ),
                                      _( "%1$s slams %2$s to the ground!" ), z->name(), target->disp_name() );
        }
        target->check_dead_state( &here );
        return true;
    }
    // Yes, it has the CQC bionic.
    bodypart_id hit = bodypart_str_id::NULL_ID();
    if( ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  2 ) ) {
        hit = bodypart_id( "leg_l" );
    } else {
        hit = bodypart_id( "leg_r" );
    }
    // Weak kick to start with, knocks you off your footing

    //~ 1$s is monster name, 2$s is bodypart name in accusative, 3$d is damage value.
    target->add_msg_if_player( m_bad, _( "The %1$s kicks your %2$s for %3$d damage…" ),
                               z->name(),
                               body_part_name_accusative( hit ), dam );
    foe->deal_damage( z,  hit, damage_instance( damage_bash, dam ) );
    // At this point, Martial Arts or Tentacle Bracing can make this much less painful
    if( target->has_grab_break_tec() ) {
        ///\EFFECT_STR increases chance to avoid being grabbed
        ///\EFFECT_DEX increases chance to avoid being grabbed
        int defender_check = ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  0,
                             std::max( foe->get_dex(), foe->get_str() ) );
        int attacker_check = ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  0,
                             z->type->melee_sides + z->type->melee_dice );
        const ma_technique grab_break = foe->progression().martial_arts_data->get_grab_break( *foe );

        if( foe->get_effect_int( effect_stunned ) ) {
            defender_check = defender_check - 2;
        }

        if( foe->get_effect_int( effect_downed ) ) {
            defender_check = defender_check - 2;
        }

        if( defender_check > attacker_check ) {
            target->add_msg_if_player( m_info, grab_break.avatar_message.translated() );
            return true;
        }
    }
    if( !target->is_immune_effect( effect_downed ) ) {
        if( ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  4 ) ) {
            hit = bodypart_id( "head" );
            // 50% damage buff for the headshot.
            dam = ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  9, 21 );
            target->add_msg_if_player( m_bad, _( "and slams you, face first, to the ground for %d damage!" ),
                                       dam );
            foe->deal_damage( z, bodypart_id( "head" ), damage_instance( damage_bash, dam ) );
        } else {
            hit = bodypart_id( "torso" );
            dam = ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  6, 18 );
            target->add_msg_if_player( m_bad, _( "and slams you to the ground for %d damage!" ), dam );
            foe->deal_damage( z, bodypart_id( "torso" ), damage_instance( damage_bash, dam ) );
        }
        foe->add_effect( effect_downed, 3_turns );
    } else if( !foe->is_armed() ||
               foe->progression().martial_arts_data->selected_has_weapon( foe->get_wielded_item()->typeId() ) ) {
        // Saved by the tentacle-bracing! :)
        hit = bodypart_id( "torso" );
        dam = ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  3, 9 );
        target->add_msg_if_player( m_bad, _( "and slams you for %d damage!" ), dam );
        foe->deal_damage( z, bodypart_id( "torso" ), damage_instance( damage_bash, dam ) );
    }
    target->on_hit( &here, z, hit,  z->type->melee_skill );
    foe->check_dead_state( &here );

    return true;
}

bool mattack::bio_op_impale( monster *z )
{
    map &here = target_map( z );

    if( !z->can_act() ) {
        return false;
    }

    Creature *target = z->attack_target();
    if( target == nullptr ||
        !z->is_adjacent( target, false ) ||
        !z->sees( here, *target ) ) {
        return false;
    }

    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr );
    const viewer &player_view = *rt->player_view();
    const bool seen = player_view.sees( here, *z );
    if( seen ) {
        ccb::sim::messages::push( ( target != nullptr ? target->world() : nullptr ),
                                  _( "The %1$s mechanically lunges at %2$s!" ), z->name(),
                                  target->disp_name() );
    }
    z->mod_moves( -to_moves<int>( 1_seconds ) );

    // Can we dodge the attack? Uses player dodge function % chance (melee.cpp)
    if( target->dodge_check( z ) ) {
        target->add_msg_player_or_npc( _( "You dodge it!" ),
                                       _( "<npcname> dodges it!" ) );
        target->on_dodge( z, z->type->melee_skill );
        return true;
    }

    // Yes, it has the CQC bionic.
    int dam = ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  8, 24 );
    bool do_bleed = false;
    int t_dam;

    if( ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  4 ) ) {
        dam = ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  12,
                                       36 ); // 50% damage buff for the crit.
        do_bleed = true;
    }

    if( !target->has_multi_part_anatomy() ) {
        // Handle mons earlier - less to check for
        target->deal_damage( z, bodypart_id( "torso" ), damage_instance( damage_stab, dam ) );
        if( do_bleed ) {
            target->add_effect( effect_source( z ), effect_bleed,
                                ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  3_minutes,
                                        10_minutes ),
                                target->get_random_body_part_of_type( bp_type::torso ) );
        }
        if( seen ) {
            ccb::sim::messages::push( ( target != nullptr ? target->world() : nullptr ),
                                      _( "The %1$s impales %2$s!" ), z->name(), target->disp_name() );
        }
        target->check_dead_state( &here );
        return true;
    }

    const bodypart_id hit = target->get_random_body_part( true );

    t_dam = target->deal_damage( z, hit, damage_instance( damage_stab, dam ) ).total_damage();

    target->add_msg_player_or_npc( _( "The %1$s tries to impale your %2$s…" ),
                                   _( "The %1$s tries to impale <npcname>'s %2$s…" ),
                                   z->name(), body_part_name_accusative( hit ) );

    if( t_dam > 0 ) {
        target->add_msg_if_player( m_bad, _( "and deals %d damage!" ), t_dam );

        if( do_bleed ) {
            target->add_effect( effect_source( z ), effect_bleed,
                                ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  75_turns, 125_turns ),
                                hit );
        }
    } else {
        target->add_msg_player_or_npc( _( "but fails to penetrate your armor!" ),
                                       _( "but fails to penetrate <npcname>'s armor!" ) );
    }

    target->on_hit( &here, z, hit, z->type->melee_skill );
    target->check_dead_state( &here );

    return true;
}

bool mattack::bio_op_disarm( monster *z )
{
    map &here = target_map( z );

    if( !z->can_act() ) {
        return false;
    }

    Creature *target = z->attack_target();
    if( target == nullptr ||
        !z->is_adjacent( target, false ) ||
        !z->sees( here, *target ) ) {
        return false;
    }

    const ccb::sim::WorldRuntime *const rt = z->world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr );
    const viewer &player_view = *rt->player_view();
    const bool seen = player_view.sees( here, *z );
    Character *foe = dynamic_cast< Character * >( target );

    // disarm doesn't work on creatures or unarmed targets
    if( foe == nullptr || !foe->is_armed() ) {
        return false;
    }

    if( seen ) {
        ccb::sim::messages::push( ( target != nullptr ? target->world() : nullptr ),
                                  _( "The %1$s mechanically reaches for %2$s!" ), z->name(),
                                  target->disp_name() );
    }
    z->mod_moves( -to_moves<int>( 1_seconds ) );

    // Can we dodge the attack? Uses player dodge function % chance (melee.cpp)
    if( target->dodge_check( z ) ) {
        target->add_msg_player_or_npc( _( "You dodge it!" ),
                                       _( "<npcname> dodges it!" ) );
        target->on_dodge( z, z->type->melee_skill );
        return true;
    }

    int mon_stat = z->type->melee_dice * z->type->melee_sides;
    int my_roll = dice( ( target != nullptr ? target->world() : nullptr ),  3, 2 * mon_stat );
    my_roll += dice( ( target != nullptr ? target->world() : nullptr ),  3, z->type->melee_skill );

    /** @ARM_STR increases chance to avoid disarm, primary stat */
    /** @EFFECT_DEX increases chance to avoid disarm, secondary stat */
    /** Grip and reaction scores increase the  chance to avoid/ resist disarm */
    /** @EFFECT_MELEE increases chance to avoid disarm */
    int their_roll = dice( ( target != nullptr ? target->world() : nullptr ),  3,
                           foe->get_limb_score( limb_score_grip ) * ( ccb::domains::character::get_arm_str( *( foe ) ) +
                                   foe->get_dex() ) );
    their_roll += dice( ( target != nullptr ? target->world() : nullptr ),  3,
                        round( foe->get_skill_level( skill_melee ) ) );
    their_roll *= foe->get_limb_score( limb_score_reaction );

    item_location it = foe->get_wielded_item();

    target->add_msg_if_player( m_bad, _( "The zombie grabs your %s…" ), it->tname() );

    if( my_roll >= their_roll && !it->has_flag( flag_NO_UNWIELD ) ) {
        target->add_msg_if_player( m_bad, _( "and throws it to the ground!" ) );
        tripoint_bub_ms tp = foe->pos_bub( here ) + tripoint( ccb::sim::random::range( (
                                 target != nullptr ? target->world() : nullptr ),  -1, 1 ),
                             ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  -1, 1 ), 0 );
        if( !here.can_put_items( tp ) ) {
            tp = foe->pos_bub( here );
        }
        here.add_item_or_charges( tp, foe->i_rem( &*it ) );
    } else {
        target->add_msg_if_player( m_good, _( "but you break its grip!" ) );
    }

    return true;
}
