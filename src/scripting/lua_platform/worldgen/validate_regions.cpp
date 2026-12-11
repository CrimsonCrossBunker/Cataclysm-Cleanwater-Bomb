#include "scripting/lua_platform/worldgen/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

void validate_region_ravines_and_lakes(
    const std::vector<region_settings_ravine_registration> &region_settings_ravines,
    const std::vector<region_settings_lake_registration> &region_settings_lakes,
    const bool check_engine_state,
    worldgen_validate_state &state )
{
    auto &region_settings_ravine_ids = state.region_settings_ravine_ids;
    for( const region_settings_ravine_registration &entry : region_settings_ravines ) {
        const region_settings_ravine_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "region settings ravine" );
        if( !region_settings_ravine_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "region settings ravine '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( !native_int( definition.num_ravines ) ||
            !native_int( definition.ravine_range ) ||
            !native_int( definition.ravine_width ) ||
            !native_int( definition.ravine_depth ) ) {
            throw std::runtime_error( "region settings ravine '" + definition.id +
                                      "' has a value outside the native integer range" );
        }
        validate_operation( check_engine_state, entry.operation,
                            region_settings_ravine_id( definition.id ).is_valid(),
                            definition.id, "region settings ravine" );
    }

    auto &region_settings_lake_ids = state.region_settings_lake_ids;
    for( const region_settings_lake_registration &entry : region_settings_lakes ) {
        const region_settings_lake_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "region settings lake" );
        if( !region_settings_lake_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "region settings lake '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( !std::isfinite( definition.noise_threshold_lake ) ||
            !native_int( definition.lake_size_min ) ||
            !native_int( definition.lake_depth ) ||
            definition.surface.empty() || definition.shore.empty() ||
            definition.interior.empty() || definition.bed.empty() ) {
            throw std::runtime_error(
                "region settings lake '" + definition.id +
                "' has invalid thresholds, native integers, or terrain definitions" );
        }
        if( definition.shore_extendable_overmap_terrain.size() > 1024 ||
            definition.shore_extendable_overmap_terrain_aliases.size() > 1024 ) {
            throw std::runtime_error( "region settings lake '" + definition.id +
                                      "' exceeds the Platform shore-entry limit" );
        }
        for( const std::string &terrain : definition.shore_extendable_overmap_terrain ) {
            if( terrain.empty() ) {
                throw std::runtime_error( "region settings lake '" + definition.id +
                                          "' has an empty shore-extendable terrain" );
            }
        }
        for( const region_settings_lake_alias_data &alias :
             definition.shore_extendable_overmap_terrain_aliases ) {
            if( alias.om_terrain.empty() || alias.alias.empty() ||
                !platform_ot_match_type( alias.match_type ).has_value() ) {
                throw std::runtime_error( "region settings lake '" + definition.id +
                                          "' has an invalid shore terrain alias" );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            region_settings_lake_id( definition.id ).is_valid(),
                            definition.id, "region settings lake" );
    }
}

