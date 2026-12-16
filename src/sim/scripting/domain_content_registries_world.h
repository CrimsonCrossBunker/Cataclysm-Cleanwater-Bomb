#pragma once
#ifndef CATA_SRC_SIM_SCRIPTING_DOMAIN_CONTENT_REGISTRIES_WORLD_H
#define CATA_SRC_SIM_SCRIPTING_DOMAIN_CONTENT_REGISTRIES_WORLD_H

// IWYU pragma: private, include "sim/scripting/domain_content_registries.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sim/scripting/domain_script_types.h"

template<typename T>
class generic_factory;
template<typename T>
class string_id;

class JsonObject;
class VehicleGroup;
class VehiclePalette;
class VehicleSpawn;
class npc_class;
class oter_vision;
class overmap_connection;
class overmap_land_use_code;
class overmap_special;
class pp_generator;
class profession;
class proficiency;
struct proficiency_category;
class scenario;
class scent_type;
class score;
class speed_description;
class start_location;
class ter_furn_transform;
class translation;
class vitamin;
class vpart_category;
class vpart_info;
class vpart_location;
class weapon_category;
class weather_generator;
class wound_fix;
class wound_type;
class zone_type;

struct SpeechBubble;
struct VehiclePlacement;
struct map_data_summary;
struct oter_t;
struct oter_type_t;
struct overmap_location;
struct overmap_special_migration;
struct profession_group;
struct quality;
struct region_settings;
struct region_settings_city;
struct region_settings_forest;
struct region_settings_forest_mapgen;
struct region_settings_forest_trail;
struct region_settings_highway;
struct region_settings_lake;
struct region_settings_map_extras;
struct region_settings_ocean;
struct region_settings_ravine;
struct region_settings_river;
struct region_settings_terrain_furniture;
struct region_terrain_furniture;
class relic_procgen_data;
struct scen_blacklist;
struct shopkeeper_blacklist;
struct shopkeeper_cons_rates;
struct shopkeeper_whitelist;
struct species_type;
struct sub_body_part_type;
struct talk_effect_t;
struct ter_t;
struct trap;
struct vehicle_prototype;
struct weakpoints;
struct weather_type;

using vgroup_id = string_id<VehicleGroup>;
using vpalette_id = string_id<VehiclePalette>;

