#include "scripting/lua_platform/worldgen/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::worldgen_detail
{

void option_slider_levels( const std::shared_ptr<owner_token> &token,
                           detail::option_slider_native_definition &def, const sol::table &values )
{
    require_building_handle( token, def, "option slider" );
    const std::size_t count = require_dense_array( values, "option slider levels", 1, 256 );
    def.levels.clear();
    def.levels.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object value = values.raw_get<sol::object>( index );
        if( !value.is<sol::table>() ) {
            throw std::runtime_error( "option slider levels must be tables" );
        }
        def.levels.push_back( read_option_slider_level( value.as<sol::table>() ) );
    }
}

void option_slider_level( const std::shared_ptr<owner_token> &token,
                          detail::option_slider_native_definition &def, const sol::table &value )
{
    require_building_handle( token, def, "option slider" );
    detail::option_slider_native_level replacement = read_option_slider_level( value );
    const auto found = std::find_if(
                           def.levels.begin(), def.levels.end(),
    [&replacement]( const detail::option_slider_native_level & existing ) {
        return existing.level == replacement.level;
    } );
    if( found == def.levels.end() ) {
        if( def.levels.size() >= 256 ) {
            throw std::runtime_error( "option slider exceeds the Platform level limit" );
        }
        def.levels.push_back( std::move( replacement ) );
    } else {
        *found = std::move( replacement );
    }
}

void omt_placeholder_grid( const std::shared_ptr<owner_token> &token,
                           omt_placeholder_definition_data &def, const sol::table &values )
{
    require_building_handle( token, def, "overmap terrain placeholder" );
    require_dense_array( values, "overmap terrain placeholder grid", 24, 24 );
    for( std::size_t index = 1; index <= def.grid.size(); ++index ) {
        const std::string row = values.get<std::string>( index );
        if( row.size() != 24 ||
        std::any_of( row.begin(), row.end(), []( const char value ) {
        return value != '0' && value != '1';
    } ) ) {
            throw std::runtime_error(
                "overmap terrain placeholder grid rows need exactly 24 binary cells" );
        }
        def.grid[index - 1] = row;
    }
    def.grid_set = true;
}

void rtf_replace_terrain( const std::shared_ptr<owner_token> &token,
                          region_terrain_furniture_definition_data &def,
                          const std::string &terrain_id, const std::int64_t weight )
{
    require_building_handle( token, def, "region terrain furniture" );
    if( terrain_id.empty() || weight <= 0 ) {
        throw std::runtime_error(
            "region terrain furniture replace_terrain needs an id and positive weight" );
    }
    add_or_replace_weighted_entry( def.replace_with_terrain, terrain_id, weight );
}

void rtf_replace_furniture( const std::shared_ptr<owner_token> &token,
                            region_terrain_furniture_definition_data &def,
                            const std::string &furniture_id, const std::int64_t weight )
{
    require_building_handle( token, def, "region terrain furniture" );
    if( furniture_id.empty() || weight <= 0 ) {
        throw std::runtime_error(
            "region terrain furniture replace_furniture needs an id and positive weight" );
    }
    add_or_replace_weighted_entry( def.replace_with_furniture, furniture_id, weight );
}

void fbc_type( const std::shared_ptr<owner_token> &token,
               forest_biome_component_definition_data &def,
               const std::string &ter_furn_id, const std::int64_t weight )
{
    require_building_handle( token, def, "forest biome component" );
    if( ter_furn_id.empty() || weight <= 0 ) {
        throw std::runtime_error( "forest biome component type needs an id and positive weight" );
    }
    add_or_replace_weighted_entry( def.types, ter_furn_id, weight );
}

void city_database_id( const std::shared_ptr<owner_token> &token,
                       city_definition_data &def, const std::int64_t value )
{
    require_building_handle( token, def, "city" );
    if( !fits_native_int( value ) ) {
        throw std::runtime_error( "city database_id outside native integer range" );
    }
    def.database_id = value;
    def.database_id_set = true;
}

void city_population( const std::shared_ptr<owner_token> &token,
                      city_definition_data &def, const std::int64_t value )
{
    require_building_handle( token, def, "city" );
    if( !fits_native_int( value ) || value < 0 ) {
        throw std::runtime_error( "city population must be a non-negative native integer" );
    }
    def.population = value;
}

