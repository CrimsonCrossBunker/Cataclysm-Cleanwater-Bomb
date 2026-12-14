#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RUNTIME_DEFINITION_DATA_WORLD_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RUNTIME_DEFINITION_DATA_WORLD_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/movement/climbing.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion_light.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_content_text.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/map/map_extras.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/omdata.h"
#include "scripting/lua_platform/runtime/definition_data.h"
#include "domains/worldgen/weather_type.h"

namespace cata::lua_platform::runtime_detail
{

const void *lua_object_metatable_key( const sol::object &value );
std::size_t require_dense_array( const sol::table &values,
                                 std::string_view description,
                                 std::size_t minimum,
                                 std::size_t maximum );
void add_or_replace_weighted_entry(
    std::vector<std::pair<std::string, std::int64_t>> &entries,
    const std::string &id,
    std::int64_t weight );
void parse_weighted_table_entries(
    const sol::table &table,
    const std::string &label,
    std::vector<std::pair<std::string, std::int64_t>> &out_entries );
std::string operation_name( definition_operation operation );
std::optional<vfx_easing> platform_vfx_easing( std::string value );
std::optional<ot_match_type> platform_ot_match_type( std::string value );
std::optional<climbing_aid::category> platform_climbing_category( std::string value );
std::optional<precip_class> platform_precipitation( std::string value );
std::optional<weather_sound_category> platform_weather_sound_category( std::string value );
std::uint64_t fnv1a( std::string_view value, std::uint64_t state = 1469598103934665603ULL );
void hash_part( std::uint64_t &state, std::string_view value );
void hash_part( std::uint64_t &state, const detail::authored_text &text );
bool platform_filesystem_path_is_within(
    const std::filesystem::path &path,
    const std::filesystem::path &directory );

struct terrain_definition_data {
    std::string id;
    std::string copy_from;
    detail::authored_text name;
    std::optional<detail::authored_text> description;
    std::string color;
    std::optional<color_grading_mask> color_grading;
    std::string symbol;
    std::optional<std::string> looks_like;
    std::optional<std::int64_t> coverage;
    std::optional<std::int64_t> movecost;
    std::optional<std::int64_t> light_emitted;
    std::optional<std::int64_t> comfort;
    std::optional<std::int64_t> max_volume_ml;
    std::optional<std::int64_t> heat_radiation;
    std::optional<bool> transparent;
    std::set<std::string> flags;
    std::optional<std::vector<std::string>> connect_groups;
    std::optional<std::vector<std::string>> connects_to;
    std::optional<std::array<int, 3>> light_color;
    std::optional<tile_bash_definition_data> bash;
    std::optional<map_shoot_info> shoot;
    std::string open;
    std::string close;
    std::string transforms_into;
    std::optional<std::string> roof;
    std::optional<std::string> lockpick_result;
    std::optional<std::string> trap;
    std::string examine_handler;
    std::string examine_name;
    bool registered = false;
};


tile_bash_definition_data read_tile_bash( const sol::table &options );
map_shoot_info read_tile_shoot( const sol::table &options );
void apply_tile_bash( map_common_bash_info &native, const tile_bash_definition_data &source );

struct fault_definition_data {
    std::string id;
    std::string fault_type;
    std::string name;
    std::string description;
    std::string item_prefix;
    std::string item_suffix;
    std::string message;
    std::string color = "bad";
    double price_modifier = 1.0;
    std::int64_t degradation_mod = 0;
    std::int64_t instant_damage = 0;
    double contact_area_mod = 1.0;
    double rolling_resistance_mod = 1.0;
    std::int64_t vehicle_move_penalty_mod = 0;
    std::int64_t encumbrance_mod_flat = 0;
    double encumbrance_mod_mult = 1.0;
    bool affected_by_degradation = false;
    std::set<std::string> flags;
    std::vector<std::string> block_faults;
    std::vector<std::string> fixes;
    bool registered = false;
};

struct fault_fix_definition_data {
    std::string id;
    std::string name;
    std::string success_msg;
    std::int64_t time_seconds = 0;
    std::int64_t mod_damage = 0;
    std::int64_t mod_degradation = 0;
    std::vector<std::pair<std::string, std::int64_t>> skills;
    std::vector<std::string> faults_removed;
    std::vector<std::string> faults_added;
    bool registered = false;
};

struct dream_definition_data {
    std::string category;
    std::int64_t strength = 0;
    std::vector<std::string> messages;
    bool registered = false;
};

struct achievement_definition_data {
    std::string id;
    std::string name;
    std::string description;
    bool is_conduct = false;
    std::vector<std::string> hidden_by;
    bool registered = false;
};

struct gate_definition_data {
    std::string id;
    std::string door;
    std::string floor;
    std::vector<std::string> walls;
    std::string pull_message;
    std::string open_message;
    std::string close_message;
    std::string fail_message;
    std::int64_t moves = 0;
    std::int64_t bashing_damage = 0;
    bool registered = false;
};

struct attack_vector_definition_data {
    std::string id;
    bool weapon = false;
    bool strict_limbs = false;
    bool armor_bonus = true;
    std::int64_t encumbrance_limit = 100;
    std::int64_t health_percent_limit = 10;
    std::vector<std::string> limbs;
    std::vector<std::string> contacts;
    std::vector<std::pair<std::string, std::int64_t>> limb_requirements;
    std::set<std::string> required_flags;
    std::set<std::string> forbidden_flags;
    bool registered = false;
};

struct terrain_transform_rule_definition_data {
    std::string kind;
    std::vector<std::string> inputs;
    std::vector<std::string> flags;
    std::vector<std::pair<std::string, std::int64_t>> results;
    std::set<std::string> optional_ids;
    detail::authored_text message;
    bool message_good = true;
};

struct terrain_transform_definition_data {
    std::string id;
    std::vector<terrain_transform_rule_definition_data> rules;
    bool registered = false;
};

struct post_process_stage_definition_data {
    std::string kind;
    std::int64_t attempts = 0;
    std::int64_t chance = 0;
    std::int64_t min_intensity = 0;
    std::int64_t max_intensity = 0;
    std::int64_t scaling_days_start = 0;
    std::int64_t scaling_days_end = 0;
    std::string scope = "omt";
};

struct post_process_generator_definition_data {
    std::string id;
    std::vector<post_process_stage_definition_data> stages;
    bool registered = false;
};

struct material_burn_definition {
    bool immune = false;
    std::int64_t volume_ml_per_turn = 0;
    double fuel = 0.0;
    double smoke = 0.0;
    double burn = 0.0;
};


struct map_extra_definition_data {
    std::string id;
    detail::authored_text name;
    detail::authored_text description;
    std::string generator_id;
    map_extra_method generator_method = map_extra_method::null;
    map_extra_visibility visibility = map_extra_visibility::none;
    std::optional<std::pair<int, int>> z_levels;
    std::string symbol;
    std::string color;
    std::set<std::string> flags;
    bool registered = false;
};

struct shopkeeper_entry_definition_data {
    std::string item;
    std::string category;
    std::string item_group;
    detail::authored_text message;
    std::int64_t rate = 0;
    std::string condition_handler;
};

struct shopkeeper_blacklist_definition_data {
    std::string kind;  // "blacklist" | "whitelist" | "consumption"
    std::string id;
    std::vector<shopkeeper_entry_definition_data> entries;
    detail::authored_text message;
    std::string predicate;
    std::int64_t default_rate = 0;
    std::int64_t junk_threshold_cents = 1;
    bool registered = false;
};

struct monster_adjustment_definition_data {
    std::string species;
    std::string stat;
    double stat_adjust = 1.0;
    std::string flag;
    bool flag_val = false;
    std::string special;
    bool registered = false;
};

struct trait_group_definition_data {
    std::string id;
    std::vector<detail::platform_trait_group_entry> entries;
    bool registered = false;
};

struct weather_generator_definition_data {
    std::string id;
    std::string inherits;
    std::optional<std::string> climate_station;
    std::optional<double> base_temperature;
    std::optional<double> base_humidity;
    std::optional<double> base_pressure;
    std::optional<double> base_wind;
    std::optional<std::int64_t> base_wind_distrib_peaks;
    std::optional<std::int64_t> base_wind_season_variation;
    std::optional<std::int64_t> summer_temp_manual_mod;
    std::optional<std::int64_t> spring_temp_manual_mod;
    std::optional<std::int64_t> autumn_temp_manual_mod;
    std::optional<std::int64_t> winter_temp_manual_mod;
    std::optional<std::int64_t> spring_humidity_manual_mod;
    std::optional<std::int64_t> summer_humidity_manual_mod;
    std::optional<std::int64_t> autumn_humidity_manual_mod;
    std::optional<std::int64_t> winter_humidity_manual_mod;
    std::vector<std::string> weather_black_list;
    std::vector<std::string> weather_white_list;
    bool has_blacklist = false;
    bool has_whitelist = false;
    bool registered = false;
};


template<typename Definition>
struct catalog_registration {
    definition_operation operation = definition_operation::add;
    std::shared_ptr<Definition> definition;
};

using terrain_transform_registration = catalog_registration<terrain_transform_definition_data>;
using post_process_generator_registration =
    catalog_registration<post_process_generator_definition_data>;
using scenario_registration = catalog_registration<scenario_definition_data>;
using vehicle_color_palette_registration =
    catalog_registration<vehicle_color_palette_definition_data>;
using monster_group_registration =
    catalog_registration<monster_group_definition_data>;
using overmap_connection_registration =
    catalog_registration<overmap_connection_definition_data>;
using speed_description_registration = catalog_registration<speed_description_definition_data>;
using harvest_drop_type_registration = catalog_registration<harvest_drop_type_definition_data>;
using harvest_registration = catalog_registration<harvest_definition_data>;
using construction_category_registration =
    catalog_registration<construction_category_definition_data>;
using construction_group_registration = catalog_registration<construction_group_definition_data>;
using vehicle_part_location_registration =
    catalog_registration<vehicle_part_location_definition_data>;
using mood_face_registration = catalog_registration<mood_face_definition_data>;
using damage_info_order_registration = catalog_registration<damage_info_order_definition_data>;
using vehicle_part_category_registration =
    catalog_registration<vehicle_part_category_definition_data>;
using named_color_registration = catalog_registration<named_color_definition_data>;
using rotatable_symbol_registration = catalog_registration<rotatable_symbol_definition_data>;
using ascii_art_registration = catalog_registration<ascii_art_definition_data>;
using limb_score_registration = catalog_registration<limb_score_definition_data>;
using hit_range_registration = catalog_registration<hit_range_definition_data>;
using bash_damage_profile_registration =
    catalog_registration<bash_damage_profile_definition_data>;
using clothing_mod_registration = catalog_registration<clothing_mod_definition_data>;
using overmap_land_use_code_registration =
    catalog_registration<overmap_land_use_code_definition_data>;
using overmap_vision_registration = catalog_registration<overmap_vision_definition_data>;
using overmap_location_registration = catalog_registration<overmap_location_definition_data>;
using map_extra_collection_registration =
    catalog_registration<map_extra_collection_definition_data>;
using vehicle_group_registration = catalog_registration<vehicle_group_definition_data>;
using vehicle_placement_registration = catalog_registration<vehicle_placement_definition_data>;
using vehicle_spawn_registration = catalog_registration<vehicle_spawn_definition_data>;
using fault_group_registration = catalog_registration<fault_group_definition_data>;
using explosion_light_registration = catalog_registration<explosion_light_definition_data>;
using addiction_type_registration = catalog_registration<addiction_type_definition_data>;
using character_modifier_registration = catalog_registration<character_modifier_definition_data>;
using start_location_registration = catalog_registration<start_location_definition_data>;
using climbing_aid_registration = catalog_registration<climbing_aid_definition_data>;
using weather_type_registration = catalog_registration<weather_type_definition_data>;
using event_transformation_registration =
    catalog_registration<event_transformation_definition_data>;
using event_statistic_registration = catalog_registration<event_statistic_definition_data>;
using relic_procgen_registration = catalog_registration<relic_procgen_definition_data>;
using attack_vector_registration = catalog_registration<attack_vector_definition_data>;
using trap_registration = catalog_registration<trap_definition_data>;
using construction_registration = catalog_registration<construction_definition_data>;
using furniture_registration = catalog_registration<furniture_definition_data>;
using terrain_registration = catalog_registration<terrain_definition_data>;
using gate_registration = catalog_registration<gate_definition_data>;
using fault_registration = catalog_registration<fault_definition_data>;
using fault_fix_registration = catalog_registration<fault_fix_definition_data>;
using dream_registration = catalog_registration<dream_definition_data>;
using achievement_registration = catalog_registration<achievement_definition_data>;
using blacklist_registration = catalog_registration<detail::platform_blacklist_data>;
using map_extra_registration = catalog_registration<map_extra_definition_data>;
using weather_generator_registration =
    catalog_registration<weather_generator_definition_data>;
using migration_registration =
    catalog_registration<detail::platform_migration_data>;
using shopkeeper_registration =
    catalog_registration<shopkeeper_blacklist_definition_data>;
using trait_group_registration =
    catalog_registration<trait_group_definition_data>;
using monster_adjustment_registration =
    catalog_registration<monster_adjustment_definition_data>;


} // namespace cata::lua_platform::runtime_detail

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_RUNTIME_DEFINITION_DATA_WORLD_H
