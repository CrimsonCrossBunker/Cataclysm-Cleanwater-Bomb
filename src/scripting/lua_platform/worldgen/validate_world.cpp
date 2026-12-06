#include "scripting/lua_platform/worldgen/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

void validate_faction_missions(
    const std::vector<faction_mission_registration> &faction_missions,
    const worldgen_validation_index &index,
    const bool check_engine_state )
{
    std::set<std::string> faction_mission_ids;
    for( const faction_mission_registration &entry : faction_missions ) {
        const faction_mission_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "faction_mission" );
        if( !faction_mission_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "faction_mission '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( definition.name.empty() || definition.description.empty() ) {
            throw std::runtime_error( "faction_mission '" + definition.id +
                                      "' requires name and description" );
        }
        if( !definition.difficulty.empty() ) {
            if( definition.difficulty != "NONE" &&
                definition.difficulty != "VERY_LOW" &&
                definition.difficulty != "LOW" &&
                definition.difficulty != "MEDIUM" &&
                definition.difficulty != "HIGH" &&
                definition.difficulty != "VERY_HIGH" ) {
                throw std::runtime_error( "faction_mission '" + definition.id +
                                          "' has invalid difficulty: " + definition.difficulty );
            }
        }
        if( !definition.risk.empty() ) {
            if( definition.risk != "NONE" &&
                definition.risk != "VERY_LOW" &&
                definition.risk != "LOW" &&
                definition.risk != "MEDIUM" &&
                definition.risk != "HIGH" &&
                definition.risk != "VERY_HIGH" ) {
                throw std::runtime_error( "faction_mission '" + definition.id +
                                          "' has invalid risk: " + definition.risk );
            }
        }
        if( !definition.activity.empty() ) {
            if( activity_levels_map.find( definition.activity ) == activity_levels_map.end() ) {
                throw std::runtime_error( "faction_mission '" + definition.id +
                                          "' has invalid activity level: " + definition.activity );
            }
        }
        if( !native_int( definition.positions ) || definition.positions < 0 ||
            definition.positions > 65535 ) {
            throw std::runtime_error( "faction_mission '" + definition.id +
                                      "' positions must be between 0 and 65535" );
        }
        if( !definition.skill.empty() ) {
            require_valid_id( definition.skill, "skill" );
            if( check_engine_state && index.skill_ids.count( definition.skill ) == 0 &&
                !skill_id( definition.skill ).is_valid() ) {
                throw std::runtime_error( "faction_mission '" + definition.id +
                                          "' references unknown skill: " + definition.skill );
            }
        }
        if( definition.items_possibilities.size() > 1024 ) {
            throw std::runtime_error( "faction_mission '" + definition.id +
                                      "' exceeds items_possibilities Platform limit" );
        }
        for( const detail::authored_text &item : definition.items_possibilities ) {
            if( item.empty() ) {
                throw std::runtime_error( "faction_mission '" + definition.id +
                                          "' has empty items_possibility" );
            }
        }
        if( definition.effects.size() > 1024 ) {
            throw std::runtime_error( "faction_mission '" + definition.id +
                                      "' exceeds effects Platform limit" );
        }
        for( const detail::authored_text &eff : definition.effects ) {
            if( eff.empty() ) {
                throw std::runtime_error( "faction_mission '" + definition.id +
                                          "' has empty effect" );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            faction_mission_id( definition.id ).is_valid(),
                            definition.id, "faction_mission" );
    }
}

