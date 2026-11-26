#include "lua_platform_content_items.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_items_ext/content_items_ext_internal.h"

namespace cata::lua_platform::items_detail
{

using i64 = std::int64_t;
using cstr = const std::string &;
using ctbl = const sol::table &;
using cobj = const sol::object &;
using otbl = const sol::optional<sol::table> &;
using obln = const sol::optional<bool> &;
using ostr = const sol::optional<std::string> &;
using odbl = const sol::optional<double> &;
using oi64 = const sol::optional<std::int64_t> &;
using oobj = const sol::optional<sol::object> &;

#define CI_0( M, FN ) self_t &M() { FN( token, *definition ); return *this; }
#define CI_1( M, FN, A1 ) self_t &M( A1 a1 ) { FN( token, *definition, a1 ); return *this; }
#define CI_2( M, FN, A1, A2 ) self_t &M( A1 a1, A2 a2 ) { FN( token, *definition, a1, a2 ); return *this; }
#define CI_3( M, FN, A1, A2, A3 ) self_t &M( A1 a1, A2 a2, A3 a3 ) { FN( token, *definition, a1, a2, a3 ); return *this; }
#define CI_4( M, FN, A1, A2, A3, A4 ) self_t &M( A1 a1, A2 a2, A3 a3, A4 a4 ) { FN( token, *definition, a1, a2, a3, a4 ); return *this; }
#define CI_5( M, FN, A1, A2, A3, A4, A5 ) self_t &M( A1 a1, A2 a2, A3 a3, A4 a4, A5 a5 ) { FN( token, *definition, a1, a2, a3, a4, a5 ); return *this; }
#define CI_6( M, FN, A1, A2, A3, A4, A5, A6 ) self_t &M( A1 a1, A2 a2, A3 a3, A4 a4, A5 a5, A6 a6 ) { FN( token, *definition, a1, a2, a3, a4, a5, a6 ); return *this; }
#define CI_ID( K ) std::string id() const { return read_handle_id( token, *definition, K ); }
#define CI_H1( H, M, FN, A1 ) H &M( A1 a1 ) { FN( token, *definition, a1 ); return *this; }
#define CI_H2( H, M, FN, A1, A2 ) H &M( A1 a1, A2 a2 ) { FN( token, *definition, a1, a2 ); return *this; }
#define CI_H3( H, M, FN, A1, A2, A3 ) H &M( A1 a1, A2 a2, A3 a3 ) { FN( token, *definition, a1, a2, a3 ); return *this; }
#define CI_H4( H, M, FN, A1, A2, A3, A4 ) H &M( A1 a1, A2 a2, A3 a3, A4 a4 ) { FN( token, *definition, a1, a2, a3, a4 ); return *this; }

struct item_definition_handle {
    std::shared_ptr<item_definition_data> definition;
    std::shared_ptr<owner_token> token;
    using self_t = item_definition_handle;
    CI_1( mass, item_mass, i64 )
    CI_1( mass_milligrams, item_mass_milligrams, i64 )
    CI_1( volume, item_volume, i64 )
    CI_1( price, item_price, i64 )
    CI_1( price_postapoc, item_price_postapoc, i64 )
    CI_2( melee, item_melee, cstr, double )
    CI_1( throwing_damage, item_throwing_damage, ctbl )
    CI_1( throw_correction, item_throw_correction, otbl )
    CI_1( adjust_measurements, item_adjust_measurements, ctbl )
    CI_1( adjust_melee_damage, item_adjust_melee_damage, ctbl )
    CI_2( magazine_ammo, item_magazine_ammo, cstr, i64 )
    CI_1( magazine_capacity, item_magazine_capacity, i64 )
    CI_2( material, item_material, cstr, i64 )
    CI_2( replace_material, item_replace_material, cstr, cstr )
    CI_2( fault, item_fault, cstr, i64 )
    CI_2( fault_group, item_fault_group, cstr, ctbl )
    CI_1( mounted_charge, item_mounted_charge, ctbl )
    CI_0( clear_mounted_charge, item_clear_mounted_charge )
    CI_3( quality, item_quality, cstr, i64, odbl )
    CI_2( adjust_quality, item_adjust_quality, cstr, i64 )
    CI_1( flag, item_flag, cstr )
    CI_0( clear_flags, item_clear_flags )
    CI_0( clear_melee_damage, item_clear_melee_damage )
    CI_1( variants, item_variants, ctbl )
    CI_1( conditional_names, item_conditional_names, ctbl )
    CI_1( ammunition, item_ammunition, ctbl )
    CI_1( comestible, item_comestible, ctbl )
    CI_2( vitamin, item_vitamin, cstr, i64 )
    CI_1( book, item_book, ctbl )
    CI_1( tool, item_tool, otbl )
    CI_1( armor, item_armor, otbl )
    CI_1( armor_portion, item_armor_portion, ctbl )
    CI_1( magazine_well, item_magazine_well, ctbl )
    CI_1( container_pocket, item_container_pocket, ctbl )
    CI_1( magazine_pocket, item_magazine_pocket, ctbl )
    CI_1( file_storage_pocket, item_file_storage_pocket, ctbl )
    CI_1( deploy_furniture, item_deploy_furniture, cstr )
    CI_1( deploy_appliance, item_deploy_appliance, cstr )
    CI_1( reveal_map, item_reveal_map, ctbl )
    CI_1( native_use, item_native_use, cstr )
    CI_1( capture_creature, item_capture_creature, cstr )
    CI_1( link_cable, item_link_cable, ctbl )
    CI_1( deploy_monster, item_deploy_monster, ctbl )
    CI_1( firestarter, item_firestarter, ctbl )
    CI_1( place_trap, item_place_trap, ctbl )
    CI_1( message_on_use, item_message_on_use, ctbl )
    CI_1( heal, item_heal, ctbl )
    CI_1( cast_spell, item_cast_spell, ctbl )
    CI_1( cast_spell_on_expiry, item_cast_spell_on_expiry, ctbl )
    CI_0( play_instrument, item_play_instrument )
    CI_1( assemble_ammo_belt, item_assemble_ammo_belt, cstr )
    CI_1( transform_on_use, item_transform_on_use, ctbl )
    CI_1( transform_into, item_transform_into, ctbl )
    CI_1( activate_effects, item_activate_effects, ctbl )
    CI_2( ammo_pocket, item_ammo_pocket, cstr, i64 )
    CI_1( passive_enchantment, item_passive_enchantment, cstr )
    CI_1( teach_spells, item_teach_spells, ctbl )
    CI_0( martial_arts_manual, item_martial_arts_manual )
    CI_0( clear_use_actions, item_clear_use_actions )
    CI_4( on_use, item_on_use, cstr, oobj, oobj, otbl )
    CI_1( on_consume, item_on_consume, cstr )
    CI_0( clear_tick_actions, item_clear_tick_actions )
    CI_1( native_on_tick, item_native_on_tick, cstr )
    CI_1( native_on_expiry, item_native_on_expiry, cstr )
    CI_1( transform_on_tick, item_transform_on_tick, ctbl )
    CI_1( sound_on_tick, item_sound_on_tick, ctbl )
    CI_1( music_on_tick, item_music_on_tick, ctbl )
    CI_1( on_tick, item_on_tick, cstr )
    CI_ID( "item" )
};
struct recipe_definition_handle {
    std::shared_ptr<recipe_definition_data> definition;
    std::shared_ptr<owner_token> token;
    using self_t = recipe_definition_handle;
    CI_1( duration, recipe_duration, i64 )
    CI_1( result_charges, recipe_result_charges, i64 )
    CI_4( component, recipe_component, cstr, i64, obln, obln )
    CI_1( component_any, recipe_component_any, ctbl )
    CI_3( tool, recipe_tool, cstr, i64, obln )
    CI_3( tool_charges, recipe_tool_charges, cstr, i64, obln )
    CI_1( tool_any, recipe_tool_any, ctbl )
    CI_3( quality, recipe_quality, cstr, i64, i64 )
    CI_1( quality_any, recipe_quality_any, ctbl )
    CI_2( learn_by_disassembly, recipe_learn_by_disassembly, cstr, i64 )
    CI_2( requires_skill, recipe_requires_skill, cstr, i64 )
    CI_2( requires_stat, recipe_requires_stat, cstr, i64 )
    CI_2( requirement, recipe_requirement, cstr, i64 )
    CI_2( proficiency, recipe_proficiency, cstr, otbl )
    CI_3( book, recipe_book, cstr, oi64, otbl )
    CI_2( learn_automatically, recipe_learn_automatically, cstr, i64 )
    CI_2( batch_discount, recipe_batch_discount_set, double, i64 )
    CI_2( batch_setup, recipe_batch_setup_set, i64, oi64 )
    CI_1( step, recipe_step, ctbl )
    CI_1( camp_blueprint, recipe_camp_blueprint, ctbl )
    CI_2( byproduct, recipe_byproduct, cstr, i64 )
    CI_1( byproducts_from_group, recipe_byproducts_from_group, cstr )
    CI_1( remove_result_flag, recipe_remove_result_flag, cstr )
    CI_1( on_complete, recipe_on_complete, cstr )
    CI_ID( "recipe" )
};
struct plant_lifecycle_definition_handle {
    std::shared_ptr<plant_lifecycle_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_H2( plant_lifecycle_definition_handle, on, plant_lifecycle_on, cstr, cstr )
    CI_ID( "plant lifecycle" )
};
struct nested_recipe_category_definition_handle {
    std::shared_ptr<recipe_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_H2( nested_recipe_category_definition_handle, recipe, nested_recipe_category_recipe,
           cstr, obln )
    CI_H2( nested_recipe_category_definition_handle, requires_skill,
           nested_recipe_category_requires_skill, cstr, i64 )
    CI_ID( "nested recipe category" )
};
struct requirement_definition_handle {
    std::shared_ptr<requirement_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_H3( requirement_definition_handle, component, requirement_component, cstr, i64, obln )
    CI_H1( requirement_definition_handle, component_any, requirement_component_any, ctbl )
    CI_H3( requirement_definition_handle, tool, requirement_tool, cstr, i64, obln )
    CI_H3( requirement_definition_handle, tool_charges, requirement_tool_charges, cstr, i64, obln )
    CI_H1( requirement_definition_handle, tool_any, requirement_tool_any, ctbl )
    CI_H3( requirement_definition_handle, quality, requirement_quality, cstr, i64, i64 )
    CI_H1( requirement_definition_handle, quality_any, requirement_quality_any, ctbl )
    CI_ID( "requirement" )
};
struct tool_quality_definition_handle {
    std::shared_ptr<tool_quality_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_H2( tool_quality_definition_handle, usage, tool_quality_usage, i64, cstr )
    CI_ID( "tool quality" )
};
struct skill_display_definition_handle {
    std::shared_ptr<skill_display_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_ID( "skill display category" )
};
struct skill_definition_handle {
    std::shared_ptr<skill_definition_data> definition;
    std::shared_ptr<owner_token> token;
    using self_t = skill_definition_handle;
    CI_1( tag, skill_tag, cstr )
    CI_2( companion_practice, skill_companion_practice, cstr, i64 )
    CI_3( level_description, skill_level_description, i64, cobj, oobj )
    CI_2( level_description_practice, skill_level_description_practice, i64, cobj )
    CI_1( requires_all_trait, skill_requires_all_trait, cstr )
    CI_1( requires_any_trait, skill_requires_any_trait, cstr )
    CI_3( attack_time, skill_attack_time, i64, i64, i64 )
    CI_3( companion_rank_factors, skill_companion_rank_factors, i64, i64, i64 )
    CI_ID( "skill" )
};
struct vitamin_definition_handle {
    std::shared_ptr<vitamin_definition_data> definition;
    std::shared_ptr<owner_token> token;
    using self_t = vitamin_definition_handle;
    CI_1( weight_micrograms, vitamin_weight_micrograms, i64 )
    CI_2( deficiency_range, vitamin_deficiency_range, i64, i64 )
    CI_2( excess_range, vitamin_excess_range, i64, i64 )
    CI_2( decays_into, vitamin_decays_into, cstr, i64 )
    CI_1( flag, vitamin_flag, cstr )
    CI_ID( "vitamin" )
};
struct json_flag_definition_handle {
    std::shared_ptr<json_flag_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_H1( json_flag_definition_handle, conflicts_with, json_flag_conflicts_with, cstr )
    CI_ID( "JSON flag" )
};
struct math_function_definition_handle {
    std::shared_ptr<math_function_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_H1( math_function_definition_handle, arguments, math_function_arguments, i64 )
    CI_H1( math_function_definition_handle, returns, math_function_returns, cstr )
    CI_ID( "math function" )
};
struct material_definition_handle {
    std::shared_ptr<material_definition_data> definition;
    std::shared_ptr<owner_token> token;
    using self_t = material_definition_handle;
    CI_2( resistance, material_resistance, cstr, double )
    CI_2( vitamin, material_vitamin, cstr, double )
    CI_2( damage_adjective, material_damage_adjective, i64, cobj )
    CI_6( burn, material_burn, i64, bool, i64, double, double, double )
    CI_2( burn_product, material_burn_product, cstr, double )
    CI_3( fuel, material_fuel, i64, ostr, obln )
    CI_5( fuel_explosion, material_fuel_explosion, i64, i64, double, bool, double )
    CI_ID( "material" )
};
struct damage_type_definition_handle {
    std::shared_ptr<damage_type_definition_data> definition;
    std::shared_ptr<owner_token> token;
    using self_t = damage_type_definition_handle;
    CI_2( derived, damage_type_derived, cstr, double )
    CI_1( immune_character_flag, damage_type_immune_character_flag, cstr )
    CI_1( immune_monster_flag, damage_type_immune_monster_flag, cstr )
    CI_1( on_hit, damage_type_on_hit, cstr )
    CI_1( on_damage, damage_type_on_damage, cstr )
    CI_ID( "damage type" )
};
struct recipe_group_definition_handle {
    std::shared_ptr<recipe_group_definition_data> definition;
    std::shared_ptr<owner_token> token;
    using self_t = recipe_group_definition_handle;
    CI_2( recipe, recipe_group_recipe, cstr, cobj )
    CI_3( terrain, recipe_group_terrain, cstr, cstr, cstr )
    CI_3( terrain_parameter, recipe_group_terrain_parameter, cstr, cstr, ctbl )
    CI_ID( "recipe group" )
};
struct scent_type_definition_handle {
    std::shared_ptr<scent_type_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_H1( scent_type_definition_handle, receptive_species, scent_type_receptive_species, cstr )
    CI_ID( "scent type" )
};
struct butchery_requirement_definition_handle {
    std::shared_ptr<butchery_requirement_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_H4( butchery_requirement_definition_handle, requirement, butchery_requirement_add,
           double, cstr, cstr, cstr )
    CI_ID( "butchery requirement" )
};
struct item_migration_definition_handle {
    std::shared_ptr<item_migration_definition_data> definition;
    std::shared_ptr<owner_token> token;
};
struct item_action_definition_handle {
    std::shared_ptr<item_action_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_ID( "item action" )
};
struct item_group_definition_handle {
    std::shared_ptr<item_group_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_H3( item_group_definition_handle, item, item_group_item, cstr, oi64, ostr )
    CI_H2( item_group_definition_handle, group, item_group_group, cstr, oi64 )
    CI_H1( item_group_definition_handle, entry, item_group_entry, ctbl )
    CI_ID( "item group" )
};
struct ammo_effect_definition_handle {
    std::shared_ptr<ammo_effect_definition_data> definition;
    std::shared_ptr<owner_token> token;
    using self_t = ammo_effect_definition_handle;
    CI_1( field_burst, ammo_effect_field_burst, ctbl )
    CI_1( trail, ammo_effect_trail, ctbl )
    CI_1( on_hit, ammo_effect_on_hit, ctbl )
    CI_1( area_effect, ammo_effect_area_effect, ctbl )
    CI_1( explosion, ammo_effect_explosion, ctbl )
    CI_1( shrapnel, ammo_effect_shrapnel, ctbl )
    CI_0( flashbang, ammo_effect_flashbang )
    CI_0( emp, ammo_effect_emp )
    CI_0( foamcrete, ammo_effect_foamcrete )
    CI_2( spell, ammo_effect_spell, cstr, otbl )
    self_t &cast_spells_on_miss( const bool enabled = true ) {
        ammo_effect_cast_spells_on_miss( token, *definition, enabled );
        return *this;
    }
    CI_1( impact_policy, ammo_effect_impact_policy, cstr )
    CI_ID( "ammo effect" )
};
struct ammunition_type_definition_handle {
    std::shared_ptr<ammunition_type_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_ID( "ammunition type" )
};
struct item_category_definition_handle {
    std::shared_ptr<item_category_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_H3( item_category_definition_handle, priority_zone, item_category_priority_zone,
           cstr, ctbl, bool )
    CI_ID( "item category" )
};
struct crafting_category_definition_handle {
    std::shared_ptr<crafting_category_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_H1( crafting_category_definition_handle, subcategory, crafting_category_subcategory, cstr )
    CI_ID( "recipe category" )
};
struct proficiency_category_definition_handle {
    std::shared_ptr<proficiency_category_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_ID( "proficiency category" )
};
struct proficiency_definition_handle {
    std::shared_ptr<proficiency_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_H1( proficiency_definition_handle, requires, proficiency_requires, cstr )
    CI_H3( proficiency_definition_handle, bonus, proficiency_bonus, cstr, cstr, double )
    CI_ID( "proficiency" )
};
struct weapon_category_definition_handle {
    std::shared_ptr<weapon_category_definition_data> definition;
    std::shared_ptr<owner_token> token;
    CI_H1( weapon_category_definition_handle, proficiency, weapon_category_proficiency, cstr )
    CI_ID( "weapon category" )
};

#undef CI_0
#undef CI_1
#undef CI_2
#undef CI_3
#undef CI_4
#undef CI_5
#undef CI_6
#undef CI_ID
#undef CI_H1
#undef CI_H2
#undef CI_H3
#undef CI_H4

} // namespace cata::lua_platform::items_detail