void city_size( const std::shared_ptr<owner_token> &token,
                city_definition_data &def, const std::int64_t value )
{
    require_building_handle( token, def, "city" );
    if( !fits_native_int( value ) || value < -1 ) {
        throw std::runtime_error( "city size must be >= -1" );
    }
    def.size = value;
}

void city_pos_om( const std::shared_ptr<owner_token> &token,
                  city_definition_data &def, const std::int64_t x, const std::int64_t y )
{
    require_building_handle( token, def, "city" );
    if( !fits_native_int( x ) || !fits_native_int( y ) ) {
        throw std::runtime_error( "city pos_om coordinate outside native integer range" );
    }
    def.pos_om[0] = x;
    def.pos_om[1] = y;
    def.pos_om_set = true;
}

void city_pos_om_table( const std::shared_ptr<owner_token> &token,
                        city_definition_data &def, const sol::table &table )
{
    require_building_handle( token, def, "city" );
    const auto [x, y] = read_exact_coordinate_table( table, "city pos_om" );
    city_pos_om( token, def, x, y );
}

void city_pos( const std::shared_ptr<owner_token> &token,
               city_definition_data &def, const std::int64_t x, const std::int64_t y )
{
    require_building_handle( token, def, "city" );
    if( !fits_native_int( x ) || !fits_native_int( y ) ) {
        throw std::runtime_error( "city pos coordinate outside native integer range" );
    }
    def.pos[0] = x;
    def.pos[1] = y;
    def.pos_set = true;
}

void city_pos_table( const std::shared_ptr<owner_token> &token,
                     city_definition_data &def, const sol::table &table )
{
    require_building_handle( token, def, "city" );
    const auto [x, y] = read_exact_coordinate_table( table, "city pos" );
    city_pos( token, def, x, y );
}

void fm_text( const std::shared_ptr<owner_token> &token,
              faction_mission_definition_data &def,
              detail::authored_text faction_mission_definition_data::*member,
              const char *field, const sol::object &value )
{
    require_building_handle( token, def, "faction_mission" );
    detail::authored_text parsed = read_required_authored_text( value, field );
    def.*member = std::move( parsed );
}

void fm_positions( const std::shared_ptr<owner_token> &token,
                   faction_mission_definition_data &def, const std::int64_t value )
{
    require_building_handle( token, def, "faction_mission" );
    if( !fits_native_int( value ) || value < 0 || value > 65535 ) {
        throw std::runtime_error( "faction_mission positions must be between 0 and 65535" );
    }
    def.positions = value;
}

void fm_append_text( const std::shared_ptr<owner_token> &token,
                     faction_mission_definition_data &def,
                     std::vector<detail::authored_text> faction_mission_definition_data::*member,
                     const char *field, const char *empty_err, const char *limit_err,
                     const sol::object &value )
{
    require_building_handle( token, def, "faction_mission" );
    detail::authored_text parsed = read_required_authored_text( value, field );
    if( parsed.empty() ) {
        throw std::runtime_error( empty_err );
    }
    auto &vec = def.*member;
    if( vec.size() >= 1024 ) {
        throw std::runtime_error( limit_err );
    }
    vec.push_back( std::move( parsed ) );
}

void fm_set_texts( const std::shared_ptr<owner_token> &token,
                   faction_mission_definition_data &def,
                   std::vector<detail::authored_text> faction_mission_definition_data::*member,
                   const char *desc, const sol::table &table )
{
    require_building_handle( token, def, "faction_mission" );
    std::vector<detail::authored_text> parsed = read_authored_text_array( table, desc );
    def.*member = std::move( parsed );
}

void rsc_city_size( const std::shared_ptr<owner_token> &token,
                    region_settings_city_definition_data &def, const std::int64_t value )
{
    require_building_handle( token, def, "region_settings_city" );
    if( !fits_native_int( value ) || value < 0 || value > 16 ) {
        throw std::runtime_error( "region_settings_city city_size must be between 0 and 16" );
    }
    def.city_size = value;
}

void rsc_city_spacing( const std::shared_ptr<owner_token> &token,
                       region_settings_city_definition_data &def, const std::int64_t value )
{
    require_building_handle( token, def, "region_settings_city" );
    if( !fits_native_int( value ) || value < 0 || value > 8 ) {
        throw std::runtime_error( "region_settings_city city_spacing must be between 0 and 8" );
    }
    def.city_spacing = value;
}