void validate_region_oceans_forests_rivers(
    const std::vector<region_settings_ocean_registration> &region_settings_oceans,
    const std::vector<region_settings_forest_registration> &region_settings_forests,
    const std::vector<region_settings_river_registration> &region_settings_rivers,
    const bool check_engine_state,
    worldgen_validate_state &state )
{
    auto &region_settings_ocean_ids = state.region_settings_ocean_ids;
    for( const region_settings_ocean_registration &entry : region_settings_oceans ) {
        const region_settings_ocean_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "region settings ocean" );
        if( !region_settings_ocean_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "region settings ocean '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        const auto valid_optional_int = [](
        const std::optional<std::int64_t> &value ) {
            return !value || native_int( *value );
        };
        if( !std::isfinite( definition.noise_threshold_ocean ) ||
            !native_int( definition.ocean_size_min ) ||
            !native_int( definition.ocean_depth ) ||
            !valid_optional_int( definition.ocean_start_north ) ||
            !valid_optional_int( definition.ocean_start_east ) ||
            !valid_optional_int( definition.ocean_start_west ) ||
            !valid_optional_int( definition.ocean_start_south ) ||
            !native_int( definition.sandy_beach_width ) ) {
            throw std::runtime_error( "region settings ocean '" + definition.id +
                                      "' has an invalid threshold or native integer" );
        }
        validate_operation( check_engine_state, entry.operation,
                            region_settings_ocean_id( definition.id ).is_valid(),
                            definition.id, "region settings ocean" );
    }

    auto &region_settings_forest_ids = state.region_settings_forest_ids;
    for( const region_settings_forest_registration &entry : region_settings_forests ) {
        const region_settings_forest_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "region settings forest" );
        if( !region_settings_forest_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "region settings forest '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        const auto native_float = []( const double value ) {
            return std::isfinite( value ) &&
                   value >= std::numeric_limits<float>::lowest() &&
                   value <= std::numeric_limits<float>::max();
        };
        if( !std::isfinite( definition.noise_threshold_forest ) ||
            !std::isfinite( definition.noise_threshold_forest_thick ) ||
            !std::isfinite( definition.noise_threshold_swamp_adjacent_water ) ||
            !std::isfinite( definition.noise_threshold_swamp_isolated ) ||
            !native_int( definition.river_floodplain_buffer_distance_min ) ||
            !native_int( definition.river_floodplain_buffer_distance_max ) ||
            !native_float( definition.forest_threshold_limit ) ) {
            throw std::runtime_error(
                "region settings forest '" + definition.id +
                "' has non-finite thresholds or values outside native ranges" );
        }
        for( const float inc : definition.forest_threshold_increase ) {
            if( !std::isfinite( inc ) ) {
                throw std::runtime_error( "region settings forest '" + definition.id +
                                          "' has non-finite threshold increase values" );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            region_settings_forest_id( definition.id ).is_valid(),
                            definition.id, "region settings forest" );
    }

    auto &region_settings_river_ids = state.region_settings_river_ids;
    for( const region_settings_river_registration &entry : region_settings_rivers ) {
        const region_settings_river_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "region settings river" );
        if( !region_settings_river_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "region settings river '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( !native_int( definition.river_scale ) ||
            !std::isfinite( definition.river_frequency ) ||
            !std::isfinite( definition.river_branch_chance ) ||
            !std::isfinite( definition.river_branch_remerge_chance ) ||
            !std::isfinite( definition.river_branch_scale_decrease ) ) {
            throw std::runtime_error(
                "region settings river '" + definition.id +
                "' has non-finite properties or a value outside the native integer range" );
        }
        validate_operation( check_engine_state, entry.operation,
                            region_settings_river_id( definition.id ).is_valid(),
                            definition.id, "region settings river" );
    }
}

void validate_region_forest_mapgens_and_extras(
    const std::vector<forest_biome_mapgen_registration> &forest_biome_mapgens,
    const std::vector<region_settings_forest_mapgen_registration> &region_settings_forest_mapgens,
    const std::vector<region_settings_map_extras_registration> &region_settings_map_extrases,
    const worldgen_validation_index &index,
    const bool check_engine_state,
    worldgen_validate_state &state )
{
    std::set<std::string> staged_forest_biome_mapgen_ids;
    for( const forest_biome_mapgen_registration &entry : forest_biome_mapgens ) {
        staged_forest_biome_mapgen_ids.insert( entry.definition->id );
    }

    auto &region_settings_forest_mapgen_ids = state.region_settings_forest_mapgen_ids;
    for( const region_settings_forest_mapgen_registration &entry :
         region_settings_forest_mapgens ) {
        const region_settings_forest_mapgen_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "region settings forest mapgen" );
        if( !region_settings_forest_mapgen_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "region settings forest mapgen '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( definition.biomes.size() > 1024 ) {
            throw std::runtime_error( "region settings forest mapgen '" + definition.id +
                                      "' exceeds the Platform biomes limit" );
        }
        std::set<std::string> seen_biomes;
        for( const std::string &biome_id : definition.biomes ) {
            require_valid_id( biome_id, "forest biome mapgen reference" );
            if( !seen_biomes.insert( biome_id ).second ) {
                throw std::runtime_error( "region settings forest mapgen '" + definition.id +
                                          "' contains duplicate biome id: " + biome_id );
            }
            if( check_engine_state && staged_forest_biome_mapgen_ids.count( biome_id ) == 0 &&
                !forest_biome_mapgen_id( biome_id ).is_valid() ) {
                throw std::runtime_error( "region settings forest mapgen '" + definition.id +
                                          "' references unknown forest biome mapgen: " + biome_id );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            region_settings_forest_mapgen_id( definition.id ).is_valid(),
                            definition.id, "region settings forest mapgen" );
    }

    auto &region_settings_map_extras_ids = state.region_settings_map_extras_ids;
    for( const region_settings_map_extras_registration &entry : region_settings_map_extrases ) {
        const region_settings_map_extras_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "region settings map extras" );
        if( !region_settings_map_extras_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "region settings map extras '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( definition.extras.size() > 1024 ) {
            throw std::runtime_error( "region settings map extras '" + definition.id +
                                      "' exceeds the Platform extras limit" );
        }
        std::set<std::string> seen_extras;
        for( const std::string &extra_id : definition.extras ) {
            require_valid_id( extra_id, "map extra collection reference" );
            if( !seen_extras.insert( extra_id ).second ) {
                throw std::runtime_error( "region settings map extras '" + definition.id +
                                          "' contains duplicate extra collection id: " + extra_id );
            }
            if( check_engine_state && index.map_extra_collection_ids.count( extra_id ) == 0 &&
                !map_extra_collection_id( extra_id ).is_valid() ) {
                throw std::runtime_error( "region settings map extras '" + definition.id +
                                          "' references unknown map extra collection: " + extra_id );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            region_settings_map_extras_id( definition.id ).is_valid(),
                            definition.id, "region settings map extras" );
    }
}

