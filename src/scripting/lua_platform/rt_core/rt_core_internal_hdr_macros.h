#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_CORE_RT_CORE_INTERNAL_HDR_MACROS_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_CORE_RT_CORE_INTERNAL_HDR_MACROS_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <functional>
#include <unordered_map>

#include "scripting/lua_platform/lua_platform_sol.h"
#include "scripting/lua_platform/runtime/definition_data.h"

namespace cata::lua_platform::rt_core_detail
{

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

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_CORE_RT_CORE_INTERNAL_HDR_MACROS_H
