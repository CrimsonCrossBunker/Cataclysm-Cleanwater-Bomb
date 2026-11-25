#include "scripting/lua_platform/worldgen/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::worldgen_detail
{

std::shared_ptr<region_settings_ravine_definition_data> build_region_settings_ravine(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<region_settings_ravine_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->num_ravines = options.get_or<std::int64_t>( "num_ravines", 0 );
    definition->ravine_range = options.get_or<std::int64_t>( "ravine_range", 45 );
    definition->ravine_width = options.get_or<std::int64_t>( "ravine_width", 1 );
    definition->ravine_depth = options.get_or<std::int64_t>( "ravine_depth", -3 );
    return definition;
}

std::shared_ptr<region_settings_lake_definition_data> build_region_settings_lake(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<region_settings_lake_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->noise_threshold_lake = options.get_or( "noise_threshold_lake", 0.25 );
    definition->lake_size_min = options.get_or<std::int64_t>( "lake_size_min", 20 );
    definition->lake_depth = options.get_or<std::int64_t>( "lake_depth", -5 );
    definition->invert_lakes = options.get_or( "invert_lakes", false );
    definition->surface = options.get_or( "surface_ter", options.get_or( "surface",
        std::string( "lake_surface" ) ) );
    definition->shore = options.get_or( "shore_ter", options.get_or( "shore",
        std::string( "lake_shore" ) ) );
    definition->interior = options.get_or( "interior_ter", options.get_or( "interior",
        std::string( "lake_water_cube" ) ) );
    definition->bed = options.get_or( "bed_ter", options.get_or( "bed", std::string( "lake_bed" ) ) );
    if( const sol::optional<sol::table> shore_tbl =
            options.get<sol::optional<sol::table>>( "shore_extendable_overmap_terrain" ) ) {
        const std::size_t count = require_dense_array( *shore_tbl, "shore extendable overmap terrain", 0,
            1024 );
        for( std::size_t i = 1; i <= count; ++i ) {
            definition->shore_extendable_overmap_terrain.push_back( ( *shore_tbl ).get<std::string>( i ) );
        }
    }
    if( const sol::optional<sol::table> aliases_tbl =
            options.get<sol::optional<sol::table>>( "shore_extendable_overmap_terrain_aliases" ) ) {
        const std::size_t count = require_dense_array( *aliases_tbl,
            "shore extendable overmap terrain aliases", 0, 1024 );
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::table alias_tbl = ( *aliases_tbl ).get<sol::table>( i );
            region_settings_lake_alias_data alias_entry;
            alias_entry.om_terrain = alias_tbl.get_or( "om_terrain", std::string() );
            alias_entry.alias = alias_tbl.get_or( "alias", std::string() );
            alias_entry.match_type = alias_tbl.get_or( "om_terrain_match_type", std::string( "exact" ) );
            definition->shore_extendable_overmap_terrain_aliases.push_back( std::move( alias_entry ) );
        }
    }
    return definition;
}

std::shared_ptr<region_settings_ocean_definition_data> build_region_settings_ocean(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<region_settings_ocean_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->noise_threshold_ocean = options.get_or( "noise_threshold_ocean", 0.25 );
    definition->ocean_size_min = options.get_or<std::int64_t>( "ocean_size_min", 100 );
    definition->ocean_depth = options.get_or<std::int64_t>( "ocean_depth", -9 );
    if( const sol::optional<std::int64_t> n =
            options.get<sol::optional<std::int64_t>>( "ocean_start_north" ) ) {
        definition->ocean_start_north = *n;
    }
    if( const sol::optional<std::int64_t> e =
            options.get<sol::optional<std::int64_t>>( "ocean_start_east" ) ) {
        definition->ocean_start_east = *e;
    }
    if( const sol::optional<std::int64_t> w =
            options.get<sol::optional<std::int64_t>>( "ocean_start_west" ) ) {
        definition->ocean_start_west = *w;
    }
    if( const sol::optional<std::int64_t> s =
            options.get<sol::optional<std::int64_t>>( "ocean_start_south" ) ) {
        definition->ocean_start_south = *s;
    }
    definition->sandy_beach_width = options.get_or<std::int64_t>( "sandy_beach_width", 2 );
    return definition;
}

