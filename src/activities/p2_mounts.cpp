#include "activities/activity_actor.h"
#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_sort_mount.h"
#include "activities/actor_defs_wait_service.h"

#include "domains/creatures/monster_uid.h"
#include "domains/creatures/mounted_charge.h"
#include <algorithm>
#include <array>

#include "domains/character/avatar_action.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/character/martialarts.h"
#include "domains/combat/damage.h"
#include "domains/character/bodypart.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/items/flag.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/mapdata.h"
#include "domains/map/trap.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/enums.h"
#include "domains/systems/json.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/monster_pet_ops.h"
#include "domains/vehicles/veh_type.h"

static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_controlled( "controlled" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_stunned( "stunned" );
static const json_character_flag json_flag_NUMB( "NUMB" );
static const json_character_flag json_flag_PSYCHOPATH( "PSYCHOPATH" );
static const morale_type morale_play_with_pet( "morale_play_with_pet" );

void play_with_pet_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = ccb::sim::random::range( who.world(), 50, 125 ) * 100;
    act.moves_left = act.moves_total;
}

void play_with_pet_activity_actor::finish( player_activity &act, Character &who )
{
    if( !playstr.empty() ) {
        who.add_msg_if_player( m_good, playstr, pet_name );
    }

    if( !who.has_flag( json_flag_PSYCHOPATH ) && !who.has_flag( json_flag_NUMB ) ) {
        who.add_morale( morale_play_with_pet, ccb::sim::random::range( who.world(),  3, 10 ), 10, 5_hours,
                        25_minutes );
        who.add_msg_if_player( m_good, _( "Playing with your %s has lifted your spirits a bit." ),
                               pet_name );
    } else {
        who.add_msg_if_player( _( "Your %s seems to enjoy the interaction, but you feel nothing." ),
                               pet_name );
    }
    act.set_to_null();
}

void play_with_pet_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "pet_name", pet_name );
    jsout.member( "playstr", playstr );
    jsout.end_object();
}

std::unique_ptr<activity_actor> play_with_pet_activity_actor::deserialize( JsonValue &jsin )
{
    play_with_pet_activity_actor actor = play_with_pet_activity_actor();
    JsonObject data = jsin.get_object();
    data.read( "pet_name", actor.pet_name );
    data.read( "playstr", actor.playstr );
    return actor.clone();
}

void find_mount_activity_actor::start( player_activity &, Character &who )
{
    if( target_monster_uid > 0 ||
        ( who.world() != nullptr && who.world()->controls() != nullptr ?
          who.world()->controls()->controlled( who ) : who.has_native_player_control() ) ) {
        return;
    }
    npc &guy = dynamic_cast<npc &>( who );
    if( const shared_ptr_fast<monster> chosen_mount = guy.chosen_mount.lock() ) {
        target_monster_uid = chosen_mount->uid().get_value();
    }
}

