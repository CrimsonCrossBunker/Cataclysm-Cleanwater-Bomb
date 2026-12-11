#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_CONTENT_TYPES_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_CONTENT_TYPES_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/common_types.h"
#include "domains/map/cube_direction.h"
#include "domains/systems/flat_set.h"
#include "domains/map/lightmap.h"
#include <plf/list.h>
#include "domains/map/point.h"
#include "domains/character/stomach.h"
#include "domains/systems/translation.h"
#include <exception>
#include <functional>
#include <initializer_list>
#include <unordered_map>

class item;
struct map_data_summary;

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
extern "C" {
#include <lua.h>
}
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/systems/distribution.h"
#include "domains/systems/enum_conversions.h"
#include "domains/npc/faction.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_content_text.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "domains/worldgen/mapgen.h"
#include "domains/systems/memory_fast.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/shop_cons_rate.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_group.h"
#include "scripting/lua_platform/world_content/vehicle_powertrain_types.h"


#include "scripting/lua_platform/lua_platform_world_content.h"

namespace cata::lua_platform::world_content_detail
{

using detail::authored_text;

enum class lifecycle : int {
    building,
    applying,
    committed,
    discarded
};

enum class operation : int {
    add,
    replace,
    edit,
    upsert
};

struct token {
    lifecycle state = lifecycle::building;
};

struct definition_base {
    std::string id;
    bool registered = false;
};

struct interval_data {
    int minimum = 0;
    int maximum = 0;
};

struct distribution_data {
    enum class kind : int {
        constant,
        random,
        dice,
        one_in,
        sum,
        multiply
    };
    kind type = kind::constant;
    double first = 0.0;
    double second = 0.0;
    double add = 0.0;
    std::vector<distribution_data> terms;
};

struct faction_epilogue_condition_data {
    std::string faction;
    std::optional<int> power_min;
    std::optional<int> power_max;
};

struct faction_epilogue_data_definition {
    std::string id;
    std::optional<int> power_min;
    std::optional<int> power_max;
    std::vector<faction_epilogue_condition_data> dynamic;
};

struct price_rule_data {
    std::string item;
    std::string group;
    std::string category;
    authored_text message;
    double markup = 1.0;
    double premium = 1.0;
    std::optional<double> fixed_adjustment;
    std::optional<int> price;
    std::string condition_handler;
};

struct faction_data : definition_base {
    std::string name;
    authored_text description;
    int likes = 0;
    int respects = 0;
    int trusts = 0;
    bool known = true;
    int size = 0;
    int power = 0;
    int wealth = 0;
    std::optional<bool> steal_persist;
    std::int64_t food_calories = 0;
    std::map<std::string, int> food_vitamins;
    bool consumes_food = false;
    bool lone_wolf = false;
    bool limited_area = false;
    std::string currency;
    std::string monster_faction = "human";
    std::vector<price_rule_data> price_rules;
    std::map<std::string, std::set<std::string>> relations;
    std::vector<faction_epilogue_data_definition> epilogues;
};

struct shop_group_data {
    std::string id;
    int trust = 0;
    bool strict = false;
    bool rigid = false;
    authored_text refusal;
    std::string condition_handler;
};

struct npc_class_data : definition_base {
    authored_text name;
    authored_text job_description;
    bool common = true;
    double common_spawn_weight = 1.0;
    bool sells_belongings = true;
    std::string worn;
    std::string carry;
    std::string weapon;
    std::optional<std::string> bye_message;
    std::string traits = "EMPTY_GROUP";
    std::string consumption_rates;
    std::string blacklist;
    std::string whitelist;
    std::int64_t restock_minutes = 6 * 24 * 60;
    std::pair<int, int> work_hours = { 0, 24 };
    distribution_data strength;
    distribution_data dexterity;
    distribution_data intelligence;
    distribution_data perception;
    distribution_data aggression;
    distribution_data bravery;
    distribution_data collector;
    distribution_data altruism;
    std::map<std::string, distribution_data> mutation_rounds;
    std::map<std::string, distribution_data> skills;
    std::map<std::string, distribution_data> bonus_skills;
    std::map<std::string, int> spells;
    std::map<std::string, int> bionics;
    std::vector<std::string> proficiencies;
    std::vector<shop_group_data> shop_groups;
    std::vector<price_rule_data> price_rules;
};

struct npc_data : definition_base {
    authored_text unique_name;
    authored_text suffix;
    authored_text temporary_suffix;
    std::string gender = "random";
    std::string npc_class;
    std::string faction;
    int attitude = 0;
    std::string mission = "NULL";
    std::string chat = "TALK_NONE";
    std::string stole_item_chat;
    std::vector<std::string> missions_offered;
    std::map<std::string, std::string> dialogue_topics;
    std::map<std::string, authored_text> snippets;
    std::optional<int> age;
    std::optional<int> height;
    std::optional<int> strength;
    std::optional<int> dexterity;
    std::optional<int> intelligence;
    std::optional<int> perception;
    std::optional<std::array<int, 4>> personality;
    std::vector<std::string> death_eocs;
    std::string death_handler;
};

struct overmap_terrain_data : definition_base {
    authored_text name;
    std::string symbol = "?";
    std::string color = "white";
    std::string see_cost = "none";
    std::string travel_cost = "other";
    std::string default_map_data = "full_omt";
    std::string vision_levels = "default";
    std::string land_use_code;
    std::string extras = "none";
    std::string connect_group;
    std::string entry_eoc;
    std::string exit_eoc;
    std::string entry_handler;
    std::string exit_handler;
    std::optional<std::string> uniform_terrain;
    std::vector<std::string> looks_like;
    std::vector<std::string> post_process_generators;
    int monster_density = 0;
    struct static_spawn_data {
        std::string group;
        interval_data population;
        int chance = 0;
    };
    std::optional<static_spawn_data> static_spawns;
    std::set<std::string> flags;
};

struct special_terrain_data {
    tripoint position = tripoint::zero;
    std::string terrain;
    std::set<std::string> locations;
    std::set<std::string> flags;
    std::optional<std::string> camp_owner;
    authored_text camp_name;
};

struct special_connection_data {
    tripoint position = tripoint::zero;
    std::optional<std::array<int, 3>> from;
    std::string terrain;
    std::string connection;
    bool existing = false;
};

struct special_location_data {
    tripoint position = tripoint::zero;
    std::set<std::string> locations;
};

struct special_spawn_data {
    std::string group;
    interval_data population;
    interval_data radius;
};

struct special_join_data {
    std::string id;
    std::string opposite;
    std::set<std::string> into_locations;
};

struct special_terrain_join_data {
    std::string id;
    std::string type = "mandatory";
    std::set<std::string> alternatives;
};

struct mutable_special_terrain_data {
    std::string terrain;
    std::set<std::string> locations;
    std::map<std::string, special_terrain_join_data> joins;
    std::map<std::string, std::string> connections;
    std::optional<std::string> camp_owner;
    authored_text camp_name;
};

struct integer_distribution_data {
    enum class kind : int {
        fixed,
        uniform,
        poisson,
        binomial
    };
    kind type = kind::fixed;
    int fixed = 0;
    interval_data bounds{ 0, std::numeric_limits<int>::max() };
    double parameter = 0.0;
    int trials = 0;
};

struct mutable_special_piece_data {
    std::string overmap;
    tripoint position = tripoint::zero;
    std::string rotation = "north";
};

struct mutable_special_rule_data {
    std::string name;
    std::vector<mutable_special_piece_data> pieces;
    std::optional<integer_distribution_data> maximum;
    std::optional<int> weight;
};

struct overmap_special_data : definition_base {
    std::string subtype = "fixed";
    std::string eoc;
    std::string condition_handler;
    std::string placement_handler;
    std::optional<special_spawn_data> spawns;
    std::vector<special_terrain_data> terrains;
    std::vector<special_connection_data> connections;
    std::vector<special_location_data> check_for_locations;
    std::vector<special_join_data> joins;
    std::map<std::string, mutable_special_terrain_data> mutable_terrains;
    std::string root;
    std::vector<std::vector<mutable_special_rule_data>> phases;
    std::set<std::string> default_locations;
    std::set<std::string> flags;
    interval_data city_size{ 0, std::numeric_limits<int>::max() };
    interval_data city_distance{ 0, std::numeric_limits<int>::max() };
    interval_data occurrences{ 0, 0 };
    int priority = 0;
    bool rotate = true;
};

struct vpart_variant_data {
    std::string id;
    std::string label;
    std::string symbols = "?";
    std::string broken_symbols = "?";
};

struct vpart_requirement_data {
    std::string id;
    int multiplier = 1;
    std::vector<std::pair<std::string, int>> using_requirements;
    int time_minutes = -1;
    std::map<std::string, int> skills;
};

struct vpart_pseudo_tool_data {
    std::string id;
    int hotkey = -1;
};

struct vpart_wheel_terrain_modifier_data {
    std::string flag;
    int move_override = 0;
    int move_penalty = 0;
};

struct vpart_wheel_data {
    float rolling_resistance = 1.0f;
    int contact_area = 1;
    float offroad_rating = 0.5f;
    std::vector<vpart_wheel_terrain_modifier_data> terrain_modifiers;
    std::optional<vpslot_tire> tire;
};

struct vpart_workbench_data {
    float multiplier = 1.0f;
    std::int64_t mass_grams = 0;
    std::int64_t volume_ml = 0;
};

struct vpart_terrain_transform_data {
    std::set<std::string> pre_flags;
    std::optional<std::string> post_terrain;
    std::optional<std::string> post_furniture;
    std::optional<std::string> post_field;
    int post_field_intensity = 0;
    std::int64_t post_field_age_seconds = 0;
};

struct vehicle_part_data : definition_base {
    std::string copy_from;
    std::optional<authored_text> name;
    std::optional<authored_text> description;
    std::optional<std::string> item;
    std::optional<std::string> remove_as;
    std::optional<std::string> location;
    std::optional<std::string> looks_like;
    std::optional<std::string> color;
    std::optional<std::string> broken_color;
    std::optional<std::string> fuel_type;
    std::optional<std::string> default_ammo;
    std::optional<int> durability;
    std::optional<int> size_ml;
    std::optional<int> folded_volume_ml;
    std::optional<int> damage_modifier;
    std::optional<int> power_watts;
    std::optional<int> epower_watts;
    std::optional<int> energy_consumption_watts;
    std::optional<float> balloon_height;
    std::optional<float> backfire_threshold;
    std::optional<int> backfire_frequency;
    std::optional<float> damaged_power_factor;
    std::optional<int> noise_factor;
    std::optional<int> m2c;
    std::optional<int> muscle_power_factor;
    std::optional<int> bonus;
    std::optional<std::array<int, 3>> light_color;
    std::optional<int> cargo_weight_modifier;
    std::optional<int> cargo_spoil_multiplier;
    std::optional<int> comfort;
    std::optional<double> floor_bedding_warmth_celsius;
    std::optional<double> bonus_fire_warmth_feet_celsius;
    std::optional<std::string> default_tint_color;
    std::optional<std::string> activatable_eoc;
    std::string activation_handler;
    std::optional<std::set<std::string>> categories;
    std::optional<std::set<std::string>> flags;
    std::optional<std::set<std::string>> emissions;
    std::optional<std::set<std::string>> exhaust;
    std::optional<std::set<std::string>> extend_categories;
    std::optional<std::set<std::string>> delete_categories;
    std::optional<std::set<std::string>> extend_flags;
    std::optional<std::set<std::string>> delete_flags;
    std::optional<std::set<std::string>> extend_emissions;
    std::optional<std::set<std::string>> delete_emissions;
    std::optional<std::set<std::string>> extend_exhaust;
    std::optional<std::set<std::string>> delete_exhaust;
    std::optional<std::vector<vpart_variant_data>> variants;
    std::optional<std::vector<std::pair<std::string, std::string>>> variant_bases;
    std::optional<std::vector<std::string>> enchantments;
    std::optional<std::map<std::string, int>> qualities;
    std::optional<std::vector<vpart_pseudo_tool_data>> pseudo_tools;
    std::vector<std::string> fuel_options;
    bool fuel_options_set = false;
    std::optional<std::set<std::string>> engine_exclusions;
    std::map<std::string, float> damage_reduction;
    bool damage_reduction_set = false;
    std::string breaks_into;
    std::optional<std::vector<std::string>> folding_tools;
    std::optional<std::vector<std::string>> unfolding_tools;
    std::optional<std::int64_t> folding_time_seconds;
    std::optional<std::int64_t> unfolding_time_seconds;
    std::optional<vpart_wheel_data> wheel;
    std::optional<int> rotor_diameter;
    std::optional<int> propeller_diameter;
    std::optional<int> ladder_length;
    std::optional<vpart_workbench_data> workbench;
    std::optional<std::set<std::string>> toolkit_allowed_tools;
    std::optional<vpart_terrain_transform_data> terrain_transform;
    vpart_requirement_data install;
    vpart_requirement_data removal;
    vpart_requirement_data repair;
    std::optional<std::set<std::string>> air_proficiencies;
    std::optional<std::set<std::string>> land_proficiencies;
    std::optional<std::map<std::string, int>> air_skills;
    std::optional<std::map<std::string, int>> land_skills;
    vpart_powertrain_data powertrain;
};

struct vehicle_part_placement_data {
    point position = point::zero;
    std::string part;
    std::string variant;
    double direction = 0.0;
    int with_ammo = 0;
    std::set<std::string> ammo_types;
    std::pair<int, int> ammo_quantity = { -1, -1 };
    std::string fuel;
    std::vector<std::string> tools;
};

struct vehicle_item_data {
    point position = point::zero;
    int chance = 0;
    int with_ammo = 0;
    int with_magazine = 0;
    std::vector<std::pair<std::string, std::string>> items;
    std::vector<std::string> groups;
};

struct vehicle_zone_data {
    point position = point::zero;
    std::string type;
    std::string name;
    std::string filter;
};

struct vehicle_data : definition_base {
    std::string copy_from;
    vehicle_powertrain_data powertrain;
    std::optional<authored_text> name;
    std::string color_palette;
    bool color_palette_set = false;
    std::vector<vehicle_part_placement_data> parts;
    std::optional<std::vector<vehicle_part_placement_data>> extend_parts;
    std::optional<std::vector<vehicle_part_placement_data>> delete_parts;
    std::vector<vehicle_item_data> items;
    bool items_set = false;
    std::vector<vehicle_zone_data> zones;
    bool zones_set = false;
};

template<typename Definition>
struct definition_handle {
    std::shared_ptr<Definition> definition;
    std::shared_ptr<token> owner;

    std::string id() const {
        if( !owner || owner->state == lifecycle::discarded ) {
            throw std::runtime_error( "Platform content handle is no longer readable" );
        }
        return definition->id;
    }
};

template<typename Definition>
struct registration {
    operation op = operation::add;
    std::shared_ptr<Definition> definition;
};

} // namespace cata::lua_platform::world_content_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_CONTENT_TYPES_H
