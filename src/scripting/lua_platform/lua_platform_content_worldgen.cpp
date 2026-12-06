#include "scripting/lua_platform/lua_platform_content_worldgen.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/worldgen/impl.h"

namespace cata::lua_platform
{

#define WG_T( H, D, K ) using self_t = H; using data_t = D; static constexpr const char *kind_name = K;
#define WG_ID std::string id() const { return read_handle_id( token, *definition, kind_name ); }
#define WG_SET( M, T ) self_t &M( T v ) { return set_handle_field( *this, &data_t::M, v ); }
#define WG_C1( M, FN, A1 ) self_t &M( A1 a1 ) { worldgen_detail::FN( token, *definition, a1 ); return *this; }
#define WG_C2( M, FN, A1, A2 ) self_t &M( A1 a1, A2 a2 ) { worldgen_detail::FN( token, *definition, a1, a2 ); return *this; }
#define WG_C3( M, FN, A1, A2, A3 ) self_t &M( A1 a1, A2 a2, A3 a3 ) { worldgen_detail::FN( token, *definition, a1, a2, a3 ); return *this; }
#define WG_LKT( M, F, E ) self_t &M( const std::string &v ) { lake_ter( token, *definition, &data_t::F, E, v ); return *this; }
#define WG_OCE( M ) self_t &M( const sol::object &v ) { ocean_start_edge( token, *definition, &data_t::M, #M, v ); return *this; }
#define WG_FOF( M, E ) self_t &M( double v ) { forest_finite_threshold( token, *definition, &data_t::M, E, v ); return *this; }
#define WG_RVF( M, E ) self_t &M( double v ) { river_finite( token, *definition, &data_t::M, E, v ); return *this; }
#define WG_HWB( M, F, E ) self_t &M( const std::string &s, std::int64_t w ) { highway_weighted( token, *definition, &data_t::F, E, s, w ); return *this; }
#define WG_RSP( M ) self_t &M( const sol::object &v ) { region_settings_profile( token, *definition, &data_t::M, #M, v ); return *this; }
#define WG_RSF( M, F ) self_t &M( const std::string &f ) { region_settings_feature_flag( token, *definition, &data_t::F, f ); return *this; }
#define WG_FMT( M, F, N ) self_t &M( const sol::object &v ) { fm_text( token, *definition, &data_t::F, N, v ); return *this; }
#define WG_FMA( M, F, N, E1, E2 ) self_t &M( const sol::object &v ) { fm_append_text( token, *definition, &data_t::F, N, E1, E2, v ); return *this; }
#define WG_FMS( M, F, N ) self_t &M( const sol::table &t ) { fm_set_texts( token, *definition, &data_t::F, N, t ); return *this; }
#define WG_RSN( M, E ) self_t &M( std::int64_t v ) { rsc_nonneg( token, *definition, &data_t::M, E, v ); return *this; }
#define WG_RSB( M, F, R, E, L ) self_t &M( const std::string &s, std::int64_t w ) { rsc_bin_entry( token, *definition, &data_t::F, E, s, w ); return *this; } \
    self_t &add_##M( const std::string &s, std::int64_t w ) { return M( s, w ); } \
    self_t &F( const sol::table &t ) { rsc_bin_table( token, *definition, &data_t::F, &data_t::R, L, t ); return *this; }
#define WG_FBN( M, E ) self_t &M( std::int64_t v ) { fbm_nonneg( token, *definition, &data_t::M, E, v ); return *this; }

struct region_settings_ravine_definition_handle {
    std::shared_ptr<region_settings_ravine_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( region_settings_ravine_definition_handle, region_settings_ravine_definition_data,
          "region settings ravine" )
    WG_SET( num_ravines, std::int64_t )
    WG_SET( ravine_range, std::int64_t )
    WG_SET( ravine_width, std::int64_t )
    WG_SET( ravine_depth, std::int64_t )
    WG_ID
};

struct region_settings_lake_definition_handle {
    std::shared_ptr<region_settings_lake_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( region_settings_lake_definition_handle, region_settings_lake_definition_data,
          "region settings lake" )
    WG_C1( noise_threshold_lake, lake_noise_threshold, double )
    WG_SET( lake_size_min, std::int64_t )
    WG_SET( lake_depth, std::int64_t )
    WG_SET( invert_lakes, bool )
    WG_LKT( surface_ter, surface, "lake surface terrain cannot be empty" )
    WG_LKT( shore_ter, shore, "lake shore terrain cannot be empty" )
    WG_LKT( interior_ter, interior, "lake interior terrain cannot be empty" )
    WG_LKT( bed_ter, bed, "lake bed terrain cannot be empty" )
    WG_C1( shore_extendable_terrain, lake_shore_extendable_terrain, const std::string & )
    self_t &shore_extendable_alias(
        const sol::object &o, sol::optional<std::string> a = sol::nullopt,
        const sol::optional<std::string> &m = sol::nullopt ) {
        lake_shore_extendable_alias( token, *definition, o, a, m );
        return *this;
    }
    WG_ID
};

struct region_settings_ocean_definition_handle {
    std::shared_ptr<region_settings_ocean_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( region_settings_ocean_definition_handle, region_settings_ocean_definition_data,
          "region settings ocean" )
    WG_C1( noise_threshold_ocean, ocean_noise_threshold, double )
    WG_SET( ocean_size_min, std::int64_t )
    WG_SET( ocean_depth, std::int64_t )
    WG_OCE( ocean_start_north )
    WG_OCE( ocean_start_east )
    WG_OCE( ocean_start_west )
    WG_OCE( ocean_start_south )
    WG_SET( sandy_beach_width, std::int64_t )
    WG_ID
};

struct region_settings_forest_definition_handle {
    std::shared_ptr<region_settings_forest_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( region_settings_forest_definition_handle, region_settings_forest_definition_data,
          "region settings forest" )
    WG_FOF( noise_threshold_forest, "forest noise threshold must be finite" )
    WG_FOF( noise_threshold_forest_thick, "thick forest noise threshold must be finite" )
    WG_FOF( noise_threshold_swamp_adjacent_water,
            "swamp adjacent water noise threshold must be finite" )
    WG_FOF( noise_threshold_swamp_isolated, "swamp isolated noise threshold must be finite" )
    WG_SET( river_floodplain_buffer_distance_min, std::int64_t )
    WG_SET( river_floodplain_buffer_distance_max, std::int64_t )
    WG_FOF( forest_threshold_limit, "forest threshold limit must be finite" )
    WG_C1( forest_threshold_increase, forest_threshold_increase, const sol::table & )
    WG_ID
};

struct region_settings_river_definition_handle {
    std::shared_ptr<region_settings_river_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( region_settings_river_definition_handle, region_settings_river_definition_data,
          "region settings river" )
    WG_C1( river_scale, river_scale_val, std::int64_t )
    WG_RVF( river_frequency, "river_frequency must be finite" )
    WG_RVF( river_branch_chance, "river_branch_chance must be finite" )
    WG_RVF( river_branch_remerge_chance, "river_branch_remerge_chance must be finite" )
    WG_RVF( river_branch_scale_decrease, "river_branch_scale_decrease must be finite" )
    WG_ID
};

struct region_settings_forest_mapgen_definition_handle {
    std::shared_ptr<region_settings_forest_mapgen_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( region_settings_forest_mapgen_definition_handle,
          region_settings_forest_mapgen_definition_data, "region settings forest mapgen" )
    WG_C1( biome, forest_mapgen_biome, const std::string & )
    WG_C1( biomes, forest_mapgen_biomes, const sol::table & )
    WG_ID
};

struct region_settings_map_extras_definition_handle {
    std::shared_ptr<region_settings_map_extras_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( region_settings_map_extras_definition_handle,
          region_settings_map_extras_definition_data, "region settings map extras" )
    WG_C1( extra, map_extras_extra, const std::string & )
    WG_C1( extras, map_extras_extras, const sol::table & )
    WG_ID
};

struct region_settings_terrain_furniture_definition_handle {
    std::shared_ptr<region_settings_terrain_furniture_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( region_settings_terrain_furniture_definition_handle,
          region_settings_terrain_furniture_definition_data, "region settings terrain furniture" )
    WG_C1( terrain_furniture, terrain_furniture_entry, const std::string & )
    WG_C1( ter_furn, terrain_furniture_table, const sol::table & )
    WG_ID
};

struct region_settings_forest_trail_definition_handle {
    std::shared_ptr<region_settings_forest_trail_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( region_settings_forest_trail_definition_handle,
          region_settings_forest_trail_definition_data, "region settings forest trail" )
    WG_SET( chance, std::int64_t )
    WG_SET( border_point_chance, std::int64_t )
    WG_SET( minimum_forest_size, std::int64_t )
    WG_SET( random_point_min, std::int64_t )
    WG_SET( random_point_max, std::int64_t )
    WG_SET( random_point_size_scalar, std::int64_t )
    WG_SET( trailhead_chance, std::int64_t )
    WG_SET( trailhead_road_distance, std::int64_t )
    WG_C2( trailhead, forest_trail_trailhead, const std::string &, std::int64_t )
    WG_C2( add_trailhead, forest_trail_trailhead, const std::string &, std::int64_t )
    WG_ID
};

struct region_settings_highway_definition_handle {
    std::shared_ptr<region_settings_highway_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( region_settings_highway_definition_handle,
          region_settings_highway_definition_data, "region settings highway" )
    WG_SET( width_of_segments, std::int64_t )
    WG_C1( straightness_chance, highway_straightness, double )
    WG_SET( reserved_terrain_id, const std::string & )
    WG_SET( reserved_terrain_water_id, const std::string & )
    WG_SET( segment_flat_special, const std::string & )
    WG_SET( segment_ramp_special, const std::string & )
    WG_SET( segment_road_bridge_special, const std::string & )
    WG_SET( segment_bridge_special, const std::string & )
    WG_SET( segment_bridge_supports_special, const std::string & )
    WG_SET( segment_overpass_special, const std::string & )
    WG_SET( clockwise_slant_special, const std::string & )
    WG_SET( counterclockwise_slant_special, const std::string & )
    WG_SET( fallback_onramp_special, const std::string & )
    WG_SET( fallback_bend_special, const std::string & )
    WG_SET( fallback_three_way_intersection_special, const std::string & )
    WG_SET( fallback_four_way_intersection_special, const std::string & )
    WG_SET( fallback_supports, const std::string & )
    WG_HWB( four_way_intersection, four_way_intersections,
            "highway four_way_intersection needs an id and positive weight" )
    WG_HWB( three_way_intersection, three_way_intersections,
            "highway three_way_intersection needs an id and positive weight" )
    WG_HWB( bend, bends, "highway bend needs an id and positive weight" )
    WG_HWB( road_connection, road_connections,
            "highway road_connection needs an id and positive weight" )
    WG_HWB( interchange, interchanges, "highway interchange needs an id and positive weight" )
    WG_ID
};

struct region_settings_definition_handle {
    std::shared_ptr<region_settings_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( region_settings_definition_handle, region_settings_definition_data, "region settings" )
    WG_C1( default_oter, region_settings_default_oter, const sol::table & )
    WG_C1( default_groundcover, region_settings_default_groundcover, const sol::table & )
    WG_C2( groundcover, region_settings_groundcover, const std::string &, std::int64_t )
    WG_RSF( feature_blacklisted, feature_blacklist )
    WG_RSF( feature_whitelisted, feature_whitelist )
    WG_SET( cities, const std::string & )
    WG_SET( forest_composition, const std::string & )
    WG_SET( weather, const std::string & )
    WG_SET( map_extras, const std::string & )
    WG_SET( terrain_furniture, const std::string & )
    WG_SET( trail_connection, const std::string & )
    WG_SET( sewer_connection, const std::string & )
    WG_SET( subway_connection, const std::string & )
    WG_SET( rail_connection, const std::string & )
    WG_SET( intra_city_road_connection, const std::string & )
    WG_SET( inter_city_road_connection, const std::string & )
    WG_RSP( forest_trails )
    WG_RSP( forests )
    WG_RSP( rivers )
    WG_RSP( lakes )
    WG_RSP( ocean )
    WG_RSP( highways )
    WG_RSP( ravines )
    WG_SET( place_swamps, bool )
    WG_SET( place_roads, bool )
    WG_SET( place_railroads, bool )
    WG_SET( place_railroads_before_roads, bool )
    WG_SET( place_specials, bool )
    WG_SET( neighbor_connections, bool )
    WG_C1( max_urbanity, region_settings_max_urbanity, double )
    WG_C1( urbanity_increase, region_settings_urbanity_increase, const sol::table & )
    WG_ID
};

struct option_slider_definition_handle {
    std::shared_ptr<detail::option_slider_native_definition> definition;
    std::shared_ptr<owner_token> token;
    WG_T( option_slider_definition_handle, detail::option_slider_native_definition, "option slider" )
    WG_SET( name, const std::string & )
    WG_SET( context, const std::string & )
    WG_SET( default_level, std::int64_t )
    WG_C1( levels, option_slider_levels, const sol::table & )
    WG_C1( level, option_slider_level, const sol::table & )
    WG_ID
};

struct dimension_definition_handle {
    std::shared_ptr<detail::dimension_native_definition> definition;
    std::shared_ptr<owner_token> token;
    WG_T( dimension_definition_handle, detail::dimension_native_definition, "dimension" )
    WG_SET( region_layout, const std::string & )
    WG_ID
};

struct dimension_region_layout_definition_handle {
    std::shared_ptr<detail::dimension_region_layout_native_definition> definition;
    std::shared_ptr<owner_token> token;
    WG_T( dimension_region_layout_definition_handle,
          detail::dimension_region_layout_native_definition, "dimension region layout" )
    WG_SET( generation_mode, const std::string & )
    WG_SET( uniform_region, const std::string & )
    WG_ID
};

struct omt_placeholder_definition_handle {
    std::shared_ptr<omt_placeholder_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( omt_placeholder_definition_handle, omt_placeholder_definition_data,
          "overmap terrain placeholder" )
    WG_C1( grid, omt_placeholder_grid, const sol::table & )
    WG_ID
};

struct region_terrain_furniture_definition_handle {
    std::shared_ptr<region_terrain_furniture_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( region_terrain_furniture_definition_handle,
          region_terrain_furniture_definition_data, "region terrain furniture" )
    WG_SET( ter_id, const std::string & )
    WG_SET( furn_id, const std::string & )
    WG_C2( replace_terrain, rtf_replace_terrain, const std::string &, std::int64_t )
    WG_C2( replace_with_terrain, rtf_replace_terrain, const std::string &, std::int64_t )
    WG_C2( replace_furniture, rtf_replace_furniture, const std::string &, std::int64_t )
    WG_C2( replace_with_furniture, rtf_replace_furniture, const std::string &, std::int64_t )
    WG_ID
};

struct forest_biome_component_definition_handle {
    std::shared_ptr<forest_biome_component_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( forest_biome_component_definition_handle,
          forest_biome_component_definition_data, "forest biome component" )
    WG_SET( chance, std::int64_t )
    WG_SET( sequence, std::int64_t )
    WG_C2( type, fbc_type, const std::string &, std::int64_t )
    WG_C2( add_type, fbc_type, const std::string &, std::int64_t )
    WG_ID
};

struct city_definition_handle {
    std::shared_ptr<city_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( city_definition_handle, city_definition_data, "city" )
    WG_C1( database_id, city_database_id, std::int64_t )
    WG_SET( name, const std::string & )
    WG_C1( population, city_population, std::int64_t )
    WG_C1( size, city_size, std::int64_t )
    // NOLINTNEXTLINE(cata-xy)
    WG_C2( pos_om, city_pos_om, std::int64_t, std::int64_t )
    WG_C1( pos_om_table, city_pos_om_table, const sol::table & )
    // NOLINTNEXTLINE(cata-xy)
    WG_C2( pos, city_pos, std::int64_t, std::int64_t )
    WG_C1( pos_table, city_pos_table, const sol::table & )
    WG_ID
};

struct faction_mission_definition_handle {
    std::shared_ptr<faction_mission_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( faction_mission_definition_handle, faction_mission_definition_data, "faction_mission" )
    WG_FMT( name, name, "faction_mission name" )
    WG_FMT( desc, description, "faction_mission description" )
    WG_FMT( description, description, "faction_mission description" )
    WG_SET( skill, const std::string & )
    WG_SET( difficulty, const std::string & )
    WG_SET( risk, const std::string & )
    WG_SET( activity, const std::string & )
    WG_FMT( time, time, "faction_mission time" )
    WG_C1( positions, fm_positions, std::int64_t )
    WG_FMT( items_label, items_label, "faction_mission items_label" )
    WG_FMA( items_possibility, items_possibilities, "faction_mission items_possibility",
            "faction_mission items_possibility needs non-empty text",
            "faction_mission items_possibilities exceeds Platform limit" )
    self_t &add_items_possibility( const sol::object &v ) {
        return items_possibility( v );
    }
    WG_FMS( items_possibilities, items_possibilities, "faction_mission items_possibilities" )
    WG_FMA( effect, effects, "faction_mission effect", "faction_mission effect needs non-empty text",
            "faction_mission effects exceeds Platform limit" )
    self_t &add_effect( const sol::object &v ) {
        return effect( v );
    }
    WG_FMS( effects, effects, "faction_mission effects" )
    WG_FMT( footer, footer, "faction_mission footer" )
    WG_ID
};

struct region_settings_city_definition_handle {
    std::shared_ptr<region_settings_city_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( region_settings_city_definition_handle, region_settings_city_definition_data,
          "region_settings_city" )
    WG_SET( is_megacity, bool )
    WG_C1( city_size, rsc_city_size, std::int64_t )
    WG_C1( city_spacing, rsc_city_spacing, std::int64_t )
    WG_RSN( shop_radius, "region_settings_city shop_radius must be a non-negative integer" )
    WG_RSN( shop_sigma, "region_settings_city shop_sigma must be a non-negative integer" )
    WG_RSN( park_radius, "region_settings_city park_radius must be a non-negative integer" )
    WG_RSN( park_sigma, "region_settings_city park_sigma must be a non-negative integer" )
    WG_SET( name_snippet, const std::string & )
    WG_RSB( house, houses, replace_houses, "region_settings_city house needs an id and positive weight",
            "region_settings_city houses" )
    WG_RSB( shop, shops, replace_shops, "region_settings_city shop needs an id and positive weight",
            "region_settings_city shops" )
    WG_RSB( park, parks, replace_parks, "region_settings_city park needs an id and positive weight",
            "region_settings_city parks" )
    WG_ID
};

struct forest_biome_mapgen_definition_handle {
    std::shared_ptr<forest_biome_mapgen_definition_data> definition;
    std::shared_ptr<owner_token> token;
    WG_T( forest_biome_mapgen_definition_handle, forest_biome_mapgen_definition_data,
          "forest_biome_mapgen" )
    WG_C1( sparseness_adjacency_factor, fbm_sparseness, std::int64_t )
    WG_SET( item_group, const std::string & )
    WG_FBN( item_group_chance, "forest_biome_mapgen item_group_chance must be >= 0" )
    WG_FBN( item_spawn_iterations, "forest_biome_mapgen item_spawn_iterations must be >= 0" )
    WG_C1( terrain, fbm_terrain, const std::string & )
    WG_C1( add_terrain, fbm_terrain, const std::string & )
    WG_C1( terrains, fbm_terrains, const sol::table & )
    WG_C1( component, fbm_component, const std::string & )
    WG_C1( add_component, fbm_component, const std::string & )
    WG_C1( components, fbm_components, const sol::table & )
    WG_C2( groundcover_entry, fbm_groundcover_entry, const std::string &, std::int64_t )
    WG_C2( add_groundcover, fbm_groundcover_entry, const std::string &, std::int64_t )
    WG_C1( groundcover, fbm_groundcover, const sol::table & )
    WG_C3( terrain_furniture_entry, fbm_terrain_furniture_entry, const std::string &, std::int64_t,
           const sol::table & )
    WG_C3( add_terrain_furniture, fbm_terrain_furniture_entry, const std::string &, std::int64_t,
           const sol::table & )
    WG_C1( terrain_furniture_table, fbm_terrain_furniture_table, const sol::table & )
    WG_ID
};

#undef WG_T
#undef WG_ID
#undef WG_SET
#undef WG_C1
#undef WG_C2
#undef WG_C3
#undef WG_LKT
#undef WG_OCE
#undef WG_FOF
#undef WG_RVF
#undef WG_HWB
#undef WG_RSP
#undef WG_RSF
#undef WG_FMT
#undef WG_FMA
#undef WG_FMS
#undef WG_RSN
#undef WG_RSB
#undef WG_FBN

#define WG_CATALOGS( X ) \
    X( "RegionSettingsRavine", "edit_region_settings_ravine", region_settings_ravine_definition_handle, build_region_settings_ravine, region_settings_ravines ) \
    X( "RegionSettingsLake", "edit_region_settings_lake", region_settings_lake_definition_handle, build_region_settings_lake, region_settings_lakes ) \
    X( "RegionSettingsOcean", "edit_region_settings_ocean", region_settings_ocean_definition_handle, build_region_settings_ocean, region_settings_oceans ) \
    X( "RegionSettingsForest", "edit_region_settings_forest", region_settings_forest_definition_handle, build_region_settings_forest, region_settings_forests ) \
    X( "RegionSettingsRiver", "edit_region_settings_river", region_settings_river_definition_handle, build_region_settings_river, region_settings_rivers ) \
    X( "RegionSettingsForestMapgen", "edit_region_settings_forest_mapgen", region_settings_forest_mapgen_definition_handle, build_region_settings_forest_mapgen, region_settings_forest_mapgens ) \
    X( "RegionSettingsMapExtras", "edit_region_settings_map_extras", region_settings_map_extras_definition_handle, build_region_settings_map_extras, region_settings_map_extrases ) \
    X( "RegionSettingsTerrainFurniture", "edit_region_settings_terrain_furniture", region_settings_terrain_furniture_definition_handle, build_region_settings_terrain_furniture, region_settings_terrain_furnitures ) \
    X( "RegionSettingsForestTrail", "edit_region_settings_forest_trail", region_settings_forest_trail_definition_handle, build_region_settings_forest_trail, region_settings_forest_trails ) \
    X( "RegionSettingsHighway", "edit_region_settings_highway", region_settings_highway_definition_handle, build_region_settings_highway, region_settings_highways ) \
    X( "RegionSettings", "edit_region_settings", region_settings_definition_handle, build_region_settings, region_settings ) \
    X( "OptionSlider", "edit_option_slider", option_slider_definition_handle, build_option_slider, option_sliders ) \
    X( "DimensionRegionLayout", "edit_dimension_region_layout", dimension_region_layout_definition_handle, build_dimension_region_layout, dimension_region_layouts ) \
    X( "Dimension", "edit_dimension", dimension_definition_handle, build_dimension, dimensions ) \
    X( "OmtPlaceholder", "edit_omt_placeholder", omt_placeholder_definition_handle, build_omt_placeholder, omt_placeholders ) \
    X( "RegionTerrainFurniture", "edit_region_terrain_furniture", region_terrain_furniture_definition_handle, build_region_terrain_furniture, region_terrain_furnitures ) \
    X( "ForestBiomeComponent", "edit_forest_biome_component", forest_biome_component_definition_handle, build_forest_biome_component, forest_biome_components ) \
    X( "City", "edit_city", city_definition_handle, build_city, cities ) \
    X( "FactionMission", "edit_faction_mission", faction_mission_definition_handle, build_faction_mission, faction_missions ) \
    X( "RegionSettingsCity", "edit_region_settings_city", region_settings_city_definition_handle, build_region_settings_city, region_settings_cities ) \
    X( "ForestBiomeMapgen", "edit_forest_biome_mapgen", forest_biome_mapgen_definition_handle, build_forest_biome_mapgen, forest_biome_mapgens )

worldgen_content_transaction::worldgen_content_transaction( std::string owner,
        const std::size_t generation ) :
    pimpl_( std::make_unique<impl>( std::move( owner ), generation ) )
{
}

worldgen_content_transaction::~worldgen_content_transaction() = default;

namespace
{

void install_worldgen_usertypes_highways_cities( sol::table &ccb )
{
    ccb.new_usertype<region_settings_highway_definition_handle>(
        "RegionSettingsHighwayDefinition", sol::no_constructor,
        "id", sol::property( &region_settings_highway_definition_handle::id ),
        "width_of_segments", &region_settings_highway_definition_handle::width_of_segments,
        "straightness_chance", &region_settings_highway_definition_handle::straightness_chance,
        "reserved_terrain_id", &region_settings_highway_definition_handle::reserved_terrain_id,
        "reserved_terrain_water_id",
        &region_settings_highway_definition_handle::reserved_terrain_water_id,
        "segment_flat_special", &region_settings_highway_definition_handle::segment_flat_special,
        "segment_ramp_special", &region_settings_highway_definition_handle::segment_ramp_special,
        "segment_road_bridge_special",
        &region_settings_highway_definition_handle::segment_road_bridge_special,
        "segment_bridge_special", &region_settings_highway_definition_handle::segment_bridge_special,
        "segment_bridge_supports_special",
        &region_settings_highway_definition_handle::segment_bridge_supports_special,
        "segment_overpass_special", &region_settings_highway_definition_handle::segment_overpass_special,
        "clockwise_slant_special", &region_settings_highway_definition_handle::clockwise_slant_special,
        "counterclockwise_slant_special",
        &region_settings_highway_definition_handle::counterclockwise_slant_special,
        "fallback_onramp_special",
        &region_settings_highway_definition_handle::fallback_onramp_special,
        "fallback_bend_special", &region_settings_highway_definition_handle::fallback_bend_special,
        "fallback_three_way_intersection_special",
        &region_settings_highway_definition_handle::fallback_three_way_intersection_special,
        "fallback_four_way_intersection_special",
        &region_settings_highway_definition_handle::fallback_four_way_intersection_special,
        "fallback_supports", &region_settings_highway_definition_handle::fallback_supports,
        "four_way_intersection", &region_settings_highway_definition_handle::four_way_intersection,
        "three_way_intersection", &region_settings_highway_definition_handle::three_way_intersection,
        "bend", &region_settings_highway_definition_handle::bend,
        "road_connection", &region_settings_highway_definition_handle::road_connection,
        "interchange", &region_settings_highway_definition_handle::interchange );
    ccb.new_usertype<region_settings_definition_handle>(
        "RegionSettingsDefinition", sol::no_constructor,
        "id", sol::property( &region_settings_definition_handle::id ),
        "default_oter", &region_settings_definition_handle::default_oter,
        "default_groundcover", &region_settings_definition_handle::default_groundcover,
        "groundcover", &region_settings_definition_handle::groundcover,
        "feature_blacklisted", &region_settings_definition_handle::feature_blacklisted,
        "feature_whitelisted", &region_settings_definition_handle::feature_whitelisted,
        "cities", &region_settings_definition_handle::cities,
        "forest_composition", &region_settings_definition_handle::forest_composition,
        "forest_trails", &region_settings_definition_handle::forest_trails,
        "weather", &region_settings_definition_handle::weather,
        "forests", &region_settings_definition_handle::forests,
        "rivers", &region_settings_definition_handle::rivers,
        "lakes", &region_settings_definition_handle::lakes,
        "ocean", &region_settings_definition_handle::ocean,
        "highways", &region_settings_definition_handle::highways,
        "ravines", &region_settings_definition_handle::ravines,
        "map_extras", &region_settings_definition_handle::map_extras,
        "terrain_furniture", &region_settings_definition_handle::terrain_furniture,
        "trail_connection", &region_settings_definition_handle::trail_connection,
        "sewer_connection", &region_settings_definition_handle::sewer_connection,
        "subway_connection", &region_settings_definition_handle::subway_connection,
        "rail_connection", &region_settings_definition_handle::rail_connection,
        "intra_city_road_connection",
        &region_settings_definition_handle::intra_city_road_connection,
        "inter_city_road_connection",
        &region_settings_definition_handle::inter_city_road_connection,
        "place_swamps", &region_settings_definition_handle::place_swamps,
        "place_roads", &region_settings_definition_handle::place_roads,
        "place_railroads", &region_settings_definition_handle::place_railroads,
        "place_railroads_before_roads",
        &region_settings_definition_handle::place_railroads_before_roads,
        "place_specials", &region_settings_definition_handle::place_specials,
        "neighbor_connections", &region_settings_definition_handle::neighbor_connections,
        "max_urbanity", &region_settings_definition_handle::max_urbanity,
        "urbanity_increase", &region_settings_definition_handle::urbanity_increase );
    ccb.new_usertype<option_slider_definition_handle>(
        "OptionSliderDefinition", sol::no_constructor,
        "id", sol::property( &option_slider_definition_handle::id ),
        "name", &option_slider_definition_handle::name,
        "context", &option_slider_definition_handle::context,
        "default_level", &option_slider_definition_handle::default_level,
        "levels", &option_slider_definition_handle::levels,
        "level", &option_slider_definition_handle::level );
    ccb.new_usertype<dimension_region_layout_definition_handle>(
        "DimensionRegionLayoutDefinition", sol::no_constructor,
        "id", sol::property( &dimension_region_layout_definition_handle::id ),
        "generation_mode", &dimension_region_layout_definition_handle::generation_mode,
        "uniform_region", &dimension_region_layout_definition_handle::uniform_region );
    ccb.new_usertype<dimension_definition_handle>(
        "DimensionDefinition", sol::no_constructor,
        "id", sol::property( &dimension_definition_handle::id ),
        "region_layout", &dimension_definition_handle::region_layout );
    ccb.new_usertype<omt_placeholder_definition_handle>(
        "OmtPlaceholderDefinition", sol::no_constructor,
        "id", sol::property( &omt_placeholder_definition_handle::id ),
        "grid", &omt_placeholder_definition_handle::grid );
}

void install_worldgen_usertypes_biomes_missions( sol::table &ccb )
{
    ccb.new_usertype<region_terrain_furniture_definition_handle>(
        "RegionTerrainFurnitureDefinition", sol::no_constructor,
        "id", sol::property( &region_terrain_furniture_definition_handle::id ),
        "ter_id", &region_terrain_furniture_definition_handle::ter_id,
        "furn_id", &region_terrain_furniture_definition_handle::furn_id,
        "replace_terrain", &region_terrain_furniture_definition_handle::replace_terrain,
        "replace_with_terrain", &region_terrain_furniture_definition_handle::replace_with_terrain,
        "replace_furniture", &region_terrain_furniture_definition_handle::replace_furniture,
        "replace_with_furniture", &region_terrain_furniture_definition_handle::replace_with_furniture );
    ccb.new_usertype<forest_biome_component_definition_handle>(
        "ForestBiomeComponentDefinition", sol::no_constructor,
        "id", sol::property( &forest_biome_component_definition_handle::id ),
        "chance", &forest_biome_component_definition_handle::chance,
        "sequence", &forest_biome_component_definition_handle::sequence,
        "type", &forest_biome_component_definition_handle::type,
        "add_type", &forest_biome_component_definition_handle::add_type );
    ccb.new_usertype<city_definition_handle>(
        "CityDefinition", sol::no_constructor,
        "id", sol::property( &city_definition_handle::id ),
        "database_id", &city_definition_handle::database_id,
        "name", &city_definition_handle::name,
        "population", &city_definition_handle::population,
        "size", &city_definition_handle::size,
        "pos_om", sol::overload(
            static_cast<city_definition_handle&( city_definition_handle::* )( std::int64_t, std::int64_t )>
            ( &city_definition_handle::pos_om ),
            &city_definition_handle::pos_om_table ),
        "pos", sol::overload(
            static_cast<city_definition_handle&( city_definition_handle::* )( std::int64_t, std::int64_t )>
            ( &city_definition_handle::pos ),
            &city_definition_handle::pos_table ) );
    ccb.new_usertype<faction_mission_definition_handle>(
        "FactionMissionDefinition", sol::no_constructor,
        "id", sol::property( &faction_mission_definition_handle::id ),
        "name", &faction_mission_definition_handle::name,
        "desc", &faction_mission_definition_handle::desc,
        "description", &faction_mission_definition_handle::description,
        "skill", &faction_mission_definition_handle::skill,
        "difficulty", &faction_mission_definition_handle::difficulty,
        "risk", &faction_mission_definition_handle::risk,
        "activity", &faction_mission_definition_handle::activity,
        "time", &faction_mission_definition_handle::time,
        "positions", &faction_mission_definition_handle::positions,
        "items_label", &faction_mission_definition_handle::items_label,
        "items_possibility", &faction_mission_definition_handle::items_possibility,
        "add_items_possibility", &faction_mission_definition_handle::add_items_possibility,
        "items_possibilities", &faction_mission_definition_handle::items_possibilities,
        "effect", &faction_mission_definition_handle::effect,
        "add_effect", &faction_mission_definition_handle::add_effect,
        "effects", &faction_mission_definition_handle::effects,
        "footer", &faction_mission_definition_handle::footer );
    ccb.new_usertype<region_settings_city_definition_handle>(
        "RegionSettingsCityDefinition", sol::no_constructor,
        "id", sol::property( &region_settings_city_definition_handle::id ),
        "is_megacity", &region_settings_city_definition_handle::is_megacity,
        "city_size", &region_settings_city_definition_handle::city_size,
        "city_spacing", &region_settings_city_definition_handle::city_spacing,
        "shop_radius", &region_settings_city_definition_handle::shop_radius,
        "shop_sigma", &region_settings_city_definition_handle::shop_sigma,
        "park_radius", &region_settings_city_definition_handle::park_radius,
        "park_sigma", &region_settings_city_definition_handle::park_sigma,
        "name_snippet", &region_settings_city_definition_handle::name_snippet,
        "house", &region_settings_city_definition_handle::house,
        "add_house", &region_settings_city_definition_handle::add_house,
        "houses", &region_settings_city_definition_handle::houses,
        "shop", &region_settings_city_definition_handle::shop,
        "add_shop", &region_settings_city_definition_handle::add_shop,
        "shops", &region_settings_city_definition_handle::shops,
        "park", &region_settings_city_definition_handle::park,
        "add_park", &region_settings_city_definition_handle::add_park,
        "parks", &region_settings_city_definition_handle::parks );
    ccb.new_usertype<forest_biome_mapgen_definition_handle>(
        "ForestBiomeMapgenDefinition", sol::no_constructor,
        "id", sol::property( &forest_biome_mapgen_definition_handle::id ),
        "sparseness_adjacency_factor", &forest_biome_mapgen_definition_handle::sparseness_adjacency_factor,
        "item_group", &forest_biome_mapgen_definition_handle::item_group,
        "item_group_chance", &forest_biome_mapgen_definition_handle::item_group_chance,
        "item_spawn_iterations", &forest_biome_mapgen_definition_handle::item_spawn_iterations,
        "terrain", &forest_biome_mapgen_definition_handle::terrain,
        "add_terrain", &forest_biome_mapgen_definition_handle::add_terrain,
        "terrains", &forest_biome_mapgen_definition_handle::terrains,
        "component", &forest_biome_mapgen_definition_handle::component,
        "add_component", &forest_biome_mapgen_definition_handle::add_component,
        "components", &forest_biome_mapgen_definition_handle::components,
        "groundcover", sol::overload(
            &forest_biome_mapgen_definition_handle::groundcover_entry,
            &forest_biome_mapgen_definition_handle::groundcover ),
        "add_groundcover", &forest_biome_mapgen_definition_handle::add_groundcover,
        "terrain_furniture", sol::overload(
            &forest_biome_mapgen_definition_handle::terrain_furniture_entry,
            &forest_biome_mapgen_definition_handle::terrain_furniture_table ),
        "add_terrain_furniture", &forest_biome_mapgen_definition_handle::add_terrain_furniture );
}

} // namespace

void worldgen_content_transaction::install_lua_api( sol::state &lua, sol::table &ccb,
        sol::table &content )
{
    ccb.new_usertype<region_settings_ravine_definition_handle>(
        "RegionSettingsRavineDefinition", sol::no_constructor,
        "id", sol::property( &region_settings_ravine_definition_handle::id ),
        "num_ravines", &region_settings_ravine_definition_handle::num_ravines,
        "ravine_range", &region_settings_ravine_definition_handle::ravine_range,
        "ravine_width", &region_settings_ravine_definition_handle::ravine_width,
        "ravine_depth", &region_settings_ravine_definition_handle::ravine_depth );
    ccb.new_usertype<region_settings_lake_definition_handle>(
        "RegionSettingsLakeDefinition", sol::no_constructor,
        "id", sol::property( &region_settings_lake_definition_handle::id ),
        "noise_threshold_lake", &region_settings_lake_definition_handle::noise_threshold_lake,
        "lake_size_min", &region_settings_lake_definition_handle::lake_size_min,
        "lake_depth", &region_settings_lake_definition_handle::lake_depth,
        "invert_lakes", &region_settings_lake_definition_handle::invert_lakes,
        "surface_ter", &region_settings_lake_definition_handle::surface_ter,
        "shore_ter", &region_settings_lake_definition_handle::shore_ter,
        "interior_ter", &region_settings_lake_definition_handle::interior_ter,
        "bed_ter", &region_settings_lake_definition_handle::bed_ter,
        "shore_extendable_terrain", &region_settings_lake_definition_handle::shore_extendable_terrain,
        "shore_extendable_alias", &region_settings_lake_definition_handle::shore_extendable_alias );
    ccb.new_usertype<region_settings_ocean_definition_handle>(
        "RegionSettingsOceanDefinition", sol::no_constructor,
        "id", sol::property( &region_settings_ocean_definition_handle::id ),
        "noise_threshold_ocean", &region_settings_ocean_definition_handle::noise_threshold_ocean,
        "ocean_size_min", &region_settings_ocean_definition_handle::ocean_size_min,
        "ocean_depth", &region_settings_ocean_definition_handle::ocean_depth,
        "ocean_start_north", &region_settings_ocean_definition_handle::ocean_start_north,
        "ocean_start_east", &region_settings_ocean_definition_handle::ocean_start_east,
        "ocean_start_west", &region_settings_ocean_definition_handle::ocean_start_west,
        "ocean_start_south", &region_settings_ocean_definition_handle::ocean_start_south,
        "sandy_beach_width", &region_settings_ocean_definition_handle::sandy_beach_width );
    ccb.new_usertype<region_settings_forest_definition_handle>(
        "RegionSettingsForestDefinition", sol::no_constructor,
        "id", sol::property( &region_settings_forest_definition_handle::id ),
        "noise_threshold_forest", &region_settings_forest_definition_handle::noise_threshold_forest,
        "noise_threshold_forest_thick",
        &region_settings_forest_definition_handle::noise_threshold_forest_thick,
        "noise_threshold_swamp_adjacent_water",
        &region_settings_forest_definition_handle::noise_threshold_swamp_adjacent_water,
        "noise_threshold_swamp_isolated",
        &region_settings_forest_definition_handle::noise_threshold_swamp_isolated,
        "river_floodplain_buffer_distance_min",
        &region_settings_forest_definition_handle::river_floodplain_buffer_distance_min,
        "river_floodplain_buffer_distance_max",
        &region_settings_forest_definition_handle::river_floodplain_buffer_distance_max,
        "forest_threshold_limit", &region_settings_forest_definition_handle::forest_threshold_limit,
        "forest_threshold_increase",
        &region_settings_forest_definition_handle::forest_threshold_increase );
    ccb.new_usertype<region_settings_river_definition_handle>(
        "RegionSettingsRiverDefinition", sol::no_constructor,
        "id", sol::property( &region_settings_river_definition_handle::id ),
        "river_scale", &region_settings_river_definition_handle::river_scale,
        "river_frequency", &region_settings_river_definition_handle::river_frequency,
        "river_branch_chance", &region_settings_river_definition_handle::river_branch_chance,
        "river_branch_remerge_chance",
        &region_settings_river_definition_handle::river_branch_remerge_chance,
        "river_branch_scale_decrease",
        &region_settings_river_definition_handle::river_branch_scale_decrease );
    ccb.new_usertype<region_settings_forest_mapgen_definition_handle>(
        "RegionSettingsForestMapgenDefinition", sol::no_constructor,
        "id", sol::property( &region_settings_forest_mapgen_definition_handle::id ),
        "biome", &region_settings_forest_mapgen_definition_handle::biome,
        "biomes", &region_settings_forest_mapgen_definition_handle::biomes );
    ccb.new_usertype<region_settings_map_extras_definition_handle>(
        "RegionSettingsMapExtrasDefinition", sol::no_constructor,
        "id", sol::property( &region_settings_map_extras_definition_handle::id ),
        "extra", &region_settings_map_extras_definition_handle::extra,
        "extras", &region_settings_map_extras_definition_handle::extras );
    ccb.new_usertype<region_settings_terrain_furniture_definition_handle>(
        "RegionSettingsTerrainFurnitureDefinition", sol::no_constructor,
        "id", sol::property( &region_settings_terrain_furniture_definition_handle::id ),
        "terrain_furniture",
        &region_settings_terrain_furniture_definition_handle::terrain_furniture,
        "ter_furn", &region_settings_terrain_furniture_definition_handle::ter_furn );
    ccb.new_usertype<region_settings_forest_trail_definition_handle>(
        "RegionSettingsForestTrailDefinition", sol::no_constructor,
        "id", sol::property( &region_settings_forest_trail_definition_handle::id ),
        "chance", &region_settings_forest_trail_definition_handle::chance,
        "border_point_chance", &region_settings_forest_trail_definition_handle::border_point_chance,
        "minimum_forest_size", &region_settings_forest_trail_definition_handle::minimum_forest_size,
        "random_point_min", &region_settings_forest_trail_definition_handle::random_point_min,
        "random_point_max", &region_settings_forest_trail_definition_handle::random_point_max,
        "random_point_size_scalar",
        &region_settings_forest_trail_definition_handle::random_point_size_scalar,
        "trailhead_chance", &region_settings_forest_trail_definition_handle::trailhead_chance,
        "trailhead_road_distance",
        &region_settings_forest_trail_definition_handle::trailhead_road_distance,
        "trailhead", &region_settings_forest_trail_definition_handle::trailhead,
        "add_trailhead", &region_settings_forest_trail_definition_handle::add_trailhead );
    install_worldgen_usertypes_highways_cities( ccb );
    install_worldgen_usertypes_biomes_missions( ccb );

    impl *const tx = pimpl_.get();
    const auto bind = [&]( const char *ctor, const char *edit_name, auto tag,
    auto builder, auto & vec ) {
        using H = std::decay_t<decltype( tag )>;
        content.set_function( ctor, [tx, builder]( const sol::table & options ) {
            return H{ builder( tx->token, options ), tx->token };
        } );
        content.set_function( edit_name, [tx, &vec]( const std::string & id ) {
            return H{ clone_staged_for_edit( tx->token, vec, id, H::kind_name ), tx->token };
        } );
    };
#define WG_BIND( C, E, H, B, V ) bind( C, E, H{}, B, tx->V );
    WG_CATALOGS( WG_BIND )
#undef WG_BIND
    static_cast<void>( lua );
}

bool worldgen_content_transaction::register_definition( const sol::object &value,
        const int raw_operation )
{
    if( raw_operation < 0 || ( raw_operation > 2 && raw_operation != 4 ) ) {
        throw std::runtime_error( "invalid Platform content operation" );
    }
    const definition_operation operation = raw_operation == 4 ? definition_operation::upsert :
                                           static_cast<definition_operation>( raw_operation );
    const auto try_reg = [&]( auto tag, auto & entries ) -> bool {
        using handle_t = std::decay_t<decltype( tag )>;
        if( !value.is<handle_t>() )
        {
            return false;
        }
        stage_handle_definition( pimpl_->token, value.as<handle_t>(), entries, operation );
        return true;
    };
#define WG_TRY( C, E, H, B, V ) try_reg( H{}, pimpl_->V ) ||
    return WG_CATALOGS( WG_TRY ) false;
#undef WG_TRY
}

#undef WG_CATALOGS

} // namespace cata::lua_platform

#else

namespace cata::lua_platform
{

struct worldgen_content_transaction::impl {};

worldgen_content_transaction::worldgen_content_transaction( std::string, std::size_t ) :
    pimpl_( std::make_unique<impl>() )
{
}

worldgen_content_transaction::~worldgen_content_transaction() = default;

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