void find_mount_activity_actor::do_turn( player_activity &act, Character &who )
{
    //npc only activity
    if( who.world() != nullptr && who.world()->controls() != nullptr ?
        who.world()->controls()->controlled( who ) : who.has_native_player_control() ) {
        act.set_to_null();
        return;
    }
    npc &guy = dynamic_cast<npc &>( who );
    if( guy.world() == nullptr || guy.world()->creatures() == nullptr ) {
        act.set_to_null();
        return;
    }
    const shared_ptr_fast<npc> npc_lifetime = guy.world()->creatures()->shared_from( guy );
    if( !npc_lifetime ) {
        act.set_to_null();
        return;
    }
    const character_id npc_id = guy.getID();
    const std::uint64_t activity_identity = act.identity_generation();
    shared_ptr_fast<monster> strong_monster;
    if( target_monster_uid > 0 ) {
        strong_monster = guy.world()->creatures()->find_by_uid( target_monster_uid );
    } else {
        strong_monster = guy.chosen_mount.lock();
        if( strong_monster ) {
            target_monster_uid = strong_monster->uid().get_value();
        }
    }
    monster *mon = strong_monster.get();
    if( !mon ) {
        act.set_to_null();
        guy.revert_after_activity();
        return;
    }
    guy.chosen_mount = strong_monster;
    const std::int64_t selected_uid = strong_monster->uid().get_value();
    if( rl_dist( guy.pos_bub(), mon->pos_bub() ) <= 1 ) {
        if( mon->has_effect( effect_controlled ) ) {
            mon->remove_effect( effect_controlled );
            if( guy.world() == nullptr || guy.world()->creatures() == nullptr ||
                guy.world()->creatures()->find_npc( npc_id ) != &guy ||
                act.identity_generation() != activity_identity ||
                guy.world()->creatures()->find_by_uid( selected_uid ) != strong_monster ) {
                return;
            }
        }
        act.set_to_null();
        if( who.can_mount( *mon ) ) {
            guy.revert_after_activity();
            guy.chosen_mount = weak_ptr_fast<monster>();
            ccb::domains::character::mount_creature( who,  *mon );
        } else {
            guy.revert_after_activity();
            return;
        }
    } else {
        const std::vector<tripoint_bub_ms> route =
            route_adjacent( who, mon->pos_bub() );
        if( route.empty() ) {
            act.set_to_null();
            guy.revert_after_activity();
            mon->remove_effect( effect_controlled );
            return;
        } else {
            who.mind().activity = player_activity();
            mon->add_effect( effect_controlled, 40_turns );
            if( guy.world() == nullptr || guy.world()->creatures() == nullptr ||
                guy.world()->creatures()->find_npc( npc_id ) != &guy || who.mind().activity ||
                guy.world()->creatures()->find_by_uid( selected_uid ) != strong_monster ) {
                return;
            }
            ccb::domains::character::set_destination( who,  route,
                    player_activity( find_mount_activity_actor( selected_uid ) ) );
        }
    }
}

void find_mount_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "target_monster_uid", target_monster_uid );
    jsout.end_object();
}

std::unique_ptr<activity_actor> find_mount_activity_actor::deserialize( JsonValue &jsin )
{
    find_mount_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "target_monster_uid", actor.target_monster_uid, false );
    return actor.clone();
}

tripoint_abs_ms mounted_charge_activity_actor::route_destination( const int max_steps ) const
{
    if( destination != tripoint_abs_ms::min ) {
        return destination;
    }
    constexpr int legacy_max_steps = 4;
    const int steps = std::min( max_steps, legacy_max_steps );
    return origin + tripoint( legacy_direction.x() * steps,
                              legacy_direction.y() * steps, legacy_direction.z() * steps );
}

const mounted_charge_profile &mounted_charge_activity_actor::charge_profile(
    const item *weapon ) const
{
    return body_charge ? mounted_body_charge_profile() : *weapon->type->mounted_charge;
}

