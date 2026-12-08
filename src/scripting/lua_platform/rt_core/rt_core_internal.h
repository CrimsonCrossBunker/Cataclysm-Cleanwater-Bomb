#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_CORE_RT_CORE_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_CORE_RT_CORE_INTERNAL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_runtime.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_runtime_internal.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_content_text.h" // IWYU pragma: export

#include <algorithm> // IWYU pragma: export
#include <cmath> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <limits> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <stdexcept> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/catacharset.h" // IWYU pragma: export
#include "domains/systems/enum_conversions.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_content_character.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_content_creatures.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_content_items.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_content_presentation.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_content_worldgen.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_world_content.h" // IWYU pragma: export
#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "scripting/lua_platform/runtime/definition_data.h" // IWYU pragma: export
#include "scripting/lua_platform/runtime/definition_data_world.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

namespace cata::lua_platform::rt_core_detail
{

using namespace runtime_detail;

template<typename Definition>
std::string read_handle_id( const std::shared_ptr<owner_token> &token,
                            const Definition &definition, const char *kind )
{
    require_readable_handle( token, definition, kind );
    return definition.id;
}

template<typename RegVec, typename Data>
void stage_catalog_entry( const std::shared_ptr<owner_token> &tx_token,
                          RegVec &registrations,
                          const std::shared_ptr<Data> &def,
                          const std::shared_ptr<owner_token> &handle_token,
                          const definition_operation operation,
                          const char *kind )
{
    if( handle_token != tx_token ) {
        throw std::runtime_error( std::string( "cannot register a " ) + kind +
                                  " definition owned by another Mod" );
    }
    require_building_handle( handle_token, *def, kind );
    def->registered = true;
    if( operation == definition_operation::edit ) {
        const auto target = std::find_if(
                                registrations.rbegin(), registrations.rend(),
        [&def]( const auto & entry ) {
            return entry.definition->id == def->id;
        } );
        if( target == registrations.rend() ) {
            def->registered = false;
            throw std::runtime_error( std::string( "edit requires a " ) + kind +
                                      " staged earlier by this Mod" );
        }
        target->definition = def;
        return;
    }
    registrations.push_back( { operation, def } );
}

template<typename RegVec>
auto clone_catalog_entry( const std::shared_ptr<owner_token> &tx_token,
                          RegVec &registrations, const std::string &id,
                          const char *kind )
{
    if( tx_token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    const auto found = std::find_if(
                           registrations.rbegin(), registrations.rend(),
    [&id]( const auto & entry ) {
        return entry.definition->id == id;
    } );
    if( found == registrations.rend() ) {
        throw std::runtime_error( std::string( "edit_" ) + kind +
                                  " requires a definition staged earlier by this Mod" );
    }
    auto definition = std::make_shared < std::decay_t < decltype( *found->definition )>>(
                          *found->definition );
    definition->registered = false;
    return definition;
}

void stage_dream_entry( const std::shared_ptr<owner_token> &tx_token,
                        std::vector<dream_registration> &regs,
                        const std::shared_ptr<dream_definition_data> &def,
                        const std::shared_ptr<owner_token> &handle_token,
                        definition_operation op );
void stage_achievement_entry( const std::shared_ptr<owner_token> &tx_token,
                              std::vector<achievement_registration> &regs,
                              const std::shared_ptr<achievement_definition_data> &def,
                              const std::shared_ptr<owner_token> &handle_token,
                              definition_operation op );
void stage_blacklist_entry( const std::shared_ptr<owner_token> &tx_token,
                            std::vector<blacklist_registration> &regs,
                            const std::shared_ptr<detail::platform_blacklist_data> &def,
                            const std::shared_ptr<owner_token> &handle_token,
                            definition_operation op );
void stage_monster_adjustment_entry( const std::shared_ptr<owner_token> &tx_token,
                                     std::vector<monster_adjustment_registration> &regs,
                                     const std::shared_ptr<monster_adjustment_definition_data> &def,
                                     const std::shared_ptr<owner_token> &handle_token,
                                     definition_operation op );
void stage_migration_entry( const std::shared_ptr<owner_token> &tx_token,
                            std::vector<migration_registration> &regs,
                            const std::shared_ptr<detail::platform_migration_data> &def,
                            const std::shared_ptr<owner_token> &handle_token,
                            definition_operation op );

// World/map/weather/construction handle mutators (handles_world.cpp)
void terrain_transform_rule( const std::shared_ptr<owner_token> &token,
                             terrain_transform_definition_data &def,
                             const std::string &kind, const sol::table &options );
void post_process_generator_stage( const std::shared_ptr<owner_token> &token,
                                   post_process_generator_definition_data &def,
                                   const std::string &kind,
                                   const sol::optional<sol::table> &options );
void overmap_connection_subtype( const std::shared_ptr<owner_token> &token,
                                 overmap_connection_definition_data &def,
                                 const std::string &terrain, std::int64_t basic_cost,
                                 const sol::table &locations, bool orthogonal,
                                 bool perpendicular_crossing );
void overmap_vision_appearance( const std::shared_ptr<owner_token> &token,
                                overmap_vision_definition_data &def,
                                const sol::table &options );
void overmap_vision_blend_adjacent( const std::shared_ptr<owner_token> &token,
                                    overmap_vision_definition_data &def );
void overmap_location_terrain( const std::shared_ptr<owner_token> &token,
                               overmap_location_definition_data &def,
                               const std::string &terrain_id );
void overmap_location_terrain_flag( const std::shared_ptr<owner_token> &token,
                                    overmap_location_definition_data &def,
                                    const std::string &flag );
void map_extra_collection_extra( const std::shared_ptr<owner_token> &token,
                                 map_extra_collection_definition_data &def,
                                 const std::string &extra_id, std::int64_t weight );
void weather_type_duration( const std::shared_ptr<owner_token> &token,
                            weather_type_definition_data &def,
                            std::int64_t minimum_turns, std::int64_t maximum_turns );
void weather_type_animation( const std::shared_ptr<owner_token> &token,
                             weather_type_definition_data &def,
                             const sol::table &options );
void weather_type_requires( const std::shared_ptr<owner_token> &token,
                            weather_type_definition_data &def,
                            const std::string &weather_id );
void weather_type_tint( const std::shared_ptr<owner_token> &token,
                        weather_type_definition_data &def,
                        const sol::table &options );
void weather_type_passive_effect( const std::shared_ptr<owner_token> &token,
                                  weather_type_definition_data &def,
                                  const sol::table &options );
void weather_type_condition( const std::shared_ptr<owner_token> &token,
                             weather_type_definition_data &def,
                             const std::string &handler_id );
void weather_type_debug_actions( const std::shared_ptr<owner_token> &token,
                                 weather_type_definition_data &def,
                                 const sol::table &options );
void trap_flag( const std::shared_ptr<owner_token> &token,
                trap_definition_data &def, const std::string &value );
void trap_drop( const std::shared_ptr<owner_token> &token,
                trap_definition_data &def, const std::string &item,
                const sol::optional<std::int64_t> &quantity,
                const sol::optional<std::int64_t> &charges );
void trap_on_trigger( const std::shared_ptr<owner_token> &token,
                      trap_definition_data &def, const std::string &handler_id );
void construction_requires_skill( const std::shared_ptr<owner_token> &token,
                                  construction_definition_data &def,
                                  const std::string &skill, std::int64_t level );
void construction_using_requirement( const std::shared_ptr<owner_token> &token,
                                     construction_definition_data &def,
                                     const std::string &requirement,
                                     std::int64_t multiplier );
void construction_precheck( const std::shared_ptr<owner_token> &token,
                            construction_definition_data &def,
                            const std::string &name );
void construction_pre_terrain( const std::shared_ptr<owner_token> &token,
                               construction_definition_data &def,
                               const std::string &value );
void construction_pre_flag( const std::shared_ptr<owner_token> &token,
                            construction_definition_data &def,
                            const std::string &flag,
                            const sol::optional<bool> &force_terrain );
void construction_post_flag( const std::shared_ptr<owner_token> &token,
                             construction_definition_data &def,
                             const std::string &flag );
void furniture_flag( const std::shared_ptr<owner_token> &token,
                     furniture_definition_data &def, const std::string &value );
void furniture_on_examine( const std::shared_ptr<owner_token> &token,
                           furniture_definition_data &def,
                           const std::string &handler_id,
                           const sol::optional<std::string> &name );
void terrain_flag( const std::shared_ptr<owner_token> &token,
                   terrain_definition_data &def, const std::string &value );
void terrain_on_examine( const std::shared_ptr<owner_token> &token,
                         terrain_definition_data &def,
                         const std::string &handler_id,
                         const sol::optional<std::string> &name );
void gate_wall( const std::shared_ptr<owner_token> &token,
                gate_definition_data &def, const std::string &value );
void map_extra_flag( const std::shared_ptr<owner_token> &token,
                     map_extra_definition_data &def, const std::string &value );
void weather_gen_blacklist( const std::shared_ptr<owner_token> &token,
                            weather_generator_definition_data &def,
                            const std::string &value );
void weather_gen_whitelist( const std::shared_ptr<owner_token> &token,
                            weather_generator_definition_data &def,
                            const std::string &value );
void weather_gen_clear_blacklist( const std::shared_ptr<owner_token> &token,
                                  weather_generator_definition_data &def );
void weather_gen_clear_whitelist( const std::shared_ptr<owner_token> &token,
                                  weather_generator_definition_data &def );

// Entity/vehicle/character/fault handle mutators (handles_entities.cpp)
void scenario_location( const std::shared_ptr<owner_token> &token,
                        scenario_definition_data &def, const std::string &id );
void scenario_profession( const std::shared_ptr<owner_token> &token,
                          scenario_definition_data &def, const std::string &id );
void scenario_allowed_trait( const std::shared_ptr<owner_token> &token,
                             scenario_definition_data &def, const std::string &id );
void scenario_forced_trait( const std::shared_ptr<owner_token> &token,
                            scenario_definition_data &def, const std::string &id );
void scenario_forbidden_trait( const std::shared_ptr<owner_token> &token,
                               scenario_definition_data &def, const std::string &id );
void scenario_flag( const std::shared_ptr<owner_token> &token,
                    scenario_definition_data &def, const std::string &name );
void scenario_requirement( const std::shared_ptr<owner_token> &token,
                           scenario_definition_data &def, const std::string &id );
void scenario_on_start( const std::shared_ptr<owner_token> &token,
                        scenario_definition_data &def, const std::string &handler_id );
void vehicle_color_palette_group( const std::shared_ptr<owner_token> &token,
                                  vehicle_color_palette_definition_data &def,
                                  const sol::table &fuzzy_ids, const sol::table &colors );
void monster_group_monster( const std::shared_ptr<owner_token> &token,
                            monster_group_definition_data &def,
                            const std::string &id, std::int64_t weight,
                            std::int64_t cost, std::int64_t pack_minimum,
                            std::int64_t pack_maximum,
                            const sol::optional<sol::table> &options );
void monster_group_group( const std::shared_ptr<owner_token> &token,
                          monster_group_definition_data &def,
                          const std::string &id, std::int64_t weight,
                          std::int64_t cost, std::int64_t pack_minimum,
                          std::int64_t pack_maximum,
                          const sol::optional<sol::table> &options );
void vehicle_group_vehicle( const std::shared_ptr<owner_token> &token,
                            vehicle_group_definition_data &def,
                            const std::string &vehicle_id, std::int64_t weight );
std::pair<std::int64_t, std::int64_t> vehicle_coordinate_range(
    const sol::object &value, std::string_view axis );
std::vector<std::int64_t> vehicle_facing_values( const sol::object &facing );
void vehicle_placement_location( const std::shared_ptr<owner_token> &token,
                                 vehicle_placement_definition_data &def,
                                 const sol::table &options );
void vehicle_spawn_builtin( const std::shared_ptr<owner_token> &token,
                            vehicle_spawn_definition_data &def,
                            const std::string &function_id, double weight );
void vehicle_spawn_vehicle( const std::shared_ptr<owner_token> &token,
                            vehicle_spawn_definition_data &def,
                            const std::string &group_id, double weight,
                            const sol::table &options );
void fault_group_fault( const std::shared_ptr<owner_token> &token,
                        fault_group_definition_data &def,
                        const std::string &fault_id, std::int64_t weight );
void fault_flag( const std::shared_ptr<owner_token> &token,
                 fault_definition_data &def, const std::string &value );
void fault_block_fault( const std::shared_ptr<owner_token> &token,
                        fault_definition_data &def, const std::string &value );
void fault_fix( const std::shared_ptr<owner_token> &token,
                fault_definition_data &def, const std::string &value );
void fault_fix_requires_skill( const std::shared_ptr<owner_token> &token,
                               fault_fix_definition_data &def,
                               const std::string &skill, std::int64_t level );
void fault_fix_removes_fault( const std::shared_ptr<owner_token> &token,
                              fault_fix_definition_data &def,
                              const std::string &value );
void fault_fix_adds_fault( const std::shared_ptr<owner_token> &token,
                           fault_fix_definition_data &def,
                           const std::string &value );
void addiction_type_tick_policy( const std::shared_ptr<owner_token> &token,
                                 addiction_type_definition_data &def,
                                 const std::string &handler_id );
void character_modifier_evaluate_with( const std::shared_ptr<owner_token> &token,
                                       character_modifier_definition_data &def,
                                       const std::string &handler_id );
void start_location_terrain( const std::shared_ptr<owner_token> &token,
                             start_location_definition_data &def,
                             const std::string &terrain_id,
                             const sol::optional<sol::table> &options );
void start_location_flag( const std::shared_ptr<owner_token> &token,
                          start_location_definition_data &def,
                          const std::string &flag_id );
void start_location_city_size( const std::shared_ptr<owner_token> &token,
                               start_location_definition_data &def,
                               std::int64_t minimum, std::int64_t maximum );
void start_location_city_distance( const std::shared_ptr<owner_token> &token,
                                   start_location_definition_data &def,
                                   std::int64_t minimum, std::int64_t maximum );
void start_location_z_levels( const std::shared_ptr<owner_token> &token,
                              start_location_definition_data &def,
                              std::int64_t minimum, std::int64_t maximum );
void climbing_aid_available_when( const std::shared_ptr<owner_token> &token,
                                  climbing_aid_definition_data &def,
                                  const sol::table &options );
void climbing_aid_descent( const std::shared_ptr<owner_token> &token,
                           climbing_aid_definition_data &def,
                           const sol::table &options );
void climbing_aid_cost( const std::shared_ptr<owner_token> &token,
                        climbing_aid_definition_data &def,
                        const sol::table &options );
void climbing_aid_deploy( const std::shared_ptr<owner_token> &token,
                          climbing_aid_definition_data &def,
                          const std::string &furniture_id );
void attack_vector_limb( const std::shared_ptr<owner_token> &token,
                         attack_vector_definition_data &def,
                         const std::string &body_part );
void attack_vector_contact( const std::shared_ptr<owner_token> &token,
                            attack_vector_definition_data &def,
                            const std::string &sub_body_part );
void attack_vector_requires_limb( const std::shared_ptr<owner_token> &token,
                                  attack_vector_definition_data &def,
                                  const std::string &kind, std::int64_t count );
void attack_vector_requires_flag( const std::shared_ptr<owner_token> &token,
                                  attack_vector_definition_data &def,
                                  const std::string &flag );
void attack_vector_forbids_flag( const std::shared_ptr<owner_token> &token,
                                 attack_vector_definition_data &def,
                                 const std::string &flag );
void trait_group_trait( const std::shared_ptr<owner_token> &token,
                        trait_group_definition_data &def,
                        const std::string &trait, std::int64_t weight,
                        const sol::optional<std::string> &variant );
void trait_group_group( const std::shared_ptr<owner_token> &token,
                        trait_group_definition_data &def,
                        const std::string &group, std::int64_t weight );
void shopkeeper_entry( const std::shared_ptr<owner_token> &token,
                       shopkeeper_blacklist_definition_data &def,
                       const std::string &item, const std::string &category,
                       const std::string &item_group, const sol::object &message,
                       const sol::optional<std::int64_t> &rate );

// Systems/UI/event/procgen handle mutators (handles_systems.cpp)
void speed_description_value( const std::shared_ptr<owner_token> &token,
                              speed_description_definition_data &def,
                              double threshold, const sol::table &descriptions );
void harvest_drop_type_skill( const std::shared_ptr<owner_token> &token,
                              harvest_drop_type_definition_data &def,
                              const std::string &id );
void harvest_drop( const std::shared_ptr<owner_token> &token,
                   harvest_definition_data &def, const sol::table &options );
void harvest_item_flag( const std::shared_ptr<owner_token> &token,
                        harvest_definition_data &def,
                        const std::string &output, const std::string &flag );
void harvest_item_fault( const std::shared_ptr<owner_token> &token,
                         harvest_definition_data &def,
                         const std::string &output, const std::string &fault );
void mood_face_value( const std::shared_ptr<owner_token> &token,
                      mood_face_definition_data &def,
                      std::int64_t score, const std::string &face );
void damage_info_order_section( const std::shared_ptr<owner_token> &token,
                                damage_info_order_definition_data &def,
                                const std::string &section, std::int64_t order,
                                bool show_type );
void ascii_art_line( const std::shared_ptr<owner_token> &token,
                     ascii_art_definition_data &def, const std::string &text );
void bash_damage_profile_factor( const std::shared_ptr<owner_token> &token,
                                 bash_damage_profile_definition_data &def,
                                 const std::string &damage_type, double multiplier );
void clothing_mod_modifier( const std::shared_ptr<owner_token> &token,
                            clothing_mod_definition_data &def,
                            const sol::table &options );
void explosion_light_stop( const std::shared_ptr<owner_token> &token,
                           explosion_light_definition_data &def,
                           std::int64_t red, std::int64_t green,
                           std::int64_t blue, std::int64_t alpha );
void explosion_light_waves( const std::shared_ptr<owner_token> &token,
                            explosion_light_definition_data &def,
                            const sol::table &options );
void explosion_light_duration( const std::shared_ptr<owner_token> &token,
                               explosion_light_definition_data &def,
                               const sol::table &options );
void explosion_light_screen_shake( const std::shared_ptr<owner_token> &token,
                                   explosion_light_definition_data &def,
                                   double magnitude, double duration_ms );
void explosion_light_shockwave( const std::shared_ptr<owner_token> &token,
                                explosion_light_definition_data &def,
                                const sol::table &options );
detail::event_source_native_definition event_source_from_options(
    const sol::table &options );
void event_transformation_derive( const std::shared_ptr<owner_token> &token,
                                  event_transformation_definition_data &def,
                                  const std::string &field,
                                  const std::string &transformation,
                                  const std::string &input_field );
void event_transformation_drop( const std::shared_ptr<owner_token> &token,
                                event_transformation_definition_data &def,
                                const std::string &field );
void event_transformation_where_equals( const std::shared_ptr<owner_token> &token,
                                        event_transformation_definition_data &def,
                                        const std::string &field,
                                        const std::string &value_type,
                                        const sol::object &value );
void event_transformation_where_any( const std::shared_ptr<owner_token> &token,
                                     event_transformation_definition_data &def,
                                     const std::string &field,
                                     const std::string &value_type,
                                     const sol::table &values );
void event_transformation_where_statistic( const std::shared_ptr<owner_token> &token,
        event_transformation_definition_data &def,
        const std::string &field,
        const std::string &statistic );
void event_transformation_where_ordered( const std::shared_ptr<owner_token> &token,
        event_transformation_definition_data &def,
        const std::string &kind,
        const std::string &field, std::int64_t value );
void relic_procgen_passive( const std::shared_ptr<owner_token> &token,
                            relic_procgen_definition_data &def,
                            const std::string &kind, const sol::table &options );
void relic_procgen_active( const std::shared_ptr<owner_token> &token,
                           relic_procgen_definition_data &def,
                           const std::string &kind, const sol::table &options );
void relic_procgen_type( const std::shared_ptr<owner_token> &token,
                         relic_procgen_definition_data &def,
                         const std::string &kind, std::int64_t weight );
void relic_procgen_item( const std::shared_ptr<owner_token> &token,
                         relic_procgen_definition_data &def,
                         const std::string &item_id, std::int64_t weight );
void relic_procgen_charge( const std::shared_ptr<owner_token> &token,
                           relic_procgen_definition_data &def,
                           const sol::table &options );
void dream_message( const std::shared_ptr<owner_token> &token,
                    dream_definition_data &def, const std::string &text );
void blacklist_entry( const std::shared_ptr<owner_token> &token,
                      detail::platform_blacklist_data &def, const std::string &value );
void blacklist_category( const std::shared_ptr<owner_token> &token,
                         detail::platform_blacklist_data &def, const std::string &value );
void blacklist_species( const std::shared_ptr<owner_token> &token,
                        detail::platform_blacklist_data &def, const std::string &value );
void achievement_hidden_by( const std::shared_ptr<owner_token> &token,
                            achievement_definition_data &def, const std::string &value );

// Builders (constructors_a.cpp)
std::shared_ptr<terrain_transform_definition_data> build_terrain_transform(
    const sol::table &options );
std::shared_ptr<post_process_generator_definition_data> build_post_process_generator(
    const sol::table &options );
std::shared_ptr<scenario_definition_data> build_scenario(
    const sol::table &options );
std::shared_ptr<vehicle_color_palette_definition_data> build_vehicle_color_palette(
    const sol::table &options );
std::shared_ptr<monster_group_definition_data> build_monster_group(
    const sol::table &options );
std::shared_ptr<overmap_connection_definition_data> build_overmap_connection(
    const sol::table &options );
std::shared_ptr<speed_description_definition_data> build_speed_description(
    const sol::table &options );
std::shared_ptr<harvest_drop_type_definition_data> build_harvest_drop_type(
    const sol::table &options );
std::shared_ptr<harvest_definition_data> build_harvest(
    const sol::table &options );
std::shared_ptr<construction_category_definition_data> build_construction_category(
    const sol::table &options );
std::shared_ptr<construction_group_definition_data> build_construction_group(
    const sol::table &options );
std::shared_ptr<vehicle_part_location_definition_data> build_vehicle_part_location(
    const sol::table &options );
std::shared_ptr<mood_face_definition_data> build_mood_face(
    const sol::table &options );
std::shared_ptr<damage_info_order_definition_data> build_damage_info_order(
    const sol::table &options );
std::shared_ptr<vehicle_part_category_definition_data> build_vehicle_part_category(
    const sol::table &options );
std::shared_ptr<named_color_definition_data> build_named_color(
    const sol::table &options );
std::shared_ptr<rotatable_symbol_definition_data> build_rotatable_symbol(
    const sol::table &options );
std::shared_ptr<ascii_art_definition_data> build_ascii_art(
    const sol::table &options );
std::shared_ptr<limb_score_definition_data> build_limb_score(
    const sol::table &options );
std::shared_ptr<hit_range_definition_data> build_hit_range(
    const sol::table &options );
std::shared_ptr<bash_damage_profile_definition_data> build_bash_damage_profile(
    const sol::table &options );
std::shared_ptr<clothing_mod_definition_data> build_clothing_mod(
    const sol::table &options );
std::shared_ptr<overmap_land_use_code_definition_data> build_overmap_land_use_code(
    const sol::table &options );
std::shared_ptr<overmap_vision_definition_data> build_overmap_vision(
    const sol::table &options );
std::shared_ptr<overmap_location_definition_data> build_overmap_location(
    const sol::table &options );
std::shared_ptr<map_extra_collection_definition_data> build_map_extra_collection(
    const sol::table &options );
std::shared_ptr<vehicle_group_definition_data> build_vehicle_group(
    const sol::table &options );
std::shared_ptr<vehicle_placement_definition_data> build_vehicle_placement(
    const sol::table &options );
std::shared_ptr<vehicle_spawn_definition_data> build_vehicle_spawn(
    const sol::table &options );
std::shared_ptr<fault_group_definition_data> build_fault_group(
    const sol::table &options );
std::shared_ptr<explosion_light_definition_data> build_explosion_light(
    const sol::table &options );

// Builders (constructors_b.cpp)
std::shared_ptr<addiction_type_definition_data> build_addiction_type(
    const sol::table &options );
std::shared_ptr<character_modifier_definition_data> build_character_modifier(
    const sol::table &options );
std::shared_ptr<start_location_definition_data> build_start_location(
    const sol::table &options );
std::shared_ptr<climbing_aid_definition_data> build_climbing_aid(
    const sol::table &options );
std::shared_ptr<weather_type_definition_data> build_weather_type(
    const sol::table &options );
std::shared_ptr<event_transformation_definition_data> build_event_transformation(
    const sol::table &options );
std::shared_ptr<event_statistic_definition_data> build_event_statistic(
    const sol::table &options );
std::shared_ptr<relic_procgen_definition_data> build_relic_procgen(
    const sol::table &options );
std::shared_ptr<attack_vector_definition_data> build_attack_vector(
    const sol::table &options );
std::shared_ptr<trap_definition_data> build_trap(
    const sol::table &options );
std::shared_ptr<construction_definition_data> build_construction(
    const sol::table &options, items_content_transaction &item_content );
std::shared_ptr<furniture_definition_data> build_furniture(
    const sol::table &options );
std::shared_ptr<terrain_definition_data> build_terrain(
    const sol::table &options );
std::shared_ptr<gate_definition_data> build_gate(
    const sol::table &options );
std::shared_ptr<fault_definition_data> build_fault(
    const sol::table &options );
std::shared_ptr<fault_fix_definition_data> build_fault_fix(
    const sol::table &options );
std::shared_ptr<dream_definition_data> build_dream(
    const sol::table &options );
std::shared_ptr<achievement_definition_data> build_achievement(
    const sol::table &options );
std::shared_ptr<achievement_definition_data> build_conduct(
    const sol::table &options );
std::shared_ptr<detail::platform_blacklist_data> build_blacklist(
    const sol::table &options );
std::shared_ptr<map_extra_definition_data> build_map_extra(
    const sol::table &options );
std::shared_ptr<weather_generator_definition_data> build_weather_generator(
    const sol::table &options );
std::shared_ptr<detail::platform_migration_data> build_migration(
    const sol::table &options );
std::shared_ptr<shopkeeper_blacklist_definition_data> build_shopkeeper(
    const sol::table &options, const std::string &kind );
std::shared_ptr<trait_group_definition_data> build_trait_group(
    const sol::table &options );
std::shared_ptr<monster_adjustment_definition_data> build_monster_adjustment(
    const sol::table &options );

using mt_dispatch_map =
    std::unordered_map<const void *, std::function<bool( const sol::object &, definition_operation )>>;

template<typename Sub>
bool try_sub_register( Sub &sub, const void *mt, mt_dispatch_map &cache,
                       const sol::object &value, definition_operation op )
{
    if( !sub.register_definition( value, static_cast<int>( op ) ) ) {
        return false;
    }
    if( mt != nullptr ) {
        cache[mt] = [&sub]( const sol::object & v, definition_operation o ) {
            return sub.register_definition( v, static_cast<int>( o ) );
        };
    }
    return true;
}

template<typename H, typename Fn>
bool try_handle_register( const void *mt, mt_dispatch_map &cache, const sol::object &value,
                          definition_operation op, Fn fn )
{
    if( !value.is<H>() ) {
        return false;
    }
    auto dispatch = [fn]( const sol::object & v, definition_operation o ) -> bool {
        if( !v.is<H>() )
    {
        return false;
    }
    fn( v.as<H>(), o );
    return true;
};
if( mt != nullptr ) {
        cache[mt] = dispatch;
    }
    dispatch( value, op );
    return true;
}

} // namespace cata::lua_platform::rt_core_detail

#define RT_EDIT_CATS( M ) \
    M( "TerrainTransform", "edit_terrain_transform", terrain_transform_definition_handle, terrain_transforms, "terrain_transform", "terrain transform", build_terrain_transform ) \
    M( "PostProcessGenerator", "edit_post_process_generator", post_process_generator_definition_handle, post_process_generators, "post_process_generator", "post-process generator", build_post_process_generator ) \
    M( "SpeedDescription", "edit_speed_description", speed_description_definition_handle, speed_descriptions, "speed_description", "speed description", build_speed_description ) \
    M( "HarvestDropType", "edit_harvest_drop_type", harvest_drop_type_definition_handle, harvest_drop_types, "harvest_drop_type", "harvest drop type", build_harvest_drop_type ) \
    M( "Harvest", "edit_harvest", harvest_definition_handle, harvests, "harvest", "harvest", build_harvest ) \
    M( "ConstructionCategory", "edit_construction_category", construction_category_definition_handle, construction_categories, "construction_category", "construction category", build_construction_category ) \
    M( "ConstructionGroup", "edit_construction_group", construction_group_definition_handle, construction_groups, "construction_group", "construction group", build_construction_group ) \
    M( "VehiclePartLocation", "edit_vehicle_part_location", vehicle_part_location_definition_handle, vehicle_part_locations, "vehicle_part_location", "vehicle part location", build_vehicle_part_location ) \
    M( "MoodFace", "edit_mood_face", mood_face_definition_handle, mood_faces, "mood_face", "mood face", build_mood_face ) \
    M( "DamageInfoOrder", "edit_damage_info_order", damage_info_order_definition_handle, damage_info_orders, "damage_info_order", "damage info order", build_damage_info_order ) \
    M( "VehiclePartCategory", "edit_vehicle_part_category", vehicle_part_category_definition_handle, vehicle_part_categories, "vehicle_part_category", "vehicle part category", build_vehicle_part_category ) \
    M( "NamedColor", "edit_named_color", named_color_definition_handle, named_colors, "named_color", "named color", build_named_color ) \
    M( "RotatableSymbol", "edit_rotatable_symbol", rotatable_symbol_definition_handle, rotatable_symbols, "rotatable_symbol", "rotatable symbol", build_rotatable_symbol ) \
    M( "AsciiArt", "edit_ascii_art", ascii_art_definition_handle, ascii_arts, "ascii_art", "ASCII art", build_ascii_art ) \
    M( "LimbScore", "edit_limb_score", limb_score_definition_handle, limb_scores, "limb_score", "limb score", build_limb_score ) \
    M( "BashDamageProfile", "edit_bash_damage_profile", bash_damage_profile_definition_handle, bash_damage_profiles, "bash_damage_profile", "bash damage profile", build_bash_damage_profile ) \
    M( "ClothingMod", "edit_clothing_mod", clothing_mod_definition_handle, clothing_mods, "clothing_mod", "clothing modification", build_clothing_mod ) \
    M( "OvermapLandUseCode", "edit_overmap_land_use_code", overmap_land_use_code_definition_handle, overmap_land_use_codes, "overmap_land_use_code", "overmap land-use code", build_overmap_land_use_code ) \
    M( "OvermapVision", "edit_overmap_vision", overmap_vision_definition_handle, overmap_visions, "overmap_vision", "overmap vision", build_overmap_vision ) \
    M( "OvermapLocation", "edit_overmap_location", overmap_location_definition_handle, overmap_locations, "overmap_location", "overmap location", build_overmap_location ) \
    M( "MapExtraCollection", "edit_map_extra_collection", map_extra_collection_definition_handle, map_extra_collections, "map_extra_collection", "map-extra collection", build_map_extra_collection ) \
    M( "VehicleGroup", "edit_vehicle_group", vehicle_group_definition_handle, vehicle_groups, "vehicle_group", "vehicle group", build_vehicle_group ) \
    M( "VehiclePlacement", "edit_vehicle_placement", vehicle_placement_definition_handle, vehicle_placements, "vehicle_placement", "vehicle placement", build_vehicle_placement ) \
    M( "VehicleSpawn", "edit_vehicle_spawn", vehicle_spawn_definition_handle, vehicle_spawns, "vehicle_spawn", "vehicle spawn", build_vehicle_spawn ) \
    M( "FaultGroup", "edit_fault_group", fault_group_definition_handle, fault_groups, "fault_group", "fault group", build_fault_group ) \
    M( "ExplosionLight", "edit_explosion_light", explosion_light_definition_handle, explosion_lights, "explosion_light", "explosion light", build_explosion_light ) \
    M( "AddictionType", "edit_addiction_type", addiction_type_definition_handle, addiction_types, "addiction_type", "addiction type", build_addiction_type ) \
    M( "CharacterModifier", "edit_character_modifier", character_modifier_definition_handle, character_modifiers, "character_modifier", "character modifier", build_character_modifier ) \
    M( "StartLocation", "edit_start_location", start_location_definition_handle, start_locations, "start_location", "start location", build_start_location ) \
    M( "ClimbingAid", "edit_climbing_aid", climbing_aid_definition_handle, climbing_aids, "climbing_aid", "climbing aid", build_climbing_aid ) \
    M( "WeatherType", "edit_weather_type", weather_type_definition_handle, weather_types, "weather_type", "weather type", build_weather_type ) \
    M( "EventTransformation", "edit_event_transformation", event_transformation_definition_handle, event_transformations, "event_transformation", "event transformation", build_event_transformation ) \
    M( "EventStatistic", "edit_event_statistic", event_statistic_definition_handle, event_statistics, "event_statistic", "event statistic", build_event_statistic ) \
    M( "RelicProcgen", "edit_relic_procgen", relic_procgen_definition_handle, relic_procgens, "relic_procgen", "relic procgen", build_relic_procgen ) \
    M( "AttackVector", "edit_attack_vector", attack_vector_definition_handle, attack_vectors, "attack_vector", "attack vector", build_attack_vector )

#define RT_STD_CATS( M ) \
    M( "Scenario", scenario_definition_handle, scenarios, "scenario", build_scenario ) \
    M( "VehicleColorPalette", vehicle_color_palette_definition_handle, vehicle_color_palettes, "vehicle color palette", build_vehicle_color_palette ) \
    M( "MonsterGroup", monster_group_definition_handle, monster_groups, "monster group", build_monster_group ) \
    M( "OvermapConnection", overmap_connection_definition_handle, overmap_connections, "overmap connection", build_overmap_connection ) \
    M( "HitRange", hit_range_definition_handle, hit_ranges, "hit range", build_hit_range ) \
    M( "Trap", trap_definition_handle, traps, "trap", build_trap ) \
    M( "Furniture", furniture_definition_handle, furniture, "furniture", build_furniture ) \
    M( "Terrain", terrain_definition_handle, terrain, "terrain", build_terrain ) \
    M( "Gate", gate_definition_handle, gates, "gate", build_gate ) \
    M( "Fault", fault_definition_handle, faults, "fault", build_fault ) \
    M( "FaultFix", fault_fix_definition_handle, fault_fixes, "fault fix", build_fault_fix ) \
    M( "MapExtra", map_extra_definition_handle, map_extras, "map extra", build_map_extra ) \
    M( "WeatherGenerator", weather_generator_definition_handle, weather_generators, "weather generator", build_weather_generator ) \
    M( "TraitGroup", trait_group_definition_handle, trait_groups, "trait group", build_trait_group )

#endif // CATA_ENABLE_LUA_PLATFORM
#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_CORE_RT_CORE_INTERNAL_H
