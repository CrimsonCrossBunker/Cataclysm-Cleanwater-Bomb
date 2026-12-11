#include "sim/creatures/ai_planner.h"

#include <algorithm>
#include <utility>

namespace ccb::sim::creatures
{

protocol::WorldCommand make_ai_walk_command(
    const protocol::ActorRef actor,
    const protocol::world_coord &from,
    const protocol::world_coord &to ) noexcept
{
    protocol::WalkMoveCmd walk;
    walk.dx = to.x - from.x;
    walk.dy = to.y - from.y;
    walk.dz = to.z - from.z;
    walk.destination = to;
    return protocol::WorldCommand{
        0,
        actor,
        protocol::command_authority::script_director,
        std::move( walk )
    };
}

protocol::WorldCommand make_ai_wait_command(
    const protocol::ActorRef actor,
    const int moves ) noexcept
{
    protocol::WaitCmd wait;
    wait.moves = moves;
    return protocol::WorldCommand{
        0,
        actor,
        protocol::command_authority::script_director,
        std::move( wait )
    };
}

protocol::WorldCommand make_ai_melee_command(
    const protocol::ActorRef actor,
    const protocol::world_coord &origin,
    const protocol::world_coord &target,
    const protocol::MeleeActionKind kind ) noexcept
{
    protocol::MeleeAttackCmd melee;
    melee.action = kind;
    melee.origin = origin;
    melee.target = target;
    return protocol::WorldCommand{
        0,
        actor,
        protocol::command_authority::script_director,
        std::move( melee )
    };
}

protocol::WorldCommand make_ai_drop_command(
    const protocol::ActorRef actor,
    std::string item_id,
    const int count )
{
    protocol::DropItemCmd drop;
    drop.item_id = std::move( item_id );
    drop.count = count;
    return protocol::WorldCommand{
        0,
        actor,
        protocol::command_authority::script_director,
        std::move( drop )
    };
}

protocol::WorldCommand make_ai_pickup_command(
    const protocol::ActorRef actor,
    std::string item_id,
    const protocol::world_coord &source_pos )
{
    protocol::PickupCmd pickup;
    pickup.item_id = std::move( item_id );
    pickup.source_pos = source_pos;
    pickup.count = 1;
    return protocol::WorldCommand{
        0,
        actor,
        protocol::command_authority::script_director,
        std::move( pickup )
    };
}

NpcTurnPlan plan_npc_early_turn( const NpcPerceptionSnapshot &snap ) noexcept
{
    const protocol::ActorRef actor = protocol::ActorRef::from_character( snap.actor_id );
    if( snap.activity_uninterruptible ) {
        return NpcTurnPlan{ NpcPlanDirective::continue_activity, std::nullopt };
    }
    if( snap.in_stasis ) {
        return NpcTurnPlan{ NpcPlanDirective::wait_stasis, make_ai_wait_command( actor, 0 ) };
    }
    if( snap.holding_armed_explosive && !snap.is_hallucination ) {
        return NpcTurnPlan{ NpcPlanDirective::dispose_armed_explosive, std::nullopt };
    }
    if( snap.activity_yieldable_forage ) {
        if( snap.danger <= snap.danger_very_low_threshold ) {
            return NpcTurnPlan{ NpcPlanDirective::continue_activity, std::nullopt };
        }
        return NpcTurnPlan{ NpcPlanDirective::yield_activity_and_replan, std::nullopt };
    }
    return NpcTurnPlan{ NpcPlanDirective::delegate_needs_and_bt, std::nullopt };
}

NpcTurnPlan plan_npc_reflex_and_threat( const NpcPerceptionSnapshot &snap ) noexcept
{
    if( !snap.in_vehicle && ( snap.standing_in_dangerous_field || snap.has_fire_bad_effect ) &&
        !snap.cannot_move ) {
        return NpcTurnPlan{ NpcPlanDirective::escape_field_or_fire, std::nullopt };
    }
    if( snap.has_dangerous_explosives && !snap.cannot_move ) {
        return NpcTurnPlan{ NpcPlanDirective::escape_explosion, std::nullopt };
    }
    if( snap.is_enemy_with_vehicle_danger && !snap.cannot_move ) {
        return NpcTurnPlan{ NpcPlanDirective::flee_vehicle_danger, std::nullopt };
    }
    if( snap.fleeing_target_or_running ) {
        if( snap.hp_percentage > 30 && snap.has_target && snap.target_dist >= 0 &&
            snap.target_dist <= 1 && !snap.cannot_attack ) {
            return NpcTurnPlan{ NpcPlanDirective::attack_adjacent_while_fleeing, std::nullopt };
        }
        if( !snap.cannot_move ) {
            return NpcTurnPlan{ NpcPlanDirective::flee_danger, std::nullopt };
        }
        return NpcTurnPlan{ NpcPlanDirective::delegate_needs_and_bt, std::nullopt };
    }
    if( snap.has_asthma_with_inhaler ) {
        return NpcTurnPlan{ NpcPlanDirective::heal_asthma, std::nullopt };
    }
    if( !snap.cannot_attack && ( snap.has_target || snap.has_hostiles ) ) {
        return NpcTurnPlan{ NpcPlanDirective::evaluate_combat, std::nullopt };
    }
    if( snap.has_target && snap.danger > 0.0f && !snap.cannot_attack ) {
        return NpcTurnPlan{ NpcPlanDirective::attack_target, std::nullopt };
    }
    if( snap.has_sound_alerts && !snap.is_walking_with_leader && !snap.cannot_move ) {
        if( snap.ignores_sound ) {
            return NpcTurnPlan{ NpcPlanDirective::discard_sound_alerts, std::nullopt };
        }
        return NpcTurnPlan{ NpcPlanDirective::investigate_sound, std::nullopt };
    }
    return NpcTurnPlan{ NpcPlanDirective::delegate_needs_and_bt, std::nullopt };
}

bool should_preempt_npc_need(
    const NpcNeedResult committed_state,
    const float committed_urgency,
    const float new_score,
    const float preempt_margin,
    const float critical_threshold ) noexcept
{
    if( committed_state == NpcNeedResult::holding ) {
        return new_score > committed_urgency + preempt_margin;
    }
    if( committed_state == NpcNeedResult::blocked ||
        committed_state == NpcNeedResult::deferred ) {
        return ( new_score > committed_urgency + preempt_margin * 2.0f ) ||
               ( new_score > critical_threshold && new_score > committed_urgency );
    }
    if( committed_state == NpcNeedResult::progressed ) {
        return ( new_score > committed_urgency + preempt_margin * 3.0f ) ||
               ( new_score > critical_threshold && new_score > committed_urgency );
    }
    return false;
}

NpcDangerAssessmentConfig compute_npc_danger_radii(
    const bool npc_ranged,
    const int confident_range,
    const int base_follow_radius,
    const bool is_player_ally,
    const bool free_fire,
    const bool self_defense_only,
    const bool no_fighting ) noexcept
{
    NpcDangerAssessmentConfig cfg;
    cfg.max_range = confident_range;
    cfg.def_radius = base_follow_radius;
    if( npc_ranged ) {
        cfg.preferred_medium_range = std::min( std::max( confident_range, 8 ), 15 );
        cfg.preferred_close_range = std::min( std::max( confident_range, 3 ),
                                              cfg.preferred_medium_range / 2 );
    }
    if( is_player_ally ) {
        if( free_fire ) {
            cfg.def_radius = std::max( 6, confident_range );
        } else if( self_defense_only ) {
            cfg.def_radius = confident_range;
        } else if( no_fighting ) {
            cfg.def_radius = 1;
        }
    }
    return cfg;
}

NeedTimeoutOutcome evaluate_need_no_progress(
    const bool low_danger,
    const int dist_to_target,
    int &no_progress_turns,
    const int max_no_progress ) noexcept
{
    if( !low_danger && dist_to_target > 1 ) {
        return NeedTimeoutOutcome::deferred;
    }
    no_progress_turns++;
    if( no_progress_turns >= max_no_progress ) {
        return NeedTimeoutOutcome::impossible;
    }
    return NeedTimeoutOutcome::blocked;
}

MonsterTurnPlan plan_monster_turn_gate( const MonsterPerceptionSnapshot &snap ) noexcept
{
    const protocol::ActorRef actor = protocol::ActorRef::from_monster( snap.monster_uid );
    if( snap.dead || snap.moves < 0 ) {
        return MonsterTurnPlan{ MonsterPlanDirective::abort_turn, std::nullopt };
    }
    if( !snap.move_effects_ok || snap.immobile_or_cannot_move || snap.immobilized_effect ) {
        return MonsterTurnPlan{
            MonsterPlanDirective::wait_zero_moves,
            make_ai_wait_command( actor, snap.moves )
        };
    }
    if( snap.stunned ) {
        return MonsterTurnPlan{
            MonsterPlanDirective::stumble_involuntary,
            make_ai_wait_command( actor, snap.moves )
        };
    }
    if( snap.harnessed_in_vehicle || snap.friendly_in_moving_vehicle ) {
        return MonsterTurnPlan{
            MonsterPlanDirective::wait_zero_moves,
            make_ai_wait_command( actor, snap.moves )
        };
    }
    if( snap.pet_or_leashed_close_to_player || snap.idle_attitude_or_within_tracking ) {
        return MonsterTurnPlan{
            MonsterPlanDirective::stumble_voluntary,
            make_ai_wait_command( actor, snap.moves )
        };
    }
    return MonsterTurnPlan{ MonsterPlanDirective::proceed_movement, std::nullopt };
}

} // namespace ccb::sim::creatures
