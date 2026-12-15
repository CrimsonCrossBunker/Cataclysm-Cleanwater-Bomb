#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_TYPES_WOUNDS_ANATOMY_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_TYPES_WOUNDS_ANATOMY_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "scripting/lua_platform/lua_platform_content_text.h"

namespace cata::lua_platform::creatures_detail
{

struct wound_limb_score_definition_data {
    std::string id;
    double penalty = 0.0;
};

struct wound_progression_definition_data {
    std::string id;
    std::int64_t chance = 0;
};

struct wound_type_definition_data {
    std::string id;
    authored_text name;
    std::string plural_name;
    authored_text description;
    std::int64_t pain_min = 0;
    std::int64_t pain_max = 0;
    std::int64_t healing_min_turns = 1;
    std::int64_t healing_max_turns = 1;
    std::int64_t damage_min = 0;
    std::int64_t damage_max = 0;
    std::int64_t weight = 1;
    std::int64_t per_part_limit = 0;
    std::string required_body_part_flag;
    std::string forbidden_body_part_flag;
    std::vector<std::string> damage_types;
    std::vector<wound_limb_score_definition_data> limb_scores;
    std::vector<wound_progression_definition_data> progressions;
    std::vector<std::string> required_body_part_types;
    std::vector<std::string> forbidden_body_part_types;
    bool registered = false;
};

struct wound_fix_proficiency_definition_data {
    std::string id;
    double multiplier = 1.0;
    bool mandatory = false;
};

struct wound_fix_requirement_definition_data {
    std::string id;
    std::int64_t count = 1;
};

struct wound_fix_definition_data {
    std::string id;
    authored_text name;
    authored_text description;
    authored_text success_message;
    std::int64_t duration_turns = 0;
    std::int64_t health_delta = 0;
    std::map<std::string, std::int64_t> skills;
    std::vector<wound_fix_proficiency_definition_data> proficiencies;
    std::set<std::string> wounds_removed;
    std::set<std::string> wounds_added;
    std::vector<wound_fix_requirement_definition_data> requirements;
    bool registered = false;
};

struct anatomy_definition_data {
    std::string id;
    std::vector<std::string> parts;
    bool registered = false;
};

struct body_graph_part_definition_data {
    std::string symbol;
    std::vector<std::string> body_parts;
    std::vector<std::string> sub_body_parts;
    std::string nested_graph;
    std::string selected_color = "white";
    std::string display_symbol;
};

struct body_graph_definition_data {
    std::string id;
    std::string parent_body_part;
    std::string mirror;
    std::vector<std::string> rows;
    std::vector<std::string> fill_rows;
    std::vector<body_graph_part_definition_data> parts;
    std::string label_fill;
    std::string fill_symbol = " ";
    std::string fill_color = "white";
    bool registered = false;
};

} // namespace cata::lua_platform::creatures_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_TYPES_WOUNDS_ANATOMY_H
