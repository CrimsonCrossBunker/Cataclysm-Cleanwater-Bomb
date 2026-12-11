#pragma once
#ifndef CATA_SRC_SIM_SCRIPTING_DOMAIN_CONTENT_REGISTRIES_A_H
#define CATA_SRC_SIM_SCRIPTING_DOMAIN_CONTENT_REGISTRIES_A_H

// IWYU pragma: private, include "sim/scripting/domain_content_registries.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

template<typename T>
class generic_factory;
template<typename T>
class string_id;

class achievement;
class activity_type;
class ammunition_type;
class anatomy;
class ascii_art;
class bash_damage_profile;
class butchery_requirements;
class climbing_aid;
class dimension_region_layout;
class dimension_world;
class disease_type;
class effect_type;
class emit;
class enchantment;
class event_statistic;
class event_transformation;
class faction_mission;
class faction_template;
class fault;
class fault_fix;
class fault_group;
class harvest_drop_type;
class harvest_list;
class item_action;
class item_category;
class json_flag;
class ma_technique;
class magic_type;
class map_extra;
struct map_extra_collection;
class martialart;
class material_type;
class monfaction;
class mood_face;
class morale_type_data;
class move_mode;

struct add_type;
struct attack_vector;
struct body_part_type;
struct character_modifier;
struct city;
struct clothing_mod;
struct connect_group;
struct construction_category;
struct construction_group;
struct damage_info_order;
struct damage_type;
struct dream;
struct forest_biome_component;
struct forest_biome_mapgen;
struct furn_t;
struct gate_data;
struct jmath_func;
struct limb_score;
struct mission_type;
struct mon_flag;
struct mtype;
struct mtype_special_attack;
struct mutation_branch;
struct mutation_category_trait;

namespace behavior
{
class node_t;
} // namespace behavior

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

using activity_id = string_id<activity_type>;
using ammotype = string_id<ammunition_type>;
using item_action_id = std::string;

