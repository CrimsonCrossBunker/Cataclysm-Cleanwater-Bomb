#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/achievement.h"
#include "activities/activity_type.h"
#include "domains/items/ammo.h"
#include "domains/systems/event_statistics.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/items/item_action.h"
#include "domains/items/item_category.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "domains/systems/event_statistics_split_internal.h"
#include "domains/creatures/mongroup.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/overmap_worldgen.h"
#include "sim/scripting/domain_content_registries.h"

namespace cata::lua_platform::detail
{

namespace
{

ccb::domains::registries::PlatformMigrationData to_domain_migration(
    const platform_migration_data &value )
{
    return ccb::domains::registries::PlatformMigrationData{
        value.kind, value.from_id, value.to_id, value.registered
    };
}

ccb::domains::registries::PlatformBlacklistData to_domain_blacklist(
    const platform_blacklist_data &value )
{
    return ccb::domains::registries::PlatformBlacklistData{
        value.kind, value.whitelist, value.entries, value.registered,
        value.exclusive, value.categories, value.species
    };
}

ccb::domains::registries::EventSourceNativeDefinition to_domain_event_source(
    const event_source_native_definition &value )
{
    return ccb::domains::registries::EventSourceNativeDefinition{ value.kind, value.id };
}

ccb::domains::registries::EventTransformationNativeDefinition to_domain_event_transformation(
    const event_transformation_native_definition &value )
{
    ccb::domains::registries::EventTransformationNativeDefinition out;
    out.id = value.id;
    out.source = to_domain_event_source( value.source );
    out.new_fields.reserve( value.new_fields.size() );
    for( const event_new_field_native_definition &nf : value.new_fields ) {
        out.new_fields.push_back( ccb::domains::registries::EventNewFieldNativeDefinition{
            nf.field, nf.transformation, nf.input_field
        } );
    }
    out.constraints.reserve( value.constraints.size() );
    for( const event_value_constraint_native_definition &vc : value.constraints ) {
        out.constraints.push_back( ccb::domains::registries::EventValueConstraintNativeDefinition{
            vc.field, vc.kind, vc.value_type, vc.values, vc.statistic
        } );
    }
    out.drop_fields = value.drop_fields;
    return out;
}

ccb::domains::registries::EventStatisticNativeDefinition to_domain_event_statistic(
    const event_statistic_native_definition &value )
{
    return ccb::domains::registries::EventStatisticNativeDefinition{
        value.id, value.statistic_type, to_domain_event_source( value.source ),
        value.field, value.description, value.description_plural
    };
}

} // namespace

struct event_transformation_snapshot {
    std::shared_ptr<ccb::domains::registries::EventTransformationSnapshot> domain_snapshot;
};

struct event_statistic_snapshot {
    std::shared_ptr<ccb::domains::registries::EventStatisticSnapshot> domain_snapshot;
};

generic_factory<achievement> &achievement_registry() { return ccb::domains::registries::achievement_registry(); }
void insert_platform_achievement( const platform_achievement_data &source )
{
    ccb::domains::registries::insert_platform_achievement(
        ccb::domains::registries::PlatformAchievementData{
            source.id, source.name, source.description, source.is_conduct, source.hidden_by
        } );
}

void erase_platform_achievement( const std::string &id ) { ccb::domains::registries::erase_platform_achievement( id ); }
void finalize_platform_achievements()
{
    ccb::domains::registries::finalize_platform_achievements();
}

bool platform_achievement_is_valid( const std::string &id ) { return ccb::domains::registries::platform_achievement_is_valid( id ); }
std::optional<activity_type> activity_type_registry_get( const activity_id &id )
{
    return ccb::domains::registries::activity_type_registry_get( id );
}

void activity_type_registry_set( const activity_type &value ) { ccb::domains::registries::activity_type_registry_set( value ); }
void activity_type_registry_erase( const activity_id &id )
{
    ccb::domains::registries::activity_type_registry_erase( id );
}

generic_factory<add_type> &addiction_type_registry() { return ccb::domains::registries::addiction_type_registry(); }
std::vector<std::pair<ammotype, ammunition_type>> ammunition_type_registry_snapshot()
{
    return ccb::domains::registries::ammunition_type_registry_snapshot();
}

generic_factory<anatomy> &anatomy_registry() { return ccb::domains::registries::anatomy_registry(); }
void append_dream( const dream &value )
{
    ccb::domains::registries::append_dream( value );
}

std::size_t dream_count() { return ccb::domains::registries::dream_count(); }
void truncate_dreams( const std::size_t count )
{
    ccb::domains::registries::truncate_dreams( count );
}

void append_platform_monster_adjustment( const std::string &species,
        const std::string &stat,
        const double stat_adjust,
        const std::string &flag,
        const bool flag_val,
        const std::string &special )
{
    ccb::domains::registries::append_platform_monster_adjustment(
        species, stat, stat_adjust, flag, flag_val, special );
}

std::size_t platform_monster_adjustment_count() { return ccb::domains::registries::platform_monster_adjustment_count(); }
void truncate_platform_monster_adjustments( const std::size_t count )
{
    ccb::domains::registries::truncate_platform_monster_adjustments( count );
}

generic_factory<ascii_art> &ascii_art_registry() { return ccb::domains::registries::ascii_art_registry(); }
generic_factory<attack_vector> &attack_vector_registry()
{
    return ccb::domains::registries::attack_vector_registry();
}

void refresh_attack_vector_registry() { ccb::domains::registries::refresh_attack_vector_registry(); }
generic_factory<bash_damage_profile> &bash_damage_profile_registry()
{
    return ccb::domains::registries::bash_damage_profile_registry();
}

generic_factory<behavior::node_t> &behavior_registry() { return ccb::domains::registries::behavior_registry(); }
generic_factory<body_part_type> &body_part_registry()
{
    return ccb::domains::registries::body_part_registry();
}

void refresh_body_part_similarity_cache() { ccb::domains::registries::refresh_body_part_similarity_cache(); }
void refresh_body_part_wound_cache()
{
    ccb::domains::registries::refresh_body_part_wound_cache();
}

generic_factory<butchery_requirements> &butchery_requirements_registry() { return ccb::domains::registries::butchery_requirements_registry(); }
monster_filter_state capture_platform_monster_filter()
{
    ccb::domains::registries::MonsterFilterState src =
        ccb::domains::registries::capture_platform_monster_filter();
    return monster_filter_state{
        std::move( src.blocked_monsters ), std::move( src.allowed_monsters ),
        std::move( src.blocked_categories ), std::move( src.allowed_categories ),
        std::move( src.blocked_species ), std::move( src.allowed_species ),
        src.exclusive
    };
}

void restore_platform_monster_filter( monster_filter_state &&state )
{
    ccb::domains::registries::restore_platform_monster_filter(
        ccb::domains::registries::MonsterFilterState{
            std::move( state.blocked_monsters ), std::move( state.allowed_monsters ),
            std::move( state.blocked_categories ), std::move( state.allowed_categories ),
            std::move( state.blocked_species ), std::move( state.allowed_species ),
            state.exclusive
        } );
}

void insert_platform_monster_blacklist( const platform_blacklist_data &value ) { ccb::domains::registries::insert_platform_monster_blacklist( to_domain_blacklist( value ) ); }
std::vector<std::string> monster_blacklist_snapshot()
{
    return ccb::domains::registries::monster_blacklist_snapshot();
}

std::vector<std::string> monster_whitelist_snapshot() { return ccb::domains::registries::monster_whitelist_snapshot(); }
generic_factory<character_modifier> &character_modifier_registry()
{
    return ccb::domains::registries::character_modifier_registry();
}

generic_factory<city> &city_registry() { return ccb::domains::registries::city_registry(); }
generic_factory<climbing_aid> &climbing_aid_registry()
{
    return ccb::domains::registries::climbing_aid_registry();
}

void refresh_climbing_aid_registry() { ccb::domains::registries::refresh_climbing_aid_registry(); }
generic_factory<clothing_mod> &clothing_mod_registry()
{
    return ccb::domains::registries::clothing_mod_registry();
}

void refresh_clothing_mod_registry_cache() { ccb::domains::registries::refresh_clothing_mod_registry_cache(); }
const connect_group *connect_group_registry_find( const std::string &id )
{
    return ccb::domains::registries::connect_group_registry_find( id );
}

std::size_t connect_group_registry_size() { return ccb::domains::registries::connect_group_registry_size(); }
void connect_group_registry_set( const connect_group &value )
{
    ccb::domains::registries::connect_group_registry_set( value );
}

void connect_group_registry_erase( const std::string &id ) { ccb::domains::registries::connect_group_registry_erase( id ); }
generic_factory<construction_category> &construction_category_registry()
{
    return ccb::domains::registries::construction_category_registry();
}

generic_factory<construction_group> &construction_group_registry() { return ccb::domains::registries::construction_group_registry(); }
generic_factory<damage_info_order> &damage_info_order_registry()
{
    return ccb::domains::registries::damage_info_order_registry();
}

void refresh_damage_info_order_registry() { ccb::domains::registries::refresh_damage_info_order_registry(); }
generic_factory<damage_type> &damage_type_registry()
{
    return ccb::domains::registries::damage_type_registry();
}

generic_factory<dimension_world> &dimension_registry() { return ccb::domains::registries::dimension_registry(); }
generic_factory<dimension_region_layout> &dimension_region_layout_registry()
{
    return ccb::domains::registries::dimension_region_layout_registry();
}

dimension_world make_dimension_native( const dimension_native_definition &definition )
{
    return ccb::domains::registries::make_dimension_native(
        ccb::domains::registries::DimensionNativeDefinition{
            definition.id, definition.region_layout, definition.registered
        } );
}

dimension_region_layout make_dimension_region_layout_native(
    const dimension_region_layout_native_definition &definition )
{
    return ccb::domains::registries::make_dimension_region_layout_native(
        ccb::domains::registries::DimensionRegionLayoutNativeDefinition{
            definition.id, definition.generation_mode,
            definition.uniform_region, definition.registered
        } );
}

generic_factory<disease_type> &disease_type_registry() { return ccb::domains::registries::disease_type_registry(); }
std::vector<std::pair<std::string, std::string>> effect_migration_snapshot()
{
    return ccb::domains::registries::effect_migration_snapshot();
}

void insert_platform_effect_migration( const platform_migration_data &value ) { ccb::domains::registries::insert_platform_effect_migration( to_domain_migration( value ) ); }
void erase_platform_effect_migration( const platform_migration_data &value )
{
    ccb::domains::registries::erase_platform_effect_migration( to_domain_migration( value ) );
}

const effect_type *effect_type_registry_find( const std::string &id ) { return ccb::domains::registries::effect_type_registry_find( id ); }
void effect_type_registry_set( const effect_type &value )
{
    ccb::domains::registries::effect_type_registry_set( value );
}

void effect_type_registry_erase( const std::string &id ) { ccb::domains::registries::effect_type_registry_erase( id ); }
const emit *emission_registry_find( const std::string &id )
{
    return ccb::domains::registries::emission_registry_find( id );
}

void emission_registry_set( const emit &value ) { ccb::domains::registries::emission_registry_set( value ); }
void emission_registry_erase( const std::string &id )
{
    ccb::domains::registries::emission_registry_erase( id );
}

generic_factory<enchantment> &enchantment_registry() { return ccb::domains::registries::enchantment_registry(); }
generic_factory<event_statistic> &event_statistic_registry()
{
    return ccb::domains::registries::event_statistic_registry();
}

generic_factory<event_transformation> &event_transformation_registry() { return ccb::domains::registries::event_transformation_registry(); }
event_statistic make_event_statistic( const event_statistic_native_definition &definition )
{
    return ccb::domains::registries::make_event_statistic( to_domain_event_statistic( definition ) );
}

event_transformation make_event_transformation(
    const event_transformation_native_definition &definition )
{
    return ccb::domains::registries::make_event_transformation(
        to_domain_event_transformation( definition ) );
}

std::shared_ptr<event_transformation_snapshot> snapshot_event_transformation( const std::string &id )
{
    auto out = std::make_shared<event_transformation_snapshot>();
    out->domain_snapshot = ccb::domains::registries::snapshot_event_transformation( id );
    return out;
}

void register_event_transformation( const event_transformation_native_definition &definition,
                                    const std::string &owner )
{
    ccb::domains::registries::register_event_transformation(
        to_domain_event_transformation( definition ), owner );
}

void restore_event_transformation( const std::string &id,
                                   const std::shared_ptr<event_transformation_snapshot> &snapshot )
{
    ccb::domains::registries::restore_event_transformation(
        id, snapshot ? snapshot->domain_snapshot : nullptr );
}

void finalize_event_transformations() { ccb::domains::registries::finalize_event_transformations(); }
std::shared_ptr<event_statistic_snapshot> snapshot_event_statistic( const std::string &id )
{
    auto out = std::make_shared<event_statistic_snapshot>();
    out->domain_snapshot = ccb::domains::registries::snapshot_event_statistic( id );
    return out;
}

void register_event_statistic( const event_statistic_native_definition &definition,
                               const std::string &owner )
{
    ccb::domains::registries::register_event_statistic(
        to_domain_event_statistic( definition ), owner );
}

void restore_event_statistic( const std::string &id,
                              const std::shared_ptr<event_statistic_snapshot> &snapshot )
{
    ccb::domains::registries::restore_event_statistic(
        id, snapshot ? snapshot->domain_snapshot : nullptr );
}

void finalize_event_statistics() { ccb::domains::registries::finalize_event_statistics(); }
generic_factory<faction_mission> &faction_mission_registry()
{
    return ccb::domains::registries::faction_mission_registry();
}

std::vector<faction_template> &faction_template_registry() { return ccb::domains::registries::faction_template_registry(); }
generic_factory<fault> &fault_registry()
{
    return ccb::domains::registries::fault_registry();
}

generic_factory<fault_fix> &fault_fix_registry() { return ccb::domains::registries::fault_fix_registry(); }
generic_factory<fault_group> &fault_group_registry()
{
    return ccb::domains::registries::fault_group_registry();
}

std::vector<fault_snapshot_entry> fault_registry_snapshot()
{
    const std::vector<ccb::domains::registries::FaultSnapshotEntry> src =
        ccb::domains::registries::fault_registry_snapshot();
    std::vector<fault_snapshot_entry> out;
    out.reserve( src.size() );
    for( const ccb::domains::registries::FaultSnapshotEntry &e : src ) {
        out.push_back( fault_snapshot_entry{
            e.id, e.name, e.type, e.description, e.item_prefix, e.item_suffix,
            e.message, e.color, e.price_mod, e.degradation_mod, e.instant_damage,
            e.contact_area_mod, e.rolling_resistance_mod, e.vehicle_move_penalty_mod,
            e.encumb_mod_flat, e.encumb_mod_mult, e.affected_by_degradation,
            e.flags, e.fixes, e.block_faults
        } );
    }
    return out;
}

generic_factory<forest_biome_component> &forest_biome_component_registry() { return ccb::domains::registries::forest_biome_component_registry(); }
generic_factory<forest_biome_mapgen> &forest_biome_mapgen_registry()
{
    return ccb::domains::registries::forest_biome_mapgen_registry();
}

generic_factory<furn_t> &furniture_registry() { return ccb::domains::registries::furniture_registry(); }
generic_factory<gate_data> &gate_registry()
{
    return ccb::domains::registries::gate_registry();
}

generic_factory<harvest_drop_type> &harvest_drop_type_registry() { return ccb::domains::registries::harvest_drop_type_registry(); }
generic_factory<harvest_list> &harvest_list_registry()
{
    return ccb::domains::registries::harvest_list_registry();
}

void insert_platform_trait_blacklist( const std::vector<std::string> &entries ) { ccb::domains::registries::insert_platform_trait_blacklist( entries ); }
void erase_platform_trait_blacklist( const std::vector<std::string> &entries )
{
    ccb::domains::registries::erase_platform_trait_blacklist( entries );
}

void insert_platform_trait_group( const std::string &id,
                                  const std::vector<platform_trait_group_entry> &entries )
{
    std::vector<ccb::domains::registries::PlatformTraitGroupEntry> dst;
    dst.reserve( entries.size() );
    for( const platform_trait_group_entry &e : entries ) {
        dst.push_back( ccb::domains::registries::PlatformTraitGroupEntry{
            e.id, e.weight, e.group, e.variant
        } );
    }
    ccb::domains::registries::insert_platform_trait_group( id, dst );
}

void erase_platform_trait_group( const std::string &id ) { ccb::domains::registries::erase_platform_trait_group( id ); }
void insert_platform_var_migration( ccb::sim::WorldRuntime *const world,
                                    const platform_migration_data &value )
{
    ccb::domains::registries::insert_platform_var_migration( world, to_domain_migration( value ) );
}

void erase_platform_var_migration( ccb::sim::WorldRuntime *const world,
                                   const platform_migration_data &value )
{
    ccb::domains::registries::erase_platform_var_migration( world, to_domain_migration( value ) );
}

const item_action *item_action_registry_find( const item_action_id &id ) { return ccb::domains::registries::item_action_registry_find( id ); }
std::vector<std::pair<item_action_id, item_action>> item_action_registry_snapshot()
{
    return ccb::domains::registries::item_action_registry_snapshot();
}

void item_action_registry_set( const item_action &value ) { ccb::domains::registries::item_action_registry_set( value ); }
void item_action_registry_erase( const item_action_id &id )
{
    ccb::domains::registries::item_action_registry_erase( id );
}

generic_factory<item_category> &item_category_registry() { return ccb::domains::registries::item_category_registry(); }
std::vector<item_category_snapshot_entry> item_category_snapshot()
{
    const std::vector<ccb::domains::registries::ItemCategorySnapshotEntry> src =
        ccb::domains::registries::item_category_snapshot();
    std::vector<item_category_snapshot_entry> out;
    out.reserve( src.size() );
    for( const ccb::domains::registries::ItemCategorySnapshotEntry &e : src ) {
        item_category_snapshot_entry dst;
        dst.id = e.id;
        dst.header = e.header;
        dst.noun = e.noun;
        dst.sort_rank = e.sort_rank;
        dst.zone = e.zone;
        dst.spawn_rate = e.spawn_rate;
        dst.priority_zones.reserve( e.priority_zones.size() );
        for( const auto &pr : e.priority_zones ) {
            dst.priority_zones.push_back( item_category_snapshot_entry::priority_rule{
                pr.zone, pr.filthy, pr.flags
            } );
        }
        out.push_back( std::move( dst ) );
    }
    return out;
}

generic_factory<jmath_func> &jmath_func_registry() { return ccb::domains::registries::jmath_func_registry(); }
generic_factory<json_flag> &json_flag_registry()
{
    return ccb::domains::registries::json_flag_registry();
}

std::vector<json_flag_snapshot_entry> json_flag_snapshot()
{
    const std::vector<ccb::domains::registries::JsonFlagSnapshotEntry> src =
        ccb::domains::registries::json_flag_snapshot();
    std::vector<json_flag_snapshot_entry> out;
    out.reserve( src.size() );
    for( const ccb::domains::registries::JsonFlagSnapshotEntry &e : src ) {
        out.push_back( json_flag_snapshot_entry{
            e.id, e.name, e.info, e.restriction, e.item_prefix, e.item_suffix,
            e.conflicts, e.inherit, e.craft_inherit, e.requires_flag,
            e.taste_mod, mod_id( e.owner )
        } );
    }
    return out;
}

generic_factory<limb_score> &limb_score_registry() { return ccb::domains::registries::limb_score_registry(); }
generic_factory<ma_technique> &ma_technique_registry()
{
    return ccb::domains::registries::ma_technique_registry();
}

generic_factory<magic_type> &magic_type_registry() { return ccb::domains::registries::magic_type_registry(); }
generic_factory<map_extra_collection> &map_extra_collection_registry()
{
    return ccb::domains::registries::map_extra_collection_registry();
}

generic_factory<map_extra> &map_extra_registry() { return ccb::domains::registries::map_extra_registry(); }
generic_factory<martialart> &martialart_registry()
{
    return ccb::domains::registries::martialart_registry();
}

generic_factory<material_type> &material_registry() { return ccb::domains::registries::material_registry(); }
generic_factory<mission_type> &mission_type_registry()
{
    return ccb::domains::registries::mission_type_registry();
}

const mtype_special_attack *monster_attack_registry_find( const std::string &id ) { return ccb::domains::registries::monster_attack_registry_find( id ); }
void monster_attack_registry_set( const mtype_special_attack &value )
{
    ccb::domains::registries::monster_attack_registry_set( value );
}

void monster_attack_registry_erase( const std::string &id ) { ccb::domains::registries::monster_attack_registry_erase( id ); }
generic_factory<monfaction> &monster_faction_registry()
{
    return ccb::domains::registries::monster_faction_registry();
}

generic_factory<mon_flag> &monster_flag_registry() { return ccb::domains::registries::monster_flag_registry(); }
generic_factory<mtype> &monster_type_registry()
{
    return ccb::domains::registries::monster_type_registry();
}

generic_factory<mood_face> &mood_face_registry() { return ccb::domains::registries::mood_face_registry(); }
generic_factory<morale_type_data> &morale_type_registry()
{
    return ccb::domains::registries::morale_type_registry();
}

generic_factory<move_mode> &movement_mode_registry() { return ccb::domains::registries::movement_mode_registry(); }
void refresh_movement_mode_registry()
{
    ccb::domains::registries::refresh_movement_mode_registry();
}

const mutation_category_trait *mutation_category_registry_find( const std::string &id ) { return ccb::domains::registries::mutation_category_registry_find( id ); }
void mutation_category_registry_set( const mutation_category_trait &value )
{
    ccb::domains::registries::mutation_category_registry_set( value );
}

void mutation_category_registry_erase( const std::string &id ) { ccb::domains::registries::mutation_category_registry_erase( id ); }
generic_factory<mutation_branch> &mutation_registry()
{
    return ccb::domains::registries::mutation_registry();
}

void refresh_mutation_registry_cache() { ccb::domains::registries::refresh_mutation_registry_cache(); }
bool mutation_type_registry_contains( const std::string &id )
{
    return ccb::domains::registries::mutation_type_registry_contains( id );
}

void mutation_type_registry_set( const std::string &id ) { ccb::domains::registries::mutation_type_registry_set( id ); }
void mutation_type_registry_erase( const std::string &id )
{
    ccb::domains::registries::mutation_type_registry_erase( id );
}

} // namespace cata::lua_platform::detail
