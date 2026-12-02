#pragma once
#ifndef CATA_SRC_SIM_BEHAVIORS_BEHAVIOR_PRIMITIVES_H
#define CATA_SRC_SIM_BEHAVIORS_BEHAVIOR_PRIMITIVES_H

#include <cstdint>
#include <string_view>
#include <vector>

namespace ccb::sim::behaviors
{

enum class ConsumableRejectReason {
    none = 0,
    underwater,
    insufficient_charges,
    no_matching_condition,
};

struct ConsumableUseInput {
    bool underwater = false;
    bool blocked_underwater = true;
    bool has_sufficient_charges = true;
    bool target_has_primary_condition = false;
    bool require_condition_when_non_interactive = false;
    bool is_interactive_actor = true;
    bool has_tolerance = false;
    bool has_lightweight = false;
    int base_duration_turns = 0;
    int move_cost = 0;
};

struct ConsumableUsePlan {
    bool allowed = false;
    ConsumableRejectReason reject_reason = ConsumableRejectReason::none;
    int scaled_duration_turns = 0;
    int move_cost = 0;
    bool consume_charge = false;
};

ConsumableUsePlan evaluate_consumable_plan( const ConsumableUseInput &input ) noexcept;

enum class ApplianceRejectReason {
    none = 0,
    underwater,
    illiterate,
    vision_impaired,
    low_power,
};

struct AppliancePreflightInput {
    bool underwater = false;
    bool illiterate = false;
    bool farsighted_uncorrected = false;
};

ApplianceRejectReason evaluate_appliance_preflight(
    const AppliancePreflightInput &input ) noexcept;

struct AppliancePowerInput {
    int available_charges = 0;
    int startup_charges = 0;
    int power_draw_watts = 0;
    int base_work_moves = 0;
    bool upgraded = false;
};

struct AppliancePowerPlan {
    bool sufficient = false;
    int effective_moves = 0;
    int total_charges_needed = 0;
};

AppliancePowerPlan evaluate_appliance_power_plan(
    const AppliancePowerInput &input ) noexcept;

struct AnesthesiaPlanInput {
    bool pain_immune = false;
    bool has_painkiller_bionic = false;
    bool is_bionic_surgery = false;
    int bionic_difficulty = 0;
    int patient_weight_kg = 0;
};

struct AnesthesiaPlan {
    bool needs_anesthesia = false;
    int duration_minutes = 0;
    int install_req_multiplier = 0;
    int uninstall_volume_ml = 0;
};

AnesthesiaPlan evaluate_anesthesia_plan( const AnesthesiaPlanInput &input ) noexcept;

enum class RiotbotPhase {
    skip = 0,
    already_restrained,
    escalate_anger,
    attempt_arrest,
    warn_or_flash,
};

struct RiotbotActionInput {
    bool has_target = false;
    bool target_is_character = false;
    bool target_restrained_or_armless = false;
    int anger = 0;
    int agro = 0;
    int dist = 0;
    bool target_interactive_unarmed = false;
    bool damaged = false;
};

struct RiotbotActionPlan {
    RiotbotPhase phase = RiotbotPhase::skip;
    int anger_delta = 0;
    bool flash_in_range = false;
    int flash_spread_delta = 1;
};

RiotbotActionPlan evaluate_riotbot_plan( const RiotbotActionInput &input ) noexcept;

struct ResurrectBudgetInput {
    int monster_moves = 0;
    int move_cost_per_revive = 0;
    int nearby_corpse_count = 0;
    bool blinded = false;
};

struct ResurrectBudgetPlan {
    bool can_attempt = false;
    int max_revives = 0;
};

ResurrectBudgetPlan evaluate_resurrect_budget( const ResurrectBudgetInput &input ) noexcept;

struct CapabilityTagPolicy {
    std::vector<std::string_view> required_all;
    std::vector<std::string_view> required_any;
    std::vector<std::string_view> forbidden_any;
};

bool matches_capability_tags( const std::vector<std::string_view> &present_tags,
                              const CapabilityTagPolicy &policy ) noexcept;

} // namespace ccb::sim::behaviors

#endif // CATA_SRC_SIM_BEHAVIORS_BEHAVIOR_PRIMITIVES_H