namespace ccb::domains::registries
{

struct PlatformBlacklistData;
struct PlatformMigrationData;

struct PlatformAchievementData {
    std::string id;
    std::string name;
    std::string description;
    bool is_conduct = false;
    std::vector<std::string> hidden_by;
};

struct PlatformTraitGroupEntry {
    std::string id;
    std::int64_t weight = 100;
    bool group = false;
    std::string variant;
};

struct EventSourceNativeDefinition {
    std::string kind;
    std::string id;
};

struct EventNewFieldNativeDefinition {
    std::string field;
    std::string transformation;
    std::string input_field;
};

struct EventValueConstraintNativeDefinition {
    std::string field;
    std::string kind;
    std::string value_type;
    std::vector<std::string> values;
    std::string statistic;
};

struct EventTransformationNativeDefinition {
    std::string id;
    EventSourceNativeDefinition source;
    std::vector<EventNewFieldNativeDefinition> new_fields;
    std::vector<EventValueConstraintNativeDefinition> constraints;
    std::vector<std::string> drop_fields;
};

struct EventStatisticNativeDefinition {
    std::string id;
    std::string statistic_type;
    EventSourceNativeDefinition source;
    std::string field;
    std::string description;
    std::string description_plural;
};

struct EventTransformationSnapshot;
struct EventStatisticSnapshot;

struct DimensionNativeDefinition {
    std::string id;
    std::string region_layout;
    bool registered = false;
};

struct DimensionRegionLayoutNativeDefinition {
    std::string id;
    std::string generation_mode = "UNIFORM";
    std::string uniform_region;
    bool registered = false;
};

struct MonsterFilterState {
    std::set<std::string> blocked_monsters;
    std::set<std::string> allowed_monsters;
    std::set<std::string> blocked_categories;
    std::set<std::string> allowed_categories;
    std::set<std::string> blocked_species;
    std::set<std::string> allowed_species;
    bool exclusive = false;
};

struct FaultSnapshotEntry {
    std::string id;
    std::string name;
    std::string type;
    std::string description;
    std::string item_prefix;
    std::string item_suffix;
    std::string message;
    std::string color;
    double price_mod = 1.0;
    int degradation_mod = 0;
    int instant_damage = 0;
    float contact_area_mod = 1.f;
    float rolling_resistance_mod = 1.f;
    int vehicle_move_penalty_mod = 1;
    double encumb_mod_flat = 0.0;
    float encumb_mod_mult = 1.f;
    bool affected_by_degradation = false;
    std::vector<std::string> flags;
    std::vector<std::string> fixes;
    std::vector<std::string> block_faults;
};

struct JsonFlagSnapshotEntry {
    std::string id;
    std::string name;
    std::string info;
    std::string restriction;
    std::string item_prefix;
    std::string item_suffix;
    std::vector<std::string> conflicts;
    bool inherit = true;
    bool craft_inherit = false;
    std::string requires_flag;
    int taste_mod = 0;
    std::string owner;
};

struct ItemCategorySnapshotEntry {
    std::string id;
    std::string header;
    std::string noun;
    int sort_rank = 0;
    std::string zone;
    struct priority_rule {
        std::string zone;
        bool filthy = false;
        std::vector<std::string> flags;
    };
    std::vector<priority_rule> priority_zones;
    float spawn_rate = 1.0F;
};

generic_factory<achievement> &achievement_registry();
void insert_platform_achievement( const PlatformAchievementData &source );
void erase_platform_achievement( const std::string &id );
void finalize_platform_achievements();
bool platform_achievement_is_valid( const std::string &id );

std::optional<activity_type> activity_type_registry_get( const activity_id &id );
void activity_type_registry_set( const activity_type &value );
void activity_type_registry_erase( const activity_id &id );

generic_factory<add_type> &addiction_type_registry();
std::vector<std::pair<ammotype, ammunition_type>> ammunition_type_registry_snapshot();
generic_factory<anatomy> &anatomy_registry();
void append_dream( const dream &value );
std::size_t dream_count();
void truncate_dreams( std::size_t count );
void append_platform_monster_adjustment( const std::string &species,
        const std::string &stat,
        double stat_adjust,
        const std::string &flag,
        bool flag_val,
        const std::string &special );
std::size_t platform_monster_adjustment_count();
void truncate_platform_monster_adjustments( std::size_t count );
generic_factory<ascii_art> &ascii_art_registry();
generic_factory<attack_vector> &attack_vector_registry();
void refresh_attack_vector_registry();
generic_factory<bash_damage_profile> &bash_damage_profile_registry();
generic_factory<behavior::node_t> &behavior_registry();
generic_factory<body_part_type> &body_part_registry();
void refresh_body_part_similarity_cache();
void refresh_body_part_wound_cache();
generic_factory<butchery_requirements> &butchery_requirements_registry();

MonsterFilterState capture_platform_monster_filter();
void restore_platform_monster_filter( MonsterFilterState &&state );
void insert_platform_monster_blacklist( const PlatformBlacklistData &value );
std::vector<std::string> monster_blacklist_snapshot();
std::vector<std::string> monster_whitelist_snapshot();

generic_factory<character_modifier> &character_modifier_registry();
generic_factory<city> &city_registry();
generic_factory<climbing_aid> &climbing_aid_registry();
void refresh_climbing_aid_registry();
generic_factory<clothing_mod> &clothing_mod_registry();
void refresh_clothing_mod_registry_cache();

const connect_group *connect_group_registry_find( const std::string &id );
std::size_t connect_group_registry_size();
void connect_group_registry_set( const connect_group &value );
void connect_group_registry_erase( const std::string &id );

generic_factory<construction_category> &construction_category_registry();
generic_factory<construction_group> &construction_group_registry();
generic_factory<damage_info_order> &damage_info_order_registry();
void refresh_damage_info_order_registry();
generic_factory<damage_type> &damage_type_registry();

generic_factory<dimension_world> &dimension_registry();
generic_factory<dimension_region_layout> &dimension_region_layout_registry();
dimension_world make_dimension_native( const DimensionNativeDefinition &definition );
dimension_region_layout make_dimension_region_layout_native(
    const DimensionRegionLayoutNativeDefinition &definition );

generic_factory<disease_type> &disease_type_registry();
std::vector<std::pair<std::string, std::string>> effect_migration_snapshot();
void insert_platform_effect_migration( const PlatformMigrationData &value );
void erase_platform_effect_migration( const PlatformMigrationData &value );
const effect_type *effect_type_registry_find( const std::string &id );
void effect_type_registry_set( const effect_type &value );
void effect_type_registry_erase( const std::string &id );

const emit *emission_registry_find( const std::string &id );
void emission_registry_set( const emit &value );
void emission_registry_erase( const std::string &id );
generic_factory<enchantment> &enchantment_registry();

generic_factory<event_statistic> &event_statistic_registry();
generic_factory<event_transformation> &event_transformation_registry();
event_statistic make_event_statistic( const EventStatisticNativeDefinition &definition );
event_transformation make_event_transformation( const EventTransformationNativeDefinition
        &definition );
std::shared_ptr<EventTransformationSnapshot> snapshot_event_transformation( const std::string &id );
void register_event_transformation( const EventTransformationNativeDefinition &definition,
                                    const std::string &owner );
void restore_event_transformation( const std::string &id,
                                   const std::shared_ptr<EventTransformationSnapshot> &snapshot );
void finalize_event_transformations();
std::shared_ptr<EventStatisticSnapshot> snapshot_event_statistic( const std::string &id );
void register_event_statistic( const EventStatisticNativeDefinition &definition,
                               const std::string &owner );
void restore_event_statistic( const std::string &id,
                              const std::shared_ptr<EventStatisticSnapshot> &snapshot );
void finalize_event_statistics();

generic_factory<faction_mission> &faction_mission_registry();
std::vector<faction_template> &faction_template_registry();
generic_factory<fault> &fault_registry();
generic_factory<fault_fix> &fault_fix_registry();
generic_factory<fault_group> &fault_group_registry();
std::vector<FaultSnapshotEntry> fault_registry_snapshot();

generic_factory<forest_biome_component> &forest_biome_component_registry();
generic_factory<forest_biome_mapgen> &forest_biome_mapgen_registry();
generic_factory<furn_t> &furniture_registry();
generic_factory<gate_data> &gate_registry();
generic_factory<harvest_drop_type> &harvest_drop_type_registry();
generic_factory<harvest_list> &harvest_list_registry();

void insert_platform_trait_blacklist( const std::vector<std::string> &entries );
void erase_platform_trait_blacklist( const std::vector<std::string> &entries );
void insert_platform_trait_group( const std::string &id,
                                  const std::vector<PlatformTraitGroupEntry> &entries );
void erase_platform_trait_group( const std::string &id );
void insert_platform_var_migration( ccb::sim::WorldRuntime *world,
                                    const PlatformMigrationData &value );
void erase_platform_var_migration( ccb::sim::WorldRuntime *world,
                                   const PlatformMigrationData &value );

const item_action *item_action_registry_find( const item_action_id &id );
std::vector<std::pair<item_action_id, item_action>> item_action_registry_snapshot();
void item_action_registry_set( const item_action &value );
void item_action_registry_erase( const item_action_id &id );
generic_factory<item_category> &item_category_registry();
std::vector<ItemCategorySnapshotEntry> item_category_snapshot();

generic_factory<jmath_func> &jmath_func_registry();
generic_factory<json_flag> &json_flag_registry();
std::vector<JsonFlagSnapshotEntry> json_flag_snapshot();
generic_factory<limb_score> &limb_score_registry();
generic_factory<ma_technique> &ma_technique_registry();
generic_factory<magic_type> &magic_type_registry();
generic_factory<map_extra_collection> &map_extra_collection_registry();
generic_factory<map_extra> &map_extra_registry();
generic_factory<martialart> &martialart_registry();
generic_factory<material_type> &material_registry();
generic_factory<mission_type> &mission_type_registry();

const mtype_special_attack *monster_attack_registry_find( const std::string &id );
void monster_attack_registry_set( const mtype_special_attack &value );
void monster_attack_registry_erase( const std::string &id );
generic_factory<monfaction> &monster_faction_registry();
generic_factory<mon_flag> &monster_flag_registry();
generic_factory<mtype> &monster_type_registry();

generic_factory<mood_face> &mood_face_registry();
generic_factory<morale_type_data> &morale_type_registry();
generic_factory<move_mode> &movement_mode_registry();
void refresh_movement_mode_registry();

const mutation_category_trait *mutation_category_registry_find( const std::string &id );
void mutation_category_registry_set( const mutation_category_trait &value );
void mutation_category_registry_erase( const std::string &id );
generic_factory<mutation_branch> &mutation_registry();
void refresh_mutation_registry_cache();
bool mutation_type_registry_contains( const std::string &id );
void mutation_type_registry_set( const std::string &id );
void mutation_type_registry_erase( const std::string &id );

} // namespace ccb::domains::registries

#endif // CATA_SRC_SIM_SCRIPTING_DOMAIN_CONTENT_REGISTRIES_A_H
