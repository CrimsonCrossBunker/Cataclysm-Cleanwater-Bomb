#include "sim/behaviors/behavior_primitives.h"

#include <cstdlib>
#include <iostream>

using namespace ccb::sim::behaviors;

namespace
{

void require( const bool cond, const char *expr )
{
    if( !cond ) {
        std::cerr << "behavior_primitives_test FAILED: " << expr << '\n';
        std::exit( 1 );
    }
}

void test_consumable_plan()
{
    ConsumableUseInput in;
    in.underwater = true;
    in.blocked_underwater = true;
    ConsumableUsePlan p = evaluate_consumable_plan( in );
    require( !p.allowed && p.reject_reason == ConsumableRejectReason::underwater,
             "underwater blocks consumable" );

    in.underwater = false;
    in.has_sufficient_charges = false;
    p = evaluate_consumable_plan( in );
    require( !p.allowed && p.reject_reason == ConsumableRejectReason::insufficient_charges,
             "insufficient charges blocks consumable" );

    in.has_sufficient_charges = true;
    in.require_condition_when_non_interactive = true;
    in.is_interactive_actor = false;
    in.target_has_primary_condition = false;
    p = evaluate_consumable_plan( in );
    require( !p.allowed && p.reject_reason == ConsumableRejectReason::no_matching_condition,
             "non-interactive skips unneeded consumable" );

    in.target_has_primary_condition = true;
    in.base_duration_turns = 100;
    in.move_cost = 1000;
    in.has_tolerance = true;
    p = evaluate_consumable_plan( in );
    require( p.allowed && p.scaled_duration_turns == 80 && p.move_cost == 1000 && p.consume_charge,
             "tolerance scales duration to 80%" );

    in.has_tolerance = false;
    in.has_lightweight = true;
    p = evaluate_consumable_plan( in );
    require( p.allowed && p.scaled_duration_turns == 120,
             "lightweight scales duration to 120%" );
}

void test_appliance_and_anesthesia_plans()
{
    AppliancePreflightInput pf;
    pf.illiterate = true;
    require( evaluate_appliance_preflight( pf ) == ApplianceRejectReason::illiterate,
             "illiterate blocks appliance" );
    pf.illiterate = false;
    pf.farsighted_uncorrected = true;
    require( evaluate_appliance_preflight( pf ) == ApplianceRejectReason::vision_impaired,
             "farsighted without glasses blocks appliance" );
    pf.farsighted_uncorrected = false;
    require( evaluate_appliance_preflight( pf ) == ApplianceRejectReason::none,
             "clear preflight passes" );

    AppliancePowerInput pw;
    pw.available_charges = 200;
    pw.startup_charges = 50;
    pw.power_draw_watts = 1000;
    pw.base_work_moves = 60000;
    pw.upgraded = false;
    AppliancePowerPlan pp = evaluate_appliance_power_plan( pw );
    require( pp.effective_moves == 120000 && pp.total_charges_needed == 170 && pp.sufficient,
             "unupgraded multicooker doubles time and checks power" );

    pw.upgraded = true;
    pp = evaluate_appliance_power_plan( pw );
    require( pp.effective_moves == 60000 && pp.total_charges_needed == 110 && pp.sufficient,
             "upgraded multicooker halves time" );

    AnesthesiaPlanInput ai;
    ai.is_bionic_surgery = true;
    ai.bionic_difficulty = 5;
    ai.patient_weight_kg = 75;
    AnesthesiaPlan ap = evaluate_anesthesia_plan( ai );
    require( ap.needs_anesthesia && ap.duration_minutes == 100 &&
             ap.install_req_multiplier == 70 && ap.uninstall_volume_ml == 200,
             "anesthesia calculation matches autodoc formula" );

    ai.pain_immune = true;
    ap = evaluate_anesthesia_plan( ai );
    require( !ap.needs_anesthesia, "pain immune skips anesthesia" );
}

void test_monster_special_and_tag_policy()
{
    RiotbotActionInput ri;
    ri.has_target = true;
    ri.target_is_character = true;
    ri.anger = 20;
    ri.agro = 100;
    RiotbotActionPlan rp = evaluate_riotbot_plan( ri );
    require( rp.phase == RiotbotPhase::escalate_anger && rp.anger_delta == 5,
             "riotbot escalates anger before arresting" );

    ri.anger = 100;
    ri.target_interactive_unarmed = true;
    rp = evaluate_riotbot_plan( ri );
    require( rp.phase == RiotbotPhase::attempt_arrest,
             "riotbot arrests unarmed interactive character" );

    ri.target_interactive_unarmed = false;
    ri.dist = 12;
    ri.damaged = false;
    rp = evaluate_riotbot_plan( ri );
    require( rp.phase == RiotbotPhase::warn_or_flash && rp.flash_in_range &&
             rp.flash_spread_delta == 4,
             "riotbot flash shot spread scales with distance when healthy" );

    ri.damaged = true;
    rp = evaluate_riotbot_plan( ri );
    require( rp.flash_spread_delta == 1, "damaged riotbot uses precision flash shot" );

    ResurrectBudgetInput rbi;
    rbi.monster_moves = 250;
    rbi.move_cost_per_revive = 100;
    rbi.nearby_corpse_count = 4;
    ResurrectBudgetPlan rbp = evaluate_resurrect_budget( rbi );
    require( rbp.can_attempt && rbp.max_revives == 2,
             "resurrect budget clamps revives by moves" );

    CapabilityTagPolicy policy;
    policy.required_all = { "SEALED", "POWERED" };
    policy.required_any = { "CUT", "LASER" };
    policy.forbidden_any = { "BROKEN" };
    require( matches_capability_tags( { "SEALED", "POWERED", "LASER" }, policy ),
             "matching tags pass policy" );
    require( !matches_capability_tags( { "SEALED", "POWERED", "LASER", "BROKEN" }, policy ),
             "forbidden tag rejects policy" );
    require( !matches_capability_tags( { "SEALED", "POWERED" }, policy ),
             "missing required_any rejects policy" );
}

} // namespace

int main()
{
    test_consumable_plan();
    test_appliance_and_anesthesia_plans();
    test_monster_special_and_tag_policy();
    std::cout << "behavior_primitives_test OK\n";
    return 0;
}