void validate_region_settings_cities(
    const std::vector<region_settings_city_registration> &region_settings_cities,
    const worldgen_validation_index &index,
    const bool check_engine_state,
    std::set<std::string> &region_settings_city_ids )
{
    for( const region_settings_city_registration &entry : region_settings_cities ) {
        const region_settings_city_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "region_settings_city" );
        if( !definition.extends.empty() ) {
            require_valid_id( definition.extends, "region_settings_city parent" );
            if( check_engine_state && region_settings_city_ids.count( definition.extends ) == 0 &&
                !region_settings_city_id( definition.extends ).is_valid() ) {
                throw std::runtime_error( "region_settings_city '" + definition.id +
                                          "' references unknown parent '" + definition.extends + "'" );
            }
        }
        if( !region_settings_city_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "region_settings_city '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( !definition.city_size && definition.extends.empty() ) {
            throw std::runtime_error( "region_settings_city '" + definition.id +
                                      "' requires city_size" );
        }
        if( const std::int64_t value = definition.city_size.value_or( 0 );
            !native_int( value ) || value < 0 || value > 16 ) {
            throw std::runtime_error( "region_settings_city '" + definition.id +
                                      "' city_size must be between 0 and 16" );
        }
        if( const std::int64_t value = definition.city_spacing.value_or( 0 );
            !native_int( value ) || value < 0 ||
            value > 8 ) {
            throw std::runtime_error( "region_settings_city '" + definition.id +
                                      "' city_spacing must be between 0 and 8" );
        }
        for( const auto &field : {
                 definition.shop_radius, definition.shop_sigma,
                 definition.park_radius, definition.park_sigma
             } ) {
            if( field && ( !native_int( *field ) || *field < 0 ) ) {
                throw std::runtime_error( "region_settings_city '" + definition.id +
                                          "' radius and sigma values must be non-negative native integers" );
            }
        }
        const auto check_city_bin = [&](
                                        const std::vector<std::pair<std::string, std::int64_t>> &bin,
        const char *label ) {
            if( bin.size() > 1024 ) {
                throw std::runtime_error( "region_settings_city '" + definition.id +
                                          "' exceeds Platform limit for " + label );
            }
            for( const auto &[special, weight] : bin ) {
                require_valid_id( special, label );
                if( !native_int( weight ) || weight <= 0 ) {
                    throw std::runtime_error( "region_settings_city '" + definition.id +
                                              "' has invalid weight for " + label + ": " + special );
                }
                if( check_engine_state && !staged_special( index, special ) &&
                    !staged_oter_type( index, special ) &&
                    !overmap_special_id( special ).is_valid() &&
                    !oter_type_str_id( special ).is_valid() &&
                    !detail::overmap_terrain_type_is_pending( special ) ) {
                    throw std::runtime_error( "region_settings_city '" + definition.id +
                                              "' references unknown overmap special or terrain type: " +
                                              special );
                }
            }
        };
        check_city_bin( definition.houses, "houses" );
        check_city_bin( definition.shops, "shops" );
        check_city_bin( definition.parks, "parks" );

        validate_operation( check_engine_state, entry.operation,
                            region_settings_city_id( definition.id ).is_valid(),
                            definition.id, "region_settings_city" );
    }
}

