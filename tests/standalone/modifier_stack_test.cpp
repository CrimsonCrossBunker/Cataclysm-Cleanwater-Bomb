#include <cassert>
#include <cmath>

#include "sim/actors/actor_capabilities.h"
#include "sim/stats/modifier_stack.h"

namespace
{

using namespace ccb::sim;

void test_modifier_stack_pipeline_and_dirty_tracking()
{
    ModifierStack stack;
    stack.set_base( StatId::dodge, 4.0 );
    assert( stack.is_dirty( StatId::dodge ) );

    stack.add_source( ModifierEntry{ "bonus", "Bonus", StatId::dodge, ModifierOp::flat_add, 1.0, 0 } );
    stack.add_source( ModifierEntry{ "trapped", "Trapped", StatId::dodge, ModifierOp::post_flat_divide, 2.0, 10 } );
    stack.add_source( ModifierEntry{ "speed", "Speed", StatId::dodge, ModifierOp::post_flat_multiply, 0.8, 30 } );
    stack.add_source( ModifierEntry{ "post", "Post", StatId::dodge, ModifierOp::post_mult_flat_add, 0.5, 0 } );
    stack.add_source( ModifierEntry{ "cap", "Cap", StatId::dodge, ModifierOp::max_clamp, 2.2, 100 } );

    const double v1 = stack.evaluate( StatId::dodge );
    assert( !stack.is_dirty( StatId::dodge ) );
    // (4 + 1) / 2 * 0.8 + 0.5 = 2.5 -> max_clamp(2.2) = 2.2
    assert( std::abs( v1 - 2.2 ) < 1e-9 );

    // Cache hit stays clean and matches.
    assert( std::abs( stack.evaluate( StatId::dodge ) - 2.2 ) < 1e-9 );

    // set_source replaces in place and marks dirty.
    stack.set_source( ModifierEntry{ "cap", "Cap", StatId::dodge, ModifierOp::max_clamp, 10.0, 100 } );
    assert( stack.is_dirty( StatId::dodge ) );
    const EvaluatedStat detail = stack.evaluate_detailed( StatId::dodge );
    assert( !stack.is_dirty( StatId::dodge ) );
    assert( std::abs( detail.final_value - 2.5 ) < 1e-9 );
    assert( detail.applied.size() == 5 );

    // override_zero short-circuits evaluation.
    stack.add_source( ModifierEntry{ "winded", "Winded", StatId::dodge, ModifierOp::override_zero, 0.0, 0 } );
    assert( stack.evaluate( StatId::dodge ) == 0.0 );

    assert( stack.remove_source( StatId::dodge, "winded" ) );
    assert( !stack.remove_source( StatId::dodge, "missing" ) );
    assert( std::abs( stack.evaluate( StatId::dodge ) - 2.5 ) < 1e-9 );

    stack.clear_all();
    assert( stack.is_dirty( StatId::dodge ) );
    assert( stack.evaluate( StatId::dodge ) == 0.0 );

    // add_or_accumulate_flat accumulates matching flat entries and drops zeroed ones.
    stack.add_or_accumulate_flat( StatId::str, "manual", "Manual", 2.0 );
    stack.add_or_accumulate_flat( StatId::str, "manual", "Manual", 3.0 );
    assert( std::abs( stack.evaluate( StatId::str ) - 5.0 ) < 1e-9 );
    stack.add_or_accumulate_flat( StatId::str, "manual", "Manual", -5.0 );
    assert( stack.evaluate_detailed( StatId::str ).applied.empty() );

    // Prefix removal and retention filters.
    stack.set_source( { "hardcoded_effect:cold", "Cold", StatId::dex, ModifierOp::flat_add, -2.0, 0 } );
    stack.set_source( { "hardcoded_effect:hallu", "Hallu", StatId::dex, ModifierOp::flat_add, -1.0, 0 } );
    stack.set_source( { "reset_stats:pain", "Pain", StatId::dex, ModifierOp::flat_add, -3.0, 0 } );
    stack.set_source( { "manual", "Manual", StatId::dex, ModifierOp::flat_add, 4.0, 0 } );
    assert( std::abs( stack.evaluate( StatId::dex ) - ( -2.0 ) ) < 1e-9 );

    stack.keep_only_sources_by_prefix( StatId::dex, "hardcoded_effect:" );
    assert( std::abs( stack.evaluate( StatId::dex ) - ( -3.0 ) ) < 1e-9 );
    assert( stack.evaluate_detailed( StatId::dex ).applied.size() == 2 );

    stack.set_source( { "reset_stats:pain", "Pain", StatId::dex, ModifierOp::flat_add, -1.0, 0 } );
    stack.remove_sources_by_prefix( StatId::dex, "hardcoded_effect:" );
    assert( std::abs( stack.evaluate( StatId::dex ) - ( -1.0 ) ) < 1e-9 );
}

void test_speed_cap_and_capabilities()
{
    ModifierStack speed;
    speed.set_base( StatId::speed, 100.0 );
    speed.add_source( { "pain", "Pain", StatId::speed, ModifierOp::flat_add, -90.0, 0 } );
    speed.add_source( { "cap", "Penalty Cap", StatId::speed, ModifierOp::min_clamp, 25.0, 100 } );
    assert( std::abs( speed.evaluate( StatId::speed ) - 25.0 ) < 1e-9 );

    const ActorCapabilities human = ActorCapabilities::for_humanoid_character();
    assert( human.opens_doors && human.uses_items && human.drives_vehicles );
    assert( human == ActorCapabilities::for_remote_player() );
    assert( ActorCapabilities::for_remote_player() == ActorCapabilities::for_autonomous_npc() );

    const ActorCapabilities flying_mon = ActorCapabilities::for_monster( false, false, false, true, true );
    assert( !flying_mon.opens_doors );
    assert( flying_mon.flies && flying_mon.climbs_stairs && !flying_mon.triggers_traps && flying_mon.can_bash );

    const ActorCapabilities observer = ActorCapabilities::for_observer();
    assert( !observer.triggers_traps && !observer.uses_items );
}

} // namespace

int main()
{
    test_modifier_stack_pipeline_and_dirty_tracking();
    test_speed_cap_and_capabilities();
    return 0;
}
