#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_LOADER_STATIC_WRITERS_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_LOADER_STATIC_WRITERS_H

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/dialogue/dialogue.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/loader/flex_writer.h"

namespace cata::lua_platform::loader_detail
{

using placement_writer = void ( * )( native_flex_writer &, const sol::table & );

// Mapgen
void write_mapgen_value_member( native_flex_writer &json, std::string_view field,
                                const sol::object &value );
void write_placement_item( native_flex_writer &json, const sol::table &options );
void write_placement_item_group( native_flex_writer &json, const sol::table &options );
void write_placement_field( native_flex_writer &json, const sol::table &options );
void write_placement_npc( native_flex_writer &json, const sol::table &options );
void write_placement_toilet( native_flex_writer &json, const sol::table &options );
void write_mapgen_string_array( native_flex_writer &json, const sol::table &options,
                                const char *field, const char *native_field );
void write_placement_liquid( native_flex_writer &json, const sol::table &options );
void write_mapgen_glyph_placement( native_flex_writer &json, const sol::table &placements,
                                   placement_writer writer );
std::vector<std::string> sorted_mapgen_glyphs( const sol::table &glyphs );
void write_mapgen_glyph_placements( native_flex_writer &json, const char *field,
                                    const sol::table &glyphs, placement_writer writer );
void write_static_mapgen_placements( native_flex_writer &json, const sol::table &layout,
                                     bool include_positions );
void write_static_mapgen_layout_fields( native_flex_writer &json, const sol::table &layout,
                                        std::size_t max_rows );
void write_overmap_mapgens( native_flex_writer &json, const char *key, const sol::table &variants );
void load_static_mapgen( const sol::table &options );
void load_static_mapgen_palette( const sol::table &options, const std::string &source );

// Items
void write_static_color_grading_mask( native_flex_writer &json, const sol::table &options,
                                      const char *description, bool allow_opacity );
void write_item_materials( native_flex_writer &json, const sol::table &values, bool armor );
void write_item_armor( native_flex_writer &json, const sol::table &armor );
void write_item_vitamins( native_flex_writer &json, const sol::table &values, const char *field );
void write_item_rot_spawn( native_flex_writer &json, const sol::table &values );
void write_item_contamination( native_flex_writer &json, const sol::table &entries );
void write_item_comestible( native_flex_writer &json, const sol::table &food );
void write_item_damage( native_flex_writer &json, const sol::table &options,
                        const char *field, const char *native );
void write_item_ammunition( native_flex_writer &json, const sol::table &ammo );
void write_item_magazine( native_flex_writer &json, const sol::table &magazine );
void write_item_gun_modes( native_flex_writer &json, const sol::table &modes,
                           const char *field = "modes" );
std::string read_item_display_id( const sol::object &value, std::string_view context = {} );
void write_item_counted_ids( native_flex_writer &json, const sol::table &options,
                             const char *field, const char *native );
void write_item_gun( native_flex_writer &json, const sol::table &gun );
void write_item_pockets( native_flex_writer &json, const sol::table &pockets,
                         const char *field = "pocket_data" );
void write_item_mod( native_flex_writer &json, const sol::table &mod );
void write_item_gunmod( native_flex_writer &json, const sol::table &mod );
void write_item_artifact( native_flex_writer &json, const sol::table &artifact );
void write_item_variants( native_flex_writer &json, const sol::table &options );
void write_item_conditional_names( native_flex_writer &json, const sol::table &names );
void write_item_faults( native_flex_writer &json, const sol::table &faults );
void write_item_qualities( native_flex_writer &json, const sol::table &qualities,
                           const char *field = "qualities" );
void write_item_inheritance( native_flex_writer &json, const sol::table &options );
void write_item_tool( native_flex_writer &json, const sol::table &tool );
void write_item_bionic( native_flex_writer &json, const sol::table &bionic );
void write_item_pet_armor( native_flex_writer &json, const sol::table &armor );
void write_item_pet_equipment( native_flex_writer &json, const sol::table &gear );
void write_item_fermentation( native_flex_writer &json, const sol::table &recipe,
                              const char *time_field, const char *result_field );
void write_item_milling( native_flex_writer &json, const sol::table &milling );
void write_item_wheel( native_flex_writer &json, const sol::table &wheel );
void write_item_seed( native_flex_writer &json, const sol::table &seed );
void write_item_transformation( native_flex_writer &json, const sol::table &options );
void write_item_blast( native_flex_writer &json, const sol::table &options );
void write_item_native_action( native_flex_writer &json, const sol::object &action );
void write_item_action_list( native_flex_writer &json, const sol::table &options,
                             const char *field, const char *native );
void load_static_item( const sol::table &options, const std::string &source );

// Dialogue
sol::table static_gendered_dialogue_line( sol::this_state state, const std::string &text,
        const sol::table &options );
void install_static_dialogue_predicates( sol::state &lua, sol::table &content,
        const std::string &mod_id );
dynamic_line_t read_static_dialogue_line( const sol::object &line, const std::string &source );
void validate_builtin_dialogue_action( const std::string &name );
void install_static_dialogue_actions( sol::state &lua, sol::table &content,
                                      const std::string &mod_id );
talk_effect_fun_t read_static_mission_reward( const sol::table &reward );
std::optional<talk_effect_t> read_static_dialogue_actions(
    const sol::table &outcome, const std::string &source,
    detail::mission_phase_handlers *handlers = nullptr );
void write_static_dialogue_native_actions( native_flex_writer &json, const sol::table &options,
        const char *context );
void load_static_dialogue_topic( const sol::table &options, const std::string &source );

// Mutations & Monsters
void load_static_mutation( const sol::table &options, const std::string &source );
void write_static_monster_attack_fields( native_flex_writer &json, const sol::table &attack,
        const char *kind_field );
void load_static_monster( const sol::table &options, const std::string &source );

// Overmap & World
void load_static_overmap_terrain( const sol::table &options, const std::string &source,
                                  bool patch );
void write_static_trait_group_entry( native_flex_writer &json, const sol::table &entry );
void write_static_trait_group( native_flex_writer &json, const sol::table &options );
void write_inline_monster_weakpoints( native_flex_writer &json, const sol::table &options );
void load_static_weakpoint_set( const sol::table &options, const std::string &source );
void write_static_monster_faction( native_flex_writer &json, const sol::table &options );
void write_static_fixed_overmap_layout( native_flex_writer &json, const sol::table &options );
void write_static_fixed_overmap_special( native_flex_writer &json, const sol::table &options );
void write_static_mutable_overmap_special( native_flex_writer &json, const sol::table &options );
void write_static_external_option( native_flex_writer &json, const sol::table &options );
void write_static_character_modifier( native_flex_writer &json, const sol::table &options );

// Regions, Misc & Widgets
void write_static_ammunition_type( native_flex_writer &json, const sol::table &options );
void write_static_vehicle_part_location( native_flex_writer &json, const sol::table &options );
void write_static_region_settings_river( native_flex_writer &json, const sol::table &options );
void write_static_region_settings_lake( native_flex_writer &json, const sol::table &options );
void write_static_region_settings_ocean( native_flex_writer &json, const sol::table &options );
void write_static_region_settings_ravine( native_flex_writer &json, const sol::table &options );
void write_static_region_settings_forest( native_flex_writer &json, const sol::table &options );
void write_static_region_settings_forest_trail( native_flex_writer &json,
        const sol::table &options );
void write_static_region_settings_forest_mapgen( native_flex_writer &json,
        const sol::table &options );
void write_static_region_settings_terrain_furniture( native_flex_writer &json,
        const sol::table &options );
void write_static_region_terrain_furniture( native_flex_writer &json, const sol::table &options );
void write_static_region_settings_map_extras( native_flex_writer &json, const sol::table &options );
void write_static_forest_biome_component( native_flex_writer &json, const sol::table &options );
void write_static_forest_biome_mapgen( native_flex_writer &json, const sol::table &options );
void write_static_map_extra( native_flex_writer &json, const sol::table &options );
void write_static_map_extra_collection( native_flex_writer &json, const sol::table &options );
void write_static_trait_migration( native_flex_writer &json, const sol::table &options );
void write_static_camp_migration( native_flex_writer &json, const sol::table &options );
void write_static_mod_migration( native_flex_writer &json, const sol::table &options );
void write_static_climate_station( native_flex_writer &json, const sol::table &options );
void write_static_ascii_art( native_flex_writer &json, const sol::table &options );
void write_static_vehicle_group( native_flex_writer &json, const sol::table &options );
void write_static_mutation_type( native_flex_writer &json, const sol::table &options );
void install_static_widget_conditions( sol::state &lua, sol::table &content );
void write_static_widget( native_flex_writer &json, const sol::table &options );

// Harvest, Constructions, Faults, Fields, Tiles, Traps
void write_static_harvest( native_flex_writer &json, const sol::table &options );
void write_static_construction_requirement( native_flex_writer &json, const sol::table &entry );
void write_static_construction_quality( native_flex_writer &json, const sol::table &options );
void write_static_fault( native_flex_writer &json, const sol::table &options );
void write_static_fault_fix( native_flex_writer &json, const sol::table &options );
void write_static_construction( native_flex_writer &json, const sol::table &options );
void write_static_tile_unit( native_flex_writer &json, const sol::table &options,
                             const char *field, const char *native );
void write_static_tile_temperatures( native_flex_writer &json, const sol::table &options,
                                     const char *field, const char *native );
void write_static_tile_drops( native_flex_writer &json, const sol::table &options,
                              const char *field, const char *native );
void write_static_tile_bash( native_flex_writer &json, const sol::table &options );
void write_static_field_type( native_flex_writer &json, const sol::table &options );
void write_static_tile_workbench( native_flex_writer &json, const sol::table &options );
void write_static_tile_crop_climate( native_flex_writer &json, const sol::table &options );
void write_static_tile_terrain( native_flex_writer &json, const sol::table &options );
void write_static_tile_furniture( native_flex_writer &json, const sol::table &options );
void write_static_trap( native_flex_writer &json, const sol::table &options );

// Character, Professions, Missions, Scenarios
void write_static_named_definition( native_flex_writer &json, const sol::table &options );
void write_static_proficiency_category( native_flex_writer &json, const sol::table &options );
void write_static_proficiency( native_flex_writer &json, const sol::table &options );
void write_static_start_location( native_flex_writer &json, const sol::table &options );
void write_static_pet_slot( native_flex_writer &json, const sol::table &options );
void write_static_riding_config( native_flex_writer &json, const sol::table &options );
void write_static_ter_furn_migration( native_flex_writer &json, const sol::table &options );
void write_static_recipe_category( native_flex_writer &json, const sol::table &options );
void write_static_addiction_type( native_flex_writer &json, const sol::table &options );
void write_static_spawn_entry( native_flex_writer &json, const sol::object &value );
void write_static_mission( native_flex_writer &json, const sol::table &options,
                           const std::string &source );
void write_static_scenario( native_flex_writer &json, const sol::table &options );
void write_static_profession( native_flex_writer &json, const sol::table &options );

// Vehicles, NPCs, Achievements, Martial Arts, Magic, Spells
void write_static_vehicle_part_powertrain( native_flex_writer &json, const sol::table &options );
void write_static_vehicle_powertrain( native_flex_writer &json, const sol::table &options );
void write_static_vehicle_part( native_flex_writer &json, const sol::table &options );
void write_static_vehicle( native_flex_writer &json, const sol::table &options );
void write_static_npc( native_flex_writer &json, const sol::table &options );
void write_static_npc_class( native_flex_writer &json, const sol::table &options,
                             const std::string &mod );
void write_static_achievement( native_flex_writer &json, const sol::table &options );
void write_static_technique( native_flex_writer &json, const sol::table &options );
void write_static_martial_art( native_flex_writer &json, const sol::table &options );
void write_static_magic_type( native_flex_writer &json, const sol::table &options );
void write_static_spell( native_flex_writer &json, const sol::table &options,
                         const std::string &source );

} // namespace cata::lua_platform::loader_detail

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_LOADER_STATIC_WRITERS_H
