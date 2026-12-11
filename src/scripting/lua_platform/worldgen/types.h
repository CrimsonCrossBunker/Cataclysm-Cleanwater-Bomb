#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLDGEN_TYPES_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLDGEN_TYPES_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/worldgen/types_common.h"

namespace cata::lua_platform::worldgen_detail
{

struct region_settings_ravine_definition_data {
    std::string id;
    std::int64_t num_ravines = 0;
    std::int64_t ravine_range = 45;
    std::int64_t ravine_width = 1;
    std::int64_t ravine_depth = -3;
    bool registered = false;
};

struct region_settings_lake_alias_data {
    std::string om_terrain;
    std::string alias;
    std::string match_type = "exact";
};

struct region_settings_lake_definition_data {
    std::string id;
    double noise_threshold_lake = 0.25;
    std::int64_t lake_size_min = 20;
    std::int64_t lake_depth = -5;
    bool invert_lakes = false;
    std::string surface = "lake_surface";
    std::string shore = "lake_shore";
    std::string interior = "lake_water_cube";
    std::string bed = "lake_bed";
    std::vector<std::string> shore_extendable_overmap_terrain;
    std::vector<region_settings_lake_alias_data> shore_extendable_overmap_terrain_aliases;
    bool registered = false;
};

struct region_settings_ocean_definition_data {
    std::string id;
    double noise_threshold_ocean = 0.25;
    std::int64_t ocean_size_min = 100;
    std::int64_t ocean_depth = -9;
    std::optional<std::int64_t> ocean_start_north;
    std::optional<std::int64_t> ocean_start_east;
    std::optional<std::int64_t> ocean_start_west;
    std::optional<std::int64_t> ocean_start_south;
    std::int64_t sandy_beach_width = 2;
    bool registered = false;
};

struct region_settings_forest_definition_data {
    std::string id;
    double noise_threshold_forest = 0.25;
    double noise_threshold_forest_thick = 0.3;
    double noise_threshold_swamp_adjacent_water = 0.3;
    double noise_threshold_swamp_isolated = 0.6;
    std::int64_t river_floodplain_buffer_distance_min = 3;
    std::int64_t river_floodplain_buffer_distance_max = 15;
    double forest_threshold_limit = 0.395;
    std::array<float, 4> forest_threshold_increase = { { 0.0f, 0.0f, 0.0f, 0.0f } };
    bool registered = false;
};

struct region_settings_river_definition_data {
    std::string id;
    std::int64_t river_scale = 1;
    double river_frequency = 1.5;
    double river_branch_chance = 64.0;
    double river_branch_remerge_chance = 4.0;
    double river_branch_scale_decrease = 1.0;
    bool registered = false;
};

struct region_settings_forest_mapgen_definition_data {
    std::string id;
    std::vector<std::string> biomes;
    bool registered = false;
};

struct region_settings_map_extras_definition_data {
    std::string id;
    std::vector<std::string> extras;
    bool registered = false;
};

struct region_settings_terrain_furniture_definition_data {
    std::string id;
    std::vector<std::string> ter_furn;
    bool registered = false;
};

struct region_settings_forest_trail_definition_data {
    std::string id;
    std::int64_t chance = 1;
    std::int64_t border_point_chance = 2;
    std::int64_t minimum_forest_size = 50;
    std::int64_t random_point_min = 4;
    std::int64_t random_point_max = 50;
    std::int64_t random_point_size_scalar = 100;
    std::int64_t trailhead_chance = 1;
    std::int64_t trailhead_road_distance = 6;
    std::vector<std::pair<std::string, std::int64_t>> trailheads;
    bool registered = false;
};

struct region_settings_highway_definition_data {
    std::string id;
    std::int64_t width_of_segments = 2;
    double straightness_chance = 0.6;
    std::string reserved_terrain_id;
    std::string reserved_terrain_water_id;
    std::string segment_flat_special;
    std::string segment_ramp_special;
    std::string segment_road_bridge_special;
    std::string segment_bridge_special;
    std::string segment_bridge_supports_special;
    std::string segment_overpass_special;
    std::string clockwise_slant_special;
    std::string counterclockwise_slant_special;
    std::string fallback_onramp_special;
    std::string fallback_bend_special;
    std::string fallback_three_way_intersection_special;
    std::string fallback_four_way_intersection_special;
    std::string fallback_supports;
    std::vector<std::pair<std::string, std::int64_t>> four_way_intersections;
    std::vector<std::pair<std::string, std::int64_t>> three_way_intersections;
    std::vector<std::pair<std::string, std::int64_t>> bends;
    std::vector<std::pair<std::string, std::int64_t>> road_connections;
    std::vector<std::pair<std::string, std::int64_t>> interchanges;
    bool registered = false;
};

struct region_settings_definition_data {
    std::string id;
    std::string extends;
    std::vector<std::string> default_oter;
    std::vector<std::pair<std::string, std::int64_t>> default_groundcover;
    bool default_groundcover_set = false;
    std::string cities;
    std::string forest_composition;
    std::optional<std::string> forest_trails;
    std::string weather;
    std::optional<std::string> forests;
    std::optional<std::string> rivers;
    std::optional<std::string> lakes;
    std::optional<std::string> ocean;
    std::optional<std::string> highways;
    std::optional<std::string> ravines;
    std::string map_extras;
    std::string terrain_furniture;
    std::vector<std::string> feature_blacklist;
    std::vector<std::string> feature_whitelist;
    bool replace_blacklist = false;
    bool replace_whitelist = false;
    bool replace_connections = false;
    std::string trail_connection;
    std::string sewer_connection;
    std::string subway_connection;
    std::string rail_connection;
    std::string intra_city_road_connection;
    std::string inter_city_road_connection;
    std::optional<bool> place_swamps;
    std::optional<bool> place_roads;
    std::optional<bool> place_railroads;
    std::optional<bool> place_railroads_before_roads;
    std::optional<bool> place_specials;
    std::optional<bool> neighbor_connections;
    std::optional<double> max_urbanity;
    std::optional<double> npc_spawn_time;
    std::optional<std::array<float, 4>> urbanity_increase;
    bool registered = false;
};

struct omt_placeholder_definition_data {
    std::string id;
    std::array<std::string, 24> grid;
    bool grid_set = false;
    bool registered = false;
};

struct region_terrain_furniture_definition_data {
    std::string id;
    std::string ter_id;
    std::string furn_id;
    std::vector<std::pair<std::string, std::int64_t>> replace_with_terrain;
    std::vector<std::pair<std::string, std::int64_t>> replace_with_furniture;
    bool registered = false;
};

struct forest_biome_component_definition_data {
    std::string id;
    std::int64_t chance = 0;
    std::int64_t sequence = 0;
    std::vector<std::pair<std::string, std::int64_t>> types;
    bool registered = false;
};

struct city_definition_data {
    std::string id;
    std::int64_t database_id = 0;
    bool database_id_set = false;
    std::string name;
    std::int64_t population = 0;
    std::int64_t size = -1;
    std::array<std::int64_t, 2> pos_om = {};
    bool pos_om_set = false;
    std::array<std::int64_t, 2> pos = {};
    bool pos_set = false;
    bool registered = false;
};

struct faction_mission_definition_data {
    std::string id;
    detail::authored_text name;
    detail::authored_text description;
    std::string skill;
    std::string difficulty;
    std::string risk;
    std::string activity;
    detail::authored_text time;
    std::int64_t positions = 0;
    detail::authored_text items_label;
    std::vector<detail::authored_text> items_possibilities;
    std::vector<detail::authored_text> effects;
    detail::authored_text footer;
    bool registered = false;
};

struct region_settings_city_definition_data {
    std::string id;
    std::string extends;
    std::optional<bool> is_megacity;
    std::optional<std::int64_t> city_size;
    std::optional<std::int64_t> city_spacing;
    std::optional<std::int64_t> shop_radius;
    std::optional<std::int64_t> shop_sigma;
    std::optional<std::int64_t> park_radius;
    std::optional<std::int64_t> park_sigma;
    std::optional<std::string> name_snippet;
    std::vector<std::pair<std::string, std::int64_t>> houses;
    bool replace_houses = false;
    std::vector<std::pair<std::string, std::int64_t>> shops;
    bool replace_shops = false;
    std::vector<std::pair<std::string, std::int64_t>> parks;
    bool replace_parks = false;
    bool registered = false;
};

struct forest_biome_terrain_furniture_data {
    std::string ter_id;
    std::int64_t chance = 0;
    std::vector<std::pair<std::string, std::int64_t>> furniture;
};

struct forest_biome_mapgen_definition_data {
    std::string id;
    std::vector<std::string> terrains;
    std::vector<std::string> components;
    std::vector<std::pair<std::string, std::int64_t>> groundcover;
    std::vector<forest_biome_terrain_furniture_data> terrain_furniture;
    std::int64_t sparseness_adjacency_factor = 0;
    std::string item_group;
    std::int64_t item_group_chance = 0;
    std::int64_t item_spawn_iterations = 0;
    bool registered = false;
};

using region_settings_ravine_registration =
    catalog_registration<region_settings_ravine_definition_data>;
using region_settings_lake_registration =
    catalog_registration<region_settings_lake_definition_data>;
using region_settings_ocean_registration =
    catalog_registration<region_settings_ocean_definition_data>;
using region_settings_forest_registration =
    catalog_registration<region_settings_forest_definition_data>;
using region_settings_river_registration =
    catalog_registration<region_settings_river_definition_data>;
using region_settings_forest_mapgen_registration =
    catalog_registration<region_settings_forest_mapgen_definition_data>;
using region_settings_map_extras_registration =
    catalog_registration<region_settings_map_extras_definition_data>;
using region_settings_terrain_furniture_registration =
    catalog_registration<region_settings_terrain_furniture_definition_data>;
using region_settings_forest_trail_registration =
    catalog_registration<region_settings_forest_trail_definition_data>;
using region_settings_highway_registration =
    catalog_registration<region_settings_highway_definition_data>;
using region_settings_registration =
    catalog_registration<region_settings_definition_data>;
using option_slider_registration =
    catalog_registration<detail::option_slider_native_definition>;
using dimension_registration =
    catalog_registration<detail::dimension_native_definition>;
using dimension_region_layout_registration =
    catalog_registration<detail::dimension_region_layout_native_definition>;
using omt_placeholder_registration =
    catalog_registration<omt_placeholder_definition_data>;
using region_terrain_furniture_registration =
    catalog_registration<region_terrain_furniture_definition_data>;
using forest_biome_component_registration =
    catalog_registration<forest_biome_component_definition_data>;
using city_registration = catalog_registration<city_definition_data>;
using faction_mission_registration = catalog_registration<faction_mission_definition_data>;
using region_settings_city_registration =
    catalog_registration<region_settings_city_definition_data>;
using forest_biome_mapgen_registration =
    catalog_registration<forest_biome_mapgen_definition_data>;

} // namespace cata::lua_platform::worldgen_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLDGEN_TYPES_H