void validate_forest_biome_mapgens(
    const std::vector<forest_biome_mapgen_registration> &forest_biome_mapgens,
    const worldgen_validation_index &index,
    const bool check_engine_state,
    const worldgen_validate_state &state )
{
    std::set<std::string> forest_biome_mapgen_ids;
    for( const forest_biome_mapgen_registration &entry : forest_biome_mapgens ) {
        const forest_biome_mapgen_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "forest_biome_mapgen" );
        if( !forest_biome_mapgen_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( !native_int( definition.sparseness_adjacency_factor ) ||
            !native_int( definition.item_group_chance ) ||
            !native_int( definition.item_spawn_iterations ) ) {
            throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                      "' has integer values outside the native range" );
        }
        if( definition.item_group_chance < 0 ) {
            throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                      "' item_group_chance must be non-negative" );
        }
        if( definition.item_spawn_iterations < 0 ) {
            throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                      "' item_spawn_iterations must be non-negative" );
        }
        if( !definition.item_group.empty() ) {
            require_valid_id( definition.item_group, "item_group" );
            if( check_engine_state && index.item_group_ids.count( definition.item_group ) == 0 &&
                !item_group_id( definition.item_group ).is_valid() ) {
                throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                          "' references unknown item_group: " + definition.item_group );
            }
        }
        if( definition.terrains.size() > 1024 ) {
            throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                      "' exceeds terrains Platform limit" );
        }
        for( const std::string &terrain : definition.terrains ) {
            require_valid_id( terrain, "terrain" );
            if( check_engine_state && !staged_oter_type( index, terrain ) &&
                !oter_type_str_id( terrain ).is_valid() &&
                !detail::overmap_terrain_type_is_pending( terrain ) ) {
                throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                          "' references unknown overmap terrain: " + terrain );
            }
        }
        if( definition.components.size() > 1024 ) {
            throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                      "' exceeds components Platform limit" );
        }
        for( const std::string &component : definition.components ) {
            require_valid_id( component, "forest_biome_component" );
            if( check_engine_state && state.forest_biome_component_ids.count( component ) == 0 &&
                !forest_biome_component_id( component ).is_valid() ) {
                throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                          "' references unknown forest biome component: " + component );
            }
        }
        if( definition.groundcover.size() > 1024 ) {
            throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                      "' exceeds groundcover Platform limit" );
        }
        for( const auto &[ter, weight] : definition.groundcover ) {
            require_valid_id( ter, "groundcover terrain" );
            if( !native_int( weight ) || weight <= 0 ) {
                throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                          "' has invalid weight for groundcover: " + ter );
            }
            if( check_engine_state && index.terrain_ids.count( ter ) == 0 &&
                !ter_str_id( ter ).is_valid() ) {
                throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                          "' references unknown groundcover terrain: " + ter );
            }
        }
        if( definition.terrain_furniture.size() > 1024 ) {
            throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                      "' exceeds terrain_furniture Platform limit" );
        }
        for( const auto &tdf : definition.terrain_furniture ) {
            require_valid_id( tdf.ter_id, "terrain_furniture terrain" );
            if( check_engine_state && index.terrain_ids.count( tdf.ter_id ) == 0 &&
                !ter_str_id( tdf.ter_id ).is_valid() ) {
                throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                          "' references unknown terrain_furniture terrain: " + tdf.ter_id );
            }
            if( !native_int( tdf.chance ) || tdf.chance < 0 ) {
                throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                          "' has invalid chance for terrain_furniture: " + tdf.ter_id );
            }
            if( tdf.furniture.size() > 1024 ) {
                throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                          "' exceeds furniture Platform limit for: " + tdf.ter_id );
            }
            for( const auto &[furn, weight] : tdf.furniture ) {
                require_valid_id( furn, "furniture" );
                if( !native_int( weight ) || weight <= 0 ) {
                    throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                              "' has invalid weight for furniture: " + furn );
                }
                if( check_engine_state && index.furniture_ids.count( furn ) == 0 &&
                    !furn_str_id( furn ).is_valid() ) {
                    throw std::runtime_error( "forest_biome_mapgen '" + definition.id +
                                              "' references unknown furniture: " + furn );
                }
            }
        }

        validate_operation( check_engine_state, entry.operation,
                            forest_biome_mapgen_id( definition.id ).is_valid(),
                            definition.id, "forest_biome_mapgen" );
    }
}