bool mounted_charge_activity_actor::valid_state( Character &who, const item *&weapon ) const
{
    weapon = nullptr;
    if( body_charge && !tec_wild_charge.is_valid() ) {
        return false;
    }
    if( completed_steps < 0 ||
        ( destination == tripoint_abs_ms::min && legacy_direction == tripoint_rel_ms::zero ) ||
        origin == tripoint_abs_ms::min ||
        ( !body_charge && charge_item_type.is_null() ) ) {
        return false;
    }
    if( ( who.world() == nullptr || &who != who.world()->primary_avatar() ) ||
        !who.is_mounted() || !who.body_state().mounted_creature ||
        who.body_state().mounted_creature->uid().get_value() != mount_uid ) {
        return false;
    }
    if( ccb::domains::creatures::get_load_weight( *who.body_state().mounted_creature ) >
        who.body_state().mounted_creature->weight_capacity() ||
        ( body_charge && !who.is_running() ) ) {
        return false;
    }

    const item_location wielded = who.get_wielded_item();
    if( !body_charge && ( !wielded || wielded->uid().get_value() != weapon_uid ||
                          wielded->typeId() != charge_item_type ||
                          !ccb::domains::items::has_technique( *( wielded ), tec_mounted_charge ) ||
                          !wielded->type->mounted_charge || !wielded->type->mounted_charge->valid() ) ) {
        return false;
    }

    const mounted_charge_profile &profile = charge_profile( wielded.get_item() );
    const tripoint_abs_ms target = route_destination( profile.max_steps );
    if( target.z() != origin.z() || target == origin ||
        rl_dist( origin, target ) > profile.max_steps ) {
        return false;
    }
    const std::vector<tripoint_abs_ms> path = line_to( origin, target );
    if( completed_steps > static_cast<int>( path.size() ) ) {
        return false;
    }
    const tripoint_abs_ms expected = completed_steps == 0 ? origin : path[completed_steps - 1];
    if( who.pos_abs() != expected || who.body_state().mounted_creature->pos_abs() != who.pos_abs() ) {
        return false;
    }

    weapon = wielded.get_item();
    return body_charge || weapon != nullptr;
}

void mounted_charge_activity_actor::stop( player_activity &act ) const
{
    act.set_to_null();
}

void mounted_charge_activity_actor::start( player_activity &act, Character &who )
{
    const matec_id technique = body_charge ? tec_wild_charge : tec_mounted_charge;
    const item *weapon = nullptr;
    const time_point now = calendar::now( who.world() );
    if( !valid_state( who, weapon ) ||
        ( !cooldown_started &&
          ( who.progression().martial_arts_data->technique_cooldown_remaining( tec_mounted_charge,
                  now ) > 0_turns ||
            who.progression().martial_arts_data->technique_cooldown_remaining( tec_wild_charge,
                    now ) > 0_turns ) ) ||
        !technique->activation_allowed( who, cooldown_started ? "continue" : "start" ) ) {
        stop( act );
        return;
    }

    act.moves_total = 1;
    act.moves_left = 1;
}

static std::optional<tripoint_bub_ms> mounted_charge_knockback_tile( map &here,
        const tripoint_bub_ms &current, const tripoint_bub_ms &next )
{
    const tripoint_rel_ms direction = next - current;
    const std::array<tripoint, 2> offsets = { {
            tripoint( -direction.y(), direction.x(), 0 ),
            tripoint( direction.y(), -direction.x(), 0 )
        }
    };
    for( const tripoint &offset : offsets ) {
        const tripoint_bub_ms landing = next + offset;
        if( here.inbounds( landing ) && !here.impassable( landing ) &&
            !ccb::domains::maps::impassable_field_at( here,  landing ) &&
            here.world() != nullptr && here.world()->creatures() != nullptr &&
            here.world()->creatures()->creature_at( landing, true ) == nullptr ) {
            return landing;
        }
    }
    return std::nullopt;
}