void validate_region_terrain_furniture_and_trails(
    const std::set<std::string> &region_terrain_furniture_ids,
    const std::vector<region_settings_terrain_furniture_registration>
    &region_settings_terrain_furnitures,
    const std::vector<region_settings_forest_trail_registration> &region_settings_forest_trails,
    const worldgen_validation_index &index,
    const bool check_engine_state,
    worldgen_validate_state &state )
{
    auto &region_settings_terrain_furniture_ids = state.region_settings_terrain_furniture_ids;
    for( const region_settings_terrain_furniture_registration &entry :
         region_settings_terrain_furnitures ) {
        const region_settings_terrain_furniture_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "region settings terrain furniture" );
        if( !region_settings_terrain_furniture_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "region settings terrain furniture '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( definition.ter_furn.size() > 1024 ) {
            throw std::runtime_error( "region settings terrain furniture '" + definition.id +
                                      "' exceeds the Platform terrain-furniture limit" );
        }
        std::set<std::string> seen_ter_furn;
        for( const std::string &tf_id : definition.ter_furn ) {
            require_valid_id( tf_id, "region terrain furniture reference" );
            if( !seen_ter_furn.insert( tf_id ).second ) {
                throw std::runtime_error( "region settings terrain furniture '" + definition.id +
                                          "' contains duplicate region terrain furniture id: " + tf_id );
            }
            if( check_engine_state && region_terrain_furniture_ids.count( tf_id ) == 0 &&
                !region_terrain_furniture_id( tf_id ).is_valid() ) {
                throw std::runtime_error( "region settings terrain furniture '" + definition.id +
                                          "' references unknown region terrain furniture: " + tf_id );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            region_settings_terrain_furniture_id( definition.id ).is_valid(),
                            definition.id, "region settings terrain furniture" );
    }

    auto &region_settings_forest_trail_ids = state.region_settings_forest_trail_ids;
    for( const region_settings_forest_trail_registration &entry :
         region_settings_forest_trails ) {
        const region_settings_forest_trail_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "region settings forest trail" );
        if( !region_settings_forest_trail_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "region settings forest trail '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( !native_int( definition.chance ) ||
            !native_int( definition.border_point_chance ) ||
            !native_int( definition.minimum_forest_size ) ||
            !native_int( definition.random_point_min ) ||
            !native_int( definition.random_point_max ) ||
            !native_int( definition.random_point_size_scalar ) ||
            !native_int( definition.trailhead_chance ) ||
            !native_int( definition.trailhead_road_distance ) ) {
            throw std::runtime_error( "region settings forest trail '" + definition.id +
                                      "' has values outside the native integer range" );
        }
        if( definition.trailheads.size() > 1024 ) {
            throw std::runtime_error( "region settings forest trail '" + definition.id +
                                      "' exceeds the Platform trailhead limit" );
        }
        for( const auto &[special, weight] : definition.trailheads ) {
            require_valid_id( special, "trailhead special" );
            if( !native_int( weight ) || weight <= 0 ) {
                throw std::runtime_error( "region settings forest trail '" + definition.id +
                                          "' has invalid weight for trailhead: " + special );
            }
            if( check_engine_state && !staged_special( index, special ) &&
                !staged_oter_type( index, special ) &&
                !overmap_special_id( special ).is_valid() &&
                !oter_type_str_id( special ).is_valid() &&
                !detail::overmap_terrain_type_is_pending( special ) ) {
                throw std::runtime_error( "region settings forest trail '" + definition.id +
                                          "' references unknown overmap special or terrain type: " +
                                          special );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            region_settings_forest_trail_id( definition.id ).is_valid(),
                            definition.id, "region settings forest trail" );
    }
}

