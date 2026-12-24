#include "domains/creatures/mon_internal.h"

#include "sim/behaviors/behavior_primitives.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/character/player_control.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_vision_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/creatures/monster_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

static const bionic_id bio_uncanny_dodge( "bio_uncanny_dodge" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_stab( "stab" );
static const efftype_id effect_fungus( "fungus" );
static const itype_id itype_e_handcuffs( "e_handcuffs" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const mtype_id mon_fungal_hedgerow( "mon_fungal_hedgerow" );
static const mtype_id mon_fungal_tendril( "mon_fungal_tendril" );
static const ter_str_id ter_t_marloss( "t_marloss" );
static const trait_id trait_MARLOSS( "MARLOSS" );
static const trait_id trait_MARLOSS_BLUE( "MARLOSS_BLUE" );
static const trait_id trait_THRESH_MARLOSS( "THRESH_MARLOSS" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );

bool mattack::none( monster * )
{
    return true;
}

namespace
{

struct fungus_marloss_result {
    bool completed_gateway = false;
    bool peaceful = true;
};

fungus_marloss_result fungus_fortify_marloss_offer( monster *z, ccb::sim::WorldRuntime *wr,
        Character &player_character, map &here, const bool mycus )
{
    if( !player_character.has_trait( trait_MARLOSS ) ||
        !player_character.has_trait( trait_MARLOSS_BLUE ) ||
        player_character.crossed_threshold() || mycus ) {
        return { false, false }; // You weren't eligible.  Fight!
    }
    // You have the other two.  Is it really necessary for us to fight?
    ccb::sim::messages::push( player_character.world(),  m_info,
                              _( "The %s spreads its tendrils.  It seems as though it's expecting you…" ),
                              z->name() );
    if( rl_dist( z->pos_bub(), player_character.pos_bub() ) >= 3 ) {
        return { false, true };
    }
    if( !ccb::sim::prompts::confirm_gameplay_yn(
            "mattack::fungus_fortify",
            _( "The tower extends and aims several tendrils from its depths.  Hold still?" ) ) ) {
        return { false, false }; // You declined the offer.  Fight!
    }
    ccb::sim::messages::push( player_character.world(),  m_warning,
                              _( "The %s works several tendrils into your arms, legs, torso, and even neck…" ),
                              z->name() );
    player_character.hurtall( 1, z );
    ccb::sim::messages::push( player_character.world(),  m_warning,
                              _( "You see a clear golden liquid pump through the tendrils--and then lose consciousness." ) );
    player_character.unset_mutation( trait_MARLOSS );
    player_character.unset_mutation( trait_MARLOSS_BLUE );
    player_character.set_mutation( trait_THRESH_MARLOSS );
    here.ter_set( player_character.pos_bub(),
                  ter_t_marloss ); // We only show you the door.  You walk through it on your own.
    if( wr->memorial() != nullptr ) {
        wr->memorial()->add(
            pgettext( "memorial_male", "Was shown to the Marloss Gateway." ),
            pgettext( "memorial_female", "Was shown to the Marloss Gateway." ) );
    }
    ccb::sim::messages::push( player_character.world(),  m_good,
                              _( "You wake up in a Marloss bush.  Almost *cradled* in it, actually, as though it grew there for you." ) );
    ccb::sim::messages::push( player_character.world(),  m_good,
                              //~ Beginning to hear the Mycus while conscious: this is it speaking
                              _( "assistance, on an arduous quest.  unity.  together we have reached the door.  now to pass through…" ) );
    return { true, true };
}

bool fungus_fortify_hedgerows( monster *z, ccb::sim::WorldRuntime *wr,
                               Character &player_character, map &here )
{
    bool fortified = false;
    bool push_player = false; // To avoid map shift weirdness
    for( const tripoint_bub_ms &dest : here.points_in_radius( z->pos_bub(), 1 ) ) {
        if( player_character.pos_bub() == dest ) {
            push_player = true;
        }
        if( monster *const wall = ccb::domains::game::place_critter_at(
                                      *wr, mon_fungal_hedgerow, dest ) ) {
            ccb::domains::creatures::make_ally( *wall,  *z );
            fortified = true;
        }
    }
    if( push_player ) {
        ccb::sim::messages::push( player_character.world(),  m_bad,
                                  _( "You're shoved away as a fungal hedgerow grows!" ) );
        ccb::domains::game::fling_creature( *wr, &player_character,
                                            coord_to_angle( z->pos_bub(), player_character.pos_bub() ),
                                            ccb::sim::random::range( player_character.world(), 10, 50 ) );
    }
    return fortified;
}

void fungus_fortify_spawn_tendril( monster *z, ccb::sim::WorldRuntime *wr,
                                   Character &player_character, Creature *target, map &here )
{
    // Oops, can't reach. ):
    // How's about we spawn more tendrils? :)
    // Aimed at the player, too?  Sure!
    const tripoint_bub_ms hit_pos = target->pos_bub() + point(
                                        ccb::sim::random::range( player_character.world(),  -1, 1 ),
                                        ccb::sim::random::range( player_character.world(),  -1, 1 ) );
    if( hit_pos == target->pos_bub() && !target->uncanny_dodge() ) {
        const bodypart_id &hit = ccb::internal::mon_split::body_part_hit_by_plant( z->world() );
        //~ %s is bodypart name in accusative.
        ccb::sim::messages::push( player_character.world(),  m_bad,
                                  _( "A fungal tendril bursts forth from the earth and pierces your %s!" ),
                                  body_part_name_accusative( hit ) );
        player_character.deal_damage( z,  hit, damage_instance( damage_cut,
                                      ccb::sim::random::range( player_character.world(),  5, 11 ) ) );
        player_character.check_dead_state( &here );
        // Probably doesn't have spores available *just* yet.  Let's be nice.
    } else if( monster *const tendril = ccb::domains::game::place_critter_at(
                                            *wr, mon_fungal_tendril, hit_pos ) ) {
        ccb::sim::messages::push( player_character.world(),  m_bad,
                                  _( "A fungal tendril bursts forth from the earth!" ) );
        ccb::domains::creatures::make_ally( *tendril,  *z );
    }
}

void fungus_fortify_spear_attack( monster *z, Character &player_character,
                                  Creature *target, map &here )
{
    ccb::sim::messages::push( player_character.world(),  m_warning,
                              _( "The %s takes aim, and spears at you with a massive tendril!" ),
                              z->name() );
    z->mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );

    bodypart_id hit = target->get_random_body_part();
    damage_instance dam_inst = damage_instance( damage_stab,
                               ccb::sim::random::range( player_character.world(),  15, 21 ) );

    // Can we dodge the attack? Uses player dodge function % chance (melee.cpp)
    if( target->dodge_check( z, hit, dam_inst ) ) {
        target->add_msg_player_or_npc( _( "You dodge it!" ),
                                       _( "<npcname> dodges it!" ) );
        target->on_dodge( z, z->type->melee_skill );
        return;
    }

    target->block_hit( z, hit, dam_inst );

    int dam = player_character.deal_damage( z, hit, dam_inst ).total_damage();
    // no way to pump spores into a bionic limb
    if( !hit->has_flag( json_flag_BIONIC_LIMB ) && dam > 0 ) {
        //~ 1$s is monster name, 2$s bodypart in accusative
        ccb::sim::messages::push( player_character.world(),  m_bad,
                                  _( "The %1$s sinks its point into your %2$s!" ), z->name(),
                                  body_part_name_accusative( hit ) );
        player_character.add_effect( effect_fungus, 40_minutes, true );
        ccb::sim::messages::push( player_character.world(),  m_warning,
                                  _( "You feel millions of live spores pumping into you…" ) );
    } else {
        //~ 1$s is monster name, 2$s bodypart in accusative
        ccb::sim::messages::push( player_character.world(),
                                  _( "The %1$s strikes your %2$s, but your armor protects you." ), z->name(),
                                  body_part_name_accusative( hit ) );
    }

    target->on_hit( &here, z, hit,  z->type->melee_skill );
    player_character.check_dead_state( &here );
}

} // namespace

bool mattack::fungus_fortify( monster *z )
{
    if( z->friendly ) {
        // TODO: handle friendly monsters
        return false;
    }
    ccb::sim::WorldRuntime *const wr = z != nullptr ? z->world() : nullptr;
    cata_assert( wr != nullptr && wr->primary_character() != nullptr &&
                 wr->active_map_context() != nullptr );
    Character &player_character = wr->player();
    Creature *target = &player_character;
    //No nifty support effects.  Yet.  This lets it rebuild hedges.
    const bool mycus = player_character.has_trait( trait_THRESH_MARLOSS ) ||
                       player_character.has_trait( trait_THRESH_MYCUS );
    map &here = wr->current_map();
    const fungus_marloss_result marloss =
        fungus_fortify_marloss_offer( z, wr, player_character, here, mycus );
    if( marloss.completed_gateway ) {
        return true;
    }

    const bool fortified = fungus_fortify_hedgerows( z, wr, player_character, here );
    if( fortified || mycus || marloss.peaceful ) {
        return true;
    }

    // TODO: De-playerize the whole block
    const int dist = rl_dist( z->pos_bub(), player_character.pos_bub() );
    if( dist >= 12 ) {
        return false;
    }
    if( dist > 3 ) {
        fungus_fortify_spawn_tendril( z, wr, player_character, target, here );
        return true;
    }

    fungus_fortify_spear_attack( z, player_character, target, here );
    return true;
}

namespace
{

void riotbot_attempt_arrest( monster *z, Character *foe, map &here, const tripoint_bub_ms &z_pos )
{
    sounds::sound( here.world(), z_pos, 15, sounds::sound_t::electronic_speech,
                   _( "Please stay in place, citizen, do not make any movements!" ), false, "speech",
                   z->type->id.str() );
    if( !z->is_adjacent( foe, false ) ) {
        return;
    }
    if( !ccb::sim::random::chance( here.world(),  10 ) ) {
        foe->add_msg_player_or_npc( _( "The robot carefully scans you." ),
                                    _( "The robot carefully scans <npcname>." ) );
        return;
    }

    enum { ur_arrest, ur_resist, ur_trick };
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.allow_cancel = false;
    cfg.text = _( "The robot orders you to present your hands and be cuffed." );
    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts = {
        { ur_arrest, "arrest", _( "Allow yourself to be arrested." ), true, 'a' },
        { ur_resist, "resist", _( "Resist arrest!" ), true, 'r' }
    };
    if( foe->get_int() > 12 || ( foe->get_int() > 10 &&
                                 !ccb::sim::random::chance( here.world(),  foe->get_int() - 8 ) ) ) {
        menu_opts.push_back( { ur_trick, "trick", _( "Feign death." ), true, 't' } );
    }

    const int choice = ccb::sim::prompts::choose_gameplay_menu(
                           "mattack::robot_arrest", cfg, menu_opts );
    if( choice == ur_arrest ) {
        z->anger = 0;
        item handcuffs( itype_e_handcuffs, calendar::turn_zero );
        handcuffs.charges = handcuffs.type->maximum_charges();
        handcuffs.active = true;
        const tripoint_bub_ms foe_pos = foe->pos_bub( here );
        handcuffs.set_var( "HANDCUFFS_X", foe_pos.x() );
        handcuffs.set_var( "HANDCUFFS_Y", foe_pos.y() );

        const bool is_uncanny = ccb::domains::character::has_active_bionic( *( foe ), bio_uncanny_dodge ) &&
                                foe->get_power_level() > bio_uncanny_dodge.obj().power_trigger &&
                                !ccb::sim::random::chance( here.world(),  3 );
        const bool is_dex = foe->get_dex() > 13 &&
                            !ccb::sim::random::chance( here.world(),  foe->get_dex() - 11 );
        if( is_uncanny || is_dex ) {
            if( is_uncanny ) {
                ccb::domains::character::mod_power_level( *( foe ), -bio_uncanny_dodge->power_trigger );
            }
            ccb::sim::messages::push( here.world(),  m_good,
                                      _( "You deftly slip out of the handcuffs just as the robot closes them.  The robot didn't seem to notice!" ) );
            foe->i_add( handcuffs );
        } else {
            foe->wield( foe->i_add( handcuffs ) );
            item_location wielded = foe->get_wielded_item();
            if( wielded && wielded->type == handcuffs.type ) {
                wielded->set_flag( flag_NO_UNWIELD );
            }
            foe->mod_moves( -to_moves<int>( 3_seconds ) );
            ccb::sim::messages::push( here.world(),  m_bad, _( "The robot puts handcuffs on you." ) );
        }

        sounds::sound( here.world(), z_pos, 5, sounds::sound_t::electronic_speech,
                       _( "You are under arrest, citizen.  You have the right to remain silent.  If you do not remain silent, anything you say may be used against you in a court of law." ),
                       false, "speech", z->type->id.str() );
        sounds::sound( here.world(), z_pos, 5, sounds::sound_t::electronic_speech,
                       _( "You have the right to an attorney.  If you cannot afford an attorney, one will be provided at no cost to you.  You may have your attorney present during any questioning." ) );
        sounds::sound( here.world(), z_pos, 5, sounds::sound_t::electronic_speech,
                       _( "If you do not understand these rights, an officer will explain them in greater detail when taking you into custody." ) );
        sounds::sound( here.world(), z_pos, 5, sounds::sound_t::electronic_speech,
                       _( "Do not attempt to flee or to remove the handcuffs, citizen.  That can be dangerous to your health." ) );
        z->mod_moves( -to_moves<int>( 3_seconds ) );
        return;
    }

    bool bad_trick = false;
    if( choice == ur_trick ) {
        if( !ccb::sim::random::chance( here.world(),  foe->get_int() - 10 ) ) {
            ccb::sim::messages::push( here.world(),  m_good,
                                      _( "You fall to the ground and feign a sudden convulsive attack.  Though you're obviously still alive, the robot cannot tell the difference between your 'attack' and a potentially fatal medical condition.  It backs off, signaling for medical help." ) );
            z->mod_moves( -to_moves<int>( 3_seconds ) );
            z->anger = -ccb::sim::random::range( here.world(),  0, 50 );
            return;
        }
        ccb::sim::messages::push( here.world(),  m_bad,
                                  _( "Your awkward movements do not fool the robot." ) );
        foe->mod_moves( -to_moves<int>( 1_seconds ) );
        bad_trick = true;
    }

    if( choice == ur_resist || bad_trick ) {
        ccb::sim::messages::push( here.world(),  m_bad, _( "The robot sprays tear gas!" ) );
        z->mod_moves( -to_moves<int>( 2_seconds ) );
        for( const tripoint_bub_ms &dest : here.points_in_radius( z_pos, 2 ) ) {
            if( here.passable( dest ) && here.clear_path( z_pos, dest, 3, 1, 100 ) ) {
                here.add_field( dest, fd_tear_gas, ccb::sim::random::range( here.world(),  1, 3 ) );
            }
        }
    }
}

void riotbot_fire_flash( monster *z, map &here, const tripoint_bub_ms &z_pos,
                         const tripoint_bub_ms &target_pos, const int delta )
{
    z->mod_moves( -to_moves<int>( 1_seconds ) * 0.5 );
    const tripoint_bub_ms dest( target_pos.x() + ccb::sim::random::range( here.world(),  0,
                                delta ) - ccb::sim::random::range( here.world(),  0, delta ),
                                target_pos.y() + ccb::sim::random::range( here.world(),  0,
                                        delta ) - ccb::sim::random::range( here.world(),  0, delta ),
                                target_pos.z() );
    sounds::sound( here.world(), z_pos, 3, sounds::sound_t::combat, _( "fzzzzzt" ), false, "misc",
                   "flash" );
    std::vector<tripoint_bub_ms> traj = line_to( z_pos, dest, 0, 0 );
    for( tripoint_bub_ms &elem : traj ) {
        if( !ccb::domains::maps::is_transparent( here, elem ) ) {
            break;
        }
        here.add_field( elem, fd_dazzling, 1 );
    }
}

} // namespace

bool mattack::riotbot( monster *z )
{
    ccb::sim::WorldRuntime *const wr = z->world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    const tripoint_bub_ms z_pos = z->pos_bub( here );

    Creature *target = z->attack_target();
    if( target == nullptr ) {
        return false;
    }

    Character *foe = dynamic_cast<Character *>( target );
    const tripoint_bub_ms target_pos = target->pos_bub( here );

    if( calendar::once_every( z->world() != nullptr ? z->world() : here.world(), 1_minutes ) ) {
        for( const tripoint_bub_ms &dest : here.points_in_radius( z_pos, 4 ) ) {
            if( here.passable( dest ) && here.clear_path( z_pos, dest, 3, 1, 100 ) ) {
                here.add_field( dest, fd_relax_gas,
                                ccb::sim::random::range( ( target != nullptr ? target->world() : nullptr ),  1, 3 ) );
            }
        }
    }

    ccb::sim::behaviors::RiotbotActionInput plan_in;
    plan_in.has_target = true;
    plan_in.target_is_character = foe != nullptr;
    if( foe != nullptr ) {
        item_location foe_weapon = foe->get_wielded_item();
        plan_in.target_restrained_or_armless =
            foe_weapon && ( foe_weapon->typeId() == itype_e_handcuffs ||
                            !ccb::domains::character::has_two_arms_lifting( *( foe ) ) );
        const ccb::sim::WorldRuntime *const rt = foe->world();
        plan_in.target_interactive_unarmed =
            rt != nullptr && rt->controls() != nullptr && rt->controls()->controlled( *foe ) &&
            !foe->is_armed();
    }
    plan_in.anger = z->anger;
    plan_in.agro = z->type->agro;
    plan_in.dist = rl_dist( z_pos, target_pos );
    plan_in.damaged = z->get_hp() < z->get_hp_max();

    const ccb::sim::behaviors::RiotbotActionPlan plan =
        ccb::sim::behaviors::evaluate_riotbot_plan( plan_in );
    switch( plan.phase ) {
        case ccb::sim::behaviors::RiotbotPhase::skip:
            return false;
        case ccb::sim::behaviors::RiotbotPhase::already_restrained:
            z->anger = 0;
            if( calendar::once_every( z->world() != nullptr ? z->world() : here.world(), 25_turns ) ) {
                sounds::sound( here.world(), z_pos, 10, sounds::sound_t::electronic_speech,
                               _( "Halt and submit to arrest, citizen!  The police will be here any moment." ),
                               false, "speech", z->type->id.str() );
            }
            return true;
        case ccb::sim::behaviors::RiotbotPhase::escalate_anger:
            z->anger += plan.anger_delta;
            return true;
        case ccb::sim::behaviors::RiotbotPhase::attempt_arrest:
            riotbot_attempt_arrest( z, foe, here, z_pos );
            return true;
        case ccb::sim::behaviors::RiotbotPhase::warn_or_flash:
            if( calendar::once_every( z->world() != nullptr ? z->world() : here.world(), 5_turns ) ) {
                sounds::sound( here.world(), z_pos, 25, sounds::sound_t::electronic_speech,
                               _( "Empty your hands and hold your position, citizen!" ),
                               false, "speech", z->type->id.str() );
            }
            if( plan.flash_in_range &&
                ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  10 ) ) {
                riotbot_fire_flash( z, here, z_pos, target_pos, plan.flash_spread_delta );
            }
            return true;
    }
    return true;
}
