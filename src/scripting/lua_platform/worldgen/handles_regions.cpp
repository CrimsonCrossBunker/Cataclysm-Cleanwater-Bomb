#include "scripting/lua_platform/worldgen/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::worldgen_detail
{

void lake_noise_threshold( const std::shared_ptr<owner_token> &token,
                           region_settings_lake_definition_data &def, const double value )
{
    require_building_handle( token, def, "region settings lake" );
    if( !std::isfinite( value ) ) {
        throw std::runtime_error( "lake noise threshold must be finite" );
    }
    def.noise_threshold_lake = value;
}

void lake_ter( const std::shared_ptr<owner_token> &token,
               region_settings_lake_definition_data &def,
               std::string region_settings_lake_definition_data::*member,
               const char *err, const std::string &value )
{
    require_building_handle( token, def, "region settings lake" );
    if( value.empty() ) {
        throw std::runtime_error( err );
    }
    def.*member = value;
}

void lake_shore_extendable_terrain( const std::shared_ptr<owner_token> &token,
                                    region_settings_lake_definition_data &def,
                                    const std::string &value )
{
    require_building_handle( token, def, "region settings lake" );
    if( value.empty() ) {
        throw std::runtime_error( "shore extendable terrain cannot be empty" );
    }
    def.shore_extendable_overmap_terrain.push_back( value );
}

void lake_shore_extendable_alias( const std::shared_ptr<owner_token> &token,
                                  region_settings_lake_definition_data &def,
                                  const sol::object &om_terrain_or_options,
                                  sol::optional<std::string> alias,
                                  const sol::optional<std::string> &match_type )
{
    require_building_handle( token, def, "region settings lake" );
    if( om_terrain_or_options.is<sol::table>() ) {
        const sol::table options = om_terrain_or_options.as<sol::table>();
        const std::string om_terrain =
            options.get<std::optional<std::string>>( "om_terrain" ).value_or( "" );
        const std::string alias_str =
            options.get<std::optional<std::string>>( "alias" ).value_or( "" );
        const std::string match =
            options.get<std::optional<std::string>>( "om_terrain_match_type" )
            .value_or( options.get<std::optional<std::string>>( "match_type" ).value_or( "exact" ) );
        if( om_terrain.empty() || alias_str.empty() ) {
            throw std::runtime_error(
                "shore extendable alias requires non-empty om_terrain and alias" );
        }
        if( !platform_ot_match_type( match ).has_value() ) {
            throw std::runtime_error( "invalid overmap terrain match type: " + match );
        }
        def.shore_extendable_overmap_terrain_aliases.push_back( { om_terrain, alias_str, match } );
        return;
    }
    if( om_terrain_or_options.is<std::string>() && alias.has_value() ) {
        const std::string om_terrain = om_terrain_or_options.as<std::string>();
        const std::string &alias_str = *alias;
        const std::string match = match_type.value_or( "exact" );
        if( om_terrain.empty() || alias_str.empty() ) {
            throw std::runtime_error(
                "shore extendable alias requires non-empty om_terrain and alias" );
        }
        if( !platform_ot_match_type( match ).has_value() ) {
            throw std::runtime_error( "invalid overmap terrain match type: " + match );
        }
        def.shore_extendable_overmap_terrain_aliases.push_back( { om_terrain, alias_str, match } );
        return;
    }
    throw std::runtime_error(
        "shore_extendable_alias expects a table { om_terrain = terrain_id, alias = alias_id, "
        "[om_terrain_match_type = match_type] } or positional strings" );
}

void ocean_noise_threshold( const std::shared_ptr<owner_token> &token,
                            region_settings_ocean_definition_data &def, const double value )
{
    require_building_handle( token, def, "region settings ocean" );
    if( !std::isfinite( value ) ) {
        throw std::runtime_error( "ocean noise threshold must be finite" );
    }
    def.noise_threshold_ocean = value;
}

void ocean_start_edge( const std::shared_ptr<owner_token> &token,
                       region_settings_ocean_definition_data &def,
                       std::optional<std::int64_t> region_settings_ocean_definition_data::*member,
                       const char *field, const sol::object &value )
{
    require_building_handle( token, def, "region settings ocean" );
    if( value.is<std::int64_t>() ) {
        def.*member = value.as<std::int64_t>();
    } else if( value.get_type() == sol::type::lua_nil || value.get_type() == sol::type::none ) {
        ( def.*member ).reset();
    } else {
        throw std::runtime_error( std::string( field ) + " must be an integer or nil" );
    }
}

void forest_finite_threshold( const std::shared_ptr<owner_token> &token,
                              region_settings_forest_definition_data &def,
                              double region_settings_forest_definition_data::*member,
                              const char *err, const double value )
{
    require_building_handle( token, def, "region settings forest" );
    if( !std::isfinite( value ) ) {
        throw std::runtime_error( err );
    }
    def.*member = value;
}

void forest_threshold_increase( const std::shared_ptr<owner_token> &token,
                                region_settings_forest_definition_data &def,
                                const sol::table &values )
{
    require_building_handle( token, def, "region settings forest" );
    const std::size_t count = require_dense_array( values, "forest threshold increase", 4, 4 );
    for( std::size_t i = 1; i <= count; ++i ) {
        const double value = values.get<double>( i );
        if( !std::isfinite( value ) ) {
            throw std::runtime_error( "forest threshold increase entries must be finite" );
        }
        def.forest_threshold_increase[i - 1] = static_cast<float>( value );
    }
}

void river_scale_val( const std::shared_ptr<owner_token> &token,
                      region_settings_river_definition_data &def, const std::int64_t value )
{
    require_building_handle( token, def, "region settings river" );
    if( value < std::numeric_limits<int>::min() ||
        value > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "river_scale out of range of int" );
    }
    def.river_scale = value;
}

