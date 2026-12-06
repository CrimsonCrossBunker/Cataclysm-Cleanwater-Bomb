#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RUNTIME_DEFINITION_DATA_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RUNTIME_DEFINITION_DATA_H

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/movement/climbing.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion_light.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_content_text.h"
#include "domains/creatures/mongroup.h"

namespace cata::lua_platform::runtime_detail
{

enum class definition_operation : int {
    add,
    replace,
    edit,
    extend,
    upsert
};

enum class handle_lifecycle : int {
    building,
    committed,
    discarded
};

struct owner_token {
    std::string mod_id;
    std::size_t generation = 0;
    handle_lifecycle lifecycle = handle_lifecycle::building;
};

template<typename Definition>
void require_building_handle( const std::shared_ptr<owner_token> &token,
                              const Definition &definition,
                              const char *kind )
{
    if( !token || token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( std::string( "stale " ) + kind +
                                  " definition handle" );
    }
    if( definition.registered ) {
        throw std::runtime_error( std::string( kind ) +
                                  " definition is already registered" );
    }
}

template<typename Definition>
void require_readable_handle( const std::shared_ptr<owner_token> &token,
                              const Definition &, const char *kind )
{
    if( !token || token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( std::string( "stale " ) + kind +
                                  " definition handle" );
    }
}

struct scenario_definition_data {
    std::string id;
    std::string inherits;
    std::optional<detail::authored_text> name;
    std::optional<detail::authored_text> female_name;
    std::optional<detail::authored_text> description;
    std::optional<detail::authored_text> female_description;
    std::optional<detail::authored_text> start_name;
    std::optional<std::int64_t> points;
    std::optional<bool> blacklist;
    std::optional<bool> extra_professions;
    std::optional<bool> hobbies_whitelist;
    std::optional<bool> reveal_locale;
    std::optional<bool> hard_requirement;
    std::optional<std::int64_t> distance_initial_visibility;
    std::vector<std::string> locations;
    std::vector<std::string> professions;
    std::vector<std::string> hobbies;
    std::vector<std::string> allowed_traits;
    std::vector<std::string> forced_traits;
    std::vector<std::string> forbidden_traits;
    std::vector<std::string> flags;
    bool has_locations = false;
    bool has_professions = false;
    bool has_hobbies = false;
    bool has_allowed_traits = false;
    bool has_forced_traits = false;
    bool has_forbidden_traits = false;
    bool has_flags = false;
    std::optional<std::string> map_extra;
    std::optional<std::string> requirement;
    std::optional<std::string> start_handler;
    bool registered = false;
};

struct vehicle_color_palette_group_data {
    std::vector<std::string> fuzzy_ids;
    std::vector<std::pair<std::string, std::int64_t>> colors;
};

struct vehicle_color_palette_definition_data {
    std::string id;
    std::vector<vehicle_color_palette_group_data> groups;
    bool registered = false;
};

struct monster_group_entry_definition_data {
    std::string monster;
    std::string group;
    std::int64_t weight = 0;
    std::int64_t cost = 0;
    std::int64_t pack_minimum = 1;
    std::int64_t pack_maximum = 1;
    time_duration starts = 0_turns;
    time_duration ends = 0_turns;
    holiday event = holiday::none;
    std::vector<std::string> conditions{};
    spawn_data data{};
    bool resolve_after_finalization = false;
};

struct monster_group_definition_data {
    std::string id;
    std::string default_monster;
    bool is_animal = false;
    bool is_safe = false;
    std::optional<bool> replace_layer;
    std::vector<monster_group_entry_definition_data> entries;
    bool registered = false;
};

struct overmap_connection_subtype_definition_data {
    std::string terrain;
    std::int64_t basic_cost = 0;
    bool orthogonal = false;
    bool perpendicular_crossing = false;
    std::vector<std::string> locations;
};

struct overmap_connection_definition_data {
    std::string id;
    std::vector<overmap_connection_subtype_definition_data> subtypes;
    bool registered = false;
};

void validate_monster_group_entry( const std::string &id,
                                   std::int64_t weight, std::int64_t cost,
                                   std::int64_t pack_minimum, std::int64_t pack_maximum );

struct speed_description_value_data {
    double threshold = 0.0;
    std::vector<std::string> descriptions;
};

struct speed_description_definition_data {
    std::string id;
    std::vector<speed_description_value_data> values;
    bool registered = false;
};

struct harvest_drop_type_definition_data {
    std::string id;
    std::vector<std::string> skills;
    std::string field_dress_success;
    std::string field_dress_failure;
    std::string butcher_success;
    std::string butcher_failure;
    std::string dissect_success;
    std::string dissect_failure;
    bool item_group = false;
    bool dissect_only = false;
    bool registered = false;
};

struct harvest_entry_definition_data {
    std::string output;
    std::string category;
    double base_minimum = 1.0;
    double base_maximum = 1.0;
    double skill_minimum = 0.0;
    double skill_maximum = 0.0;
    std::int64_t maximum = 1000;
    double mass_ratio = 0.0;
    std::set<std::string> flags;
    std::set<std::string> faults;
};

struct harvest_definition_data {
    std::string id;
    std::string message;
    std::string leftovers = "ruined_chunks";
    std::string butchery_requirements = "default";
    std::vector<harvest_entry_definition_data> entries;
    bool registered = false;
};

struct construction_category_definition_data {
    std::string id;
    detail::authored_text name;
    bool registered = false;
};

struct construction_group_definition_data {
    std::string id;
    detail::authored_text name;
    bool registered = false;
};

struct vehicle_part_location_definition_data {
    std::string id;
    std::string name;
    std::string description;
    std::int64_t z_order = 0;
    std::int64_t list_order = 5;
    bool registered = false;
};

struct mood_face_value_definition_data {
    std::int64_t score = 0;
    std::string face;
};

struct mood_face_definition_data {
    std::string id;
    std::vector<mood_face_value_definition_data> values;
    bool registered = false;
};

struct damage_info_order_section_definition_data {
    std::string section;
    std::int64_t order = -1;
    bool show_type = true;
};

struct damage_info_order_definition_data {
    std::string id;
    std::string display = "detailed";
    detail::authored_text verb;
    std::vector<damage_info_order_section_definition_data> sections;
    bool registered = false;
};

struct vehicle_part_category_definition_data {
    std::string id;
    detail::authored_text name;
    detail::authored_text short_name;
    std::int64_t priority = 0;
    bool registered = false;
};

struct named_color_definition_data {
    std::string id;
    std::string name;
    std::int64_t red = 0;
    std::int64_t green = 0;
    std::int64_t blue = 0;
    std::int64_t alpha = 255;
    bool registered = false;
};

struct rotatable_symbol_definition_data {
    std::string id;
    std::string key;
    std::vector<std::uint32_t> symbols;
    bool registered = false;
};

struct ascii_art_definition_data {
    std::string id;
    std::vector<std::string> lines;
    bool registered = false;
};

struct limb_score_definition_data {
    std::string id;
    std::string name;
    bool affected_by_wounds = true;
    bool affected_by_encumbrance = true;
    bool registered = false;
};

struct hit_range_definition_data {
    std::string id = "global";
    std::vector<std::int64_t> even_good;
    bool registered = false;
};

struct bash_damage_profile_definition_data {
    std::string id;
    std::map<std::string, double> factors;
    bool registered = false;
};

struct clothing_modifier_definition_data {
    std::string stat;
    double amount = 0.0;
    bool round_up = false;
    bool per_thickness = false;
    bool per_coverage = false;
};

struct clothing_mod_definition_data {
    std::string id;
    std::string flag;
    std::string material_item;
    std::string apply_prompt;
    std::string remove_prompt;
    bool restricted = false;
    std::vector<clothing_modifier_definition_data> modifiers;
    bool registered = false;
};

struct overmap_land_use_code_definition_data {
    std::string id;
    std::int64_t code = 0;
    std::string name;
    std::string description;
    std::uint32_t symbol = 0;
    std::string color = "black";
    bool registered = false;
};

struct overmap_vision_level_definition_data {
    std::string name;
    std::uint32_t symbol = 0;
    std::string color = "black";
    std::string looks_like;
    bool blends_adjacent = false;
};

struct overmap_vision_definition_data {
    std::string id;
    std::vector<overmap_vision_level_definition_data> levels;
    bool registered = false;
};

struct overmap_location_definition_data {
    std::string id;
    std::vector<std::string> terrains;
    std::vector<std::string> terrain_flags;
    bool registered = false;
};

struct map_extra_collection_definition_data {
    std::string id;
    std::int64_t chance = 0;
    std::vector<std::pair<std::string, std::int64_t>> entries;
    bool registered = false;
};

struct vehicle_group_definition_data {
    std::string id;
    std::vector<std::pair<std::string, std::int64_t>> entries;
    bool registered = false;
};

struct vehicle_placement_location_definition_data {
    std::int64_t x_min = 0;
    std::int64_t x_max = 0;
    std::int64_t y_min = 0;
    std::int64_t y_max = 0;
    std::vector<std::int64_t> facings;
};

struct vehicle_placement_definition_data {
    std::string id;
    std::vector<vehicle_placement_location_definition_data> locations;
    bool registered = false;
};

struct vehicle_spawn_entry_definition_data {
    bool builtin = false;
    double weight = 0.0;
    std::string builtin_id;
    std::string vehicle_group;
    std::int64_t number_min = 1;
    std::int64_t number_max = 1;
    std::int64_t fuel = -1;
    std::int64_t status = -1;
    std::string placement;
    std::optional<vehicle_placement_location_definition_data> location;
};

struct vehicle_spawn_definition_data {
    std::string id;
    std::vector<vehicle_spawn_entry_definition_data> entries;
    bool registered = false;
};

struct fault_group_definition_data {
    std::string id;
    std::vector<std::pair<std::string, std::int64_t>> entries;
    bool registered = false;
};

struct explosion_light_definition_data {
    std::string id;
    std::vector<light_stop> stops;
    std::string easing = "linear";
    double wave_travel = 0.38;
    double wave_gap = 0.25;
    double rise = 0.05;
    double fade = 0.1;
    double blend = 0.05;
    double spread_jitter = 0.07;
    double color_jitter = 0.05;
    double flicker = 0.18;
    double duration_base_ms = 120.0;
    double duration_per_tile_ms = 45.0;
    double duration_min_ms = 150.0;
    double duration_max_ms = 900.0;
    double screen_shake_magnitude = 0.0;
    double screen_shake_duration_ms = 0.0;
    bool shockwave = false;
    double shockwave_strength = 0.0;
    double shockwave_speed = 1.0;
    double shockwave_thickness = 1.5;
    bool registered = false;
};

struct addiction_type_definition_data {
    std::string id;
    std::string name;
    std::string type_name;
    std::string description;
    std::string craving_morale;
    std::string tick_handler;
    std::optional<std::int64_t> sated_turns;
    std::vector<std::string> satisfying_effects;
    bool registered = false;
};

struct character_modifier_definition_data {
    std::string id;
    std::string description;
    std::string operation = "multiply";
    std::string evaluator_handler;
    bool registered = false;
};

struct start_location_target_definition_data {
    std::string terrain;
    std::string match = "type";
    std::unordered_map<std::string, std::string> parameters;
};

struct start_location_definition_data {
    std::string id;
    detail::authored_text name;
    std::vector<start_location_target_definition_data> targets;
    std::set<std::string> flags;
    std::int64_t city_size_min = 0;
    std::int64_t city_size_max = std::numeric_limits<int>::max();
    std::int64_t city_distance_min = 0;
    std::int64_t city_distance_max = std::numeric_limits<int>::max();
    std::int64_t z_min = -OVERMAP_DEPTH;
    std::int64_t z_max = OVERMAP_HEIGHT;
    bool registered = false;
};

struct climbing_aid_definition_data {
    std::string id;
    std::int64_t slip_chance_modifier = 0;
    std::string category;
    std::string flag;
    std::int64_t uses = 0;
    std::int64_t range = 1;
    std::int64_t max_height = 1;
    std::int64_t easy_climb_back_up = 0;
    bool allow_remaining_height = true;
    detail::authored_text menu_text;
    detail::authored_text unavailable_text;
    std::string hotkey;
    detail::authored_text confirm_text;
    detail::authored_text before_message;
    detail::authored_text after_message;
    std::int64_t pain = 0;
    std::int64_t damage = 0;
    std::int64_t kilocalories = 0;
    std::int64_t thirst = 0;
    std::string deploy_furniture;
    bool registered = false;
};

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

struct tile_bash_definition_data {
    int minimum_strength = -1;
    int maximum_strength = -1;
    detail::authored_text sound;
    detail::authored_text failure_sound;
    std::string drops = "EMPTY_GROUP";
    std::string result;
    std::string result_from_above;
};

struct furniture_definition_data {
    std::string id;
    detail::authored_text name;
    detail::authored_text description;
    std::string color;
    std::string symbol;
    std::string looks_like;
    std::int64_t coverage = 0;
    std::int64_t movecost = 0;
    std::int64_t required_str = 0;
    std::int64_t light_emitted = 0;
    std::int64_t comfort = 0;
    std::optional<std::int64_t> max_volume_ml;
    std::int64_t mass_grams = 0;
    std::int64_t keg_capacity_ml = 0;
    bool transparent = false;
    std::set<std::string> flags;
    std::string open;
    std::string close;
    std::string lockpick_result;
    std::string crafting_pseudo_item;
    std::string deployed_item;
    std::string builtin_examine;
    std::optional<float> surgery_skill_multiplier;
    std::optional<tile_bash_definition_data> bash;
    std::optional<std::string> deconstruct_drops;
    std::string examine_handler;
    std::string examine_name;
    bool registered = false;
};


} // namespace cata::lua_platform::runtime_detail

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_RUNTIME_DEFINITION_DATA_H