namespace ccb::domains::registries
{

struct PlatformBlacklistData;
struct PlatformMigrationData;

struct ProfessionItemSubstitutionNativeRequirement {
    std::vector<std::string> present;
    std::vector<std::string> absent;
};

struct ProfessionItemSubstitutionNativeReplacement {
    std::string item;
    double ratio = 1.0;
};

struct ProfessionItemSubstitutionNativeRule {
    ProfessionItemSubstitutionNativeRequirement requirements;
    std::vector<ProfessionItemSubstitutionNativeReplacement> replacements;
};

struct ProfessionItemSubstitutionNativeEntry {
    std::string item;
    std::vector<ProfessionItemSubstitutionNativeRule> rules;
};

struct ProfessionItemBonusNativeEntry {
    std::string group;
    std::vector<ProfessionItemSubstitutionNativeRequirement> requirements;
};

struct ProfessionItemSubstitutionNativeSnapshot {
    std::vector<ProfessionItemSubstitutionNativeEntry> substitutions;
    std::vector<ProfessionItemBonusNativeEntry> bonuses;
};

struct NamedColorNativeDefinition {
    std::string name;
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;
    std::uint8_t alpha = 255;
};

struct RotatableSymbolNativeEntry {
    std::uint32_t symbol = 0;
    std::array<std::uint32_t, 3> rotations = {};
};

struct RecipeGroupTerrainDefinition {
    std::string overmap_terrain;
    std::string match_type = "TYPE";
    std::map<std::string, std::set<std::string>> parameters;
};

struct RecipeGroupRecipeDefinition {
    std::string id;
    std::shared_ptr<translation> description;
    std::vector<RecipeGroupTerrainDefinition> overmap_terrains;
};

struct RecipeGroupNativeDefinition {
    std::string id;
    std::string building_type = "NONE";
    std::vector<std::pair<std::string, std::string>> sources;
    std::vector<RecipeGroupRecipeDefinition> recipes;
};

struct ScenarioSnapshotEntry {
    std::string id;
    std::string name;
    std::string description;
    std::string start_name;
    int points = 0;
    bool blacklist = false;
    bool extra_professions = false;
    std::vector<std::string> professions;
    std::vector<std::string> allowed_traits;
    std::vector<std::string> forced_traits;
    std::vector<std::string> forbidden_traits;
    std::vector<std::string> locations;
    std::vector<std::string> flags;
    std::string requirement;
    bool hard_requirement = false;
    bool reveal_locale = true;
    int distance_initial_visibility = 0;
};

struct SkillTimeInfoSnapshot {
    int min_time = 50;
    int base_time = 220;
    int time_reduction_per_level = 25;
};

struct SkillSnapshotEntry {
    std::string id;
    std::string name;
    std::string description;
    std::vector<std::string> tags;
    std::string display_category;
    int sort_rank = 0;
    std::vector<std::pair<std::string, int>> companion_practice;
    std::vector<std::pair<int, std::string>> theory_descriptions;
    std::vector<std::pair<int, std::string>> practice_descriptions;
    bool teachable = true;
    bool obsolete = false;
    bool consumes_focus = true;
    SkillTimeInfoSnapshot attack_times;
    int combat_rank = 0;
    int survival_rank = 0;
    int industry_rank = 0;
    std::vector<std::string> requires_all;
    std::vector<std::string> requires_any;
};

struct StartLocationSnapshotEntry {
    std::string id;
    std::string name;
    struct target {
        std::string overmap_terrain;
        std::string match_type;
        std::vector<std::pair<std::string, std::string>> parameters;
    };
    std::vector<target> targets;
    std::vector<std::string> flags;
    int city_size_min = 0;
    int city_size_max = 0;
    int city_distance_min = 0;
    int city_distance_max = 0;
    int z_min = 0;
    int z_max = 0;
    std::string owner;
};

using MissionPhaseHandlers = std::vector<std::pair<std::size_t, std::string>>;

std::vector<NamedColorNativeDefinition> named_color_registry_snapshot();
bool named_color_registry_contains( const std::string &name );
bool named_color_registry_color_in_use( const NamedColorNativeDefinition &value,
                                        const std::string &except_name );
void named_color_registry_set( const NamedColorNativeDefinition &value );
void named_color_registry_restore( const std::vector<NamedColorNativeDefinition> &snapshot );

generic_factory<npc_class> &npc_class_registry();
generic_factory<map_data_summary> &omt_placeholder_registry();

generic_factory<overmap_connection> &overmap_connection_registry();
generic_factory<overmap_land_use_code> &overmap_land_use_code_registry();
generic_factory<overmap_location> &overmap_location_registry();
generic_factory<overmap_special_migration> &overmap_special_migration_registry();
std::vector<std::pair<std::string, std::string>> overmap_special_migration_snapshot();
generic_factory<overmap_special> &overmap_special_registry();
generic_factory<oter_t> &overmap_terrain_registry();
bool overmap_terrain_type_is_pending( std::string_view id );
generic_factory<oter_type_t> &overmap_terrain_type_registry();
generic_factory<oter_vision> &overmap_vision_registry();

generic_factory<pp_generator> &post_process_generator_registry();
generic_factory<profession_group> &profession_group_registry();
generic_factory<profession> &profession_registry();
void insert_platform_profession_blacklist( const PlatformBlacklistData &value );
void erase_platform_profession_blacklist( const PlatformBlacklistData &value );
ProfessionItemSubstitutionNativeSnapshot profession_item_substitution_registry_snapshot();
bool profession_item_substitution_registry_contains( const std::string &item );
bool profession_item_bonus_registry_contains( const std::string &group );
void profession_item_substitution_registry_set(
    const ProfessionItemSubstitutionNativeEntry &entry );
void profession_item_bonus_registry_set( const ProfessionItemBonusNativeEntry &entry );
void profession_item_substitution_registry_restore(
    const ProfessionItemSubstitutionNativeSnapshot &snapshot );

generic_factory<proficiency_category> &proficiency_category_registry();
generic_factory<proficiency> &proficiency_registry();
std::vector<std::pair<std::string, std::string>> proficiency_migration_snapshot();
void insert_platform_proficiency_migration( const PlatformMigrationData &value );
void erase_platform_proficiency_migration( const PlatformMigrationData &value );

ccb::sim::scripting::ShopConditionPredicate read_ordered_shop_condition(
    const JsonObject &jo, std::string_view policy,
    std::string_view selector_kind, std::string_view selector_id );

bool recipe_group_exists( std::string_view id );
std::optional<RecipeGroupNativeDefinition> recipe_group_get( std::string_view id );
std::vector<RecipeGroupNativeDefinition> recipe_group_snapshot();
void recipe_group_set( const RecipeGroupNativeDefinition &definition );
void recipe_group_erase( std::string_view id );

generic_factory<region_settings_city> &region_settings_city_registry();
generic_factory<region_settings_forest_mapgen> &region_settings_forest_mapgen_registry();
generic_factory<region_settings_forest> &region_settings_forest_registry();
generic_factory<region_settings_forest_trail> &region_settings_forest_trail_registry();
generic_factory<region_settings_highway> &region_settings_highway_registry();
generic_factory<region_settings_lake> &region_settings_lake_registry();
generic_factory<region_settings_map_extras> &region_settings_map_extras_registry();
generic_factory<region_settings_ocean> &region_settings_ocean_registry();
generic_factory<region_settings_ravine> &region_settings_ravine_registry();
generic_factory<region_settings> &region_settings_registry();
generic_factory<region_settings_river> &region_settings_river_registry();
generic_factory<region_settings_terrain_furniture> &region_settings_terrain_furniture_registry();
generic_factory<region_terrain_furniture> &region_terrain_furniture_registry();
generic_factory<relic_procgen_data> &relic_procgen_registry();

std::vector<RotatableSymbolNativeEntry> rotatable_symbol_registry_snapshot();
std::vector<std::uint32_t> rotatable_symbol_registry_group( std::uint32_t symbol );
void rotatable_symbol_registry_set( const std::vector<std::uint32_t> &symbols );
void rotatable_symbol_registry_restore(
    const std::vector<RotatableSymbolNativeEntry> &snapshot );

void insert_platform_scenario_blacklist( const PlatformBlacklistData &value,
        const std::string &source, bool replace );
std::size_t platform_scenario_blacklist_count();
void truncate_platform_scenario_blacklist( std::size_t count );
scen_blacklist scenario_blacklist_snapshot();
generic_factory<scenario> &scenario_registry();
std::vector<ScenarioSnapshotEntry> scenario_registry_snapshot();

generic_factory<scent_type> &scent_type_registry();
generic_factory<score> &score_registry();
generic_factory<shopkeeper_blacklist> &shopkeeper_blacklist_registry();
generic_factory<shopkeeper_cons_rates> &shopkeeper_cons_rates_registry();
generic_factory<shopkeeper_whitelist> &shopkeeper_whitelist_registry();
std::vector<SkillSnapshotEntry> skill_registry_snapshot();
generic_factory<species_type> &species_registry();

const std::vector<SpeechBubble> *speech_registry_find( std::string_view label );
std::vector<std::pair<std::string, std::vector<SpeechBubble>>> speech_registry_snapshot();
void speech_registry_set( const std::string &label, std::vector<SpeechBubble> lines );
void speech_registry_erase( std::string_view label );

generic_factory<speed_description> &speed_description_registry();
std::size_t stage_mission_actions( talk_effect_t actions, MissionPhaseHandlers handlers );
void clear_staged_mission_actions();
generic_factory<start_location> &start_location_registry();
std::vector<StartLocationSnapshotEntry> start_location_snapshot();
generic_factory<sub_body_part_type> &sub_body_part_registry();
void refresh_sub_body_part_similarity_cache();

generic_factory<ter_furn_transform> &ter_furn_transform_registry();
generic_factory<ter_t> &terrain_registry();
generic_factory<quality> &tool_quality_registry();
generic_factory<trap> &trap_registry();

const VehiclePalette *vehicle_color_palette_registry_find( const vpalette_id &id );
void vehicle_color_palette_registry_set( const VehiclePalette &value );
void vehicle_color_palette_registry_erase( const vpalette_id &id );
const VehicleGroup *vehicle_group_registry_find( const std::string &id );
void vehicle_group_registry_set( const std::string &id, const VehicleGroup &value );
void vehicle_group_registry_erase( const std::string &id );
std::vector<std::pair<std::string, int>> vehicle_group_weighted_entries( const vgroup_id &id );
int vehicle_part_category_priority( const vpart_category &category );
const vpart_category *vehicle_part_category_registry_find( const std::string &id );
void vehicle_part_category_registry_set( const vpart_category &value );
void vehicle_part_category_registry_erase( const std::string &id );
void vehicle_part_category_registry_finalize();
generic_factory<vpart_location> &vehicle_part_location_registry();
void insert_platform_vpart_migration( const PlatformMigrationData &value );
void erase_platform_vpart_migration( const PlatformMigrationData &value );
std::vector<std::pair<std::string, std::string>> vehicle_part_migration_snapshot();
generic_factory<vpart_info> &vehicle_part_registry();
const VehiclePlacement *vehicle_placement_registry_find( const std::string &id );
void vehicle_placement_registry_set( const std::string &id, const VehiclePlacement &value );
void vehicle_placement_registry_erase( const std::string &id );
generic_factory<vehicle_prototype> &vehicle_prototype_registry();
const VehicleSpawn *vehicle_spawn_registry_find( const std::string &id );
void vehicle_spawn_registry_set( const std::string &id, const VehicleSpawn &value );
void vehicle_spawn_registry_erase( const std::string &id );

generic_factory<vitamin> &vitamin_registry();
generic_factory<weakpoints> &weakpoint_set_registry();
generic_factory<weapon_category> &weapon_category_registry();
generic_factory<weather_generator> &weather_generator_registry();
generic_factory<weather_type> &weather_type_registry();
generic_factory<wound_fix> &wound_fix_registry();
generic_factory<wound_type> &wound_type_registry();
void refresh_wound_fix_links();
generic_factory<zone_type> &zone_type_registry();

} // namespace ccb::domains::registries

#endif // CATA_SRC_SIM_SCRIPTING_DOMAIN_CONTENT_REGISTRIES_WORLD_H