std::optional<bool> mounted_charge_activity_actor::execute_body_charge(
    player_activity &act, Character &who, map &here, Creature &target,
    const mounted_charge_profile &profile, const matec_id &technique,
    const units::mass combined_weight ) const
{
    const character_action_guard rider( who );
    const safe_reference<map> context = here.get_context_reference();
    const std::uint64_t generation = act.identity_generation();
    const shared_ptr_fast<monster> mount = who.body_state().mounted_creature;
    const safe_reference<Creature> target_reference = target.get_safe_reference();
    const auto activity_alive = [&]() {
        return rider && context && act.identity_generation() == generation && act.actor.get() == this;
    };
    const item *unused_weapon = nullptr;
    if( npc *person = target.as_npc() ) {
        person->on_attacked( who );
    }
    if( !activity_alive() ) {
        return std::nullopt;
    }
    if( !target_reference || target.is_dead_state() || !valid_state( who, unused_weapon ) ) {
        return false;
    }
    const int hit_spread = target.deal_melee_attack( mount.get(),
                           static_cast<int>( mount->hit_roll() ) );
    if( !activity_alive() ) {
        return std::nullopt;
    }
    if( !target_reference || !valid_state( who, unused_weapon ) ) {
        return false;
    }
    who.mod_moves( -100 );
    if( hit_spread < 0 ) {
        who.add_msg_if_player( m_info, _( "%s evades your mount's charge." ), target.disp_name() );
        return false;
    }
    constexpr units::mass mass_per_damage = 25_kilogram;
    const float mass_damage = static_cast<float>( combined_weight.value() ) / mass_per_damage.value();
    const float damage = std::clamp( mass_damage *
                                     technique->charge_damage_multiplier( who, profile, completed_steps ),
                                     0.0f, 60.0f );
    dealt_damage_instance dealt;
    safe_reference<Creature> hit_target;
    const bodypart_id torso( "torso" );
    target.deal_melee_hit( mount.get(), hit_spread, false,
                           damage_instance( damage_bash, damage ), dealt,
                           weakpoint_attack(), &torso, &who, &hit_target );
    if( !rider || !context ) {
        return std::nullopt;
    }
    if( hit_target ) {
        hit_target->check_dead_state( &here );
    }
    if( !activity_alive() ) {
        return std::nullopt;
    }
    if( !hit_target || !target_reference || !valid_state( who, unused_weapon ) ) {
        return false;
    }
    constexpr int knockback_mass_ratio = 4;
    monster *const hit_monster = hit_target->as_monster();
    if( !hit_target->is_dead_state() && dealt.total_damage() > 0 &&
        hit_target->get_weight() * knockback_mass_ratio <= combined_weight &&
        ( hit_monster == nullptr || !hit_monster->has_flag( mon_flag_FLIES ) ) ) {
        hit_target->add_effect( effect_downed, time_duration::from_turns( technique->down_dur ) );
        if( !activity_alive() ) {
            return std::nullopt;
        }
        if( !hit_target || !target_reference || !valid_state( who, unused_weapon ) ) {
            return false;
        }
        hit_target->add_effect( effect_stunned, time_duration::from_turns( technique->stun_dur ) );
    }
    if( !activity_alive() ) {
        return std::nullopt;
    }
    if( !hit_target || !target_reference || !valid_state( who, unused_weapon ) ) {
        return false;
    }
    who.add_msg_if_player( m_good, _( "Your mount rams %s." ), hit_target->disp_name() );
    return hit_target.get() == &target;
}