void rsc_nonneg( const std::shared_ptr<owner_token> &token,
                 region_settings_city_definition_data &def,
                 std::optional<std::int64_t> region_settings_city_definition_data::*member,
                 const char *err, const std::int64_t value )
{
    require_building_handle( token, def, "region_settings_city" );
    if( !fits_native_int( value ) || value < 0 ) {
        throw std::runtime_error( err );
    }
    def.*member = value;
}

void rsc_bin_entry( const std::shared_ptr<owner_token> &token,
                    region_settings_city_definition_data &def,
                    std::vector<std::pair<std::string, std::int64_t>>
                    region_settings_city_definition_data::*member,
                    const char *err, const std::string &special_id, const std::int64_t weight )
{
    require_building_handle( token, def, "region_settings_city" );
    if( special_id.empty() || weight <= 0 ) {
        throw std::runtime_error( err );
    }
    add_or_replace_weighted_entry( def.*member, special_id, weight );
}

void rsc_bin_table( const std::shared_ptr<owner_token> &token,
                    region_settings_city_definition_data &def,
                    std::vector<std::pair<std::string, std::int64_t>>
                    region_settings_city_definition_data::*member,
                    bool region_settings_city_definition_data::*replace_member,
                    const char *label, const sol::table &table )
{
    require_building_handle( token, def, "region_settings_city" );
    ( def.*member ).clear();
    def.*replace_member = true;
    parse_weighted_table_entries( table, label, def.*member );
}

void fbm_sparseness( const std::shared_ptr<owner_token> &token,
                     forest_biome_mapgen_definition_data &def, const std::int64_t value )
{
    require_building_handle( token, def, "forest_biome_mapgen" );
    if( !fits_native_int( value ) ) {
        throw std::runtime_error(
            "forest_biome_mapgen sparseness_adjacency_factor outside native integer range" );
    }
    def.sparseness_adjacency_factor = value;
}

void fbm_nonneg( const std::shared_ptr<owner_token> &token,
                 forest_biome_mapgen_definition_data &def,
                 std::int64_t forest_biome_mapgen_definition_data::*member,
                 const char *err, const std::int64_t value )
{
    require_building_handle( token, def, "forest_biome_mapgen" );
    if( !fits_native_int( value ) || value < 0 ) {
        throw std::runtime_error( err );
    }
    def.*member = value;
}

static void fbm_insert_sorted( std::vector<std::string> &target, const std::string &value,
                               const char *empty_err, const char *limit_err )
{
    if( value.empty() ) {
        throw std::runtime_error( empty_err );
    }
    if( target.size() >= 1024 ) {
        throw std::runtime_error( limit_err );
    }
    if( std::find( target.begin(), target.end(), value ) == target.end() ) {
        target.push_back( value );
        std::sort( target.begin(), target.end() );
    }
}

void fbm_terrain( const std::shared_ptr<owner_token> &token,
                  forest_biome_mapgen_definition_data &def, const std::string &value )
{
    require_building_handle( token, def, "forest_biome_mapgen" );
    fbm_insert_sorted( def.terrains, value, "forest_biome_mapgen terrain cannot be empty",
                       "forest_biome_mapgen terrains exceeds Platform limit" );
}

void fbm_terrains( const std::shared_ptr<owner_token> &token,
                   forest_biome_mapgen_definition_data &def, const sol::table &table )
{
    require_building_handle( token, def, "forest_biome_mapgen" );
    const std::size_t count =
        require_dense_array( table, "forest_biome_mapgen terrains", 0, 1024 );
    def.terrains.clear();
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::object elem = table.raw_get<sol::object>( i );
        if( !elem.is<std::string>() ) {
            throw std::runtime_error( "forest_biome_mapgen terrains entries must be strings" );
        }
        fbm_terrain( token, def, elem.as<std::string>() );
    }
}

void fbm_component( const std::shared_ptr<owner_token> &token,
                    forest_biome_mapgen_definition_data &def, const std::string &value )
{
    require_building_handle( token, def, "forest_biome_mapgen" );
    fbm_insert_sorted( def.components, value, "forest_biome_mapgen component cannot be empty",
                       "forest_biome_mapgen components exceeds Platform limit" );
}

