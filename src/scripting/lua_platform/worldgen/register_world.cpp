#include "scripting/lua_platform/worldgen/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::worldgen_detail
{

std::shared_ptr<detail::option_slider_native_definition> build_option_slider(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<detail::option_slider_native_definition>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = options.get_or( "name", std::string() );
    definition->context = options.get_or( "context", std::string() );
    definition->default_level = options.get_or<std::int64_t>( "default_level", 0 );

    if( const sol::optional<sol::table> levels =
            options.get<sol::optional<sol::table>>( "levels" ) ) {
        option_slider_levels( token, *definition, *levels );
    }
    return definition;
}

std::shared_ptr<detail::dimension_region_layout_native_definition> build_dimension_region_layout(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition =
        std::make_shared<detail::dimension_region_layout_native_definition>();
    definition->id = options.get_or( "id", std::string() );
    definition->generation_mode = options.get_or(
                                      "generation_mode", std::string( "UNIFORM" ) );
    definition->uniform_region = options.get_or( "uniform_region", std::string() );
    return definition;
}

std::shared_ptr<detail::dimension_native_definition> build_dimension(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<detail::dimension_native_definition>();
    definition->id = options.get_or( "id", std::string() );
    definition->region_layout = options.get_or( "region_layout", std::string() );
    return definition;
}

std::shared_ptr<omt_placeholder_definition_data> build_omt_placeholder(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<omt_placeholder_definition_data>();
    definition->id = options.get_or( "id", std::string() );

    if( const sol::optional<sol::table> grid =
            options.get<sol::optional<sol::table>>( "grid" ) ) {
        omt_placeholder_grid( token, *definition, *grid );
    }
    return definition;
}

std::shared_ptr<region_terrain_furniture_definition_data> build_region_terrain_furniture(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<region_terrain_furniture_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->ter_id = options.get_or( "ter_id", std::string() );
    definition->furn_id = options.get_or( "furn_id", std::string() );
    if( const sol::optional<sol::table> rwt_tbl =
            options.get<sol::optional<sol::table>>( "replace_with_terrain" ) ) {
        parse_weighted_table_entries( *rwt_tbl, "region terrain furniture replace_with_terrain",
                                      definition->replace_with_terrain );
    }
    if( const sol::optional<sol::table> rwf_tbl =
            options.get<sol::optional<sol::table>>( "replace_with_furniture" ) ) {
        parse_weighted_table_entries( *rwf_tbl, "region terrain furniture replace_with_furniture",
                                      definition->replace_with_furniture );
    }
    return definition;
}

std::shared_ptr<forest_biome_component_definition_data> build_forest_biome_component(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<forest_biome_component_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->chance = options.get_or<std::int64_t>( "chance", 0 );
    definition->sequence = options.get_or<std::int64_t>( "sequence", 0 );
    if( const sol::optional<sol::table> types_tbl =
            options.get<sol::optional<sol::table>>( "types" ) ) {
        parse_weighted_table_entries( *types_tbl, "forest biome component types", definition->types );
    }
    return definition;
}

std::shared_ptr<city_definition_data> build_city(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<city_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    if( options["database_id"].valid() ) {
        definition->database_id = options.get<std::int64_t>( "database_id" );
        definition->database_id_set = true;
    }
    definition->name = options.get_or( "name", std::string() );
    definition->population = options.get_or<std::int64_t>( "population", 0 );
    definition->size = options.get_or<std::int64_t>( "size", -1 );
    if( const sol::optional<sol::table> pos_om_tbl =
            options.get<sol::optional<sol::table>>( "pos_om" ) ) {
        const auto [x, y] = read_exact_coordinate_table( *pos_om_tbl, "city pos_om" );
        definition->pos_om[0] = x;
        definition->pos_om[1] = y;
        definition->pos_om_set = true;
    }
    if( const sol::optional<sol::table> pos_tbl =
            options.get<sol::optional<sol::table>>( "pos" ) ) {
        const auto [x, y] = read_exact_coordinate_table( *pos_tbl, "city pos" );
        definition->pos[0] = x;
        definition->pos[1] = y;
        definition->pos_set = true;
    }
    return definition;
}

std::shared_ptr<faction_mission_definition_data> build_faction_mission(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<faction_mission_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = detail::read_singular_text_or(
                           options.raw_get<sol::object>( "name" ), {}, "faction_mission name" );
    sol::object description = options.raw_get<sol::object>( "desc" );
    if( !description.valid() || description.get_type() == sol::type::nil ) {
        description = options.raw_get<sol::object>( "description" );
    }
    definition->description = detail::read_singular_text_or(
                                  description, {}, "faction_mission description" );
    definition->skill = options.get_or( "skill", std::string() );
    definition->difficulty = options.get_or( "difficulty", std::string() );
    definition->risk = options.get_or( "risk", std::string() );
    definition->activity = options.get_or( "activity", std::string() );
    definition->time = detail::read_singular_text_or(
                           options.raw_get<sol::object>( "time" ), {}, "faction_mission time" );
    definition->positions = options.get_or<std::int64_t>( "positions", 0 );
    definition->items_label = detail::read_singular_text_or(
                                  options.raw_get<sol::object>( "items_label" ), {},
                                  "faction_mission items_label" );
    if( const sol::optional<sol::table> items_tbl =
            options.get<sol::optional<sol::table>>( "items_possibilities" ) ) {
        definition->items_possibilities = read_authored_text_array(
                                              *items_tbl, "faction_mission items_possibilities" );
    }
    if( const sol::optional<sol::table> eff_tbl =
            options.get<sol::optional<sol::table>>( "effects" ) ) {
        definition->effects = read_authored_text_array( *eff_tbl, "faction_mission effects" );
    }
    definition->footer = detail::read_singular_text_or(
                             options.raw_get<sol::object>( "footer" ), {}, "faction_mission footer" );
    return definition;
}

std::shared_ptr<region_settings_city_definition_data> build_region_settings_city(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<region_settings_city_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->extends = options.get_or( "extends", std::string() );
    definition->is_megacity = options.get<std::optional<bool>>( "is_megacity" );
    definition->city_size = options.get<std::optional<std::int64_t>>( "city_size" );
    definition->city_spacing = options.get<std::optional<std::int64_t>>( "city_spacing" );
    definition->shop_radius = options.get<std::optional<std::int64_t>>( "shop_radius" );
    definition->shop_sigma = options.get<std::optional<std::int64_t>>( "shop_sigma" );
    definition->park_radius = options.get<std::optional<std::int64_t>>( "park_radius" );
    definition->park_sigma = options.get<std::optional<std::int64_t>>( "park_sigma" );
    definition->name_snippet = options.get<std::optional<std::string>>( "name_snippet" );
    const auto read_bin = [&options]( const char *member, const char *added,
    auto & destination ) {
        if( const auto values = options.get<sol::optional<sol::table>>( member ) ) {
            parse_weighted_table_entries( *values, member, destination );
            return true;
        }
        if( const auto values = options.get<sol::optional<sol::table>>( added ) ) {
            parse_weighted_table_entries( *values, added, destination );
        }
        return false;
    };
    definition->replace_houses = read_bin( "houses", "add_houses", definition->houses );
    definition->replace_shops = read_bin( "shops", "add_shops", definition->shops );
    definition->replace_parks = read_bin( "parks", "add_parks", definition->parks );
    return definition;
}

std::shared_ptr<forest_biome_mapgen_definition_data> build_forest_biome_mapgen(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    auto definition = std::make_shared<forest_biome_mapgen_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->sparseness_adjacency_factor =
        options.get_or<std::int64_t>( "sparseness_adjacency_factor", 0 );
    definition->item_group = options.get_or( "item_group", std::string() );
    definition->item_group_chance = options.get_or<std::int64_t>( "item_group_chance", 0 );
    definition->item_spawn_iterations = options.get_or<std::int64_t>( "item_spawn_iterations", 0 );

    if( const sol::optional<sol::table> ter_tbl =
            options.get<sol::optional<sol::table>>( "terrains" ) ) {
        fbm_terrains( token, *definition, *ter_tbl );
    }
    if( const sol::optional<sol::table> comp_tbl =
            options.get<sol::optional<sol::table>>( "components" ) ) {
        fbm_components( token, *definition, *comp_tbl );
    }
    if( const sol::optional<sol::table> gc_tbl =
            options.get<sol::optional<sol::table>>( "groundcover" ) ) {
        fbm_groundcover( token, *definition, *gc_tbl );
    }
    if( const sol::optional<sol::table> tf_tbl =
            options.get<sol::optional<sol::table>>( "terrain_furniture" ) ) {
        fbm_terrain_furniture_table( token, *definition, *tf_tbl );
    }
    return definition;
}

} // namespace cata::lua_platform::worldgen_detail

#endif // CATA_ENABLE_LUA_PLATFORM
