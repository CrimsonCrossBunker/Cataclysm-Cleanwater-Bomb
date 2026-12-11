#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_EXT_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_EXT_INTERNAL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_items/impl.h" // IWYU pragma: export

namespace cata::lua_platform::items_detail
{

inline void require_building_tx( const std::shared_ptr<owner_token> &token )
{
    if( !token || token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
}

template<typename Data>
std::string read_handle_id( const std::shared_ptr<owner_token> &token,
                            const Data &definition, const char *kind )
{
    require_readable_handle( token, definition, kind );
    return definition.id;
}

// Item definition core methods
void item_mass( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                std::int64_t grams );
void item_mass_milligrams( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                           std::int64_t milligrams );
void item_volume( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                  std::int64_t milliliters );
void item_price( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                 std::int64_t cents );
void item_price_postapoc( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          std::int64_t cents );
void item_melee( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                 const std::string &damage_type, double amount );
void item_throwing_damage( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                           const sol::table &entries );
void item_throw_correction( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const sol::optional<sol::table> &options );
void item_adjust_measurements( const std::shared_ptr<owner_token> &token,
                               item_definition_data &def, const sol::table &options );
void item_adjust_melee_damage( const std::shared_ptr<owner_token> &token,
                               item_definition_data &def, const sol::table &options );
void item_magazine_ammo( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                         const std::string &ammo_type, std::int64_t capacity );
void item_magazine_capacity( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                             std::int64_t capacity );
void item_material( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                    const std::string &id, std::int64_t portions );
void item_replace_material( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const std::string &original, const std::string &replacement );
void item_fault( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                 const std::string &id, std::int64_t weight );
void item_fault_group( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                       const std::string &id, const sol::table &options );
void item_mounted_charge( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          const sol::table &options );
void item_clear_mounted_charge( const std::shared_ptr<owner_token> &token,
                                item_definition_data &def );
void item_quality( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                   const std::string &id, std::int64_t level,
                   const sol::optional<double> &speed );
void item_adjust_quality( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          const std::string &quality, std::int64_t offset );
void item_flag( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                const std::string &id );
void item_clear_flags( const std::shared_ptr<owner_token> &token, item_definition_data &def );
void item_clear_melee_damage( const std::shared_ptr<owner_token> &token,
                              item_definition_data &def );
void item_variants( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                    const sol::table &variants );
void item_conditional_names( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                             const sol::table &rules );
void item_ammunition( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const sol::table &options );
void item_comestible( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const sol::table &options );
void item_vitamin( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                   const std::string &id, std::int64_t amount );
void item_book( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                const sol::table &options );
void item_tool( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                const sol::optional<sol::table> &options );
void item_armor( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                 const sol::optional<sol::table> &options );
void item_armor_portion( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                         const sol::table &options );

// Item builders and pockets
void item_stage_pocket( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                        const sol::table &options, pocket_type kind );
void item_magazine_well( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                         const sol::table &options );
void item_container_pocket( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const sol::table &options );
void item_magazine_pocket( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                           const sol::table &options );
void item_file_storage_pocket( const std::shared_ptr<owner_token> &token,
                               item_definition_data &def, const sol::table &options );
std::shared_ptr<item_definition_data> build_item_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<item_migration_definition_data> build_item_migration_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
void stage_item_migration(
    const std::shared_ptr<owner_token> &tx_token,
    std::vector<std::shared_ptr<item_migration_definition_data>> &migrations,
    const std::shared_ptr<item_migration_definition_data> &def,
    const std::shared_ptr<owner_token> &def_token, definition_operation op );
std::shared_ptr<item_definition_data> clone_item_for_edit(
    const std::shared_ptr<owner_token> &token,
    const std::vector<item_registration> &items, const std::string &id );

// Item actions and tick handlers
void item_deploy_furniture( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const std::string &id );
void item_deploy_appliance( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const std::string &base_id );
void item_reveal_map( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const sol::table &options );
void item_native_use( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const std::string &action );
void item_capture_creature( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const std::string &size );
void item_link_cable( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const sol::table &options );
void item_deploy_monster( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          const sol::table &options );
void item_firestarter( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                       const sol::table &options );
void item_place_trap( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const sol::table &options );
void item_message_on_use( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          const sol::table &options );
void item_heal( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                const sol::table &options );
void item_cast_spell( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const sol::table &options );
void item_cast_spell_on_expiry( const std::shared_ptr<owner_token> &token,
                                item_definition_data &def, const sol::table &options );
void item_play_instrument( const std::shared_ptr<owner_token> &token, item_definition_data &def );
void item_assemble_ammo_belt( const std::shared_ptr<owner_token> &token,
                              item_definition_data &def, const std::string &belt );
void item_transform_on_use( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const sol::table &options );
void item_transform_into( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          const sol::table &result );
void item_activate_effects( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const sol::table &options );
void item_ammo_pocket( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                       const std::string &ammo, std::int64_t capacity );
void item_passive_enchantment( const std::shared_ptr<owner_token> &token,
                               item_definition_data &def, const std::string &id );
void item_teach_spells( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                        const sol::table &spells );
void item_martial_arts_manual( const std::shared_ptr<owner_token> &token,
                               item_definition_data &def );
void item_clear_use_actions( const std::shared_ptr<owner_token> &token,
                             item_definition_data &def );
void item_on_use( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                  const std::string &handler, const sol::optional<sol::object> &label,
                  const sol::optional<sol::object> &description,
                  const sol::optional<sol::table> &options );
void item_on_consume( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const std::string &handler_id );
void item_clear_tick_actions( const std::shared_ptr<owner_token> &token,
                              item_definition_data &def );
void item_native_on_tick( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          const std::string &action );
void item_native_on_expiry( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const std::string &action );
void item_transform_on_tick( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                             const sol::table &options );
void item_sound_on_tick( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                         const sol::table &options );
void item_music_on_tick( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                         const sol::table &options );
void item_on_tick( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                   const std::string &handler_id );

// Recipe, plant lifecycle, nested recipe category, requirement helpers and builders
void recipe_duration( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                      std::int64_t moves );
void recipe_result_charges( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                            std::int64_t charges );
void recipe_component( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                       const std::string &id, std::int64_t count,
                       const sol::optional<bool> &requirement,
                       const sol::optional<bool> &recoverable );
void recipe_component_any( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                           const sol::table &choices );
void recipe_tool( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                  const std::string &id, std::int64_t count,
                  const sol::optional<bool> &requirement );
void recipe_tool_charges( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                          const std::string &id, std::int64_t charges,
                          const sol::optional<bool> &requirement );
void recipe_tool_any( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                      const sol::table &choices );
void recipe_quality( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                     const std::string &id, std::int64_t level, std::int64_t count );
void recipe_quality_any( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                         const sol::table &choices );
void recipe_learn_by_disassembly( const std::shared_ptr<owner_token> &token,
                                  recipe_definition_data &def,
                                  const std::string &id, std::int64_t level );
void recipe_requires_skill( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                            const std::string &id, std::int64_t level );
void recipe_requires_stat( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                           const std::string &name, std::int64_t minimum );
void recipe_requirement( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                         const std::string &id, std::int64_t multiplier );
void recipe_proficiency( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                         const std::string &id, const sol::optional<sol::table> &options );
void recipe_book( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                  const std::string &id, const sol::optional<std::int64_t> &skill_level,
                  const sol::optional<sol::table> &options );
void recipe_learn_automatically( const std::shared_ptr<owner_token> &token,
                                 recipe_definition_data &def,
                                 const std::string &id, std::int64_t level );
void recipe_batch_discount_set( const std::shared_ptr<owner_token> &token,
                                recipe_definition_data &def,
                                double max_percent, std::int64_t at_batch );
void recipe_batch_setup_set( const std::shared_ptr<owner_token> &token,
                             recipe_definition_data &def, std::int64_t moves,
                             const sol::optional<std::int64_t> &max_batch );
void recipe_step( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                  const sol::table &options );
void recipe_camp_blueprint( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                            const sol::table &options );
void recipe_byproduct( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                       const std::string &id, std::int64_t count );
void recipe_byproducts_from_group( const std::shared_ptr<owner_token> &token,
                                   recipe_definition_data &def, const std::string &id );
void recipe_remove_result_flag( const std::shared_ptr<owner_token> &token,
                                recipe_definition_data &def, const std::string &id );
void recipe_on_complete( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                         const std::string &handler_id );
void plant_lifecycle_on( const std::shared_ptr<owner_token> &token,
                         plant_lifecycle_definition_data &def,
                         const std::string &phase, const std::string &handler_id );
void nested_recipe_category_recipe( const std::shared_ptr<owner_token> &token,
                                    recipe_definition_data &def,
                                    const std::string &id, const sol::optional<bool> &optional );
void nested_recipe_category_requires_skill( const std::shared_ptr<owner_token> &token,
        recipe_definition_data &def, const std::string &id, std::int64_t level );
void requirement_component( const std::shared_ptr<owner_token> &token,
                            requirement_definition_data &def, const std::string &id,
                            std::int64_t count, const sol::optional<bool> &requirement );
void requirement_component_any( const std::shared_ptr<owner_token> &token,
                                requirement_definition_data &def, const sol::table &choices );
void requirement_tool( const std::shared_ptr<owner_token> &token,
                       requirement_definition_data &def, const std::string &id,
                       std::int64_t count, const sol::optional<bool> &requirement );
void requirement_tool_charges( const std::shared_ptr<owner_token> &token,
                               requirement_definition_data &def, const std::string &id,
                               std::int64_t charges, const sol::optional<bool> &requirement );
void requirement_tool_any( const std::shared_ptr<owner_token> &token,
                           requirement_definition_data &def, const sol::table &choices );
void requirement_quality( const std::shared_ptr<owner_token> &token,
                          requirement_definition_data &def, const std::string &id,
                          std::int64_t level, std::int64_t count );
void requirement_quality_any( const std::shared_ptr<owner_token> &token,
                              requirement_definition_data &def, const sol::table &choices );

std::shared_ptr<recipe_definition_data> build_recipe_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<plant_lifecycle_definition_data> build_plant_lifecycle_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<recipe_definition_data> build_nested_recipe_category_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<requirement_definition_data> build_requirement_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
void retire_recipe_definition(
    const std::shared_ptr<owner_token> &token, std::vector<recipe_registration> &recipes,
    const std::string &id, const std::string &result );
void stage_uncraft_recipe(
    const std::shared_ptr<owner_token> &tx_token, std::vector<recipe_registration> &recipes,
    const std::shared_ptr<recipe_definition_data> &def,
    const std::shared_ptr<owner_token> &def_token );
void stage_merged_requirement(
    const std::shared_ptr<owner_token> &tx_token,
    std::vector<requirement_registration> &requirements,
    const std::shared_ptr<requirement_definition_data> &def,
    const std::shared_ptr<owner_token> &def_token,
    const std::shared_ptr<requirement_definition_data> &alt_def,
    const std::shared_ptr<owner_token> &alt_token );
std::shared_ptr<recipe_definition_data> clone_recipe_for_edit(
    const std::shared_ptr<owner_token> &token,
    const std::vector<recipe_registration> &recipes, const std::string &id, bool nested_only );

// Groups and ammo effects
void recipe_group_recipe( const std::shared_ptr<owner_token> &token,
                          recipe_group_definition_data &def,
                          const std::string &id, const sol::object &description_value );
void recipe_group_terrain( const std::shared_ptr<owner_token> &token,
                           recipe_group_definition_data &def, const std::string &recipe_id,
                           const std::string &overmap_terrain, const std::string &match_type );
void recipe_group_terrain_parameter( const std::shared_ptr<owner_token> &token,
                                     recipe_group_definition_data &def,
                                     const std::string &recipe_id, const std::string &parameter,
                                     const sol::table &values );
void scent_type_receptive_species( const std::shared_ptr<owner_token> &token,
                                   scent_type_definition_data &def, const std::string &id );
void butchery_requirement_add( const std::shared_ptr<owner_token> &token,
                               butchery_requirement_definition_data &def,
                               double speed, const std::string &size, const std::string &butcher,
                               const std::string &requirement_id );
void item_group_item( const std::shared_ptr<owner_token> &token, item_group_definition_data &def,
                      const std::string &id, const sol::optional<std::int64_t> &probability,
                      const sol::optional<std::string> &variant );
void item_group_group( const std::shared_ptr<owner_token> &token, item_group_definition_data &def,
                       const std::string &id, const sol::optional<std::int64_t> &probability );
void item_group_entry( const std::shared_ptr<owner_token> &token, item_group_definition_data &def,
                       const sol::table &options );
void ammo_effect_field_burst( const std::shared_ptr<owner_token> &token,
                              ammo_effect_definition_data &def, const sol::table &options );
void ammo_effect_trail( const std::shared_ptr<owner_token> &token,
                        ammo_effect_definition_data &def, const sol::table &options );
void ammo_effect_on_hit( const std::shared_ptr<owner_token> &token,
                         ammo_effect_definition_data &def, const sol::table &options );
void ammo_effect_area_effect( const std::shared_ptr<owner_token> &token,
                              ammo_effect_definition_data &def, const sol::table &options );
void ammo_effect_explosion( const std::shared_ptr<owner_token> &token,
                            ammo_effect_definition_data &def, const sol::table &options );
void ammo_effect_shrapnel( const std::shared_ptr<owner_token> &token,
                           ammo_effect_definition_data &def, const sol::table &options );
void ammo_effect_flashbang( const std::shared_ptr<owner_token> &token,
                            ammo_effect_definition_data &def );
void ammo_effect_emp( const std::shared_ptr<owner_token> &token,
                      ammo_effect_definition_data &def );
void ammo_effect_foamcrete( const std::shared_ptr<owner_token> &token,
                            ammo_effect_definition_data &def );
void ammo_effect_spell( const std::shared_ptr<owner_token> &token,
                        ammo_effect_definition_data &def, const std::string &spell_id,
                        const sol::optional<sol::table> &options );
void ammo_effect_cast_spells_on_miss( const std::shared_ptr<owner_token> &token,
                                      ammo_effect_definition_data &def, bool enabled );
void ammo_effect_impact_policy( const std::shared_ptr<owner_token> &token,
                                ammo_effect_definition_data &def, const std::string &handler_id );
std::shared_ptr<recipe_group_definition_data> build_recipe_group_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<scent_type_definition_data> build_scent_type_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<butchery_requirement_definition_data> build_butchery_requirement_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<item_action_definition_data> build_item_action_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<item_group_definition_data> build_item_group_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<ammo_effect_definition_data> build_ammo_effect_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );

// Catalog handles and constructors
void tool_quality_usage( const std::shared_ptr<owner_token> &token,
                         tool_quality_definition_data &def,
                         std::int64_t level, const std::string &text );
void skill_tag( const std::shared_ptr<owner_token> &token, skill_definition_data &def,
                const std::string &value );
void skill_companion_practice( const std::shared_ptr<owner_token> &token,
                               skill_definition_data &def,
                               const std::string &id, std::int64_t weight );
void skill_level_description( const std::shared_ptr<owner_token> &token,
                              skill_definition_data &def, std::int64_t level,
                              const sol::object &theory_value,
                              const sol::optional<sol::object> &practice_value );
void skill_level_description_practice( const std::shared_ptr<owner_token> &token,
                                       skill_definition_data &def, std::int64_t level,
                                       const sol::object &practice_value );
void skill_requires_all_trait( const std::shared_ptr<owner_token> &token,
                               skill_definition_data &def, const std::string &id );
void skill_requires_any_trait( const std::shared_ptr<owner_token> &token,
                               skill_definition_data &def, const std::string &id );
void skill_attack_time( const std::shared_ptr<owner_token> &token, skill_definition_data &def,
                        std::int64_t minimum, std::int64_t base,
                        std::int64_t reduction_per_level );
void skill_companion_rank_factors( const std::shared_ptr<owner_token> &token,
                                   skill_definition_data &def, std::int64_t combat,
                                   std::int64_t survival, std::int64_t industry );
void vitamin_weight_micrograms( const std::shared_ptr<owner_token> &token,
                                vitamin_definition_data &def, std::int64_t value );
void vitamin_deficiency_range( const std::shared_ptr<owner_token> &token,
                               vitamin_definition_data &def,
                               std::int64_t start, std::int64_t end );
void vitamin_excess_range( const std::shared_ptr<owner_token> &token,
                           vitamin_definition_data &def,
                           std::int64_t start, std::int64_t end );
void vitamin_decays_into( const std::shared_ptr<owner_token> &token,
                          vitamin_definition_data &def,
                          const std::string &id, std::int64_t rate );
void vitamin_flag( const std::shared_ptr<owner_token> &token, vitamin_definition_data &def,
                   const std::string &id );
void json_flag_conflicts_with( const std::shared_ptr<owner_token> &token,
                               json_flag_definition_data &def, const std::string &id );
void math_function_arguments( const std::shared_ptr<owner_token> &token,
                              math_function_definition_data &def, std::int64_t count );
void math_function_returns( const std::shared_ptr<owner_token> &token,
                            math_function_definition_data &def, const std::string &expression );
void material_resistance( const std::shared_ptr<owner_token> &token,
                          material_definition_data &def,
                          const std::string &damage_id, double value );
void material_vitamin( const std::shared_ptr<owner_token> &token, material_definition_data &def,
                       const std::string &vitamin_id, double value );
void material_damage_adjective( const std::shared_ptr<owner_token> &token,
                                material_definition_data &def,
                                std::int64_t level, const sol::object &value );
void material_burn( const std::shared_ptr<owner_token> &token, material_definition_data &def,
                    std::int64_t intensity, bool immune, std::int64_t volume_ml_per_turn,
                    double fuel, double smoke, double burned );
void material_burn_product( const std::shared_ptr<owner_token> &token,
                            material_definition_data &def,
                            const std::string &item_id, double efficiency );
void material_fuel( const std::shared_ptr<owner_token> &token, material_definition_data &def,
                    std::int64_t energy_kilojoules,
                    const sol::optional<std::string> &pump_terrain,
                    const sol::optional<bool> &perpetual );
void material_fuel_explosion( const std::shared_ptr<owner_token> &token,
                              material_definition_data &def,
                              std::int64_t chance_hot, std::int64_t chance_cold,
                              double factor, bool fiery, double size_factor );
void damage_type_derived( const std::shared_ptr<owner_token> &token,
                          damage_type_definition_data &def,
                          const std::string &id, double factor );
void damage_type_immune_character_flag( const std::shared_ptr<owner_token> &token,
                                        damage_type_definition_data &def, const std::string &id );
void damage_type_immune_monster_flag( const std::shared_ptr<owner_token> &token,
                                      damage_type_definition_data &def, const std::string &id );
void damage_type_on_hit( const std::shared_ptr<owner_token> &token,
                         damage_type_definition_data &def, const std::string &handler_id );
void damage_type_on_damage( const std::shared_ptr<owner_token> &token,
                            damage_type_definition_data &def, const std::string &handler_id );
void item_category_priority_zone( const std::shared_ptr<owner_token> &token,
                                  item_category_definition_data &def, const std::string &zone,
                                  const sol::table &flags, bool filthy );
void crafting_category_subcategory( const std::shared_ptr<owner_token> &token,
                                    crafting_category_definition_data &def, const std::string &id );
void proficiency_requires( const std::shared_ptr<owner_token> &token,
                           proficiency_definition_data &def, const std::string &id );
void proficiency_bonus( const std::shared_ptr<owner_token> &token,
                        proficiency_definition_data &def,
                        const std::string &category, const std::string &attribute, double value );
void weapon_category_proficiency( const std::shared_ptr<owner_token> &token,
                                  weapon_category_definition_data &def, const std::string &id );

std::shared_ptr<tool_quality_definition_data> build_tool_quality_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<skill_display_definition_data> build_skill_display_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<skill_definition_data> build_skill_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<vitamin_definition_data> build_vitamin_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<json_flag_definition_data> build_json_flag_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<math_function_definition_data> build_math_function_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<damage_type_definition_data> build_damage_type_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<material_definition_data> build_material_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<ammunition_type_definition_data> build_ammunition_type_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<item_category_definition_data> build_item_category_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<crafting_category_definition_data> build_crafting_category_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<proficiency_category_definition_data> build_proficiency_category_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<proficiency_definition_data> build_proficiency_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<weapon_category_definition_data> build_weapon_category_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options );

} // namespace cata::lua_platform::items_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_EXT_INTERNAL_H