namespace cata::lua_platform
{

#define CI_CATALOG_LIST( X ) \
    X( "ToolQuality", "edit_tool_quality", tool_quality_definition_handle, build_tool_quality_definition, tool_qualities, "tool_quality", "tool quality" ) \
    X( "SkillDisplay", "edit_skill_display", skill_display_definition_handle, build_skill_display_definition, skill_displays, "skill_display", "skill display category" ) \
    X( "Skill", "edit_skill", skill_definition_handle, build_skill_definition, skills, "skill", "skill" ) \
    X( "Vitamin", "edit_vitamin", vitamin_definition_handle, build_vitamin_definition, vitamins, "vitamin", "vitamin" ) \
    X( "JsonFlag", "edit_json_flag", json_flag_definition_handle, build_json_flag_definition, json_flags, "json_flag", "JSON flag" ) \
    X( "MathFunction", "edit_math_function", math_function_definition_handle, build_math_function_definition, math_functions, "math_function", "math function" ) \
    X( "DamageType", "edit_damage_type", damage_type_definition_handle, build_damage_type_definition, damage_types, "damage_type", "damage type" ) \
    X( "Material", "edit_material", material_definition_handle, build_material_definition, materials, "material", "material" ) \
    X( "AmmunitionType", "edit_ammunition_type", ammunition_type_definition_handle, build_ammunition_type_definition, ammunition_types, "ammunition_type", "ammunition type" ) \
    X( "ItemCategory", "edit_item_category", item_category_definition_handle, build_item_category_definition, item_categories, "item_category", "item category" ) \
    X( "RecipeCategory", "edit_recipe_category", crafting_category_definition_handle, build_crafting_category_definition, crafting_categories, "recipe_category", "recipe category" ) \
    X( "ProficiencyCategory", "edit_proficiency_category", proficiency_category_definition_handle, build_proficiency_category_definition, proficiency_categories, "proficiency_category", "proficiency category" ) \
    X( "Proficiency", "edit_proficiency", proficiency_definition_handle, build_proficiency_definition, proficiencies, "proficiency", "proficiency" ) \
    X( "WeaponCategory", "edit_weapon_category", weapon_category_definition_handle, build_weapon_category_definition, weapon_categories, "weapon_category", "weapon category" ) \
    X( "Requirement", "edit_requirement", requirement_definition_handle, build_requirement_definition, requirements, "requirement", "requirement" ) \
    X( "RecipeGroup", "edit_recipe_group", recipe_group_definition_handle, build_recipe_group_definition, recipe_groups, "recipe_group", "recipe group" ) \
    X( "ScentType", "edit_scent_type", scent_type_definition_handle, build_scent_type_definition, scent_types, "scent_type", "scent type" ) \
    X( "ItemGroup", "edit_item_group", item_group_definition_handle, build_item_group_definition, item_groups, "item_group", "item group" ) \
    X( "AmmoEffect", "edit_ammo_effect", ammo_effect_definition_handle, build_ammo_effect_definition, ammo_effects, "ammo_effect", "ammo effect" )

items_content_transaction::items_content_transaction( std::string owner,
        const std::size_t generation ) :
    pimpl_( std::make_unique<impl>( std::move( owner ), generation ) )
{}

items_content_transaction::~items_content_transaction() = default;

void items_content_transaction::install_lua_api( sol::state &lua, sol::table &ccb,
        sol::table &content )
{
    detail::install_content_text( content );
    ccb.new_usertype<tool_quality_definition_handle>(
        "ToolQualityDefinition", sol::no_constructor,
        "id", sol::property( &tool_quality_definition_handle::id ),
        "usage", &tool_quality_definition_handle::usage );
    ccb.new_usertype<skill_display_definition_handle>(
        "SkillDisplayDefinition", sol::no_constructor,
        "id", sol::property( &skill_display_definition_handle::id ) );
    ccb.new_usertype<skill_definition_handle>(
        "SkillDefinition", sol::no_constructor,
        "id", sol::property( &skill_definition_handle::id ),
        "tag", &skill_definition_handle::tag,
        "companion_practice", &skill_definition_handle::companion_practice,
        "level_description", &skill_definition_handle::level_description,
        "level_description_practice", &skill_definition_handle::level_description_practice,
        "requires_all_trait", &skill_definition_handle::requires_all_trait,
        "requires_any_trait", &skill_definition_handle::requires_any_trait,
        "attack_time", &skill_definition_handle::attack_time,
        "companion_rank_factors", &skill_definition_handle::companion_rank_factors );
    ccb.new_usertype<vitamin_definition_handle>(
        "VitaminDefinition", sol::no_constructor,
        "id", sol::property( &vitamin_definition_handle::id ),
        "weight_micrograms", &vitamin_definition_handle::weight_micrograms,
        "deficiency_range", &vitamin_definition_handle::deficiency_range,
        "excess_range", &vitamin_definition_handle::excess_range,
        "decays_into", &vitamin_definition_handle::decays_into,
        "flag", &vitamin_definition_handle::flag );
    ccb.new_usertype<json_flag_definition_handle>(
        "JsonFlagDefinition", sol::no_constructor,
        "id", sol::property( &json_flag_definition_handle::id ),
        "conflicts_with", &json_flag_definition_handle::conflicts_with );
    ccb.new_usertype<math_function_definition_handle>(
        "MathFunctionDefinition", sol::no_constructor,
        "id", sol::property( &math_function_definition_handle::id ),
        "arguments", &math_function_definition_handle::arguments,
        "returns", &math_function_definition_handle::returns );
    ccb.new_usertype<damage_type_definition_handle>(
        "DamageTypeDefinition", sol::no_constructor,
        "id", sol::property( &damage_type_definition_handle::id ),
        "derived", &damage_type_definition_handle::derived,
        "immune_character_flag", &damage_type_definition_handle::immune_character_flag,
        "immune_monster_flag", &damage_type_definition_handle::immune_monster_flag,
        "on_hit", &damage_type_definition_handle::on_hit,
        "on_damage", &damage_type_definition_handle::on_damage );
    ccb.new_usertype<material_definition_handle>(
        "MaterialDefinition", sol::no_constructor,
        "id", sol::property( &material_definition_handle::id ),
        "resistance", &material_definition_handle::resistance,
        "vitamin", &material_definition_handle::vitamin,
        "damage_adjective", &material_definition_handle::damage_adjective,
        "burn", &material_definition_handle::burn,
        "burn_product", &material_definition_handle::burn_product,
        "fuel", &material_definition_handle::fuel,
        "fuel_explosion", &material_definition_handle::fuel_explosion );
    ccb.new_usertype<ammunition_type_definition_handle>(
        "AmmunitionTypeDefinition", sol::no_constructor,
        "id", sol::property( &ammunition_type_definition_handle::id ) );
    ccb.new_usertype<item_category_definition_handle>(
        "ItemCategoryDefinition", sol::no_constructor,
        "id", sol::property( &item_category_definition_handle::id ),
        "priority_zone", &item_category_definition_handle::priority_zone );
    ccb.new_usertype<crafting_category_definition_handle>(
        "RecipeCategoryDefinition", sol::no_constructor,
        "id", sol::property( &crafting_category_definition_handle::id ),
        "subcategory", &crafting_category_definition_handle::subcategory );
    ccb.new_usertype<proficiency_category_definition_handle>(
        "ProficiencyCategoryDefinition", sol::no_constructor,
        "id", sol::property( &proficiency_category_definition_handle::id ) );
    ccb.new_usertype<proficiency_definition_handle>(
        "ProficiencyDefinition", sol::no_constructor,
        "id", sol::property( &proficiency_definition_handle::id ),
        "requires", &proficiency_definition_handle::requires,
        "bonus", &proficiency_definition_handle::bonus );
    ccb.new_usertype<weapon_category_definition_handle>(
        "WeaponCategoryDefinition", sol::no_constructor,
        "id", sol::property( &weapon_category_definition_handle::id ),
        "proficiency", &weapon_category_definition_handle::proficiency );
    ccb.new_usertype<item_definition_handle>(
        "ItemDefinition", sol::no_constructor,
        "id", sol::property( &item_definition_handle::id ),
        "mass_grams", &item_definition_handle::mass,
        "mass_milligrams", &item_definition_handle::mass_milligrams,
        "volume_ml", &item_definition_handle::volume,
        "price_cents", &item_definition_handle::price,
        "price_postapoc_cents", &item_definition_handle::price_postapoc,
        "melee_damage", &item_definition_handle::melee,
        "clear_melee_damage", &item_definition_handle::clear_melee_damage,
        "throwing_damage", &item_definition_handle::throwing_damage,
        "throw_correction", &item_definition_handle::throw_correction,
        "adjust_measurements", &item_definition_handle::adjust_measurements,
        "adjust_melee_damage", &item_definition_handle::adjust_melee_damage,
        "magazine_ammo", &item_definition_handle::magazine_ammo,
        "magazine_capacity", &item_definition_handle::magazine_capacity,
        "material", &item_definition_handle::material,
        "replace_material", &item_definition_handle::replace_material,
        "fault", &item_definition_handle::fault,
        "fault_group", &item_definition_handle::fault_group,
        "mounted_charge", &item_definition_handle::mounted_charge,
        "clear_mounted_charge", &item_definition_handle::clear_mounted_charge,
        "quality", &item_definition_handle::quality,
        "adjust_quality", &item_definition_handle::adjust_quality,
        "flag", &item_definition_handle::flag,
        "clear_flags", &item_definition_handle::clear_flags,
        "variants", &item_definition_handle::variants,
        "conditional_names", &item_definition_handle::conditional_names,
        "ammunition", &item_definition_handle::ammunition,
        "comestible", &item_definition_handle::comestible,
        "vitamin", &item_definition_handle::vitamin,
        "book", &item_definition_handle::book,
        "tool", &item_definition_handle::tool,
        "magazine_well", &item_definition_handle::magazine_well,
        "armor", &item_definition_handle::armor,
        "armor_portion", &item_definition_handle::armor_portion,
        "container_pocket", &item_definition_handle::container_pocket,
        "magazine_pocket", &item_definition_handle::magazine_pocket,
        "file_storage_pocket", &item_definition_handle::file_storage_pocket,
        "deploy_furniture", &item_definition_handle::deploy_furniture,
        "deploy_appliance", &item_definition_handle::deploy_appliance,
        "reveal_map", &item_definition_handle::reveal_map,
        "native_use", &item_definition_handle::native_use,
        "link_cable", &item_definition_handle::link_cable,
        "deploy_monster", &item_definition_handle::deploy_monster,
        "firestarter", &item_definition_handle::firestarter,
        "place_trap", &item_definition_handle::place_trap,
        "message_on_use", &item_definition_handle::message_on_use,
        "capture_creature", &item_definition_handle::capture_creature,
        "heal", &item_definition_handle::heal,
        "cast_spell", &item_definition_handle::cast_spell,
        "cast_spell_on_expiry", &item_definition_handle::cast_spell_on_expiry,
        "play_instrument", &item_definition_handle::play_instrument,
        "assemble_ammo_belt", &item_definition_handle::assemble_ammo_belt,
        "transform_on_use", &item_definition_handle::transform_on_use,
        "transform_into", &item_definition_handle::transform_into,
        "activate_effects", &item_definition_handle::activate_effects,
        "ammo_pocket", &item_definition_handle::ammo_pocket,
        "passive_enchantment", &item_definition_handle::passive_enchantment,
        "teach_spells", &item_definition_handle::teach_spells,
        "martial_arts_manual", &item_definition_handle::martial_arts_manual,
        "clear_use_actions", &item_definition_handle::clear_use_actions,
        "on_use", &item_definition_handle::on_use,
        "clear_tick_actions", &item_definition_handle::clear_tick_actions,
        "native_on_tick", &item_definition_handle::native_on_tick,
        "native_on_expiry", &item_definition_handle::native_on_expiry,
        "transform_on_tick", &item_definition_handle::transform_on_tick,
        "sound_on_tick", &item_definition_handle::sound_on_tick,
        "music_on_tick", &item_definition_handle::music_on_tick,
        "on_tick", &item_definition_handle::on_tick,
        "on_consume", &item_definition_handle::on_consume );
    ccb.new_usertype<recipe_definition_handle>(
        "RecipeDefinition", sol::no_constructor,
        "id", sol::property( &recipe_definition_handle::id ),
        "duration_moves", &recipe_definition_handle::duration,
        "result_charges", &recipe_definition_handle::result_charges,
        "component", &recipe_definition_handle::component,
        "component_any", &recipe_definition_handle::component_any,
        "tool", &recipe_definition_handle::tool,
        "tool_charges", &recipe_definition_handle::tool_charges,
        "tool_any", &recipe_definition_handle::tool_any,
        "quality", &recipe_definition_handle::quality,
        "quality_any", &recipe_definition_handle::quality_any,
        "learn_by_disassembly", &recipe_definition_handle::learn_by_disassembly,
        "requires_skill", &recipe_definition_handle::requires_skill,
        "requires_stat", &recipe_definition_handle::requires_stat,
        "requirement", &recipe_definition_handle::requirement,
        "proficiency", &recipe_definition_handle::proficiency,
        "book", &recipe_definition_handle::book,
        "learn_automatically", &recipe_definition_handle::learn_automatically,
        "batch_discount", &recipe_definition_handle::batch_discount,
        "batch_setup", &recipe_definition_handle::batch_setup,
        "step", &recipe_definition_handle::step,
        "camp_blueprint", &recipe_definition_handle::camp_blueprint,
        "byproduct", &recipe_definition_handle::byproduct,
        "byproducts_from_group", &recipe_definition_handle::byproducts_from_group,
        "remove_result_flag", &recipe_definition_handle::remove_result_flag,
        "on_complete", &recipe_definition_handle::on_complete );
    ccb.new_usertype<plant_lifecycle_definition_handle>(
        "PlantLifecycleDefinition", sol::no_constructor,
        "id", sol::property( &plant_lifecycle_definition_handle::id ),
        "on", &plant_lifecycle_definition_handle::on );
    ccb.new_usertype<nested_recipe_category_definition_handle>(
        "NestedRecipeCategoryDefinition", sol::no_constructor,
        "id", sol::property( &nested_recipe_category_definition_handle::id ),
        "requires_skill", &nested_recipe_category_definition_handle::requires_skill,
        "recipe", &nested_recipe_category_definition_handle::recipe );
    ccb.new_usertype<requirement_definition_handle>(
        "RequirementDefinition", sol::no_constructor,
        "id", sol::property( &requirement_definition_handle::id ),
        "component", &requirement_definition_handle::component,
        "component_any", &requirement_definition_handle::component_any,
        "tool", &requirement_definition_handle::tool,
        "tool_charges", &requirement_definition_handle::tool_charges,
        "tool_any", &requirement_definition_handle::tool_any,
        "quality", &requirement_definition_handle::quality,
        "quality_any", &requirement_definition_handle::quality_any );
    ccb.new_usertype<recipe_group_definition_handle>(
        "RecipeGroupDefinition", sol::no_constructor,
        "id", sol::property( &recipe_group_definition_handle::id ),
        "recipe", &recipe_group_definition_handle::recipe,
        "terrain", &recipe_group_definition_handle::terrain,
        "terrain_parameter", &recipe_group_definition_handle::terrain_parameter );
    ccb.new_usertype<scent_type_definition_handle>(
        "ScentTypeDefinition", sol::no_constructor,
        "id", sol::property( &scent_type_definition_handle::id ),
        "receptive_species", &scent_type_definition_handle::receptive_species );
    ccb.new_usertype<butchery_requirement_definition_handle>(
        "ButcheryRequirementDefinition", sol::no_constructor,
        "id", sol::property( &butchery_requirement_definition_handle::id ),
        "requirement", &butchery_requirement_definition_handle::requirement );
    ccb.new_usertype<item_migration_definition_handle>( "ItemMigrationDefinition",
            sol::no_constructor );
    ccb.new_usertype<item_action_definition_handle>(
        "ItemActionDefinition", sol::no_constructor,
        "id", sol::property( &item_action_definition_handle::id ) );
    ccb.new_usertype<item_group_definition_handle>(
        "ItemGroupDefinition", sol::no_constructor,
        "id", sol::property( &item_group_definition_handle::id ),
        "item", &item_group_definition_handle::item,
        "group", &item_group_definition_handle::group,
        "entry", &item_group_definition_handle::entry );
    ccb.new_usertype<ammo_effect_definition_handle>(
        "AmmoEffectDefinition", sol::no_constructor,
        "id", sol::property( &ammo_effect_definition_handle::id ),
        "field_burst", &ammo_effect_definition_handle::field_burst,
        "trail", &ammo_effect_definition_handle::trail,
        "on_hit", &ammo_effect_definition_handle::on_hit,
        "area_effect", &ammo_effect_definition_handle::area_effect,
        "explosion", &ammo_effect_definition_handle::explosion,
        "shrapnel", &ammo_effect_definition_handle::shrapnel,
        "flashbang", &ammo_effect_definition_handle::flashbang,
        "emp", &ammo_effect_definition_handle::emp,
        "foamcrete", &ammo_effect_definition_handle::foamcrete,
        "spell", &ammo_effect_definition_handle::spell,
        "cast_spells_on_miss", &ammo_effect_definition_handle::cast_spells_on_miss,
        "impact_policy", &ammo_effect_definition_handle::impact_policy );

    impl *const tx = pimpl_.get();
    const auto bind_ctor = [&]( const char *name, auto tag, auto builder ) {
        using H = std::decay_t<decltype( tag )>;
        content.set_function( name, [tx, builder]( const sol::table & options ) {
            return H{ builder( tx->token, options ), tx->token };
        } );
    };
    const auto bind_cat = [&]( const char *ctor, const char *edit, auto tag,
    auto builder, auto & vec, const char *kind ) {
        using H = std::decay_t<decltype( tag )>;
        bind_ctor( ctor, tag, builder );
        content.set_function( edit, [tx, &vec, kind]( const std::string & id ) {
            return H{ content_detail::clone_staged_for_edit( id, vec, tx->token, kind ), tx->token };
        } );
    };
    const auto bind_stage = [&]( const char *name, auto tag, auto & vec,
    const definition_operation op, const char *kind ) {
        using H = std::decay_t<decltype( tag )>;
        content.set_function( name, [tx, &vec, op, kind]( const H & handle ) {
            content_detail::register_catalog_handle( handle, vec, tx->token, op, kind );
        } );
    };
#define CI_BIND( C, E, H, B, V, K, N ) bind_cat( C, E, H{}, B, tx->V, K );
    CI_CATALOG_LIST( CI_BIND )
#undef CI_BIND
#define CI_CTOR( N, H, B ) bind_ctor( N, H{}, B );
    CI_CTOR( "Item", item_definition_handle, build_item_definition )
    CI_CTOR( "ItemMigration", item_migration_definition_handle, build_item_migration_definition )
    CI_CTOR( "Recipe", recipe_definition_handle, build_recipe_definition )
    CI_CTOR( "PlantLifecycle", plant_lifecycle_definition_handle, build_plant_lifecycle_definition )
    CI_CTOR( "NestedRecipeCategory", nested_recipe_category_definition_handle,
             build_nested_recipe_category_definition )
    CI_CTOR( "ButcheryRequirement", butchery_requirement_definition_handle,
             build_butchery_requirement_definition )
    CI_CTOR( "ItemAction", item_action_definition_handle, build_item_action_definition )
#undef CI_CTOR
    content.set_function( "retire_recipe", [tx]( const std::string & id, const std::string & res ) {
        retire_recipe_definition( tx->token, tx->recipes, id, res );
    } );
    content.set_function( "upsert_uncraft", [tx]( const recipe_definition_handle & h ) {
        stage_uncraft_recipe( tx->token, tx->recipes, h.definition, h.token );
    } );
    content.set_function( "merge_requirement", [tx]( const requirement_definition_handle & h,
    const sol::optional<requirement_definition_handle> &alt ) {
        stage_merged_requirement( tx->token, tx->requirements, h.definition, h.token,
                                  alt ? alt->definition : nullptr, alt ? alt->token : nullptr );
    } );
#define CI_STAGE( N, H, V, O, K ) bind_stage( N, H{}, tx->V, definition_operation::O, K );
    CI_STAGE( "extend_item_group", item_group_definition_handle, item_groups, extend, "item group" )
    CI_STAGE( "upsert_item_group", item_group_definition_handle, item_groups, upsert, "item group" )
    CI_STAGE( "upsert_json_flag", json_flag_definition_handle, json_flags, upsert, "JSON flag" )
    CI_STAGE( "upsert_ammunition_type", ammunition_type_definition_handle, ammunition_types,
              upsert, "ammunition type" )
    CI_STAGE( "upsert_item", item_definition_handle, items, upsert, "item" )
#undef CI_STAGE
    content.set_function( "edit_item", [tx]( const std::string & id ) {
        return item_definition_handle{ clone_item_for_edit( tx->token, tx->items, id ), tx->token };
    } );
    content.set_function( "edit_recipe", [tx]( const std::string & id ) {
        return recipe_definition_handle{
            clone_recipe_for_edit( tx->token, tx->recipes, id, false ), tx->token };
    } );
    content.set_function( "edit_nested_recipe_category", [tx]( const std::string & id ) {
        return nested_recipe_category_definition_handle{
            clone_recipe_for_edit( tx->token, tx->recipes, id, true ), tx->token };
    } );
    static_cast<void>( lua );
}

requirement_data items_content_transaction::read_inline_requirement( const sol::object &value )
const
{
    if( !value.is<requirement_definition_handle>() ) {
        throw std::runtime_error( "inline requirements must use a Requirement builder" );
    }
    const auto handle = value.as<requirement_definition_handle>();
    if( handle.token != pimpl_->token ) {
        throw std::runtime_error( "inline requirements must come from the same Mod" );
    }
    require_building_handle( handle.token, *handle.definition, "inline requirement" );
    if( !handle.definition->id.empty() || !handle.definition->name.empty() ) {
        throw std::runtime_error( "inline requirements cannot have an id or a name" );
    }
    return native_requirement_groups( *handle.definition );
}

bool items_content_transaction::register_definition( const sol::object &value,
        const int raw_operation )
{
    if( raw_operation < 0 || ( raw_operation > 2 && raw_operation != 4 ) ) {
        throw std::runtime_error( "invalid Platform content operation" );
    }
    const definition_operation operation = static_cast<definition_operation>( raw_operation );
    require_building_tx( pimpl_->token );
    const void *const mt = lua_object_metatable_key( value );
    if( mt != nullptr ) {
        const auto cached = pimpl_->mt_dispatch.find( mt );
        if( cached != pimpl_->mt_dispatch.end() && cached->second( value, operation ) ) {
            return true;
        }
    }
    impl *const self = pimpl_.get();
    const auto install_dispatch = [&]( auto dispatch ) {
        if( mt != nullptr ) {
            self->mt_dispatch[mt] = dispatch;
        }
        dispatch( value, operation );
        return true;
    };
    const auto try_catalog = [&]( const auto & tag, auto & registrations,
    const char *kind, const bool add_only = false ) -> bool {
        using handle_type = std::decay_t<decltype( tag )>;
        if( !value.is<handle_type>() )
        {
            return false;
        }
        return install_dispatch( [self, &registrations, kind, add_only](
        const sol::object & v, const definition_operation op ) -> bool {
            if( !v.is<handle_type>() )
        {
            return false;
        }
        if( add_only && op != definition_operation::add )
        {
            throw std::runtime_error( "plant lifecycle definitions can only be added" );
            }
            content_detail::register_catalog_handle(
                v.as<handle_type>(), registrations, self->token, op, kind );
            return true;
        } );
    };
    if( value.is<item_migration_definition_handle>() ) {
        return install_dispatch( [self]( const sol::object & v, const definition_operation op ) -> bool {
            if( !v.is<item_migration_definition_handle>() )
        {
            return false;
        }
        const auto handle = v.as<item_migration_definition_handle>();
        stage_item_migration( self->token, self->item_migrations, handle.definition, handle.token, op );
        return true;
    } );
    }
#define CI_TRY( C, E, H, B, V, K, N ) try_catalog( H{}, self->V, N ) ||
    return try_catalog( item_definition_handle {}, self->items, "item" ) ||
           try_catalog( recipe_definition_handle{}, self->recipes, "recipe" ) ||
           CI_CATALOG_LIST( CI_TRY )
           try_catalog( nested_recipe_category_definition_handle{}, self->recipes,
                        "nested recipe category" ) ||
           try_catalog( butchery_requirement_definition_handle{},
                        self->butchery_requirement_entries, "butchery requirement" ) ||
           try_catalog( item_action_definition_handle{}, self->item_actions, "item action" ) ||
           try_catalog( plant_lifecycle_definition_handle{}, self->plant_lifecycles,
                        "plant lifecycle", true );
#undef CI_TRY
}

#undef CI_CATALOG_LIST

} // namespace cata::lua_platform

#else

namespace cata::lua_platform
{

struct items_content_transaction::impl {};

items_content_transaction::items_content_transaction( std::string, std::size_t ) :
    pimpl_( std::make_unique<impl>() )
{}

items_content_transaction::~items_content_transaction() = default;

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
