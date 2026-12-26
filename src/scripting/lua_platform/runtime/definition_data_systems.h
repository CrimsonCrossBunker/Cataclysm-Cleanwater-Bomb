#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RUNTIME_DEFINITION_DATA_SYSTEMS_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RUNTIME_DEFINITION_DATA_SYSTEMS_H

#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/enums.h"
#include "domains/crafting/requirements.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_content_text.h"

namespace cata::lua_platform::runtime_detail
{

struct weather_passive_effect_definition_data {
    std::string effect;
    std::int64_t minimum_duration_turns = 1;
    std::int64_t maximum_duration_turns = 1;
    std::int64_t intensity = 1;
    std::string body_part;
    bool environmental = true;
    bool immune_in_vehicle = false;
    bool immune_inside_vehicle = false;
    bool immune_outside_vehicle = false;
    std::int64_t chance_in_vehicle = 0;
    std::int64_t chance_inside_vehicle = 0;
    std::int64_t chance_outside_vehicle = 0;
    detail::authored_text message;
    detail::authored_text npc_message;
    std::vector<std::pair<bp_type, int>> environmental_resistance;
};

struct weather_type_definition_data {
    std::string id;
    detail::authored_text name;
    std::string color = "white";
    std::string map_color = "white";
    std::string symbol = "%";
    std::string sun_symbol = "☼";
    std::int64_t ranged_penalty = 0;
    double sight_penalty = 1.0;
    std::int64_t light_modifier = 0;
    double temperature_delta_kelvin = 0.0;
    double light_multiplier = 1.0;
    double sun_multiplier = 1.0;
    std::array<std::int64_t, 3> tint_color = {};
    double tint_strength = 0.0;
    std::int64_t sound_attenuation = 0;
    bool dangerous = false;
    std::string precipitation = "none";
    bool rains = false;
    std::string tiles_animation;
    std::string sound_category = "silent";
    std::int64_t priority = 0;
    std::int64_t minimum_duration_turns = 300;
    std::int64_t maximum_duration_turns = 300;
    bool has_animation = false;
    double animation_factor = 0.0;
    std::string animation_color = "white";
    std::string animation_symbol;
    std::vector<std::string> required_weathers;
    std::vector<weather_passive_effect_definition_data> passive_effects;
    std::string condition_handler;
    std::string debug_enter_handler;
    std::string debug_leave_handler;
    bool registered = false;
};

struct event_transformation_definition_data :
    detail::event_transformation_native_definition {
    bool registered = false;
};

struct event_statistic_definition_data : detail::event_statistic_native_definition {
    bool registered = false;
};

struct relic_procgen_passive_definition_data {
    std::string kind;
    std::string type;
    std::int64_t weight = 0;
    std::int64_t power_per_increment = 1;
    double increment = 1.0;
    double minimum = 0.0;
    double maximum = 0.0;
    std::string has = "HELD";
};

struct relic_procgen_active_definition_data {
    std::string kind = "active_enchantment";
    std::string spell;
    std::int64_t weight = 0;
    std::int64_t base_power = 0;
    std::int64_t power_per_increment = 1;
    std::int64_t increment = 1;
    std::int64_t minimum_level = 0;
    std::int64_t maximum_level = 0;
    std::string has = "HELD";
};

struct relic_procgen_charge_definition_data {
    std::int64_t weight = 0;
    std::int64_t initial_minimum = 0;
    std::int64_t initial_maximum = 0;
    std::int64_t use_minimum = 0;
    std::int64_t use_maximum = 0;
    std::int64_t maximum_minimum = 0;
    std::int64_t maximum_maximum = 0;
    std::int64_t time_minimum_turns = 0;
    std::int64_t time_maximum_turns = 0;
    std::int64_t power = 0;
    std::string recharge_type = "none";
};

struct relic_procgen_definition_data {
    std::string id;
    std::vector<relic_procgen_passive_definition_data> passive_values;
    std::vector<relic_procgen_active_definition_data> active_values;
    std::vector<std::pair<std::string, std::int64_t>> type_weights;
    std::vector<std::pair<std::string, std::int64_t>> item_weights;
    std::vector<relic_procgen_charge_definition_data> charges;
    bool registered = false;
};

struct trap_definition_data {
    std::string id;
    detail::authored_text name;
    std::string color;
    std::string symbol;
    std::int64_t visibility = 1;
    std::int64_t avoidance = 0;
    std::int64_t difficulty = 0;
    std::string action;
    std::string spell;
    detail::authored_text memorial_male;
    detail::authored_text memorial_female;
    detail::authored_text trigger_message_u;
    detail::authored_text trigger_message_npc;
    std::set<std::string> flags;
    std::int64_t trap_radius = 0;
    bool benign = false;
    bool always_invisible = false;
    std::int64_t funnel_radius = 0;
    std::int64_t comfort = 0;
    std::int64_t trigger_weight_grams = 500;
    std::int64_t sound_threshold_min = 0;
    std::int64_t sound_threshold_max = 0;
    std::vector<std::tuple<std::string, std::int64_t, std::int64_t>> drops;
    std::string trigger_handler;
    bool registered = false;
};

struct construction_definition_data {
    std::string id;
    std::string group;
    std::string category;
    std::string pre_note;
    std::string post_terrain;
    std::string byproducts;
    requirement_data inline_requirements;
    std::vector<std::string> preconditions;
    std::int64_t time_moves = 0;
    double activity_level = 1.0;
    std::vector<std::pair<std::string, std::int64_t>> required_skills;
    std::vector<std::pair<std::string, std::int64_t>> reqs_using;
    std::vector<std::string> pre_terrain;
    std::vector<std::pair<std::string, bool>> pre_flags;
    std::vector<std::string> post_flags;
    bool registered = false;
};

} // namespace cata::lua_platform::runtime_detail

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_RUNTIME_DEFINITION_DATA_SYSTEMS_H