bool mounted_charge_activity_actor::resolve_target_collision(
    player_activity &act, Character &who, map &here,
    const tripoint_bub_ms &current, const tripoint_bub_ms &next, Creature &target,
    const mounted_charge_profile &profile, const matec_id &technique,
    const time_duration cooldown )
{
    if( body_charge && completed_steps < 2 ) {
        who.add_msg_if_player( m_info, _( "Your mount needs at least two clear tiles of run-up." ) );
        stop( act );
        return false;
    }
    if( body_charge && target.attitude_to( who ) != Creature::Attitude::HOSTILE ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    who.world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "mounted_charge::ram_non_hostile",
                        string_format( _( "Ram %s?" ), target.disp_name() ), false ) );
        if( ans == nullptr ) {
            const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( who.world() );
            if( cs != nullptr && cs->has_pending_choice() ) {
                return false;
            }
            stop( act );
            return false;
        }
        if( ans->cancelled || !ans->confirmed ) {
            stop( act );
            return false;
        }
    }
    if( !ccb::domains::character::try_break_relax_gas( who, _( "Your mount surges forward!" ),
            _( "You are too pacified to charge." ) ) ) {
        stop( act );
        return false;
    }
    monster *const struck_monster = target.as_monster();
    const units::mass combined_weight = who.body_state().mounted_creature->get_weight() +
                                        ( body_charge ? ccb::domains::creatures::get_load_weight( *who.body_state().mounted_creature,
                                                &who ) :
                                          who.get_weight() );
    // Only a small fraction of the rider and mount's combined mass can be thrown clear.
    constexpr int knockback_mass_ratio = 4;
    const bool light_monster = struck_monster != nullptr &&
                               struck_monster->get_weight() * knockback_mass_ratio <= combined_weight;
    const std::optional<tripoint_bub_ms> landing = light_monster ?
            mounted_charge_knockback_tile( here, current, next ) : std::nullopt;
    std::vector<int64_t> existing_corpse_uids;
    if( landing ) {
        for( const item &ground_item : here.i_at( next ) ) {
            if( ground_item.is_corpse() ) {
                existing_corpse_uids.push_back( ground_item.uid().get_value() );
            }
        }
    }
    bool attacked = false;
    if( body_charge ) {
        const std::optional<bool> hit = execute_body_charge(
                                            act, who, here, target, profile, technique, combined_weight );
        if( !hit ) {
            return false;
        }
        if( !*hit ) {
            stop( act );
            return false;
        }
        attacked = true;
    } else {
        ccb::domains::character::set_mounted_charge_damage_multiplier( who,
                damage_type_id( profile.damage_type ),
                technique->charge_damage_multiplier( who, profile, completed_steps ) );
        attacked = who.melee_attack( target, false, matec_id(), false );
        ccb::domains::character::clear_mounted_charge_stab_multiplier( who );
    }
    const time_point now = calendar::now( who.world() );
    if( attacked && !cooldown_started ) {
        who.progression().martial_arts_data->start_technique_cooldown( tec_mounted_charge, cooldown, now );
        who.progression().martial_arts_data->start_technique_cooldown( tec_wild_charge, cooldown, now );
        cooldown_started = true;
    }
    if( !body_charge ) {
        target.make_angry();
    }
    if( !landing || struck_monster == nullptr ) {
        stop( act );
        return false;
    }
    if( struck_monster->is_dead() ) {
        for( item &ground_item : here.i_at( next ) ) {
            if( ground_item.is_corpse() &&
                ccb::domains::items::get_corpse_mon( ground_item ) == struck_monster->type &&
                std::find( existing_corpse_uids.begin(), existing_corpse_uids.end(),
                           ground_item.uid().get_value() ) == existing_corpse_uids.end() ) {
                item corpse = ground_item;
                here.i_rem( next, &ground_item );
                here.add_item_or_charges( *landing, std::move( corpse ), false );
                break;
            }
        }
    } else {
        struck_monster->setpos( here, *landing );
    }
    if( who.world() != nullptr && who.world()->creatures() != nullptr &&
        who.world()->creatures()->creature_at( next ) != nullptr ) {
        stop( act );
        return false;
    }
    return true;
}