void validate_region_highways(
    const std::vector<region_settings_highway_registration> &region_settings_highways,
    const worldgen_validation_index &index,
    const bool check_engine_state,
    worldgen_validate_state &state )
{
    auto &region_settings_highway_ids = state.region_settings_highway_ids;
    for( const region_settings_highway_registration &entry :
         region_settings_highways ) {
        const region_settings_highway_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "region settings highway" );
        if( !region_settings_highway_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "region settings highway '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( !native_int( definition.width_of_segments ) ||
            !std::isfinite( definition.straightness_chance ) ) {
            throw std::runtime_error( "region settings highway '" + definition.id +
                                      "' has non-finite properties or integer out of range" );
        }
        if( definition.clockwise_slant_special.empty() ||
            definition.counterclockwise_slant_special.empty() ) {
            throw std::runtime_error( "region settings highway '" + definition.id +
                                      "' requires clockwise and counterclockwise slant specials" );
        }
        const auto check_oter_type = [&]( const std::string & oter, const char *label ) {
            if( !oter.empty() ) {
                require_valid_id( oter, label );
                if( check_engine_state && !staged_oter_type( index, oter ) &&
                    !oter_type_str_id( oter ).is_valid() &&
                    !detail::overmap_terrain_type_is_pending( oter ) ) {
                    throw std::runtime_error( "region settings highway '" + definition.id +
                                              "' references unknown " + label + ": " + oter );
                }
            }
        };
        const auto check_special = [&]( const std::string & spec, const char *label ) {
            if( !spec.empty() ) {
                require_valid_id( spec, label );
                if( check_engine_state && !staged_special( index, spec ) &&
                    !overmap_special_id( spec ).is_valid() ) {
                    throw std::runtime_error( "region settings highway '" + definition.id +
                                              "' references unknown " + label + ": " + spec );
                }
            }
        };
        check_oter_type( definition.reserved_terrain_id, "reserved terrain id" );
        check_oter_type( definition.reserved_terrain_water_id, "reserved terrain water id" );
        check_oter_type( definition.fallback_supports, "fallback supports" );

        check_special( definition.segment_flat_special, "segment_flat" );
        check_special( definition.segment_ramp_special, "segment_ramp" );
        check_special( definition.segment_road_bridge_special, "segment_road_bridge" );
        check_special( definition.segment_bridge_special, "segment_bridge" );
        check_special( definition.segment_bridge_supports_special, "segment_bridge_supports" );
        check_special( definition.segment_overpass_special, "segment_overpass" );
        check_special( definition.clockwise_slant_special, "clockwise_slant" );
        check_special( definition.counterclockwise_slant_special, "counterclockwise_slant" );
        check_special( definition.fallback_onramp_special, "fallback_onramp" );
        check_special( definition.fallback_bend_special, "fallback_bend" );
        check_special( definition.fallback_three_way_intersection_special,
                       "fallback_three_way_intersection" );
        check_special( definition.fallback_four_way_intersection_special,
                       "fallback_four_way_intersection" );

        const auto check_building_bin = [&](
                                            const std::vector<std::pair<std::string, std::int64_t>> &bin,
        const char *label ) {
            if( bin.size() > 1024 ) {
                throw std::runtime_error( "region settings highway '" + definition.id +
                                          "' exceeds the Platform limit for " + label );
            }
            for( const auto &[special, weight] : bin ) {
                require_valid_id( special, label );
                if( !native_int( weight ) || weight <= 0 ) {
                    throw std::runtime_error( "region settings highway '" + definition.id +
                                              "' has invalid weight for " + label + ": " + special );
                }
                if( check_engine_state && !staged_special( index, special ) &&
                    !staged_oter_type( index, special ) &&
                    !overmap_special_id( special ).is_valid() &&
                    !oter_type_str_id( special ).is_valid() &&
                    !detail::overmap_terrain_type_is_pending( special ) ) {
                    throw std::runtime_error( "region settings highway '" + definition.id +
                                              "' references unknown overmap special or terrain type: " +
                                              special );
                }
            }
        };
        check_building_bin( definition.four_way_intersections, "four_way_intersection" );
        check_building_bin( definition.three_way_intersections, "three_way_intersection" );
        check_building_bin( definition.bends, "bend" );
        check_building_bin( definition.road_connections, "road_connection" );
        check_building_bin( definition.interchanges, "interchange" );

        validate_operation( check_engine_state, entry.operation,
                            region_settings_highway_id( definition.id ).is_valid(),
                            definition.id, "region settings highway" );
    }
}