std::shared_ptr<region_settings_forest_definition_data> build_region_settings_forest(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<region_settings_forest_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->noise_threshold_forest = options.get_or( "noise_threshold_forest", 0.25 );
    definition->noise_threshold_forest_thick = options.get_or( "noise_threshold_forest_thick", 0.3 );
    definition->noise_threshold_swamp_adjacent_water =
        options.get_or( "noise_threshold_swamp_adjacent_water", 0.3 );
    definition->noise_threshold_swamp_isolated = options.get_or( "noise_threshold_swamp_isolated",
        0.6 );
    definition->river_floodplain_buffer_distance_min =
        options.get_or<std::int64_t>( "river_floodplain_buffer_distance_min", 3 );
    definition->river_floodplain_buffer_distance_max =
        options.get_or<std::int64_t>( "river_floodplain_buffer_distance_max", 15 );
    definition->forest_threshold_limit = options.get_or( "forest_threshold_limit",
        options.get_or( "max_forest", 0.395 ) );
    if( const sol::optional<sol::table> inc_tbl =
            options.get<sol::optional<sol::table>>( "forest_threshold_increase" ) ) {
        const std::size_t count = require_dense_array( *inc_tbl, "forest threshold increase", 4, 4 );
        for( std::size_t i = 1; i <= count; ++i ) {
            definition->forest_threshold_increase[i - 1] = static_cast<float>( ( *inc_tbl ).get<double>( i ) );
        }
    }
    return definition;
}

std::shared_ptr<region_settings_river_definition_data> build_region_settings_river(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<region_settings_river_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->river_scale = options.get_or<std::int64_t>( "river_scale", 1 );
    definition->river_frequency = options.get_or( "river_frequency", 1.5 );
    definition->river_branch_chance = options.get_or( "river_branch_chance", 64.0 );
    definition->river_branch_remerge_chance = options.get_or( "river_branch_remerge_chance", 4.0 );
    definition->river_branch_scale_decrease = options.get_or( "river_branch_scale_decrease", 1.0 );
    return definition;
}

std::shared_ptr<region_settings_forest_mapgen_definition_data> build_region_settings_forest_mapgen(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<region_settings_forest_mapgen_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    if( const sol::optional<sol::table> biomes_tbl =
            options.get<sol::optional<sol::table>>( "biomes" ) ) {
        const std::size_t count = require_dense_array( *biomes_tbl,
            "region settings forest mapgen biomes", 0, 1024 );
        for( std::size_t i = 1; i <= count; ++i ) {
            const std::string val = ( *biomes_tbl ).get<std::string>( i );
            if( val.empty() ) {
                throw std::runtime_error( "forest biome mapgen id must be non-empty" );
            }
            if( std::find( definition->biomes.begin(), definition->biomes.end(), val ) !=
                definition->biomes.end() ) {
                throw std::runtime_error( "duplicate biome in region settings forest mapgen: " + val );
            }
            definition->biomes.push_back( val );
        }
    }
    return definition;
}

std::shared_ptr<region_settings_map_extras_definition_data> build_region_settings_map_extras(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<region_settings_map_extras_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    if( const sol::optional<sol::table> extras_tbl =
            options.get<sol::optional<sol::table>>( "extras" ) ) {
        const std::size_t count = require_dense_array( *extras_tbl, "region settings map extras", 0,
            1024 );
        for( std::size_t i = 1; i <= count; ++i ) {
            const std::string val = ( *extras_tbl ).get<std::string>( i );
            if( val.empty() ) {
                throw std::runtime_error( "map extra collection id must be non-empty" );
            }
            if( std::find( definition->extras.begin(), definition->extras.end(), val ) !=
                definition->extras.end() ) {
                throw std::runtime_error( "duplicate extra in region settings map extras: " + val );
            }
            definition->extras.push_back( val );
        }
    }
    return definition;
}

std::shared_ptr<region_settings_terrain_furniture_definition_data>
build_region_settings_terrain_furniture(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<region_settings_terrain_furniture_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    if( const sol::optional<sol::table> tf_tbl =
            options.get<sol::optional<sol::table>>( "ter_furn" ) ) {
        const std::size_t count = require_dense_array( *tf_tbl, "region settings terrain furniture", 0,
            1024 );
        for( std::size_t i = 1; i <= count; ++i ) {
            const std::string val = ( *tf_tbl ).get<std::string>( i );
            if( val.empty() ) {
                throw std::runtime_error( "region terrain furniture id must be non-empty" );
            }
            if( std::find( definition->ter_furn.begin(), definition->ter_furn.end(), val ) !=
                definition->ter_furn.end() ) {
                throw std::runtime_error(
                    "duplicate terrain furniture in region settings terrain furniture: " + val );
            }
            definition->ter_furn.push_back( val );
        }
    }
    return definition;
}

