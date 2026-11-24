#include "sim/combat/combat_ops.h"

#include <algorithm>
#include <variant>

namespace ccb::sim::combat
{

namespace
{

struct prepared_attack {
    protocol::world_event_kind action_kind = protocol::world_event_kind::melee_strike;
    protocol::world_coord target_pos;
    int action_magnitude = 0;
    std::string action_tag;
    attack_resolution_info resolution;
};

combat_op_result finalize_attack(
    const protocol::play_command_envelope &cmd,
    const protocol::world_coord &origin,
    const prepared_attack &attack,
    body::creature_body_iface &body_port )
{
    if( !attack.resolution.failure_reason.empty() ) {
        return {
            core::status::failure(
            core::status_code::precondition_failed,
            attack.resolution.failure_reason ),
            {}
        };
    }

    combat_op_result result;
    result.status = core::status::success();

    const protocol::world_target actor_target{ cmd.actor };
    const protocol::world_target defender_target =
        attack.resolution.defender.is_valid()
        ? protocol::world_target{ attack.resolution.defender }
        :
        protocol::world_target{ attack.target_pos };

    body::damage_application_result dmg_result;
    if( attack.resolution.hit ) {
        dmg_result = body_port.apply_damage(
                         attack.resolution.defender,
                         attack.resolution.preferred_part,
                         std::max( 0, attack.resolution.raw_damage ) );
    }

    const int strike_magnitude =
        attack.action_kind == protocol::world_event_kind::melee_strike
        ? dmg_result.total_damage_applied
        : attack.action_magnitude;

    result.events.push_back( protocol::world_event{
        cmd.sequence,
        attack.action_kind,
        actor_target,
        defender_target,
        origin,
        attack.target_pos,
        strike_magnitude,
        attack.action_tag,
        {}
    } );

    if( attack.resolution.hit && dmg_result.target_found ) {
        if( dmg_result.total_damage_applied > 0 ) {
            result.events.push_back( protocol::world_event{
                cmd.sequence,
                protocol::world_event_kind::entity_damaged,
                actor_target,
                defender_target,
                origin,
                attack.resolution.defender_pos,
                dmg_result.total_damage_applied,
                dmg_result.hit_part_id,
                {}
            } );
        }
        if( dmg_result.target_killed ) {
            result.events.push_back( protocol::world_event{
                cmd.sequence,
                protocol::world_event_kind::entity_died,
                actor_target,
                defender_target,
                origin,
                attack.resolution.defender_pos,
                dmg_result.total_damage_applied,
                dmg_result.hit_part_id,
                {}
            } );
        }
    }

    return result;
}

} // namespace

combat_op_result execute_combat_command(
    const protocol::play_command_envelope &cmd,
    combat_world_iface &combat_world,
    body::creature_body_iface &body_port )
{
    const auto *melee = std::get_if<protocol::melee_attack_cmd>( &cmd.payload );
    const auto *fire = std::get_if<protocol::fire_weapon_cmd>( &cmd.payload );
    const auto *thrown = std::get_if<protocol::throw_item_cmd>( &cmd.payload );
    if( melee == nullptr && fire == nullptr && thrown == nullptr ) {
        return {
            core::status::failure(
            core::status_code::unsupported,
            "Unsupported combat command" ),
            {}
        };
    }

    if( !cmd.actor.is_valid() ) {
        return {
            core::status::failure(
            core::status_code::invalid_argument,
            "Combat command requires a valid actor_handle" ),
            {}
        };
    }

    const std::optional<protocol::world_coord> origin = combat_world.actor_pos( cmd.actor );
    if( !origin.has_value() ) {
        return {
            core::status::failure(
            core::status_code::not_found,
            "Actor not found in combat world" ),
            {}
        };
    }

    prepared_attack attack;
    if( melee != nullptr ) {
        attack.action_kind = protocol::world_event_kind::melee_strike;
        attack.target_pos = melee->target;
        attack.action_tag = melee->technique_id;
        attack.resolution =
            combat_world.resolve_melee( cmd.actor, melee->target, melee->technique_id );
    } else if( fire != nullptr ) {
        if( fire->burst <= 0 ) {
            return {
                core::status::failure(
                core::status_code::invalid_argument,
                "fire_weapon_cmd requires burst > 0" ),
                {}
            };
        }
        attack.action_kind = protocol::world_event_kind::projectile_fired;
        attack.target_pos = fire->target;
        attack.action_magnitude = fire->burst;
        attack.action_tag = "fire";
        attack.resolution =
            combat_world.resolve_fire( cmd.actor, fire->target, fire->burst );
    } else {
        if( thrown->item_id.empty() ) {
            return {
                core::status::failure(
                core::status_code::invalid_argument,
                "throw_item_cmd requires a non-empty item_id" ),
                {}
            };
        }
        attack.action_kind = protocol::world_event_kind::projectile_fired;
        attack.target_pos = thrown->target;
        attack.action_magnitude = 1;
        attack.action_tag = thrown->item_id;
        attack.resolution =
            combat_world.resolve_throw( cmd.actor, thrown->item_id, thrown->target );
    }

    return finalize_attack( cmd, *origin, attack, body_port );
}

} // namespace ccb::sim::combat