void validate_region_settings_references(
    const region_settings_definition_data &definition,
    const std::set<std::string> &region_settings_city_ids,
    const worldgen_validation_index &index,
    const bool check_engine_state,
    const worldgen_validate_state &state )
{
    const auto require_reference = [&]( const std::string & reference,
                                        const std::set<std::string> &staged,
                                        const bool native_valid,
    const char *label, const bool required ) {
        if( reference.empty() ) {
            if( required ) {
                throw std::runtime_error( "region settings '" + definition.id +
                                          "' requires " + label );
            }
            return;
        }
        require_valid_id( reference, label );
        if( check_engine_state && staged.count( reference ) == 0 && !native_valid ) {
            throw std::runtime_error( "region settings '" + definition.id +
                                      "' references unknown " + label + " '" +
                                      reference + "'" );
        }
    };
    require_reference( definition.cities, region_settings_city_ids,
                       region_settings_city_id( definition.cities ).is_valid(),
                       "city settings", definition.extends.empty() );
    require_reference( definition.forest_composition,
                       state.region_settings_forest_mapgen_ids,
                       region_settings_forest_mapgen_id(
                           definition.forest_composition ).is_valid(),
                       "forest composition", false );
    require_reference( definition.forest_trails.value_or( "" ),
                       state.region_settings_forest_trail_ids,
                       region_settings_forest_trail_id(
                           definition.forest_trails.value_or( "" ) ).is_valid(),
                       "forest trail settings", false );
    require_reference( definition.weather, index.weather_generator_ids,
                       weather_generator_id( definition.weather ).is_valid(),
                       "weather generator", false );
    require_reference( definition.forests.value_or( "" ), state.region_settings_forest_ids,
                       region_settings_forest_id( definition.forests.value_or( "" ) ).is_valid(),
                       "forest settings", false );
    require_reference( definition.rivers.value_or( "" ), state.region_settings_river_ids,
                       region_settings_river_id( definition.rivers.value_or( "" ) ).is_valid(),
                       "river settings", false );
    require_reference( definition.lakes.value_or( "" ), state.region_settings_lake_ids,
                       region_settings_lake_id( definition.lakes.value_or( "" ) ).is_valid(),
                       "lake settings", false );
    require_reference( definition.ocean.value_or( "" ), state.region_settings_ocean_ids,
                       region_settings_ocean_id( definition.ocean.value_or( "" ) ).is_valid(),
                       "ocean settings", false );
    require_reference( definition.highways.value_or( "" ), state.region_settings_highway_ids,
                       region_settings_highway_id( definition.highways.value_or( "" ) ).is_valid(),
                       "highway settings", false );
    require_reference( definition.ravines.value_or( "" ), state.region_settings_ravine_ids,
                       region_settings_ravine_id( definition.ravines.value_or( "" ) ).is_valid(),
                       "ravine settings", false );
    require_reference( definition.map_extras, state.region_settings_map_extras_ids,
                       region_settings_map_extras_id(
                           definition.map_extras ).is_valid(),
                       "map extras settings", false );
    require_reference( definition.terrain_furniture,
                       state.region_settings_terrain_furniture_ids,
                       region_settings_terrain_furniture_id(
                           definition.terrain_furniture ).is_valid(),
                       "terrain furniture settings", false );
}

