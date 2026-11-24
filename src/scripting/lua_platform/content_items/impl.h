#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_IMPL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_IMPL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_items/types_catalogs.h"

namespace cata::lua_platform::items_detail
{

inline void require_valid_id( const std::string &id, const char *kind )
{
    if( id.empty() || id.find( '#' ) != std::string::npos ||
        id.find( '\0' ) != std::string::npos || id.size() > 256 ) {
        throw std::runtime_error( std::string( "invalid " ) + kind + " id '" + id + "'" );
    }
}

inline void validate_operation( const bool check_engine_state,
                                const definition_operation operation,
                                const bool exists, const std::string &id, const char *kind )
{
    if( !check_engine_state ) {
        return;
    }
    if( operation == definition_operation::add && exists ) {
        throw std::runtime_error( std::string( "add would overwrite existing " ) +
                                  kind + " '" + id + "'; use replace explicitly" );
    }
    if( operation == definition_operation::replace && !exists ) {
        throw std::runtime_error( std::string( "replace requires existing " ) +
                                  kind + " '" + id + "'" );
    }
    if( operation == definition_operation::extend && !exists ) {
        throw std::runtime_error( std::string( "extend requires existing " ) +
                                  kind + " '" + id + "'" );
    }
}

inline bool ctx_defines( const std::function<bool( std::string_view )> &predicate,
                         const std::string &id )
{
    return predicate && predicate( id );
}

} // namespace cata::lua_platform::items_detail

namespace cata::lua_platform
{

using namespace items_detail;

struct items_content_transaction::impl {
    impl( std::string owner_id, std::size_t owner_generation ) :
        owner( std::move( owner_id ) ), generation( owner_generation ),
        token( std::make_shared<owner_token>( owner_token{ owner, generation,
                handle_lifecycle::building } ) ) {}

    std::string owner;
    std::size_t generation = 0;
    std::shared_ptr<owner_token> token;
    std::vector<plant_lifecycle_registration> plant_lifecycles;
    std::vector<tool_quality_registration> tool_qualities;
    std::vector<skill_display_registration> skill_displays;
    std::vector<skill_registration> skills;
    std::vector<vitamin_registration> vitamins;
    std::vector<json_flag_registration> json_flags;
    std::vector<math_function_registration> math_functions;
    std::vector<material_registration> materials;
    std::vector<std::shared_ptr<item_migration_definition_data>> item_migrations;
    std::vector<std::pair<itype_id, std::optional<std::vector<migration>>>> item_migration_undo;
    std::vector<damage_type_registration> damage_types;
    std::vector<ammunition_type_registration> ammunition_types;
    std::vector<item_category_registration> item_categories;
    std::vector<crafting_category_registration> crafting_categories;
    std::vector<proficiency_category_registration> proficiency_categories;
    std::vector<proficiency_registration> proficiencies;
    std::vector<weapon_category_registration> weapon_categories;
    std::vector<requirement_registration> requirements;
    std::vector<recipe_group_registration> recipe_groups;
    std::vector<scent_type_registration> scent_types;
    std::vector<butchery_requirement_registration> butchery_requirement_entries;
    std::vector<item_action_registration> item_actions;
    std::vector<item_group_registration> item_groups;
    std::vector<ammo_effect_registration> ammo_effects;
    std::vector<item_registration> items;
    std::vector<recipe_registration> recipes;

