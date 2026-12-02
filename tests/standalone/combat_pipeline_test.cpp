#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

#include "sim/combat/combat_pipeline.h"

namespace
{

using namespace ccb::sim::combat;

bool approx_eq( const double a, const double b, const double eps = 1e-6 )
{
    return std::fabs( a - b ) <= eps;
}

struct RecordingSubscriber final : public ICombatEventSubscriber {
    std::vector<CombatEvent> events;
    void on_combat_event( const CombatEvent &event ) override {
        events.push_back( event );
    }
};

void test_ballistics_trace_math()
{
    assert( approx_eq( BallisticsTrace::effective_missed_by( 0.2, 0.1, 1 ), 0.2 ) );
    assert( approx_eq( BallisticsTrace::effective_missed_by( 0.2, 0.1, 4 ), 0.5 ) );
    assert( approx_eq( BallisticsTrace::effective_missed_by( 0.8, 0.2, 5 ), 1.0 ) );

    assert( approx_eq( BallisticsTrace::excess_penetration_scale( 2 ), 0.4 ) );
    assert( approx_eq( BallisticsTrace::excess_penetration_scale( 0 ), 0.8 ) );

    assert( BallisticsTrace::blood_trail_length( 0 ) == 0 );
    assert( BallisticsTrace::blood_trail_length( 10 ) == 1 );
    assert( BallisticsTrace::blood_trail_length( 100 ) == 5 );

    assert( BallisticsTrace::clipped_draw_length( 10, 4 ) == 4 );
    assert( BallisticsTrace::clipped_draw_length( 10, 0 ) == 10 );
    assert( BallisticsTrace::clamped_miss_range_offset( 10.0, 16.0 ) == 4 );
    assert( BallisticsTrace::clamped_miss_range_offset( 2.0, 16.0 ) == 2 );
}

void test_hit_roll_stages()
{
    const HitRoll miss = HitRoll::from_melee( -3, false );
    assert( !miss.hit && !miss.critical && !miss.grazing );

    const HitRoll graze = HitRoll::from_melee( 0, false );
    assert( graze.hit && !graze.critical && graze.grazing );

    const HitRoll crit = HitRoll::from_melee( 5, true );
    assert( crit.hit && crit.critical && !crit.grazing );

    const HitRoll shot_crit = HitRoll::from_ballistics( 0.15, 0.2, 120.0, 1.0, false );
    assert( shot_crit.kind == CombatKind::ranged && shot_crit.hit && shot_crit.critical );

    const HitRoll shot_graze = HitRoll::from_ballistics( 0.8, 0.9, 250.0, 1.0, true );
    assert( shot_graze.kind == CombatKind::thrown && shot_graze.hit && shot_graze.grazing );

    const HitRoll shot_miss = HitRoll::from_ballistics( 1.2, 1.5, 400.0, 0.5, false );
    assert( !shot_miss.hit );

    assert( approx_eq( HitRoll::apply_hard_to_hit_reroll( 0.3, 0.8 ), 0.8 ) );
    assert( approx_eq( HitRoll::apply_hard_to_hit_reroll( 0.9, 0.2 ), 0.9 ) );
}

void test_damage_plan_and_blast_math()
{
    assert( approx_eq( DamagePlan::melee_stance_multiplier( false, false, false, false, false, false ), 1.0 ) );
    assert( approx_eq( DamagePlan::melee_stance_multiplier( true, false, false, false, false, false ), 0.7 ) );
    assert( approx_eq( DamagePlan::melee_stance_multiplier( false, true, false, false, false, false ), 0.3 ) );
    assert( approx_eq( DamagePlan::melee_stance_multiplier( false, true, false, false, false, true ), 0.24 ) );
    assert( approx_eq( DamagePlan::melee_stance_multiplier( false, false, true, false, false, false ), 0.8 ) );
    assert( approx_eq( DamagePlan::melee_stance_multiplier( false, false, true, true, false, false ), 1.0 ) );

    assert( DamagePlan::melee_miss_move_cost( 100, 90, false ) == 160 );
    assert( DamagePlan::melee_miss_move_cost( 100, 90, true ) == 80 );

    assert( approx_eq( DamagePlan::blast_force( 100.0f, 0.5f, 2.0f ), 25.0 ) );
    assert( approx_eq( DamagePlan::blast_bash_force( 40.0f, 4, false ), 60.0 ) );
    assert( approx_eq( DamagePlan::blast_bash_force( 40.0f, 4, true ), 20.0 ) );
    assert( approx_eq( DamagePlan::blast_non_character_damage_base( 30.0f, 20.0 ), 20.0 ) );
    assert( approx_eq( DamagePlan::blast_non_character_damage_base( 5.0f, 20.0 ), 0.0 ) );

    assert( DamagePlan::blast_fire_intensity( 5.0f, false ) == 0 );
    assert( DamagePlan::blast_fire_intensity( 5.0f, true ) == 1 );
    assert( DamagePlan::blast_fire_intensity( 60.0f, false ) == 2 );
    assert( DamagePlan::blast_fire_intensity( 120.0f, false ) == 3 );

    assert( DamagePlan::blast_color_tier( 5.0f ) == 0 );
    assert( DamagePlan::blast_color_tier( 20.0f ) == 1 );
    assert( DamagePlan::blast_color_tier( 30.0f ) == 2 );

    assert( DamagePlan::emp_deactivation_chance( 0 ) == 6 );
    assert( DamagePlan::emp_deactivation_chance( 1 ) == 3 );
    assert( DamagePlan::emp_deactivation_chance( 2 ) == 0 );
}

void test_combat_event_bus()
{
    CombatEventBus bus;
    RecordingSubscriber sub;
    {
        ScopedCombatEventSubscriber guard( bus, &sub );
        assert( bus.subscriber_count() == 1 );
        CombatEvent ev;
        ev.kind = CombatEventKind::attack_hit;
        ev.hit = HitRoll::from_melee( 4, true );
        ev.commit.kind = CombatKind::melee;
        ev.commit.dealt_damage = 42;
        ev.commit.target_killed = true;
        ev.sound_variant = "whack";
        bus.publish( ev );
    }
    assert( bus.subscriber_count() == 0 );
    assert( sub.events.size() == 1 );
    assert( sub.events[0].commit.dealt_damage == 42 );
    assert( sub.events[0].hit.critical );
}

} // namespace

int main()
{
    test_ballistics_trace_math();
    test_hit_roll_stages();
    test_damage_plan_and_blast_math();
    test_combat_event_bus();
    std::cout << "combat_pipeline_test PASSED\n";
    return 0;
}
