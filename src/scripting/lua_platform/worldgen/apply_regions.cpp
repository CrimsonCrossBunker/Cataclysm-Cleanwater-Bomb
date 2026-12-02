#include "scripting/lua_platform/worldgen/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{
namespace
{

void apply_region_water_and_ravines(
    const std::vector<region_settings_ravine_registration> &region_settings_ravines,
    std::vector<std::pair<region_settings_ravine_id, std::optional<region_settings_ravine>>>
    &region_settings_ravine_undo,
    const std::vector<region_settings_lake_registration> &region_settings_lakes,
    std::vector<std::pair<region_settings_lake_id, std::optional<region_settings_lake>>>
    &region_settings_lake_undo,
    const std::vector<region_settings_ocean_registration> &region_settings_oceans,
    std::vector<std::pair<region_settings_ocean_id, std::optional<region_settings_ocean>>>
    &region_settings_ocean_undo )
{
    for( const region_settings_ravine_registration &entry : region_settings_ravines ) {
        const region_settings_ravine_id id( entry.definition->id );
        region_settings_ravine_undo.emplace_back(
            id, id.is_valid() ? std::optional<region_settings_ravine>( id.obj() ) : std::nullopt );
        region_settings_ravine native;
        native.id = id;
        native.num_ravines = static_cast<int>( entry.definition->num_ravines );
        native.ravine_range = static_cast<int>( entry.definition->ravine_range );
        native.ravine_width = static_cast<int>( entry.definition->ravine_width );
        native.ravine_depth = static_cast<int>( entry.definition->ravine_depth );
        native.was_loaded = true;
        detail::region_settings_ravine_registry().insert( native );
    }
    if( !region_settings_ravines.empty() ) {
        detail::region_settings_ravine_registry().finalize();
    }

    for( const region_settings_lake_registration &entry : region_settings_lakes ) {
        const region_settings_lake_id id( entry.definition->id );
        region_settings_lake_undo.emplace_back(
            id, id.is_valid() ? std::optional<region_settings_lake>( id.obj() ) : std::nullopt );
        region_settings_lake native;
        native.id = id;
        native.noise_threshold_lake = entry.definition->noise_threshold_lake;
        native.lake_size_min = static_cast<int>( entry.definition->lake_size_min );
        native.lake_depth = static_cast<int>( entry.definition->lake_depth );
        native.invert_lakes = entry.definition->invert_lakes;
        native.surface = oter_str_id( entry.definition->surface );
        native.shore = oter_str_id( entry.definition->shore );
        native.interior = oter_str_id( entry.definition->interior );
        native.bed = oter_str_id( entry.definition->bed );
        for( const std::string &oter : entry.definition->shore_extendable_overmap_terrain ) {
            native.shore_extendable_overmap_terrain.emplace_back( oter );
        }
        for( const region_settings_lake_alias_data &alias_data :
             entry.definition->shore_extendable_overmap_terrain_aliases ) {
            shore_extendable_overmap_terrain_alias alias;
            alias.overmap_terrain = alias_data.om_terrain;
            alias.alias = oter_str_id( alias_data.alias );
            const std::optional<ot_match_type> match =
                platform_ot_match_type( alias_data.match_type );
            alias.match_type = match.value_or( ot_match_type::exact );
            native.shore_extendable_overmap_terrain_aliases.push_back( std::move( alias ) );
        }
        native.was_loaded = true;
        detail::region_settings_lake_registry().insert( native );
    }
    if( !region_settings_lakes.empty() ) {
        detail::region_settings_lake_registry().finalize();
    }

    for( const region_settings_ocean_registration &entry : region_settings_oceans ) {
        const region_settings_ocean_id id( entry.definition->id );
        region_settings_ocean_undo.emplace_back(
            id, id.is_valid() ? std::optional<region_settings_ocean>( id.obj() ) : std::nullopt );
        region_settings_ocean native;
        native.id = id;
        native.noise_threshold_ocean = entry.definition->noise_threshold_ocean;
        native.ocean_size_min = static_cast<int>( entry.definition->ocean_size_min );
        native.ocean_depth = static_cast<int>( entry.definition->ocean_depth );
        if( entry.definition->ocean_start_north.has_value() ) {
            native.ocean_start_north = static_cast<int>( *entry.definition->ocean_start_north );
        }
        if( entry.definition->ocean_start_east.has_value() ) {
            native.ocean_start_east = static_cast<int>( *entry.definition->ocean_start_east );
        }
        if( entry.definition->ocean_start_west.has_value() ) {
            native.ocean_start_west = static_cast<int>( *entry.definition->ocean_start_west );
        }
        if( entry.definition->ocean_start_south.has_value() ) {
            native.ocean_start_south = static_cast<int>( *entry.definition->ocean_start_south );
        }
        native.sandy_beach_width = static_cast<int>( entry.definition->sandy_beach_width );
        native.was_loaded = true;
        detail::region_settings_ocean_registry().insert( native );
    }
    if( !region_settings_oceans.empty() ) {
        detail::region_settings_ocean_registry().finalize();
    }
}

void apply_region_biomes_and_extras(
    const std::vector<region_settings_forest_registration> &region_settings_forests,
    std::vector<std::pair<region_settings_forest_id, std::optional<region_settings_forest>>>
    &region_settings_forest_undo,
    const std::vector<region_settings_river_registration> &region_settings_rivers,
    std::vector<std::pair<region_settings_river_id, std::optional<region_settings_river>>>
    &region_settings_river_undo,
    const std::vector<region_settings_forest_mapgen_registration> &region_settings_forest_mapgens,
    std::vector<std::pair<region_settings_forest_mapgen_id,
    std::optional<region_settings_forest_mapgen>>> &region_settings_forest_mapgen_undo,
    const std::vector<region_settings_map_extras_registration> &region_settings_map_extrases,
    std::vector<std::pair<region_settings_map_extras_id,
    std::optional<region_settings_map_extras>>> &region_settings_map_extras_undo,
    const std::vector<region_settings_terrain_furniture_registration>
    &region_settings_terrain_furnitures,
    std::vector<std::pair<region_settings_terrain_furniture_id,
    std::optional<region_settings_terrain_furniture>>>
    &region_settings_terrain_furniture_undo )
{
    for( const region_settings_forest_registration &entry : region_settings_forests ) {
        const region_settings_forest_id id( entry.definition->id );
        region_settings_forest_undo.emplace_back(
            id, id.is_valid() ? std::optional<region_settings_forest>( id.obj() ) : std::nullopt );
        region_settings_forest native;
        native.id = id;
        native.noise_threshold_forest = entry.definition->noise_threshold_forest;
        native.noise_threshold_forest_thick = entry.definition->noise_threshold_forest_thick;
        native.noise_threshold_swamp_adjacent_water =
            entry.definition->noise_threshold_swamp_adjacent_water;
        native.noise_threshold_swamp_isolated = entry.definition->noise_threshold_swamp_isolated;
        native.river_floodplain_buffer_distance_min = static_cast<int>
            ( entry.definition->river_floodplain_buffer_distance_min );
        native.river_floodplain_buffer_distance_max = static_cast<int>
            ( entry.definition->river_floodplain_buffer_distance_max );
        native.max_forest = static_cast<float>( entry.definition->forest_threshold_limit );
        native.forest_increase = entry.definition->forest_threshold_increase;
        native.was_loaded = true;
        detail::region_settings_forest_registry().insert( native );
    }
    if( !region_settings_forests.empty() ) {
        detail::region_settings_forest_registry().finalize();
    }

    for( const region_settings_river_registration &entry : region_settings_rivers ) {
        const region_settings_river_id id( entry.definition->id );
        region_settings_river_undo.emplace_back(
            id, id.is_valid() ? std::optional<region_settings_river>( id.obj() ) : std::nullopt );
        region_settings_river native;
        native.id = id;
        native.river_scale = static_cast<int>( entry.definition->river_scale );
        native.river_frequency = entry.definition->river_frequency;
        native.river_branch_chance = entry.definition->river_branch_chance;
        native.river_branch_remerge_chance = entry.definition->river_branch_remerge_chance;
        native.river_branch_scale_decrease = entry.definition->river_branch_scale_decrease;
        native.was_loaded = true;
        detail::region_settings_river_registry().insert( native );
    }
    if( !region_settings_rivers.empty() ) {
        detail::region_settings_river_registry().finalize();
    }

    for( const region_settings_forest_mapgen_registration &entry :
         region_settings_forest_mapgens ) {
        const region_settings_forest_mapgen_id id( entry.definition->id );
        region_settings_forest_mapgen_undo.emplace_back(
            id, id.is_valid() ? std::optional<region_settings_forest_mapgen>( id.obj() ) :
            std::nullopt );
        region_settings_forest_mapgen native;
        native.id = id;
        for( const std::string &biome_id : entry.definition->biomes ) {
            native.biomes.insert( forest_biome_mapgen_id( biome_id ) );
        }
        native.was_loaded = true;
        detail::region_settings_forest_mapgen_registry().insert( native );
    }
    if( !region_settings_forest_mapgens.empty() ) {
        detail::region_settings_forest_mapgen_registry().finalize();
    }

    for( const region_settings_map_extras_registration &entry : region_settings_map_extrases ) {
        const region_settings_map_extras_id id( entry.definition->id );
        region_settings_map_extras_undo.emplace_back(
            id, id.is_valid() ? std::optional<region_settings_map_extras>( id.obj() ) :
            std::nullopt );
        region_settings_map_extras native;
        native.id = id;
        for( const std::string &extra_id : entry.definition->extras ) {
            native.extras.insert( map_extra_collection_id( extra_id ) );
        }
        native.was_loaded = true;
        detail::region_settings_map_extras_registry().insert( native );
    }
    if( !region_settings_map_extrases.empty() ) {
        detail::region_settings_map_extras_registry().finalize();
    }

    for( const region_settings_terrain_furniture_registration &entry :
         region_settings_terrain_furnitures ) {
        const region_settings_terrain_furniture_id id( entry.definition->id );
        region_settings_terrain_furniture_undo.emplace_back(
            id, id.is_valid() ? std::optional<region_settings_terrain_furniture>( id.obj() ) :
            std::nullopt );
        region_settings_terrain_furniture native;
        native.id = id;
        for( const std::string &tf_id : entry.definition->ter_furn ) {
            native.ter_furn.insert( region_terrain_furniture_id( tf_id ) );
        }
        native.was_loaded = true;
        detail::region_settings_terrain_furniture_registry().insert( native );
    }
    if( !region_settings_terrain_furnitures.empty() ) {
        detail::region_settings_terrain_furniture_registry().finalize();
    }
}

void apply_region_trails_and_highways(
    const std::vector<region_settings_forest_trail_registration> &region_settings_forest_trails,
    std::vector<std::pair<region_settings_forest_trail_id,
    std::optional<region_settings_forest_trail>>> &region_settings_forest_trail_undo,
    const std::vector<region_settings_highway_registration> &region_settings_highways,
    std::vector<std::pair<region_settings_highway_id,
    std::optional<region_settings_highway>>> &region_settings_highway_undo )
{
    for( const region_settings_forest_trail_registration &entry : region_settings_forest_trails ) {
        const region_settings_forest_trail_id id( entry.definition->id );
        region_settings_forest_trail_undo.emplace_back(
            id, id.is_valid() ? std::optional<region_settings_forest_trail>( id.obj() ) :
            std::nullopt );
        region_settings_forest_trail native;
        native.id = id;
        native.chance = static_cast<int>( entry.definition->chance );
        native.border_point_chance = static_cast<int>( entry.definition->border_point_chance );
        native.minimum_forest_size = static_cast<int>( entry.definition->minimum_forest_size );
        native.random_point_min = static_cast<int>( entry.definition->random_point_min );
        native.random_point_max = static_cast<int>( entry.definition->random_point_max );
        native.random_point_size_scalar =
            static_cast<int>( entry.definition->random_point_size_scalar );
        native.trailhead_chance = static_cast<int>( entry.definition->trailhead_chance );
        native.trailhead_road_distance =
            static_cast<int>( entry.definition->trailhead_road_distance );
        for( const auto &[special, weight] : entry.definition->trailheads ) {
            native.trailheads.add( overmap_special_id( special ), static_cast<int>( weight ) );
        }
        native.was_loaded = true;
        detail::region_settings_forest_trail_registry().insert( native );
    }

    for( const region_settings_highway_registration &entry : region_settings_highways ) {
        const region_settings_highway_id id( entry.definition->id );
        region_settings_highway_undo.emplace_back(
            id, id.is_valid() ? std::optional<region_settings_highway>( id.obj() ) : std::nullopt );
        region_settings_highway native;
        native.id = id;
        native.width_of_segments = static_cast<int>( entry.definition->width_of_segments );
        native.straightness_chance = entry.definition->straightness_chance;
        if( !entry.definition->reserved_terrain_id.empty() ) {
            native.reserved_terrain_id = oter_type_str_id( entry.definition->reserved_terrain_id );
        }
        if( !entry.definition->reserved_terrain_water_id.empty() ) {
            native.reserved_terrain_water_id =
                oter_type_str_id( entry.definition->reserved_terrain_water_id );
        }
        if( !entry.definition->segment_flat_special.empty() ) {
            native.segment_flat = overmap_special_id( entry.definition->segment_flat_special );
        }
        if( !entry.definition->segment_ramp_special.empty() ) {
            native.segment_ramp = overmap_special_id( entry.definition->segment_ramp_special );
        }
        if( !entry.definition->segment_road_bridge_special.empty() ) {
            native.segment_road_bridge =
                overmap_special_id( entry.definition->segment_road_bridge_special );
        }
        if( !entry.definition->segment_bridge_special.empty() ) {
            native.segment_bridge = overmap_special_id( entry.definition->segment_bridge_special );
        }
        if( !entry.definition->segment_bridge_supports_special.empty() ) {
            native.segment_bridge_supports =
                overmap_special_id( entry.definition->segment_bridge_supports_special );
        }
        if( !entry.definition->segment_overpass_special.empty() ) {
            native.segment_overpass =
                overmap_special_id( entry.definition->segment_overpass_special );
        }
        if( !entry.definition->clockwise_slant_special.empty() ) {
            native.clockwise_slant =
                overmap_special_id( entry.definition->clockwise_slant_special );
        }
        if( !entry.definition->counterclockwise_slant_special.empty() ) {
            native.counterclockwise_slant =
                overmap_special_id( entry.definition->counterclockwise_slant_special );
        }
        if( !entry.definition->fallback_onramp_special.empty() ) {
            native.fallback_onramp =
                overmap_special_id( entry.definition->fallback_onramp_special );
        }
        if( !entry.definition->fallback_bend_special.empty() ) {
            native.fallback_bend = overmap_special_id( entry.definition->fallback_bend_special );
        }
        if( !entry.definition->fallback_three_way_intersection_special.empty() ) {
            native.fallback_three_way_intersection =
                overmap_special_id( entry.definition->fallback_three_way_intersection_special );
        }
        if( !entry.definition->fallback_four_way_intersection_special.empty() ) {
            native.fallback_four_way_intersection =
                overmap_special_id( entry.definition->fallback_four_way_intersection_special );
        }
        if( !entry.definition->fallback_supports.empty() ) {
            native.fallback_supports = oter_type_str_id( entry.definition->fallback_supports );
        }
        for( const auto &[special, weight] : entry.definition->four_way_intersections ) {
            native.four_way_intersections.add( overmap_special_id( special ),
                                               static_cast<int>( weight ) );
        }
        for( const auto &[special, weight] : entry.definition->three_way_intersections ) {
            native.three_way_intersections.add( overmap_special_id( special ),
                                                static_cast<int>( weight ) );
        }
        for( const auto &[special, weight] : entry.definition->bends ) {
            native.bends.add( overmap_special_id( special ), static_cast<int>( weight ) );
        }
        for( const auto &[special, weight] : entry.definition->road_connections ) {
            native.road_connections.add( overmap_special_id( special ),
                                         static_cast<int>( weight ) );
        }
        for( const auto &[special, weight] : entry.definition->interchanges ) {
            native.interchanges.add( overmap_special_id( special ), static_cast<int>( weight ) );
        }
        native.was_loaded = true;
        detail::region_settings_highway_registry().insert( native );
    }
}

void apply_region_settings_entries(
    const std::vector<region_settings_registration> &region_settings,
    std::vector<std::pair<region_settings_id, std::optional<::region_settings>>>
    &region_settings_undo )
{
    const auto assign_profile = []( auto & destination, const auto & value ) {
        if( value ) {
            if( value->empty() ) {
                destination.reset();
            } else {
                destination.emplace( *value );
            }
        }
    };
    for( const region_settings_registration &entry : region_settings ) {
        const region_settings_id id( entry.definition->id );
        region_settings_undo.emplace_back(
            id, id.is_valid() ? std::optional<::region_settings>( id.obj() ) : std::nullopt );
        const region_settings_definition_data &definition = *entry.definition;
        ::region_settings native = definition.extends.empty() ?
                                   ::region_settings() :
                                   region_settings_id( definition.extends ).obj();
        native.id = id;
        if( !definition.default_oter.empty() ) {
            native.finalized = false;
            for( std::size_t index = 0; index < OVERMAP_LAYERS; ++index ) {
                native.default_oter[index] = oter_str_id( definition.default_oter[index] );
            }
        }
        if( definition.default_groundcover_set ) {
            native.default_groundcover.clear();
            for( const auto &[terrain, weight] : definition.default_groundcover ) {
                native.default_groundcover.add( ter_id( terrain ), static_cast<int>( weight ) );
            }
        }
        if( !definition.cities.empty() ) {
            native.city_spec = region_settings_city_id( definition.cities );
        }
        if( !definition.forest_composition.empty() ) {
            native.forest_composition = region_settings_forest_mapgen_id(
                                            definition.forest_composition );
        }
        if( !definition.weather.empty() ) {
            native.weather = weather_generator_id( definition.weather );
        }
        assign_profile( native.forest_trail, definition.forest_trails );
        assign_profile( native.overmap_forest, definition.forests );
        assign_profile( native.overmap_river, definition.rivers );
        assign_profile( native.overmap_lake, definition.lakes );
        assign_profile( native.overmap_ocean, definition.ocean );
        assign_profile( native.overmap_highway, definition.highways );
        assign_profile( native.overmap_ravine, definition.ravines );
        if( !definition.map_extras.empty() ) {
            native.region_extras = region_settings_map_extras_id( definition.map_extras );
        }
        if( !definition.terrain_furniture.empty() ) {
            native.region_terrain_and_furniture = region_settings_terrain_furniture_id(
                    definition.terrain_furniture );
        }
        if( definition.replace_blacklist ) {
            native.overmap_feature_flag.blacklist.clear();
        }
        if( definition.replace_whitelist ) {
            native.overmap_feature_flag.whitelist.clear();
        }
        native.overmap_feature_flag.blacklist.insert(
            definition.feature_blacklist.begin(),
            definition.feature_blacklist.end() );
        native.overmap_feature_flag.whitelist.insert(
            definition.feature_whitelist.begin(),
            definition.feature_whitelist.end() );
        if( definition.replace_connections ) {
            native.overmap_connection = region_settings_overmap_connection();
        }
        if( !definition.trail_connection.empty() ) {
            native.overmap_connection.trail_connection =
                overmap_connection_id( definition.trail_connection );
        }
        if( !definition.sewer_connection.empty() ) {
            native.overmap_connection.sewer_connection =
                overmap_connection_id( definition.sewer_connection );
        }
        if( !definition.subway_connection.empty() ) {
            native.overmap_connection.subway_connection =
                overmap_connection_id( definition.subway_connection );
        }
        if( !definition.rail_connection.empty() ) {
            native.overmap_connection.rail_connection =
                overmap_connection_id( definition.rail_connection );
        }
        if( !definition.intra_city_road_connection.empty() ) {
            native.overmap_connection.intra_city_road_connection =
                overmap_connection_id( definition.intra_city_road_connection );
        }
        if( !definition.inter_city_road_connection.empty() ) {
            native.overmap_connection.inter_city_road_connection =
                overmap_connection_id( definition.inter_city_road_connection );
        }
        assign_region_setting( native.place_swamps, definition.place_swamps );
        assign_region_setting( native.place_roads, definition.place_roads );
        assign_region_setting( native.place_railroads, definition.place_railroads );
        assign_region_setting( native.place_railroads_before_roads,
                               definition.place_railroads_before_roads );
        assign_region_setting( native.place_specials, definition.place_specials );
        assign_region_setting( native.neighbor_connections, definition.neighbor_connections );
        assign_region_setting( native.max_urban, definition.max_urbanity );
        assign_region_setting( native.urban_increase, definition.urbanity_increase );
        assign_region_setting( native.npc_spawn_time, definition.npc_spawn_time );
        native.was_loaded = true;
        detail::region_settings_registry().insert( native );
    }
}

} // namespace

void worldgen_content_transaction::impl::apply_regions()
{
    apply_region_water_and_ravines( region_settings_ravines, region_settings_ravine_undo,
                                    region_settings_lakes, region_settings_lake_undo,
                                    region_settings_oceans, region_settings_ocean_undo );
    apply_region_biomes_and_extras( region_settings_forests, region_settings_forest_undo,
                                    region_settings_rivers, region_settings_river_undo,
                                    region_settings_forest_mapgens,
                                    region_settings_forest_mapgen_undo,
                                    region_settings_map_extrases, region_settings_map_extras_undo,
                                    region_settings_terrain_furnitures,
                                    region_settings_terrain_furniture_undo );
    apply_region_trails_and_highways( region_settings_forest_trails,
                                      region_settings_forest_trail_undo,
                                      region_settings_highways, region_settings_highway_undo );
    apply_region_settings_entries( region_settings, region_settings_undo );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