void validate_region_settings(
    const std::vector<region_settings_registration> &region_settings,
    const std::set<std::string> &region_settings_city_ids,
    const worldgen_validation_index &index,
    const bool check_engine_state,
    const worldgen_validate_state &state,
    std::set<std::string> &region_settings_ids )
{
    for( const region_settings_registration &entry : region_settings ) {
        const region_settings_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "region settings" );
        if( !definition.extends.empty() ) {
            require_valid_id( definition.extends, "region settings parent" );
            if( check_engine_state && region_settings_ids.count( definition.extends ) == 0 &&
                !region_settings_id( definition.extends ).is_valid() ) {
                throw std::runtime_error( "region settings '" + definition.id +
                                          "' references unknown parent '" + definition.extends + "'" );
            }
        }
        if( !region_settings_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "region settings '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( !definition.default_oter.empty() &&
            definition.default_oter.size() != OVERMAP_LAYERS ) {
            throw std::runtime_error( "region settings '" + definition.id +
                                      "' requires exactly " +
                                      std::to_string( OVERMAP_LAYERS ) +
                                      " default overmap terrains" );
        }
        for( const std::string &terrain : definition.default_oter ) {
            require_valid_id( terrain, "default overmap terrain" );
        }
        for( const auto &[terrain, weight] : definition.default_groundcover ) {
            require_valid_id( terrain, "default groundcover terrain" );
            if( !native_int( weight ) || weight <= 0 ||
                ( check_engine_state && index.terrain_ids.count( terrain ) == 0 &&
                  !ter_str_id( terrain ).is_valid() ) ) {
                throw std::runtime_error( "region settings '" + definition.id +
                                          "' has unknown or invalidly weighted groundcover '" +
                                          terrain + "'" );
            }
        }
        validate_region_settings_references( definition, region_settings_city_ids,
                                             index, check_engine_state, state );
        std::set<std::string> feature_flags;
        for( const std::string &flag : definition.feature_blacklist ) {
            if( flag.empty() || !feature_flags.insert( flag ).second ) {
                throw std::runtime_error( "region settings '" + definition.id +
                                          "' has an empty or repeated feature flag" );
            }
        }
        feature_flags.clear();
        for( const std::string &flag : definition.feature_whitelist ) {
            if( flag.empty() || !feature_flags.insert( flag ).second ) {
                throw std::runtime_error( "region settings '" + definition.id +
                                          "' has an empty or repeated feature flag" );
            }
        }
        const auto check_connection = [&]( const char *label,
        const std::string & connection, const bool require_resolved = true ) {
            if( connection.empty() ) {
                return;
            }
            require_valid_id( connection, label );
            if( check_engine_state && require_resolved &&
                index.overmap_connection_ids.count( connection ) == 0 &&
                !overmap_connection_id( connection ).is_valid() ) {
                throw std::runtime_error( "region settings '" + definition.id +
                                          "' references unknown " + std::string( label ) +
                                          " '" + connection + "'" );
            }
        };
        check_connection( "trail connection", definition.trail_connection );
        check_connection( "sewer connection", definition.sewer_connection );
        check_connection( "subway connection", definition.subway_connection );
        check_connection( "rail connection", definition.rail_connection,
                          definition.place_railroads.value_or( false ) );
        check_connection( "intra-city road connection",
                          definition.intra_city_road_connection );
        check_connection( "inter-city road connection",
                          definition.inter_city_road_connection );
        if( const double value = definition.max_urbanity.value_or( 0.0 );
            !std::isfinite( value ) || value < std::numeric_limits<float>::lowest() ||
            value > std::numeric_limits<float>::max() ) {
            throw std::runtime_error( "region settings '" + definition.id +
                                      "' has max urbanity outside the native float range" );
        }
        if( definition.npc_spawn_time &&
            ( !std::isfinite( *definition.npc_spawn_time ) || *definition.npc_spawn_time < 0.0 ) ) {
            throw std::runtime_error( "region settings '" + definition.id +
                                      "' requires a finite non-negative NPC spawn time" );
        }
        validate_operation( check_engine_state, entry.operation,
                            region_settings_id( definition.id ).is_valid(),
                            definition.id, "region settings" );
    }
}

void validate_option_sliders(
    const std::vector<option_slider_registration> &option_sliders,
    const bool check_engine_state )
{
    std::set<std::string> option_slider_ids;
    for( const option_slider_registration &entry : option_sliders ) {
        const detail::option_slider_native_definition &definition = *entry.definition;
        require_valid_id( definition.id, "option slider" );
        if( definition.name.empty() ||
            !option_slider_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "option slider '" + definition.id +
                                      "' requires a name and one registration per transaction" );
        }
        if( definition.levels.empty() || definition.levels.size() > 256 ||
            !native_int( definition.default_level ) ) {
            throw std::runtime_error( "option slider '" + definition.id +
                                      "' has invalid levels or default level" );
        }
        std::set<std::int64_t> levels;
        for( const detail::option_slider_native_level &level : definition.levels ) {
            if( !native_int( level.level ) || level.level < 0 ||
                static_cast<std::size_t>( level.level ) >= definition.levels.size() ||
                level.name.empty() || !levels.insert( level.level ).second ) {
                throw std::runtime_error( "option slider '" + definition.id +
                                          "' needs unique dense numbered levels with names" );
            }
            if( level.options.size() > 512 ) {
                throw std::runtime_error( "option slider '" + definition.id +
                                          "' exceeds the Platform option limit" );
            }
            for( const detail::option_slider_native_option &option : level.options ) {
                if( option.option.empty() ||
                    ( option.type != "int" && option.type != "float" &&
                      option.type != "bool" && option.type != "string" ) ) {
                    throw std::runtime_error( "option slider '" + definition.id +
                                              "' has an invalid option entry" );
                }
            }
        }
        if( levels.count( definition.default_level ) == 0 ) {
            throw std::runtime_error( "option slider '" + definition.id +
                                      "' default level is not defined" );
        }
        validate_operation( check_engine_state, entry.operation,
                            option_slider_id( definition.id ).is_valid(),
                            definition.id, "option slider" );
    }
}