void mounted_charge_activity_actor::do_turn( player_activity &act, Character &who )
{
    const matec_id technique = body_charge ? tec_wild_charge : tec_mounted_charge;
    const item *weapon = nullptr;
    const time_point now = calendar::now( who.world() );
    if( !valid_state( who, weapon ) ||
        ( !cooldown_started &&
          ( who.progression().martial_arts_data->technique_cooldown_remaining( tec_mounted_charge,
                  now ) > 0_turns ||
            who.progression().martial_arts_data->technique_cooldown_remaining( tec_wild_charge,
                    now ) > 0_turns ) ) ||
        !technique->activation_allowed( who, "continue" ) ) {
        stop( act );
        return;
    }

    const mounted_charge_profile &profile = charge_profile( weapon );
    const std::vector<tripoint_abs_ms> path = line_to( origin, route_destination( profile.max_steps ) );
    if( completed_steps >= static_cast<int>( path.size() ) ||
        who.world() == nullptr || &who != who.world()->primary_avatar() ) {
        stop( act );
        return;
    }

    map &here = who.world()->current_map();
    const tripoint_bub_ms current = who.pos_bub( here );
    const tripoint_abs_ms next_abs = path[completed_steps];
    const tripoint_bub_ms next = here.get_bub( next_abs );
    if( next.z() != current.z() || here.impassable( next ) ||
        ccb::domains::maps::impassable_field_at( here,  next ) ||
        ( here.has_flag( ter_furn_flag::TFLAG_DOOR, next ) &&
          here.open_door( who, next, !here.is_outside( current ), true ) ) ||
        here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, next ) ||
        here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, next ) ||
        here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, next ) ||
        here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, next ) ||
        here.veh_at( next ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
        stop( act );
        return;
    }

    const time_duration cooldown = cooldown_started ? 0_turns : technique->activation_cooldown( who );
    Creature *const target = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                             who.world()->creatures()->creature_at( next, true ) : nullptr;
    if( target != nullptr &&
        !resolve_target_collision( act, who, here, current, next, *target, profile, technique,
                                   cooldown ) ) {
        return;
    }

    const tripoint_abs_ms before = who.pos_abs();
    const int moves_before = who.get_moves();
    const tripoint_rel_ms direction = next - current;
    avatar_action::move( who, here, direction, nullptr );
    if( !cooldown_started && ( who.pos_abs() != before || who.get_moves() < moves_before ) ) {
        who.progression().martial_arts_data->start_technique_cooldown( tec_mounted_charge, cooldown, now );
        who.progression().martial_arts_data->start_technique_cooldown( tec_wild_charge, cooldown, now );
        cooldown_started = true;
    }
    if( who.pos_abs() != next_abs || !who.is_mounted() || !who.body_state().mounted_creature ||
        who.body_state().mounted_creature->uid().get_value() != mount_uid ||
        who.body_state().mounted_creature->pos_abs() != who.pos_abs() ) {
        stop( act );
        return;
    }

    ++completed_steps;
    if( who.get_moves() >= moves_before || completed_steps >= static_cast<int>( path.size() ) ) {
        // A native hook must not leave this actor in a zero-cost loop.
        stop( act );
        return;
    }

    // Keep an actor-driven activity alive across turns without consuming a
    // second movement step in the same callback.
    act.moves_total = 1;
    act.moves_left = 1;
}

void mounted_charge_activity_actor::finish( player_activity &act, Character &who )
{
    ccb::domains::character::clear_mounted_charge_stab_multiplier( who );
    stop( act );
}

void mounted_charge_activity_actor::canceled( player_activity &, Character &who )
{
    ccb::domains::character::clear_mounted_charge_stab_multiplier( who );
}

void mounted_charge_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    if( destination != tripoint_abs_ms::min ) {
        jsout.member( "destination", destination );
    } else {
        jsout.member( "direction", legacy_direction );
    }
    jsout.member( "mount_uid", mount_uid );
    jsout.member( "weapon_uid", weapon_uid );
    jsout.member( "origin", origin );
    jsout.member( "charge_item_type", charge_item_type );
    jsout.member( "body_charge", body_charge );
    jsout.member( "completed_steps", completed_steps );
    jsout.member( "cooldown_started", cooldown_started );
    jsout.end_object();
}

std::unique_ptr<activity_actor> mounted_charge_activity_actor::deserialize( JsonValue &jsin )
{
    mounted_charge_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "mount_uid", actor.mount_uid );
    data.read( "weapon_uid", actor.weapon_uid );
    data.read( "origin", actor.origin );
    data.read( "charge_item_type", actor.charge_item_type );
    data.read( "body_charge", actor.body_charge );
    if( !actor.body_charge ) {
        actor.charge_item_type = item_controller->migrate_id( actor.charge_item_type );
    }
    data.read( "completed_steps", actor.completed_steps );
    actor.cooldown_started = actor.completed_steps > 0;
    data.read( "cooldown_started", actor.cooldown_started );
    if( data.has_member( "destination" ) ) {
        data.read( "destination", actor.destination );
    } else {
        // Resume activities written by the pre-selection directional format.
        data.read( "direction", actor.legacy_direction );
    }
    return actor.clone();
}

