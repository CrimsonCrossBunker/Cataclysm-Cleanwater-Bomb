#include "sim/behaviors/behavior_primitives.h"

#include <algorithm>

namespace ccb::sim::behaviors
{

ConsumableUsePlan evaluate_consumable_plan( const ConsumableUseInput &input ) noexcept
{
    ConsumableUsePlan plan;
    if( input.blocked_underwater && input.underwater ) {
        plan.reject_reason = ConsumableRejectReason::underwater;
        return plan;
    }
    if( !input.has_sufficient_charges ) {
        plan.reject_reason = ConsumableRejectReason::insufficient_charges;
        return plan;
    }
    if( input.require_condition_when_non_interactive &&
        !input.is_interactive_actor &&
        !input.target_has_primary_condition ) {
        plan.reject_reason = ConsumableRejectReason::no_matching_condition;
        return plan;
    }

    int duration = input.base_duration_turns;
    if( input.has_tolerance && !input.has_lightweight ) {
        duration = ( duration * 4 ) / 5;
    } else if( input.has_lightweight && !input.has_tolerance ) {
        duration = ( duration * 6 ) / 5;
    }

    plan.allowed = true;
    plan.scaled_duration_turns = std::max( 0, duration );
    plan.move_cost = std::max( 0, input.move_cost );
    plan.consume_charge = true;
    return plan;
}

ApplianceRejectReason evaluate_appliance_preflight(
    const AppliancePreflightInput &input ) noexcept
{
    if( input.underwater ) {
        return ApplianceRejectReason::underwater;
    }
    if( input.illiterate ) {
        return ApplianceRejectReason::illiterate;
    }
    if( input.farsighted_uncorrected ) {
        return ApplianceRejectReason::vision_impaired;
    }
    return ApplianceRejectReason::none;
}

AppliancePowerPlan evaluate_appliance_power_plan(
    const AppliancePowerInput &input ) noexcept
{
    AppliancePowerPlan plan;
    plan.effective_moves = input.upgraded
                           ? input.base_work_moves
                           : input.base_work_moves * 2;
    const std::int64_t power_charges =
        ( static_cast<std::int64_t>( plan.effective_moves ) *
          static_cast<std::int64_t>( input.power_draw_watts ) ) / 1000 / 1000;
    plan.total_charges_needed = input.startup_charges + static_cast<int>( power_charges );
    plan.sufficient = input.available_charges >= plan.total_charges_needed;
    return plan;
}

AnesthesiaPlan evaluate_anesthesia_plan( const AnesthesiaPlanInput &input ) noexcept
{
    AnesthesiaPlan plan;
    plan.needs_anesthesia = input.is_bionic_surgery &&
                            !input.pain_immune &&
                            !input.has_painkiller_bionic;
    const int diff = std::max( 0, input.bionic_difficulty );
    plan.duration_minutes = diff * 20;
    const int weight_buckets = std::max( 0, input.patient_weight_kg ) / 10;
    plan.install_req_multiplier = ( diff * 2 ) * weight_buckets;
    plan.uninstall_volume_ml = diff * 20 * 2;
    return plan;
}

RiotbotActionPlan evaluate_riotbot_plan( const RiotbotActionInput &input ) noexcept
{
    RiotbotActionPlan plan;
    if( !input.has_target ) {
        plan.phase = RiotbotPhase::skip;
        return plan;
    }
    if( input.target_is_character && input.target_restrained_or_armless ) {
        plan.phase = RiotbotPhase::already_restrained;
        return plan;
    }
    if( input.anger < input.agro ) {
        plan.phase = RiotbotPhase::escalate_anger;
        plan.anger_delta = input.agro / 20;
        return plan;
    }
    if( input.target_is_character && input.target_interactive_unarmed ) {
        plan.phase = RiotbotPhase::attempt_arrest;
        return plan;
    }
    plan.phase = RiotbotPhase::warn_or_flash;
    plan.flash_in_range = input.dist > 5 && input.dist < 18;
    plan.flash_spread_delta = input.damaged ? 1 : ( input.dist / 4 + 1 );
    return plan;
}

ResurrectBudgetPlan evaluate_resurrect_budget( const ResurrectBudgetInput &input ) noexcept
{
    ResurrectBudgetPlan plan;
    if( input.blinded || input.nearby_corpse_count <= 0 || input.move_cost_per_revive <= 0 ) {
        return plan;
    }
    if( input.monster_moves < input.move_cost_per_revive ) {
        return plan;
    }
    plan.can_attempt = true;
    plan.max_revives = std::min( input.nearby_corpse_count,
                                 input.monster_moves / input.move_cost_per_revive );
    return plan;
}

bool matches_capability_tags( const std::vector<std::string_view> &present_tags,
                              const CapabilityTagPolicy &policy ) noexcept
{
    const auto has_tag = [&]( const std::string_view tag ) {
        return std::find( present_tags.begin(), present_tags.end(), tag ) != present_tags.end();
    };
    for( const std::string_view forbidden : policy.forbidden_any ) {
        if( has_tag( forbidden ) ) {
            return false;
        }
    }
    for( const std::string_view req : policy.required_all ) {
        if( !has_tag( req ) ) {
            return false;
        }
    }
    if( !policy.required_any.empty() ) {
        bool any_match = false;
        for( const std::string_view opt : policy.required_any ) {
            if( has_tag( opt ) ) {
                any_match = true;
                break;
            }
        }
        if( !any_match ) {
            return false;
        }
    }
    return true;
}

} // namespace ccb::sim::behaviors