void validate_dimensions_and_placeholders(
    const std::vector<dimension_region_layout_registration> &dimension_region_layouts,
    const std::vector<dimension_registration> &dimensions,
    const std::vector<omt_placeholder_registration> &omt_placeholders,
    const std::set<std::string> &region_settings_ids,
    const bool check_engine_state )
{
    std::set<std::string> dimension_region_layout_ids;
    for( const dimension_region_layout_registration &entry :
         dimension_region_layouts ) {
        const detail::dimension_region_layout_native_definition &definition =
            *entry.definition;
        require_valid_id( definition.id, "dimension region layout" );
        if( !dimension_region_layout_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "dimension region layout '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( definition.generation_mode != "UNIFORM" ) {
            throw std::runtime_error( "dimension region layout '" + definition.id +
                                      "' only supports the native UNIFORM mode" );
        }
        require_valid_id( definition.uniform_region, "uniform region" );
        if( check_engine_state &&
            region_settings_ids.count( definition.uniform_region ) == 0 &&
            !region_settings_id( definition.uniform_region ).is_valid() ) {
            throw std::runtime_error( "dimension region layout '" + definition.id +
                                      "' references unknown region settings '" +
                                      definition.uniform_region + "'" );
        }
        validate_operation( check_engine_state, entry.operation,
                            dimension_region_layout_id( definition.id ).is_valid(),
                            definition.id, "dimension region layout" );
    }

    std::set<std::string> dimension_ids;
    for( const dimension_registration &entry : dimensions ) {
        const detail::dimension_native_definition &definition = *entry.definition;
        require_valid_id( definition.id, "dimension" );
        if( !dimension_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "dimension '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        require_valid_id( definition.region_layout, "dimension region layout" );
        if( check_engine_state &&
            dimension_region_layout_ids.count( definition.region_layout ) == 0 &&
            !dimension_region_layout_id( definition.region_layout ).is_valid() ) {
            throw std::runtime_error( "dimension '" + definition.id +
                                      "' references unknown region layout '" +
                                      definition.region_layout + "'" );
        }
        validate_operation( check_engine_state, entry.operation,
                            dimension_id( definition.id ).is_valid(),
                            definition.id, "dimension" );
    }

    std::set<std::string> omt_placeholder_ids;
    for( const omt_placeholder_registration &entry : omt_placeholders ) {
        const omt_placeholder_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "overmap terrain placeholder" );
        if( !definition.grid_set ||
            !omt_placeholder_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "overmap terrain placeholder '" + definition.id +
                                      "' requires a 24 by 24 grid and one registration per transaction" );
        }
        validate_operation( check_engine_state, entry.operation,
                            string_id<map_data_summary>( definition.id ).is_valid(),
                            definition.id, "overmap terrain placeholder" );
    }
}

} // namespace

void worldgen_content_transaction::impl::validate_world(
    const worldgen_validation_index &index,
    const bool check_engine_state,
    const worldgen_validate_state &state ) const
{
    validate_faction_missions( faction_missions, index, check_engine_state );
    std::set<std::string> region_settings_city_ids;
    validate_region_settings_cities( region_settings_cities, index, check_engine_state,
                                     region_settings_city_ids );
    validate_forest_biome_mapgens( forest_biome_mapgens, index, check_engine_state, state );
    std::set<std::string> region_settings_ids;
    validate_region_settings( region_settings, region_settings_city_ids, index,
                              check_engine_state, state, region_settings_ids );
    validate_option_sliders( option_sliders, check_engine_state );
    validate_dimensions_and_placeholders( dimension_region_layouts, dimensions, omt_placeholders,
                                          region_settings_ids, check_engine_state );
}

bool worldgen_content_transaction::validate( const worldgen_validation_index &index,
        const bool check_engine_state, std::string &error ) const
{
    try {
        worldgen_validate_state state;
        pimpl_->validate_regions( index, check_engine_state, state );
        pimpl_->validate_world( index, check_engine_state, state );
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_content_worldgen.h"

namespace cata::lua_platform
{

bool worldgen_content_transaction::validate( const worldgen_validation_index &, bool,
        std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