void fbm_components( const std::shared_ptr<owner_token> &token,
                     forest_biome_mapgen_definition_data &def, const sol::table &table )
{
    require_building_handle( token, def, "forest_biome_mapgen" );
    const std::size_t count =
        require_dense_array( table, "forest_biome_mapgen components", 0, 1024 );
    def.components.clear();
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::object elem = table.raw_get<sol::object>( i );
        if( !elem.is<std::string>() ) {
            throw std::runtime_error( "forest_biome_mapgen components entries must be strings" );
        }
        fbm_component( token, def, elem.as<std::string>() );
    }
}

void fbm_groundcover_entry( const std::shared_ptr<owner_token> &token,
                            forest_biome_mapgen_definition_data &def,
                            const std::string &ter_id, const std::int64_t weight )
{
    require_building_handle( token, def, "forest_biome_mapgen" );
    if( ter_id.empty() || weight <= 0 ) {
        throw std::runtime_error(
            "forest_biome_mapgen groundcover needs terrain id and positive weight" );
    }
    add_or_replace_weighted_entry( def.groundcover, ter_id, weight );
}

void fbm_groundcover( const std::shared_ptr<owner_token> &token,
                      forest_biome_mapgen_definition_data &def, const sol::table &table )
{
    require_building_handle( token, def, "forest_biome_mapgen" );
    def.groundcover.clear();
    parse_weighted_table_entries( table, "forest_biome_mapgen groundcover", def.groundcover );
}

void fbm_terrain_furniture_entry( const std::shared_ptr<owner_token> &token,
                                  forest_biome_mapgen_definition_data &def,
                                  const std::string &ter_id, const std::int64_t chance,
                                  const sol::table &furniture_table )
{
    require_building_handle( token, def, "forest_biome_mapgen" );
    if( ter_id.empty() ) {
        throw std::runtime_error( "forest_biome_mapgen terrain_furniture needs a terrain id" );
    }
    if( !fits_native_int( chance ) || chance < 0 ) {
        throw std::runtime_error(
            "forest_biome_mapgen terrain_furniture chance must be >= 0" );
    }
    auto it = std::find_if( def.terrain_furniture.begin(), def.terrain_furniture.end(),
    [&ter_id]( const forest_biome_terrain_furniture_data & entry ) {
        return entry.ter_id == ter_id;
    } );
    if( it == def.terrain_furniture.end() ) {
        if( def.terrain_furniture.size() >= 1024 ) {
            throw std::runtime_error(
                "forest_biome_mapgen terrain_furniture exceeds Platform limit" );
        }
        def.terrain_furniture.push_back( { ter_id, chance, {} } );
        it = def.terrain_furniture.end() - 1;
    } else {
        it->chance = chance;
    }
    it->furniture.clear();
    parse_weighted_table_entries( furniture_table, "forest_biome_mapgen terrain_furniture furniture",
                                  it->furniture );
    std::sort( def.terrain_furniture.begin(), def.terrain_furniture.end(),
               []( const forest_biome_terrain_furniture_data & lhs,
    const forest_biome_terrain_furniture_data & rhs ) {
        return lhs.ter_id < rhs.ter_id;
    } );
}

void fbm_terrain_furniture_table( const std::shared_ptr<owner_token> &token,
                                  forest_biome_mapgen_definition_data &def,
                                  const sol::table &table )
{
    require_building_handle( token, def, "forest_biome_mapgen" );
    def.terrain_furniture.clear();
    for( const auto &[key, val] : table ) {
        if( !key.is<std::string>() || !val.is<sol::table>() ) {
            throw std::runtime_error(
                "forest_biome_mapgen terrain_furniture map keys must be terrain strings and values tables" );
        }
        const std::string ter_id = key.as<std::string>();
        const sol::table entry_tbl = val.as<sol::table>();
        const std::int64_t chance = entry_tbl.get_or<std::int64_t>( "chance", 0 );
        const sol::optional<sol::table> furn_tbl =
            entry_tbl.get<sol::optional<sol::table>>( "furniture" );
        if( !furn_tbl ) {
            throw std::runtime_error(
                "forest_biome_mapgen terrain_furniture entry missing furniture table" );
        }
        fbm_terrain_furniture_entry( token, def, ter_id, chance, *furn_tbl );
    }
}

} // namespace cata::lua_platform::worldgen_detail

#endif // CATA_ENABLE_LUA_PLATFORM