void validate_region_terrain_furnitures(
    const std::vector<region_terrain_furniture_registration> &region_terrain_furnitures,
    const worldgen_validation_index &index,
    const bool check_engine_state )
{
    for( const region_terrain_furniture_registration &entry :
         region_terrain_furnitures ) {
        const region_terrain_furniture_definition_data &definition = *entry.definition;
        if( !definition.ter_id.empty() ) {
            require_valid_id( definition.ter_id, "replaced terrain id" );
            if( check_engine_state && index.terrain_ids.count( definition.ter_id ) == 0 &&
                !ter_str_id( definition.ter_id ).is_valid() ) {
                throw std::runtime_error( "region terrain furniture '" + definition.id +
                                          "' references unknown terrain: " + definition.ter_id );
            }
        }
        if( !definition.furn_id.empty() ) {
            require_valid_id( definition.furn_id, "replaced furniture id" );
            if( check_engine_state && index.furniture_ids.count( definition.furn_id ) == 0 &&
                !furn_str_id( definition.furn_id ).is_valid() ) {
                throw std::runtime_error( "region terrain furniture '" + definition.id +
                                          "' references unknown furniture: " + definition.furn_id );
            }
        }
        if( definition.replace_with_terrain.size() > 1024 ||
            definition.replace_with_furniture.size() > 1024 ) {
            throw std::runtime_error( "region terrain furniture '" + definition.id +
                                      "' exceeds the Platform replacement limit" );
        }
        for( const auto &[terrain, weight] : definition.replace_with_terrain ) {
            require_valid_id( terrain, "replace terrain id" );
            if( !native_int( weight ) || weight <= 0 ) {
                throw std::runtime_error( "region terrain furniture '" + definition.id +
                                          "' has invalid weight for terrain: " + terrain );
            }
            if( check_engine_state && index.terrain_ids.count( terrain ) == 0 &&
                !ter_str_id( terrain ).is_valid() ) {
                throw std::runtime_error( "region terrain furniture '" + definition.id +
                                          "' references unknown terrain: " + terrain );
            }
        }
        for( const auto &[furniture, weight] : definition.replace_with_furniture ) {
            require_valid_id( furniture, "replace furniture id" );
            if( !native_int( weight ) || weight <= 0 ) {
                throw std::runtime_error( "region terrain furniture '" + definition.id +
                                          "' has invalid weight for furniture: " + furniture );
            }
            if( check_engine_state && index.furniture_ids.count( furniture ) == 0 &&
                !furn_str_id( furniture ).is_valid() ) {
                throw std::runtime_error( "region terrain furniture '" + definition.id +
                                          "' references unknown furniture: " + furniture );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            region_terrain_furniture_id( definition.id ).is_valid(),
                            definition.id, "region terrain furniture" );
    }
}

void validate_forest_components_and_cities(
    const std::vector<forest_biome_component_registration> &forest_biome_components,
    const std::vector<city_registration> &cities,
    const std::set<std::string> &region_terrain_furniture_ids,
    const worldgen_validation_index &index,
    const bool check_engine_state,
    worldgen_validate_state &state )
{
    auto &forest_biome_component_ids = state.forest_biome_component_ids;
    for( const forest_biome_component_registration &entry :
         forest_biome_components ) {
        const forest_biome_component_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "forest biome component" );
        if( !forest_biome_component_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "forest biome component '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( !native_int( definition.chance ) || !native_int( definition.sequence ) ) {
            throw std::runtime_error( "forest biome component '" + definition.id +
                                      "' has integer values outside the native range" );
        }
        if( definition.types.size() > 1024 ) {
            throw std::runtime_error( "forest biome component '" + definition.id +
                                      "' exceeds the Platform type limit" );
        }
        for( const auto &[type, weight] : definition.types ) {
            require_valid_id( type, "forest biome component type" );
            if( !native_int( weight ) || weight <= 0 ) {
                throw std::runtime_error( "forest biome component '" + definition.id +
                                          "' has invalid weight for type: " + type );
            }
            if( check_engine_state ) {
                const bool valid_type = ter_str_id( type ).is_valid() ||
                                        furn_str_id( type ).is_valid() ||
                                        region_terrain_furniture_id( type ).is_valid() ||
                                        index.terrain_ids.count( type ) > 0 ||
                                        index.furniture_ids.count( type ) > 0 ||
                                        region_terrain_furniture_ids.count( type ) > 0;
                if( !valid_type ) {
                    throw std::runtime_error( "forest biome component '" + definition.id +
                                              "' references unknown type: " + type );
                }
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            forest_biome_component_id( definition.id ).is_valid(),
                            definition.id, "forest biome component" );
    }

    std::set<std::string> city_ids;
    for( const city_registration &entry : cities ) {
        const city_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "city" );
        if( !city_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "city '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( !definition.database_id_set || !definition.pos_om_set ||
            !definition.pos_set ) {
            throw std::runtime_error( "city '" + definition.id +
                                      "' requires database_id, pos_om, and pos" );
        }
        if( !native_int( definition.database_id ) ||
            !native_int( definition.population ) ||
            !native_int( definition.size ) ||
            !native_int( definition.pos_om[0] ) ||
            !native_int( definition.pos_om[1] ) ||
            !native_int( definition.pos[0] ) ||
            !native_int( definition.pos[1] ) ) {
            throw std::runtime_error( "city '" + definition.id +
                                      "' has integer values outside the native range" );
        }
        if( definition.population < 0 ) {
            throw std::runtime_error( "city '" + definition.id +
                                      "' population must be non-negative" );
        }
        if( definition.size < -1 ) {
            throw std::runtime_error( "city '" + definition.id +
                                      "' size must be >= -1" );
        }
        validate_operation( check_engine_state, entry.operation,
                            city_id( definition.id ).is_valid(),
                            definition.id, "city" );
    }
}

} // namespace