    std::vector<std::pair<quality_id, std::optional<quality>>> tool_quality_undo;
    std::vector<std::pair<skill_displayType_id, std::optional<SkillDisplayType>>>
    skill_display_undo;
    std::vector<std::pair<skill_id, std::optional<Skill>>> skill_undo;
    std::vector<std::pair<vitamin_id, std::optional<vitamin>>> vitamin_undo;
    std::vector<std::pair<flag_id, std::optional<json_flag>>> json_flag_undo;
    std::vector<std::pair<jmath_func_id, std::optional<jmath_func>>> math_function_undo;
    std::vector<std::pair<damage_type_id, std::optional<damage_type>>> damage_type_undo;
    std::vector<std::pair<material_id, std::optional<material_type>>> material_undo;
    std::vector<std::pair<ammotype, std::optional<ammunition_type>>> ammunition_type_undo;
    std::vector<std::tuple<item_category_id, std::optional<item_category>, float>>
    item_category_undo;
    std::vector<std::pair<crafting_category_id, std::optional<crafting_category>>>
    crafting_category_undo;
    std::vector<std::pair<proficiency_category_id, std::optional<proficiency_category>>>
    proficiency_category_undo;
    std::vector<std::pair<proficiency_id, std::optional<proficiency>>> proficiency_undo;
    std::vector<std::pair<weapon_category_id, std::optional<weapon_category>>>
    weapon_category_undo;
    std::vector<std::pair<requirement_id, std::optional<requirement_data>>> requirement_undo;
    std::vector<std::pair<std::string,
        std::optional<detail::recipe_group_native_definition>>> recipe_group_undo;
    std::vector<std::pair<scenttype_id, std::optional<scent_type>>> scent_type_undo;
    std::vector<std::pair<string_id<butchery_requirements>,
        std::optional<butchery_requirements>>> butchery_requirements_undo;
    std::vector<std::pair<std::string, std::optional<item_action>>> item_action_undo;
    std::vector<std::pair<item_group_id, std::unique_ptr<Item_spawn_data>>> item_group_undo;
    std::vector<std::pair<item_group_id, std::size_t>> item_group_extension_undo;
    std::vector<std::pair<ammo_effect_str_id, std::optional<ammo_effect>>> ammo_effect_undo;
    std::vector<std::pair<itype_id, std::optional<itype>>> item_undo;
    std::vector<std::pair<std::string, std::optional<itype>>> item_abstract_undo;
    std::vector<std::pair<recipe_id, std::optional<recipe>>> recipe_undo;
    std::vector<std::pair<recipe_id, std::optional<recipe>>> uncraft_undo;
    std::vector<std::pair<requirement_id, std::optional<requirement_data>>> recipe_requirement_undo;

    std::unordered_map<const void *, std::function<bool( const sol::object &, definition_operation )>>
    mt_dispatch;

    mutable bool finalization_validated = false;
    items_content_apply_phase next_apply_phase = items_content_apply_phase::foundations;
    // A phase is considered applied only after all of its native writes have
    // completed.  Keeping this separate from `next_apply_phase` lets a
    // failed phase be rolled back without disturbing the strict phase order.
    int applied_phase_count = 0;
    bool requirement_changes = false;

    struct validation_state {
        std::set<std::string> tool_quality_ids;
        std::set<std::string> skill_display_ids;
        std::set<std::string> skill_ids;
        std::set<std::string> vitamin_ids;
        std::set<std::string> json_flag_ids;
        std::set<std::string> math_function_ids;
        std::set<std::string> damage_type_ids;
        std::set<std::string> declared_item_ids;
        std::set<std::string> item_migration_ids;
        std::set<std::string> declared_recipe_ids;
        std::set<std::string> material_ids;
        std::set<std::string> proficiency_category_ids;
        std::set<std::string> proficiency_ids;
        std::set<std::string> weapon_category_ids;
        std::set<std::string> item_category_ids;
        std::set<std::string> crafting_category_ids;
        std::set<std::string> ammunition_type_ids;
        std::set<std::string> requirement_ids;
        std::set<std::string> exclusive_requirement_ids;
        std::set<std::string> recipe_group_ids;
        std::set<std::string> scent_type_ids;
        std::set<std::string> butchery_requirement_ids;
        std::set<std::string> item_action_ids;
        std::set<std::string> item_group_ids;
        std::set<std::string> ammo_effect_ids;
    };

    void validate_foundations( const runtime &owner_runtime, bool check_engine_state,
                               const items_content_validation_context &context,
                               validation_state &state ) const;
    void validate_groups_and_ammo( const runtime &owner_runtime, bool check_engine_state,
                                   const items_content_validation_context &context,
                                   validation_state &state ) const;
    void validate_items( const runtime &owner_runtime, bool check_engine_state,
                         const items_content_validation_context &context,
                         validation_state &state ) const;
    void validate_recipes( const runtime &owner_runtime, bool check_engine_state,
                           const items_content_validation_context &context,
                           validation_state &state ) const;

    void apply_foundations();
    void apply_materials();
    void apply_catalogs();
    void apply_ammunition_effects();
    void apply_metadata();
    void apply_item_groups();
    void apply_requirements();
    void apply_recipe_groups();
    void apply_definitions();
    void apply_item_core_fields( const item_registration &entry, const itype_id &id,
                                 itype &native ) const;
    void apply_item_actions( const item_definition_data &definition, itype &native ) const;
    void apply_recipes();

    void append_fingerprint_catalogs( items_content_fingerprint_phase phase,
                                      std::uint64_t &state ) const;
    void append_fingerprint_definitions( std::uint64_t &state ) const;
    void append_fingerprint_recipes( std::uint64_t &state ) const;

    bool applied = false;
};

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_IMPL_H
