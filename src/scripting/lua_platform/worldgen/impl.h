#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLDGEN_IMPL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLDGEN_IMPL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/worldgen/handles.h" // IWYU pragma: export

namespace cata::lua_platform
{

using namespace worldgen_detail;

struct worldgen_validate_state {
    std::set<std::string> region_settings_ravine_ids;
    std::set<std::string> region_settings_lake_ids;
    std::set<std::string> region_settings_ocean_ids;
    std::set<std::string> region_settings_forest_ids;
    std::set<std::string> region_settings_river_ids;
    std::set<std::string> region_settings_forest_mapgen_ids;
    std::set<std::string> region_settings_map_extras_ids;
    std::set<std::string> region_settings_terrain_furniture_ids;
    std::set<std::string> region_settings_forest_trail_ids;
    std::set<std::string> region_settings_highway_ids;
    std::set<std::string> forest_biome_component_ids;
};

struct worldgen_content_transaction::impl {
    impl( std::string owner_id, const std::size_t owner_generation ) :
        owner( std::move( owner_id ) ), generation( owner_generation ),
        token( std::make_shared<owner_token>( owner_token{ owner, generation,
                handle_lifecycle::building } ) ) {}

    std::string owner;
    std::size_t generation = 0;
    std::shared_ptr<owner_token> token;
    bool applied = false;
    mutable bool finalization_validated = false;

    std::vector<region_settings_ravine_registration> region_settings_ravines;
    std::vector<region_settings_lake_registration> region_settings_lakes;
    std::vector<region_settings_ocean_registration> region_settings_oceans;
    std::vector<region_settings_forest_registration> region_settings_forests;
    std::vector<region_settings_river_registration> region_settings_rivers;
    std::vector<region_settings_forest_mapgen_registration> region_settings_forest_mapgens;
    std::vector<region_settings_map_extras_registration> region_settings_map_extrases;
    std::vector<region_settings_terrain_furniture_registration> region_settings_terrain_furnitures;
    std::vector<region_settings_forest_trail_registration> region_settings_forest_trails;
    std::vector<region_settings_highway_registration> region_settings_highways;
    std::vector<region_settings_registration> region_settings;
    std::vector<option_slider_registration> option_sliders;
    std::vector<dimension_region_layout_registration> dimension_region_layouts;
    std::vector<dimension_registration> dimensions;
    std::vector<omt_placeholder_registration> omt_placeholders;
    std::vector<region_terrain_furniture_registration> region_terrain_furnitures;
    std::vector<forest_biome_component_registration> forest_biome_components;
    std::vector<city_registration> cities;
    std::vector<faction_mission_registration> faction_missions;
    std::vector<region_settings_city_registration> region_settings_cities;
    std::vector<forest_biome_mapgen_registration> forest_biome_mapgens;

    std::vector<std::pair<region_settings_ravine_id, std::optional<region_settings_ravine>>>
    region_settings_ravine_undo;
    std::vector<std::pair<region_settings_lake_id, std::optional<region_settings_lake>>>
    region_settings_lake_undo;
    std::vector<std::pair<region_settings_ocean_id, std::optional<region_settings_ocean>>>
    region_settings_ocean_undo;
    std::vector<std::pair<region_settings_forest_id, std::optional<region_settings_forest>>>
    region_settings_forest_undo;
    std::vector<std::pair<region_settings_river_id, std::optional<region_settings_river>>>
    region_settings_river_undo;
    std::vector<std::pair<region_settings_forest_mapgen_id,
        std::optional<region_settings_forest_mapgen>>>
        region_settings_forest_mapgen_undo;
    std::vector<std::pair<region_settings_map_extras_id,
        std::optional<region_settings_map_extras>>>
        region_settings_map_extras_undo;
    std::vector<std::pair<region_settings_terrain_furniture_id,
        std::optional<region_settings_terrain_furniture>>>
        region_settings_terrain_furniture_undo;
    std::vector<std::pair<region_settings_forest_trail_id,
        std::optional<region_settings_forest_trail>>>
        region_settings_forest_trail_undo;
    std::vector<std::pair<region_settings_highway_id,
        std::optional<region_settings_highway>>>
        region_settings_highway_undo;
    std::vector<std::pair<region_settings_id, std::optional<::region_settings>>>
    region_settings_undo;
    std::vector<std::pair<option_slider_id, std::optional<option_slider>>>
    option_slider_undo;
    std::vector<std::pair<dimension_region_layout_id,
        std::optional<dimension_region_layout>>> dimension_region_layout_undo;
    std::vector<std::pair<dimension_id, std::optional<dimension_world>>>
    dimension_undo;
    std::vector<std::pair<string_id<map_data_summary>,
        std::optional<map_data_summary>>> omt_placeholder_undo;
    std::vector<std::pair<region_terrain_furniture_id,
        std::optional<region_terrain_furniture>>> region_terrain_furniture_undo;
    std::vector<std::pair<forest_biome_component_id,
        std::optional<forest_biome_component>>> forest_biome_component_undo;
    std::vector<std::pair<city_id, std::optional<city>>> city_undo;
    std::vector<std::pair<faction_mission_id,
        std::optional<faction_mission>>> faction_mission_undo;
    std::vector<std::pair<region_settings_city_id,
        std::optional<region_settings_city>>> region_settings_city_undo;
    std::vector<std::pair<forest_biome_mapgen_id,
        std::optional<forest_biome_mapgen>>> forest_biome_mapgen_undo;

    void validate_regions( const worldgen_validation_index &index,
                           bool check_engine_state,
                           worldgen_validate_state &state ) const;
    void validate_world( const worldgen_validation_index &index,
                         bool check_engine_state,
                         const worldgen_validate_state &state ) const;
    void apply_regions();
    void apply_world();
};

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLDGEN_IMPL_H