void worldgen_content_transaction::impl::validate_regions(
    const worldgen_validation_index &index,
    const bool check_engine_state,
    worldgen_validate_state &state ) const
{
    validate_region_ravines_and_lakes(
        region_settings_ravines, region_settings_lakes, check_engine_state, state );
    validate_region_oceans_forests_rivers(
        region_settings_oceans, region_settings_forests, region_settings_rivers,
        check_engine_state, state );
    validate_region_forest_mapgens_and_extras(
        forest_biome_mapgens, region_settings_forest_mapgens, region_settings_map_extrases,
        index, check_engine_state, state );

    std::set<std::string> region_terrain_furniture_ids;
    for( const region_terrain_furniture_registration &entry :
         region_terrain_furnitures ) {
        const std::string &id = entry.definition->id;
        require_valid_id( id, "region terrain furniture" );
        if( !region_terrain_furniture_ids.insert( id ).second ) {
            throw std::runtime_error( "region terrain furniture '" + id +
                                      "' is registered more than once per transaction" );
        }
    }

    validate_region_terrain_furniture_and_trails(
        region_terrain_furniture_ids, region_settings_terrain_furnitures,
        region_settings_forest_trails, index, check_engine_state, state );
    validate_region_highways( region_settings_highways, index, check_engine_state, state );
    validate_region_terrain_furnitures( region_terrain_furnitures, index, check_engine_state );
    validate_forest_components_and_cities(
        forest_biome_components, cities, region_terrain_furniture_ids,
        index, check_engine_state, state );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
