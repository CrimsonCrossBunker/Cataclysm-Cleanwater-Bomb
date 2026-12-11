#pragma once
#ifndef CATA_SRC_SIM_CREATURES_AI_PLANNER_H
#define CATA_SRC_SIM_CREATURES_AI_PLANNER_H

#include <cstdint>
#include <optional>
#include <string>

#include "protocol/command.h"
#include "protocol/handles.h"

namespace ccb::sim::creatures
{

enum class NpcNeedResult : std::uint8_t {
    idle = 0,
    progressed,
    satisfied,
    holding,
    blocked,
    deferred,
    impossible
};

enum class NeedTimeoutOutcome : std::uint8_t {
    deferred = 0,
    blocked,
    impossible
};

struct NpcPerceptionSnapshot {
    int actor_id = 0;
    protocol::world_coord self_pos;
    bool in_vehicle = false;
    bool cannot_move = false;
    bool cannot_attack = false;
    bool in_stasis = false;
    bool holding_armed_explosive = false;
    bool is_hallucination = false;
    bool activity_uninterruptible = false;
    bool activity_yieldable_forage = false;
    float danger = 0.0f;
    float danger_very_low_threshold = 0.0f;
    bool standing_in_dangerous_field = false;
    bool has_fire_bad_effect = false;
    bool has_dangerous_explosives = false;
    bool is_enemy_with_vehicle_danger = false;
    bool fleeing_target_or_running = false;
    int hp_percentage = 100;
    bool has_target = false;
    int target_dist = -1;
    bool has_asthma_with_inhaler = false;
    bool has_hostiles = false;
    bool has_sound_alerts = false;
    bool is_walking_with_leader = false;
    bool ignores_sound = false;
};

enum class NpcPlanDirective : std::uint8_t {
    continue_activity = 0,
    wait_stasis,
    dispose_armed_explosive,
    yield_activity_and_replan,
    escape_field_or_fire,
    escape_explosion,
    flee_vehicle_danger,
    attack_adjacent_while_fleeing,
    flee_danger,
    heal_asthma,
    evaluate_combat,
    attack_target,
    discard_sound_alerts,
    investigate_sound,
    delegate_needs_and_bt
};

struct NpcTurnPlan {
    NpcPlanDirective directive = NpcPlanDirective::delegate_needs_and_bt;
    std::optional<protocol::WorldCommand> command;
};

struct NpcDangerAssessmentConfig {
    int max_range = 0;
    int preferred_medium_range = 6;
    int preferred_close_range = 3;
    int def_radius = 0;
};

struct MonsterPerceptionSnapshot {
    std::uint64_t monster_uid = 0;
    protocol::world_coord self_pos;
    int moves = 0;
    bool dead = false;
    bool move_effects_ok = true;
    bool immobile_or_cannot_move = false;
    bool immobilized_effect = false;
    bool stunned = false;
    bool harnessed_in_vehicle = false;
    bool friendly_in_moving_vehicle = false;
    bool pet_or_leashed_close_to_player = false;
    bool idle_attitude_or_within_tracking = false;
};

enum class MonsterPlanDirective : std::uint8_t {
    abort_turn = 0,
    wait_zero_moves,
    stumble_involuntary,
    stumble_voluntary,
    proceed_movement
};

struct MonsterTurnPlan {
    MonsterPlanDirective directive = MonsterPlanDirective::proceed_movement;
    std::optional<protocol::WorldCommand> command;
};

protocol::WorldCommand make_ai_walk_command(
    protocol::ActorRef actor,
    const protocol::world_coord &from,
    const protocol::world_coord &to ) noexcept;

protocol::WorldCommand make_ai_wait_command(
    protocol::ActorRef actor,
    int moves = 0 ) noexcept;

protocol::WorldCommand make_ai_melee_command(
    protocol::ActorRef actor,
    const protocol::world_coord &origin,
    const protocol::world_coord &target,
    protocol::MeleeActionKind kind = protocol::MeleeActionKind::strike ) noexcept;

protocol::WorldCommand make_ai_drop_command(
    protocol::ActorRef actor,
    std::string item_id,
    int count = 1 );

protocol::WorldCommand make_ai_pickup_command(
    protocol::ActorRef actor,
    std::string item_id,
    const protocol::world_coord &source_pos );

NpcTurnPlan plan_npc_early_turn( const NpcPerceptionSnapshot &snap ) noexcept;

NpcTurnPlan plan_npc_reflex_and_threat( const NpcPerceptionSnapshot &snap ) noexcept;

bool should_preempt_npc_need(
    NpcNeedResult committed_state,
    float committed_urgency,
    float new_score,
    float preempt_margin = 0.15f,
    float critical_threshold = 0.75f ) noexcept;

NpcDangerAssessmentConfig compute_npc_danger_radii(
    bool npc_ranged,
    int confident_range,
    int base_follow_radius,
    bool is_player_ally,
    bool free_fire,
    bool self_defense_only,
    bool no_fighting ) noexcept;

NeedTimeoutOutcome evaluate_need_no_progress(
    bool low_danger,
    int dist_to_target,
    int &no_progress_turns,
    int max_no_progress = 5 ) noexcept;

MonsterTurnPlan plan_monster_turn_gate( const MonsterPerceptionSnapshot &snap ) noexcept;

} // namespace ccb::sim::creatures

#endif // CATA_SRC_SIM_CREATURES_AI_PLANNER_H