void river_finite( const std::shared_ptr<owner_token> &token,
                   region_settings_river_definition_data &def,
                   double region_settings_river_definition_data::*member,
                   const char *err, const double value )
{
    require_building_handle( token, def, "region settings river" );
    if( !std::isfinite( value ) ) {
        throw std::runtime_error( err );
    }
    def.*member = value;
}

static void push_unique_id( std::vector<std::string> &target, const std::string &value,
                            const char *empty_err, const char *dup_prefix )
{
    if( value.empty() ) {
        throw std::runtime_error( empty_err );
    }
    if( std::find( target.begin(), target.end(), value ) != target.end() ) {
        throw std::runtime_error( std::string( dup_prefix ) + value );
    }
    target.push_back( value );
}

void forest_mapgen_biome( const std::shared_ptr<owner_token> &token,
                          region_settings_forest_mapgen_definition_data &def,
                          const std::string &value )
{
    require_building_handle( token, def, "region settings forest mapgen" );
    push_unique_id( def.biomes, value, "forest biome mapgen id must be non-empty",
                    "duplicate biome in region settings forest mapgen: " );
}

void forest_mapgen_biomes( const std::shared_ptr<owner_token> &token,
                           region_settings_forest_mapgen_definition_data &def,
                           const sol::table &values )
{
    require_building_handle( token, def, "region settings forest mapgen" );
    const std::size_t count =
        require_dense_array( values, "region settings forest mapgen biomes", 0, 1024 );
    for( std::size_t i = 1; i <= count; ++i ) {
        push_unique_id( def.biomes, values.get<std::string>( i ),
                        "forest biome mapgen id must be non-empty",
                        "duplicate biome in region settings forest mapgen: " );
    }
}

void map_extras_extra( const std::shared_ptr<owner_token> &token,
                       region_settings_map_extras_definition_data &def,
                       const std::string &value )
{
    require_building_handle( token, def, "region settings map extras" );
    push_unique_id( def.extras, value, "map extra collection id must be non-empty",
                    "duplicate extra in region settings map extras: " );
}

void map_extras_extras( const std::shared_ptr<owner_token> &token,
                        region_settings_map_extras_definition_data &def,
                        const sol::table &values )
{
    require_building_handle( token, def, "region settings map extras" );
    const std::size_t count = require_dense_array( values, "region settings map extras", 0, 1024 );
    for( std::size_t i = 1; i <= count; ++i ) {
        push_unique_id( def.extras, values.get<std::string>( i ),
                        "map extra collection id must be non-empty",
                        "duplicate extra in region settings map extras: " );
    }
}

void terrain_furniture_entry( const std::shared_ptr<owner_token> &token,
                              region_settings_terrain_furniture_definition_data &def,
                              const std::string &value )
{
    require_building_handle( token, def, "region settings terrain furniture" );
    push_unique_id( def.ter_furn, value, "region terrain furniture id must be non-empty",
                    "duplicate terrain furniture in region settings terrain furniture: " );
}

void terrain_furniture_table( const std::shared_ptr<owner_token> &token,
                              region_settings_terrain_furniture_definition_data &def,
                              const sol::table &values )
{
    require_building_handle( token, def, "region settings terrain furniture" );
    const std::size_t count =
        require_dense_array( values, "region settings terrain furniture", 0, 1024 );
    for( std::size_t i = 1; i <= count; ++i ) {
        push_unique_id( def.ter_furn, values.get<std::string>( i ),
                        "region terrain furniture id must be non-empty",
                        "duplicate terrain furniture in region settings terrain furniture: " );
    }
}