std::shared_ptr<region_settings_forest_trail_definition_data> build_region_settings_forest_trail(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<region_settings_forest_trail_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->chance = options.get_or<std::int64_t>( "chance", 1 );
    definition->border_point_chance = options.get_or<std::int64_t>( "border_point_chance", 2 );
    definition->minimum_forest_size = options.get_or<std::int64_t>( "minimum_forest_size", 50 );
    definition->random_point_min = options.get_or<std::int64_t>( "random_point_min", 4 );
    definition->random_point_max = options.get_or<std::int64_t>( "random_point_max", 50 );
    definition->random_point_size_scalar =
        options.get_or<std::int64_t>( "random_point_size_scalar", 100 );
    definition->trailhead_chance = options.get_or<std::int64_t>( "trailhead_chance", 1 );
    definition->trailhead_road_distance =
        options.get_or<std::int64_t>( "trailhead_road_distance", 6 );
    if( const sol::optional<sol::table> th_tbl =
            options.get<sol::optional<sol::table>>( "trailheads" ) ) {
        parse_weighted_table_entries( *th_tbl, "region settings forest trail trailheads",
                                      definition->trailheads );
    }
    return definition;
}

std::shared_ptr<region_settings_highway_definition_data> build_region_settings_highway(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<region_settings_highway_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->width_of_segments = options.get_or<std::int64_t>( "width_of_segments", 2 );
    definition->straightness_chance = options.get_or( "straightness_chance", 0.6 );
    definition->reserved_terrain_id = options.get_or( "reserved_terrain_id", std::string() );
    definition->reserved_terrain_water_id =
        options.get_or( "reserved_terrain_water_id", std::string() );
    definition->segment_flat_special = options.get_or( "segment_flat_special",
        options.get_or( "segment_flat", std::string() ) );
    definition->segment_ramp_special = options.get_or( "segment_ramp_special",
        options.get_or( "segment_ramp", std::string() ) );
    definition->segment_road_bridge_special =
        options.get_or( "segment_road_bridge_special",
                        options.get_or( "segment_road_bridge", std::string() ) );
    definition->segment_bridge_special = options.get_or( "segment_bridge_special",
        options.get_or( "segment_bridge", std::string() ) );
    definition->segment_bridge_supports_special =
        options.get_or( "segment_bridge_supports_special",
                        options.get_or( "segment_bridge_supports", std::string() ) );
    definition->segment_overpass_special = options.get_or( "segment_overpass_special",
        options.get_or( "segment_overpass", std::string() ) );
    definition->clockwise_slant_special = options.get_or( "clockwise_slant_special",
        options.get_or( "clockwise_slant", std::string() ) );
    definition->counterclockwise_slant_special =
        options.get_or( "counterclockwise_slant_special",
                        options.get_or( "counterclockwise_slant", std::string() ) );
    definition->fallback_onramp_special = options.get_or( "fallback_onramp_special",
        options.get_or( "fallback_onramp", std::string() ) );
    definition->fallback_bend_special = options.get_or( "fallback_bend_special",
        options.get_or( "fallback_bend", std::string() ) );
    definition->fallback_three_way_intersection_special =
        options.get_or( "fallback_three_way_intersection_special",
                        options.get_or( "fallback_three_way_intersection", std::string() ) );
    definition->fallback_four_way_intersection_special =
        options.get_or( "fallback_four_way_intersection_special",
                        options.get_or( "fallback_four_way_intersection", std::string() ) );
    definition->fallback_supports = options.get_or( "fallback_supports", std::string() );

    if( const sol::optional<sol::table> fwi_tbl =
            options.get<sol::optional<sol::table>>( "four_way_intersections" ) ) {
        parse_weighted_table_entries( *fwi_tbl, "highway four_way_intersections",
                                      definition->four_way_intersections );
    }
    if( const sol::optional<sol::table> twi_tbl =
            options.get<sol::optional<sol::table>>( "three_way_intersections" ) ) {
        parse_weighted_table_entries( *twi_tbl, "highway three_way_intersections",
                                      definition->three_way_intersections );
    }
    if( const sol::optional<sol::table> bends_tbl =
            options.get<sol::optional<sol::table>>( "bends" ) ) {
        parse_weighted_table_entries( *bends_tbl, "highway bends", definition->bends );
    }
    if( const sol::optional<sol::table> rc_tbl =
            options.get<sol::optional<sol::table>>( "road_connections" ) ) {
        parse_weighted_table_entries( *rc_tbl, "highway road_connections",
                                      definition->road_connections );
    }
    if( const sol::optional<sol::table> ic_tbl =
            options.get<sol::optional<sol::table>>( "interchanges" ) ) {
        parse_weighted_table_entries( *ic_tbl, "highway interchanges", definition->interchanges );
    }
    return definition;
}

