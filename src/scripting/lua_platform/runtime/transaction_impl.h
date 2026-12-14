#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RUNTIME_TRANSACTION_IMPL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RUNTIME_TRANSACTION_IMPL_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "domains/systems/achievement.h"
#include "domains/character/addiction.h"
#include "domains/worldgen/ascii_art.h"
#include "domains/character/bodypart.h"
#include "domains/character/character_modifier.h"
#include "domains/movement/climbing.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/construction_category.h"
#include "domains/crafting/construction_group.h"
#include "domains/combat/damage.h"
#include "domains/combat/explosion_light.h"
#include "domains/items/fault.h"
#include "domains/map/gates.h"
#include "domains/items/harvest.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_content_character.h"
#include "scripting/lua_platform/lua_platform_content_creatures.h"
#include "scripting/lua_platform/lua_platform_content_items.h"
#include "scripting/lua_platform/lua_platform_content_presentation.h"
#include "scripting/lua_platform/lua_platform_content_worldgen.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_world_content.h"
#include "domains/systems/magic_ter_furn_transform.h"
#include "domains/map/map_accessories.h"
#include "domains/map/map_extras.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/mapgen_post_process.h"
#include "domains/character/martialarts.h"
#include "domains/creatures/mongroup.h"
#include "domains/character/mood_face.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap_connection.h"
#include "domains/worldgen/overmap_location.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/items/relic.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/scenario.h"
#include "scripting/lua_platform/runtime/definition_data_world.h"
#include "domains/systems/speed_description.h"
#include "domains/worldgen/start_location.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_group.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