void forest_trail_trailhead( const std::shared_ptr<owner_token> &token,
                             region_settings_forest_trail_definition_data &def,
                             const std::string &special_id, const std::int64_t weight )
{
    require_building_handle( token, def, "region settings forest trail" );
    if( special_id.empty() || weight <= 0 ) {
        throw std::runtime_error(
            "region settings forest trail trailhead needs an id and positive weight" );
    }
    add_or_replace_weighted_entry( def.trailheads, special_id, weight );
}

void highway_straightness( const std::shared_ptr<owner_token> &token,
                           region_settings_highway_definition_data &def, const double value )
{
    require_building_handle( token, def, "region settings highway" );
    if( !std::isfinite( value ) ) {
        throw std::runtime_error( "highway straightness chance must be finite" );
    }
    def.straightness_chance = value;
}

void highway_weighted( const std::shared_ptr<owner_token> &token,
                       region_settings_highway_definition_data &def,
                       std::vector<std::pair<std::string, std::int64_t>>
                       region_settings_highway_definition_data::*member,
                       const char *err, const std::string &special_id, const std::int64_t weight )
{
    require_building_handle( token, def, "region settings highway" );
    if( special_id.empty() || weight <= 0 ) {
        throw std::runtime_error( err );
    }
    add_or_replace_weighted_entry( def.*member, special_id, weight );
}

void region_settings_default_oter( const std::shared_ptr<owner_token> &token,
                                   region_settings_definition_data &def, const sol::table &values )
{
    require_building_handle( token, def, "region settings" );
    const std::size_t count = require_dense_array(
                                  values, "region settings default_oter",
                                  OVERMAP_LAYERS, OVERMAP_LAYERS );
    def.default_oter.clear();
    def.default_oter.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        def.default_oter.push_back( values.get<std::string>( index ) );
    }
}

void region_settings_default_groundcover( const std::shared_ptr<owner_token> &token,
        region_settings_definition_data &def, const sol::table &values )
{
    require_building_handle( token, def, "region settings" );
    def.default_groundcover.clear();
    def.default_groundcover_set = true;
    parse_weighted_table_entries( values, "region settings default_groundcover",
                                  def.default_groundcover );
}

void region_settings_groundcover( const std::shared_ptr<owner_token> &token,
                                  region_settings_definition_data &def,
                                  const std::string &terrain_id, const std::int64_t weight )
{
    require_building_handle( token, def, "region settings" );
    if( terrain_id.empty() || weight <= 0 ) {
        throw std::runtime_error(
            "region settings groundcover needs a terrain id and positive weight" );
    }
    def.default_groundcover_set = true;
    add_or_replace_weighted_entry( def.default_groundcover, terrain_id, weight );
}

void region_settings_feature_flag( const std::shared_ptr<owner_token> &token,
                                   region_settings_definition_data &def,
                                   std::vector<std::string> region_settings_definition_data::*member,
                                   const std::string &flag )
{
    require_building_handle( token, def, "region settings" );
    if( flag.empty() ) {
        throw std::runtime_error( "region settings feature flag cannot be empty" );
    }
    auto &vec = def.*member;
    if( std::find( vec.begin(), vec.end(), flag ) == vec.end() ) {
        vec.push_back( flag );
    }
}

void region_settings_profile( const std::shared_ptr<owner_token> &token,
                              region_settings_definition_data &def,
                              std::optional<std::string> region_settings_definition_data::*member,
                              const char *field, const sol::object &value )
{
    require_building_handle( token, def, "region settings" );
    def.*member = read_region_profile_id( value, field );
}

void region_settings_max_urbanity( const std::shared_ptr<owner_token> &token,
                                   region_settings_definition_data &def, const double value )
{
    require_building_handle( token, def, "region settings" );
    if( !std::isfinite( value ) ) {
        throw std::runtime_error( "region settings max urbanity must be finite" );
    }
    def.max_urbanity = value;
}

void region_settings_urbanity_increase( const std::shared_ptr<owner_token> &token,
                                        region_settings_definition_data &def,
                                        const sol::table &values )
{
    require_building_handle( token, def, "region settings" );
    const std::size_t count = require_dense_array(
                                  values, "region settings urbanity_increase", 4, 4 );
    std::array<float, 4> increases;
    for( std::size_t index = 1; index <= count; ++index ) {
        const double value = values.get<double>( index );
        if( !std::isfinite( value ) ||
            value < std::numeric_limits<float>::lowest() ||
            value > std::numeric_limits<float>::max() ) {
            throw std::runtime_error(
                "region settings urbanity increase must contain finite native floats" );
        }
        increases[index - 1] = static_cast<float>( value );
    }
    def.urbanity_increase = increases;
}

} // namespace cata::lua_platform::worldgen_detail

#endif // CATA_ENABLE_LUA_PLATFORM
