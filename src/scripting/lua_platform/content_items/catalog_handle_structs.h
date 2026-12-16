#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_CATALOG_HANDLE_STRUCTS_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_CATALOG_HANDLE_STRUCTS_H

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

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_CATALOG_HANDLE_STRUCTS_H
