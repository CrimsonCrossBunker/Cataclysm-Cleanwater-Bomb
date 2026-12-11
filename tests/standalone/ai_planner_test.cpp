#include <cassert>
#include <variant>

#include "sim/creatures/ai_planner.h"

namespace
{

using namespace ccb::sim::creatures;
namespace proto = ccb::protocol;

void test_npc_early_turn_planning()
{
    NpcPerceptionSnapshot snap;
    snap.actor_id = 42;

    snap.activity_uninterruptible = true;
    auto plan = plan_npc_early_turn( snap );
    assert( plan.directive == NpcPlanDirective::continue_activity );
    assert( !plan.command.has_value() );

    snap.activity_uninterruptible = false;
    snap.in_stasis = true;
    plan = plan_npc_early_turn( snap );
    assert( plan.directive == NpcPlanDirective::wait_stasis );
    assert( plan.command.has_value() );
    assert( std::holds_alternative<proto::WaitCmd>( plan.command->payload ) );
    assert( plan.command->actor == proto::ActorRef::from_character( 42 ) );

    snap.in_stasis = false;
    snap.holding_armed_explosive = true;
    plan = plan_npc_early_turn( snap );
    assert( plan.directive == NpcPlanDirective::dispose_armed_explosive );

    snap.is_hallucination = true;
    plan = plan_npc_early_turn( snap );
    assert( plan.directive == NpcPlanDirective::delegate_needs_and_bt );

    snap.holding_armed_explosive = false;
    snap.is_hallucination = false;
    snap.activity_yieldable_forage = true;
    snap.danger = 1.0f;
    snap.danger_very_low_threshold = 5.0f;
    plan = plan_npc_early_turn( snap );
    assert( plan.directive == NpcPlanDirective::continue_activity );

    snap.danger = 12.0f;
    plan = plan_npc_early_turn( snap );
    assert( plan.directive == NpcPlanDirective::yield_activity_and_replan );
}

void test_npc_reflex_and_threat_planning()
{
    NpcPerceptionSnapshot snap;
    snap.actor_id = 7;

    snap.standing_in_dangerous_field = true;
    assert( plan_npc_reflex_and_threat( snap ).directive == NpcPlanDirective::escape_field_or_fire );
    snap.in_vehicle = true;
    assert( plan_npc_reflex_and_threat( snap ).directive == NpcPlanDirective::delegate_needs_and_bt );
    snap.in_vehicle = false;
    snap.standing_in_dangerous_field = false;

    snap.has_dangerous_explosives = true;
    assert( plan_npc_reflex_and_threat( snap ).directive == NpcPlanDirective::escape_explosion );
    snap.has_dangerous_explosives = false;

    snap.fleeing_target_or_running = true;
    snap.hp_percentage = 50;
    snap.has_target = true;
    snap.target_dist = 1;
    assert( plan_npc_reflex_and_threat( snap ).directive ==
            NpcPlanDirective::attack_adjacent_while_fleeing );
    snap.hp_percentage = 20;
    assert( plan_npc_reflex_and_threat( snap ).directive == NpcPlanDirective::flee_danger );
    snap.fleeing_target_or_running = false;
    snap.has_target = false;

    snap.has_asthma_with_inhaler = true;
    assert( plan_npc_reflex_and_threat( snap ).directive == NpcPlanDirective::heal_asthma );
    snap.has_asthma_with_inhaler = false;

    snap.has_hostiles = true;
    assert( plan_npc_reflex_and_threat( snap ).directive == NpcPlanDirective::evaluate_combat );
    snap.has_hostiles = false;

    snap.has_sound_alerts = true;
    assert( plan_npc_reflex_and_threat( snap ).directive == NpcPlanDirective::investigate_sound );
    snap.ignores_sound = true;
    assert( plan_npc_reflex_and_threat( snap ).directive == NpcPlanDirective::discard_sound_alerts );
}

void test_npc_preemption_and_radii()
{
    assert( should_preempt_npc_need( NpcNeedResult::holding, 0.40f, 0.60f ) );
    assert( !should_preempt_npc_need( NpcNeedResult::holding, 0.40f, 0.50f ) );
    assert( should_preempt_npc_need( NpcNeedResult::blocked, 0.50f, 0.85f ) );
    assert( !should_preempt_npc_need( NpcNeedResult::progressed, 0.40f, 0.70f ) );
    assert( should_preempt_npc_need( NpcNeedResult::progressed, 0.70f, 0.80f ) );

    const auto ranged_cfg = compute_npc_danger_radii( true, 12, 4, true, true, false, false );
    assert( ranged_cfg.preferred_medium_range == 12 );
    assert( ranged_cfg.preferred_close_range == 6 );
    assert( ranged_cfg.def_radius == 12 );

    int no_prog = 4;
    assert( evaluate_need_no_progress( false, 3, no_prog ) == NeedTimeoutOutcome::deferred );
    assert( no_prog == 4 );
    assert( evaluate_need_no_progress( true, 3, no_prog ) == NeedTimeoutOutcome::impossible );
    assert( no_prog == 5 );
}

void test_monster_turn_gate_and_commands()
{
    MonsterPerceptionSnapshot snap;
    snap.monster_uid = 9001;
    snap.moves = 100;

    snap.dead = true;
    assert( plan_monster_turn_gate( snap ).directive == MonsterPlanDirective::abort_turn );
    snap.dead = false;

    snap.stunned = true;
    auto plan = plan_monster_turn_gate( snap );
    assert( plan.directive == MonsterPlanDirective::stumble_involuntary );
    assert( plan.command.has_value() );
    assert( plan.command->actor == proto::ActorRef::from_monster( 9001 ) );
    snap.stunned = false;

    snap.idle_attitude_or_within_tracking = true;
    plan = plan_monster_turn_gate( snap );
    assert( plan.directive == MonsterPlanDirective::stumble_voluntary );
    snap.idle_attitude_or_within_tracking = false;

    plan = plan_monster_turn_gate( snap );
    assert( plan.directive == MonsterPlanDirective::proceed_movement );
    assert( !plan.command.has_value() );

    const auto walk = make_ai_walk_command( proto::ActorRef::from_monster( 9001 ),
                                            proto::world_coord{ 10, 20, 0 },
                                            proto::world_coord{ 11, 20, 0 } );
    const auto *w = std::get_if<proto::WalkMoveCmd>( &walk.payload );
    assert( w != nullptr && w->dx == 1 && w->dy == 0 && w->dz == 0 );
    assert( w->destination.has_value() && w->destination->x == 11 );

    const auto melee = make_ai_melee_command( proto::ActorRef::from_character( 42 ),
                                              proto::world_coord{ 1, 2, 0 },
                                              proto::world_coord{ 2, 2, 0 } );
    const auto *m = std::get_if<proto::MeleeAttackCmd>( &melee.payload );
    assert( m != nullptr && m->target.x == 2 && m->origin.x == 1 );
}

} // namespace

int main()
{
    test_npc_early_turn_planning();
    test_npc_reflex_and_threat_planning();
    test_npc_preemption_and_radii();
    test_monster_turn_gate_and_commands();
    return 0;
}