namespace cata::lua_platform
{

namespace runtime_detail
{

inline void require_valid_definition_id( const std::string &id, const char *kind )
{
    if( id.empty() || id.find( '#' ) != std::string::npos ||
        id.find( '\0' ) != std::string::npos || id.size() > 256 ) {
        throw std::runtime_error( std::string( "invalid " ) + kind + " id '" + id + "'" );
    }
}

inline void validate_definition_operation( const definition_operation operation,
        const bool exists, const std::string &id, const char *kind,
        const bool check_engine_state )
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
}

template<typename UndoVec, typename Registry, typename PostFn = std::nullptr_t>
void rollback_registry_undo( UndoVec &undo, Registry &registry, PostFn && post = nullptr )
{
    for( auto it = undo.rbegin(); it != undo.rend(); ++it ) {
        if( it->second ) {
            registry.restore( *it->second );
        } else {
            registry.erase( it->first );
        }
    }
    if constexpr( !std::is_same_v<std::decay_t<PostFn>, std::nullptr_t> ) {
        if( !undo.empty() ) {
            post();
        }
    }
    undo.clear();
}

template<typename RegVec, typename Pred>
bool check_finalized_survival( const RegVec &regs, const char *kind, std::string &error,
                               Pred &&is_valid )
{
    for( const auto &entry : regs ) {
        if( !is_valid( entry.definition->id ) ) {
            error = std::string( "Lua-first " ) + kind + " '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    return true;
}

struct transaction_validation_context {
    explicit transaction_validation_context( items_content_staged_ids staged,
            bool engine_state ) :
        staged_items( std::move( staged ) ),
        check_engine_state( engine_state ) {}

    items_content_staged_ids staged_items;
    bool check_engine_state = false;
    std::set<std::string> named_color_ids;
    std::set<std::string> overmap_location_ids;
    std::set<std::string> map_extra_ids;
    std::set<std::string> map_extra_collection_ids;
    std::set<std::string> start_location_ids;
    std::set<std::string> trap_ids;
    std::set<std::string> furniture_ids;
    std::set<std::string> terrain_ids;
    std::set<std::string> fault_ids;
    std::set<std::string> weather_generator_ids;
    std::set<std::string> overmap_connection_ids;
};

template<typename RegVec>
bool is_id_staged( const RegVec &regs, const std::string_view id )
{
    return std::any_of( regs.begin(), regs.end(),
    [id]( const auto & entry ) {
        return entry.definition->id == id;
    } );
}

} // namespace runtime_detail

struct content_transaction::impl {
    impl( std::string owner_id, std::size_t owner_generation ) :
        owner( std::move( owner_id ) ), generation( owner_generation ),
        token( std::make_shared<runtime_detail::owner_token>( runtime_detail::owner_token{
                    owner, generation, runtime_detail::handle_lifecycle::building } ) ),
        world( owner, generation ), presentation( owner, generation ),
        worldgen( owner, generation ), item_content( owner, generation ),
        creatures( owner, generation ), character( owner, generation ) {}

    std::string owner;
    std::size_t generation = 0;
    std::shared_ptr<runtime_detail::owner_token> token;
    world_content_transaction world;
    presentation_content_transaction presentation;
    worldgen_content_transaction worldgen;
    items_content_transaction item_content;
    creatures_content_transaction creatures;
    character_content_transaction character;
    mutable bool finalization_validated = false;
    std::vector<runtime_detail::terrain_transform_registration> terrain_transforms;
    std::vector<runtime_detail::post_process_generator_registration> post_process_generators;
    std::vector<runtime_detail::scenario_registration> scenarios;
    std::vector<runtime_detail::vehicle_color_palette_registration> vehicle_color_palettes;
    std::vector<runtime_detail::monster_group_registration> monster_groups;
    std::vector<runtime_detail::overmap_connection_registration> overmap_connections;
    std::vector<runtime_detail::speed_description_registration> speed_descriptions;
    std::vector<runtime_detail::harvest_drop_type_registration> harvest_drop_types;
    std::vector<runtime_detail::harvest_registration> harvests;
    std::vector<runtime_detail::construction_category_registration> construction_categories;
    std::vector<runtime_detail::construction_group_registration> construction_groups;
    std::vector<runtime_detail::vehicle_part_location_registration> vehicle_part_locations;
    std::vector<runtime_detail::mood_face_registration> mood_faces;
    std::vector<runtime_detail::damage_info_order_registration> damage_info_orders;
    std::vector<runtime_detail::vehicle_part_category_registration> vehicle_part_categories;
    std::vector<runtime_detail::named_color_registration> named_colors;
    std::vector<runtime_detail::rotatable_symbol_registration> rotatable_symbols;
    std::vector<runtime_detail::ascii_art_registration> ascii_arts;
    std::vector<runtime_detail::limb_score_registration> limb_scores;
    std::vector<runtime_detail::hit_range_registration> hit_ranges;
    std::vector<runtime_detail::bash_damage_profile_registration> bash_damage_profiles;
    std::vector<runtime_detail::clothing_mod_registration> clothing_mods;
    std::vector<runtime_detail::overmap_land_use_code_registration> overmap_land_use_codes;
    std::vector<runtime_detail::overmap_vision_registration> overmap_visions;
    std::vector<runtime_detail::overmap_location_registration> overmap_locations;
    std::vector<runtime_detail::map_extra_collection_registration> map_extra_collections;
    std::vector<runtime_detail::vehicle_group_registration> vehicle_groups;
    std::vector<runtime_detail::vehicle_placement_registration> vehicle_placements;
    std::vector<runtime_detail::vehicle_spawn_registration> vehicle_spawns;
    std::vector<runtime_detail::fault_group_registration> fault_groups;
    std::vector<runtime_detail::explosion_light_registration> explosion_lights;
    std::vector<runtime_detail::addiction_type_registration> addiction_types;
    std::vector<runtime_detail::character_modifier_registration> character_modifiers;
    std::vector<runtime_detail::start_location_registration> start_locations;
    std::vector<runtime_detail::climbing_aid_registration> climbing_aids;
    std::vector<runtime_detail::weather_type_registration> weather_types;
    std::vector<runtime_detail::event_transformation_registration> event_transformations;
    std::vector<runtime_detail::event_statistic_registration> event_statistics;
    std::vector<runtime_detail::relic_procgen_registration> relic_procgens;
    std::vector<runtime_detail::attack_vector_registration> attack_vectors;
    std::vector<runtime_detail::trap_registration> traps;
    std::vector<runtime_detail::construction_registration> constructions;
    std::vector<runtime_detail::furniture_registration> furniture;
    std::vector<runtime_detail::terrain_registration> terrain;
    std::vector<runtime_detail::gate_registration> gates;
    std::vector<runtime_detail::fault_registration> faults;
    std::vector<runtime_detail::fault_fix_registration> fault_fixes;
    std::vector<runtime_detail::dream_registration> dreams;
    std::vector<runtime_detail::achievement_registration> achievements;
    std::vector<runtime_detail::blacklist_registration> blacklists;
    std::vector<runtime_detail::map_extra_registration> map_extras;
    std::vector<runtime_detail::weather_generator_registration> weather_generators;
    std::vector<runtime_detail::migration_registration> migrations;
    std::vector<runtime_detail::shopkeeper_registration> shopkeeper_rules;
    std::vector<runtime_detail::trait_group_registration> trait_groups;
    std::vector<runtime_detail::monster_adjustment_registration> monster_adjustments;
    std::vector<std::pair<ter_furn_transform_id, std::optional<ter_furn_transform>>>
    terrain_transform_undo;
    std::vector<std::pair<pp_generator_id, std::optional<pp_generator>>>
    post_process_generator_undo;
    std::vector<std::pair<string_id<scenario>, std::optional<scenario>>> scenario_undo;
    std::vector<std::pair<vpalette_id, std::optional<VehiclePalette>>>
    vehicle_color_palette_undo;
    std::vector<std::pair<mongroup_id, std::optional<MonsterGroup>>> monster_group_undo;
    std::vector<std::pair<string_id<overmap_connection>,
        std::optional<overmap_connection>>> overmap_connection_undo;
    std::vector<std::pair<speed_description_id, std::optional<speed_description>>>
    speed_description_undo;
    std::vector<std::pair<harvest_drop_type_id, std::optional<harvest_drop_type>>>
    harvest_drop_type_undo;
    std::vector<std::pair<harvest_id, std::optional<harvest_list>>> harvest_undo;
    std::vector<std::pair<construction_category_id,
        std::optional<construction_category>>> construction_category_undo;
    std::vector<std::pair<construction_group_str_id,
        std::optional<construction_group>>> construction_group_undo;
    std::vector<std::pair<vpart_location_id,
        std::optional<vpart_location>>> vehicle_part_location_undo;
    std::vector<std::pair<mood_face_id, std::optional<mood_face>>> mood_face_undo;
    std::vector<std::pair<damage_info_order_id,
        std::optional<damage_info_order>>> damage_info_order_undo;
    std::vector<std::pair<std::string,
        std::optional<vpart_category>>> vehicle_part_category_undo;
    std::optional<std::vector<detail::named_color_native_definition>> named_color_undo;
    std::optional<std::vector<detail::rotatable_symbol_native_entry>> rotatable_symbol_undo;
    std::vector<std::pair<ascii_art_id, std::optional<ascii_art>>> ascii_art_undo;
    std::vector<std::pair<limb_score_id, std::optional<limb_score>>> limb_score_undo;
    std::optional<std::vector<int>> hit_range_undo;
    std::vector<std::pair<bash_damage_profile_id, std::optional<bash_damage_profile>>>
    bash_damage_profile_undo;
    std::vector<std::pair<clothing_mod_id, std::optional<clothing_mod>>> clothing_mod_undo;
    std::vector<std::pair<overmap_land_use_code_id,
        std::optional<overmap_land_use_code>>> overmap_land_use_code_undo;
    std::vector<std::pair<oter_vision_id, std::optional<oter_vision>>> overmap_vision_undo;
    std::vector<std::pair<overmap_location_id, std::optional<overmap_location>>>
    overmap_location_undo;
    std::vector<std::pair<map_extra_collection_id, std::optional<map_extra_collection>>>
    map_extra_collection_undo;
    std::vector<std::pair<std::string, std::optional<VehicleGroup>>> vehicle_group_undo;
    std::vector<std::pair<std::string, std::optional<VehiclePlacement>>>
    vehicle_placement_undo;
    std::vector<std::pair<std::string, std::optional<VehicleSpawn>>> vehicle_spawn_undo;
    std::vector<std::pair<fault_group_id, std::optional<fault_group>>> fault_group_undo;
    std::vector<std::pair<explosion_light_str_id, std::optional<explosion_light>>>
    explosion_light_undo;
    std::vector<std::pair<addiction_id, std::optional<add_type>>> addiction_type_undo;
    std::vector<std::pair<character_modifier_id, std::optional<character_modifier>>>
    character_modifier_undo;
    std::vector<std::pair<start_location_id, std::optional<start_location>>>
    start_location_undo;
    std::vector<std::pair<climbing_aid_id, std::optional<climbing_aid>>>
    climbing_aid_undo;
    std::vector<std::pair<weather_type_id, std::optional<weather_type>>> weather_type_undo;
    std::vector<std::pair<std::string,
        std::shared_ptr<detail::event_transformation_snapshot>>> event_transformation_undo;
    std::vector<std::pair<std::string,
        std::shared_ptr<detail::event_statistic_snapshot>>> event_statistic_undo;
    std::vector<std::pair<relic_procgen_id,
        std::optional<relic_procgen_data>>> relic_procgen_undo;
    std::vector<std::pair<attack_vector_id, std::optional<attack_vector>>>
    attack_vector_undo;
    std::vector<std::pair<trap_str_id, std::optional<trap>>> trap_undo;
    std::vector<std::pair<construction_str_id, std::optional<construction>>>
    construction_undo;
    std::vector<std::pair<requirement_id, std::optional<requirement_data>>>
    construction_requirement_undo;
    std::vector<std::pair<furn_str_id, std::optional<furn_t>>> furniture_undo;
    std::vector<std::pair<ter_str_id, std::optional<ter_t>>> terrain_undo;
    std::vector<std::pair<gate_id, std::optional<gate_data>>> gate_undo;
    std::vector<std::pair<fault_id, std::optional<fault>>> fault_undo;
    std::vector<std::pair<fault_fix_id, std::optional<fault_fix>>> fault_fix_undo;
    std::size_t dream_undo = 0;
    std::vector<achievement_id> achievement_undo;
    std::vector<detail::platform_blacklist_data> blacklist_undo;
    std::optional<detail::monster_filter_state> monster_filter_undo;
    std::optional<std::size_t> item_blacklist_undo;
    std::optional<std::size_t> scenario_blacklist_undo;
    std::vector<std::pair<map_extra_id, std::optional<map_extra>>> map_extra_undo;
    std::vector<std::pair<weather_generator_id, std::optional<weather_generator>>>
    weather_generator_undo;
    std::vector<detail::platform_migration_data> migration_undo;
    std::vector<std::pair<std::string, std::optional<std::string>>> shopkeeper_undo;
    std::vector<std::string> trait_group_undo;
    std::size_t monster_adjustment_undo = 0;
    ccb::sim::WorldRuntime *applied_var_world_ = nullptr;
    bool applied = false;

    void apply_character_phase( character_content_apply_phase phase, std::string &error ) {
        if( !character.apply_phase( phase, error ) ) {
            throw std::runtime_error( error );
        }
    }

    bool validate_core( const runtime &owner_runtime,
                        runtime_detail::transaction_validation_context &ctx,
                        std::string &error ) const;
    void validate_profiles( const runtime_detail::transaction_validation_context &ctx ) const;
    bool validate_effects( const runtime &owner_runtime,
                           runtime_detail::transaction_validation_context &ctx,
                           std::string &error ) const;
    bool validate_systems( const runtime &owner_runtime,
                           runtime_detail::transaction_validation_context &ctx,
                           std::string &error );
    bool validate_catalogs( const runtime &owner_runtime,
                            runtime_detail::transaction_validation_context &ctx,
                            std::string &error ) const;
    bool validate_world( const runtime &owner_runtime,
                         runtime_detail::transaction_validation_context &ctx,
                         std::string &error ) const;

    void apply_damage_metadata();
    void apply_construction_and_vehicle_parts();
    void apply_visual_and_combat_metadata();
    void apply_overmap_metadata();
    void apply_map_and_vehicle_spawns();
    void apply_fault_groups_and_explosion_lights();
    void apply_addictions_and_modifiers();
    void apply_core( std::string &error );

    void apply_start_locations_and_climbing_aids();
    void apply_weather_types();
    void apply_events_and_relic_procgens();
    void apply_attack_vectors();
    void apply_traps();
    void apply_constructions();
    void apply_furniture();
    void apply_effects( std::string &error );

    void apply_terrain_entries();
    void apply_gate_and_fault_entries();
    void apply_fault_fix_dream_achievement_entries();
    void apply_blacklist_and_map_extra_entries();
    void apply_weather_generator_entries();
    void apply_shopkeeper_entries();
    void apply_migration_entries( ccb::sim::WorldRuntime *world );
    void apply_systems( std::string &error, ccb::sim::WorldRuntime *world );

    static void apply_scenario_lists(
        scenario &native,
        const runtime_detail::scenario_definition_data &source );
    void apply_scenarios();
    void apply_vehicle_color_palettes();
    void apply_monster_groups();
    void apply_overmap_connections();
    void apply_speed_descriptions();
    void apply_harvests();
    void apply_creature_and_item_phases( std::string &error );
    void apply_clothing_mods();
    void apply_terrain_transforms();
    void apply_post_process_generators();
    void apply_world( std::string &error );

    void rollback_world_and_creatures();
    void rollback_groups_and_structures();
    void rollback_filters_migrations_and_events();
    void rollback_vehicles_and_worldgen();
    void rollback_catalogs_and_foundations();

    void fingerprint_core( std::uint64_t &state ) const;
    void fingerprint_shopkeeper_rules( std::uint64_t &state ) const;
    void fingerprint_world_catalogs( std::uint64_t &state ) const;
    void fingerprint_world( std::uint64_t &state ) const;
    void validate_shopkeeper_rules( const runtime &owner_runtime ) const;
};

} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_RUNTIME_TRANSACTION_IMPL_H