std::shared_ptr<region_settings_definition_data> build_region_settings(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<region_settings_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->extends = options.get_or( "extends", std::string() );
    definition->cities = options.get_or( "cities", std::string() );
    definition->forest_composition = options.get_or(
                                         "forest_composition", std::string() );
    definition->forest_trails = read_region_profile_id( options["forest_trails"], "forest_trails" );
    definition->weather = options.get_or( "weather", std::string() );
    definition->forests = read_region_profile_id( options["forests"], "forests" );
    definition->rivers = read_region_profile_id( options["rivers"], "rivers" );
    definition->lakes = read_region_profile_id( options["lakes"], "lakes" );
    definition->ocean = read_region_profile_id( options["ocean"], "ocean" );
    definition->highways = read_region_profile_id( options["highways"], "highways" );
    definition->ravines = read_region_profile_id( options["ravines"], "ravines" );
    definition->map_extras = options.get_or( "map_extras", std::string() );
    definition->terrain_furniture = options.get_or(
                                        "terrain_furniture", std::string() );
    definition->place_swamps = options.get<std::optional<bool>>( "place_swamps" );
    definition->place_roads = options.get<std::optional<bool>>( "place_roads" );
    definition->place_railroads = options.get<std::optional<bool>>( "place_railroads" );
    definition->place_railroads_before_roads =
        options.get<std::optional<bool>>( "place_railroads_before_roads" );
    definition->place_specials = options.get<std::optional<bool>>( "place_specials" );
    definition->neighbor_connections = options.get<std::optional<bool>>( "neighbor_connections" );
    definition->max_urbanity = options.get<std::optional<double>>( "max_urbanity" );
    definition->npc_spawn_time = options.get<std::optional<double>>( "npc_spawn_time" );


    if( const sol::optional<sol::table> default_oter =
            options.get<sol::optional<sol::table>>( "default_oter" ) ) {
        region_settings_default_oter( token, *definition, *default_oter );
    }
    if( const sol::optional<sol::table> groundcover =
            options.get<sol::optional<sol::table>>( "default_groundcover" ) ) {
        region_settings_default_groundcover( token, *definition, *groundcover );
    }
    if( const sol::optional<sol::table> increases =
            options.get<sol::optional<sol::table>>( "urbanity_increase" ) ) {
        region_settings_urbanity_increase( token, *definition, *increases );
    }
    if( const sol::optional<sol::table> features =
            options.get<sol::optional<sol::table>>( "feature_flag_settings" ) ) {
        const auto read_flags = []( const sol::table & values,
        std::vector<std::string> &destination ) {
            const std::size_t count = require_dense_array(
                                          values, "region settings feature flags", 0, 1024 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const std::string flag = values.get<std::string>( index );
                if( flag.empty() ) {
                    throw std::runtime_error(
                        "region settings feature flags must be non-empty" );
                }
                if( std::find( destination.begin(), destination.end(), flag ) ==
                    destination.end() ) {
                    destination.push_back( flag );
                }
            }
        };
        const auto read_list = [&]( const char *member, const char *added,
        std::vector<std::string> &destination ) {
            if( const auto values = features->get<sol::optional<sol::table>>( member ) ) {
                read_flags( *values, destination );
                return true;
            }
            if( const auto values = features->get<sol::optional<sol::table>>( added ) ) {
                read_flags( *values, destination );
            }
            return false;
        };
        definition->replace_blacklist = read_list( "blacklist", "add_blacklist",
            definition->feature_blacklist );
        definition->replace_whitelist = read_list( "whitelist", "add_whitelist",
            definition->feature_whitelist );
    }
    if( const sol::optional<sol::table> connections =
            options.get<sol::optional<sol::table>>( "connections" ) ) {
        definition->replace_connections = true;
        definition->trail_connection = connections->get_or(
                                           "trail_connection", std::string() );
        definition->sewer_connection = connections->get_or(
                                           "sewer_connection", std::string() );
        definition->subway_connection = connections->get_or(
                                            "subway_connection", std::string() );
        definition->rail_connection = connections->get_or(
                                          "rail_connection", std::string() );
        definition->intra_city_road_connection = connections->get_or(
                "intra_city_road_connection", std::string() );
        definition->inter_city_road_connection = connections->get_or(
                "inter_city_road_connection", std::string() );
    }
    return definition;
}

} // namespace cata::lua_platform::worldgen_detail

#endif // CATA_ENABLE_LUA_PLATFORM
