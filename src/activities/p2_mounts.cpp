#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"

#include "domains/creatures/monster_uid.h"
#include "domains/creatures/mounted_charge.h"
#include <array>
#include <stdexcept>

#include "domains/character/avatar_action.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/items/item_factory.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/character/character_martial_arts.h"
#include "domains/character/martialarts.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "sim/world/world_runtime.h"

static const efftype_id effect_controlled( "controlled" );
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

bool mounted_charge_activity_actor::valid_state( Character &who, const item *&weapon ) const
{
    weapon = nullptr;
    if( completed_steps < 0 ||
        ( destination == tripoint_abs_ms::min && legacy_direction == tripoint_rel_ms::zero ) ||
        origin == tripoint_abs_ms::min ||
        charge_item_type.is_null() ) {
        return false;
    }
    if( ( who.world() == nullptr || &who != who.world()->primary_avatar() ) ||
        !who.is_mounted() || !who.body_state().mounted_creature ||
        who.body_state().mounted_creature->uid().get_value() != mount_uid ) {
        return false;
    }

    const item_location wielded = who.get_wielded_item();
    if( !wielded || wielded->uid().get_value() != weapon_uid ||
        wielded->typeId() != charge_item_type ||
        !ccb::domains::items::has_technique( *(wielded),  tec_mounted_charge ) ||
        !wielded->type->mounted_charge || !wielded->type->mounted_charge->valid() ) {
        return false;
    }

    const mounted_charge_profile &profile = *wielded->type->mounted_charge;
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
    return weapon != nullptr;
}

void mounted_charge_activity_actor::stop( player_activity &act ) const
{
    act.set_to_null();
}

void mounted_charge_activity_actor::start( player_activity &act, Character &who )
{
    const item *weapon = nullptr;
    if( !valid_state( who, weapon ) ||
        ( !cooldown_started &&
          who.progression().martial_arts_data->technique_cooldown_remaining( tec_mounted_charge,
                  calendar::now( who.world() ) ) > 0_turns ) ||
        !tec_mounted_charge->activation_allowed( who, cooldown_started ? "continue" : "start" ) ) {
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

void mounted_charge_activity_actor::do_turn( player_activity &act, Character &who )
{
    const item *weapon = nullptr;
    if( !valid_state( who, weapon ) ||
        ( !cooldown_started &&
          who.progression().martial_arts_data->technique_cooldown_remaining( tec_mounted_charge,
                  calendar::now( who.world() ) ) > 0_turns ) ||
        !tec_mounted_charge->activation_allowed( who, "continue" ) ) {
        stop( act );
        return;
    }

    const mounted_charge_profile &profile = *weapon->type->mounted_charge;
    const std::vector<tripoint_abs_ms> path = line_to( origin, route_destination( profile.max_steps ) );
    if( completed_steps >= static_cast<int>( path.size() ) ) {
        stop( act );
        return;
    }

    if( who.world() == nullptr || &who != who.world()->primary_avatar() ) {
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

    const time_duration cooldown = cooldown_started ? 0_turns :
                                   tec_mounted_charge->activation_cooldown( who );
    Creature *const target = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                             who.world()->creatures()->creature_at( next, true ) : nullptr;
    if( target != nullptr ) {
        if( !ccb::domains::character::try_break_relax_gas( who, _( "Your mount surges forward!" ),
                _( "You are too pacified to charge." ) ) ) {
            stop( act );
            return;
        }

        monster *const struck_monster = target->as_monster();
        // Only a small fraction of the rider and mount's combined mass can be thrown clear.
        constexpr int knockback_mass_ratio = 4;
        const bool light_monster = struck_monster != nullptr &&
                                   struck_monster->get_weight() * knockback_mass_ratio <=
                                   who.get_weight() + who.body_state().mounted_creature->get_weight();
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

        ccb::domains::character::set_mounted_charge_damage_multiplier( who,
                damage_type_id( profile.damage_type ),
                tec_mounted_charge->charge_damage_multiplier( who, profile, completed_steps ) );
        const bool attacked = who.melee_attack( *target, false, matec_id(), false );
        ccb::domains::character::clear_mounted_charge_stab_multiplier( who );
        if( attacked && !cooldown_started ) {
            who.progression().martial_arts_data->start_technique_cooldown( tec_mounted_charge, cooldown,
                    calendar::now( who.world() ) );
            cooldown_started = true;
        }
        target->make_angry();
        if( !landing || struck_monster == nullptr ) {
            stop( act );
            return;
        }
        if( struck_monster->is_dead() ) {
            for( item &ground_item : here.i_at( next ) ) {
                if( ground_item.is_corpse() && ccb::domains::items::get_corpse_mon( ground_item ) == struck_monster->type &&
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
            return;
        }
    }

    const tripoint_abs_ms before = who.pos_abs();
    const int moves_before = who.get_moves();
    const tripoint_rel_ms direction = next - current;
    avatar_action::move( who, here, direction, nullptr );
    if( !cooldown_started && ( who.pos_abs() != before || who.get_moves() < moves_before ) ) {
        who.progression().martial_arts_data->start_technique_cooldown( tec_mounted_charge, cooldown,
                calendar::now( who.world() ) );
        cooldown_started = true;
    }
    const tripoint_abs_ms expected_after = next_abs;
    if( who.pos_abs() != expected_after || !who.is_mounted() || !who.body_state().mounted_creature ||
        who.body_state().mounted_creature->uid().get_value() != mount_uid ||
        who.body_state().mounted_creature->pos_abs() != who.pos_abs() ) {
        stop( act );
        return;
    }

    ++completed_steps;
    if( who.get_moves() >= moves_before ) {
        // A native hook must not leave this actor in a zero-cost loop.
        stop( act );
        return;
    }
    if( completed_steps >= static_cast<int>( path.size() ) ) {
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
    actor.charge_item_type = item_controller->migrate_id( actor.charge_item_type );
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

