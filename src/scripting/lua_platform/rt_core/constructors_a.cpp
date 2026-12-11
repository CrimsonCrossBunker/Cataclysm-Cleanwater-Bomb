#include "scripting/lua_platform/rt_core/rt_core_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::rt_core_detail
{

std::shared_ptr<terrain_transform_definition_data> build_terrain_transform(
    const sol::table &options )
{
    auto definition = std::make_shared<terrain_transform_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<post_process_generator_definition_data> build_post_process_generator(
    const sol::table &options )
{
    auto definition = std::make_shared<post_process_generator_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<scenario_definition_data> build_scenario(
    const sol::table &options )
{
    auto definition = std::make_shared<scenario_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->inherits = options.get_or( "inherits", std::string() );
    const auto read_text = [&]( const char *field ) -> std::optional<detail::authored_text> {
        const sol::object value = options[field];
        if( !value.valid() || value.get_type() == sol::type::lua_nil )
        {
            return std::nullopt;
        }
        return detail::read_singular_text( value, {}, std::string( "Scenario." ) + field );
    };
    const auto read_integer = [&]( const char *field ) -> std::optional<std::int64_t> {
        const sol::optional<std::int64_t> value =
        options.get<sol::optional<std::int64_t>>( field );
        return value ? std::optional<std::int64_t>( *value ) : std::nullopt;
    };
    const auto read_boolean = [&]( const char *field ) -> std::optional<bool> {
        const sol::optional<bool> value = options.get<sol::optional<bool>>( field );
        return value ? std::optional<bool>( *value ) : std::nullopt;
    };
    const auto read_string = [&]( const char *field ) -> std::optional<std::string> {
        const sol::optional<std::string> value = options.get<sol::optional<std::string>>( field );
        return value ? std::optional<std::string>( *value ) : std::nullopt;
    };
    const auto read_ids = [&]( const char *field, std::vector<std::string> &ids,
    bool & present ) {
        const sol::optional<sol::table> values = options.get<sol::optional<sol::table>>( field );
        if( !values ) {
            return;
        }
        const std::size_t count = require_dense_array( *values,
            std::string( "Scenario." ) + field, 0, values->size() );
        for( std::size_t index = 1; index <= count; ++index ) {
            const std::string id = values->get<std::string>( index );
            if( id.empty() ) {
                throw std::invalid_argument( std::string( "Scenario." ) + field +
                                             " cannot contain an empty id" );
            }
            ids.push_back( id );
        }
        present = true;
    };
    definition->name = read_text( "name" );
    definition->female_name = read_text( "female_name" );
    definition->description = read_text( "description" );
    definition->female_description = read_text( "female_description" );
    definition->start_name = read_text( "start_name" );
    definition->points = read_integer( "points" );
    definition->blacklist = read_boolean( "blacklist" );
    definition->extra_professions = read_boolean( "extra_professions" );
    definition->hobbies_whitelist = read_boolean( "whitelist_hobbies" );
    definition->reveal_locale = read_boolean( "reveal_locale" );
    definition->hard_requirement = read_boolean( "hard_requirement" );
    definition->distance_initial_visibility = read_integer( "distance_initial_visibility" );
    definition->map_extra = read_string( "map_extra" );
    definition->requirement = read_string( "requirement" );
    definition->start_handler = read_string( "on_start" );
    if( !definition->start_handler ) {
        definition->start_handler = read_string( "start_handler" );
    }
    read_ids( "locations", definition->locations, definition->has_locations );
    read_ids( "professions", definition->professions, definition->has_professions );
    read_ids( "hobbies", definition->hobbies, definition->has_hobbies );
    read_ids( "allowed_traits", definition->allowed_traits, definition->has_allowed_traits );
    read_ids( "forced_traits", definition->forced_traits, definition->has_forced_traits );
    read_ids( "forbidden_traits", definition->forbidden_traits, definition->has_forbidden_traits );
    read_ids( "flags", definition->flags, definition->has_flags );
    return definition;
}

std::shared_ptr<vehicle_color_palette_definition_data> build_vehicle_color_palette(
    const sol::table &options )
{
    auto definition = std::make_shared<vehicle_color_palette_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<monster_group_definition_data> build_monster_group(
    const sol::table &options )
{
    auto definition = std::make_shared<monster_group_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->default_monster = options.get_or( "default_monster", std::string() );
    definition->is_animal = options.get_or( "is_animal", false );
    definition->is_safe = options.get_or( "is_safe", false );
    if( const auto mode = options.get<sol::optional<std::string>>( "load_mode" ) ) {
        if( *mode != "append" && *mode != "replace" ) {
            throw std::runtime_error( "monster group load_mode must be 'append' or 'replace'" );
        }
        definition->replace_layer = *mode == "replace";
    }
    return definition;
}

std::shared_ptr<overmap_connection_definition_data> build_overmap_connection(
    const sol::table &options )
{
    auto definition = std::make_shared<overmap_connection_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<speed_description_definition_data> build_speed_description(
    const sol::table &options )
{
    auto definition = std::make_shared<speed_description_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<harvest_drop_type_definition_data> build_harvest_drop_type(
    const sol::table &options )
{
    auto definition = std::make_shared<harvest_drop_type_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->field_dress_success = options.get_or(
                                          "field_dress_success", std::string() );
    definition->field_dress_failure = options.get_or(
                                          "field_dress_failure", std::string() );
    definition->butcher_success = options.get_or( "butcher_success", std::string() );
    definition->butcher_failure = options.get_or( "butcher_failure", std::string() );
    definition->dissect_success = options.get_or( "dissect_success", std::string() );
    definition->dissect_failure = options.get_or( "dissect_failure", std::string() );
    definition->item_group = options.get_or( "item_group", false );
    definition->dissect_only = options.get_or( "dissect_only", false );
    return definition;
}

std::shared_ptr<harvest_definition_data> build_harvest(
    const sol::table &options )
{
    auto definition = std::make_shared<harvest_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->message = options.get_or( "message", std::string() );
    definition->leftovers = options.get_or(
                                "leftovers", std::string( "ruined_chunks" ) );
    definition->butchery_requirements = options.get_or(
                                            "butchery_requirements", std::string( "default" ) );
    return definition;
}

std::shared_ptr<construction_category_definition_data> build_construction_category(
    const sol::table &options )
{
    auto definition = std::make_shared<construction_category_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = detail::read_singular_text( options["name"], definition->id,
        "ConstructionCategory.name" );
    return definition;
}

std::shared_ptr<construction_group_definition_data> build_construction_group(
    const sol::table &options )
{
    auto definition = std::make_shared<construction_group_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = detail::read_singular_text( options["name"], definition->id,
        "ConstructionGroup.name" );
    return definition;
}

std::shared_ptr<vehicle_part_location_definition_data> build_vehicle_part_location(
    const sol::table &options )
{
    auto definition = std::make_shared<vehicle_part_location_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = options.get_or( "name", definition->id );
    definition->description = options.get_or( "description", std::string() );
    definition->z_order = options.get_or<std::int64_t>( "z_order", 0 );
    definition->list_order = options.get_or<std::int64_t>( "list_order", 5 );
    return definition;
}

std::shared_ptr<mood_face_definition_data> build_mood_face(
    const sol::table &options )
{
    auto definition = std::make_shared<mood_face_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<damage_info_order_definition_data> build_damage_info_order(
    const sol::table &options )
{
    auto definition = std::make_shared<damage_info_order_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->display = options.get_or( "display", std::string( "detailed" ) );
    definition->verb = detail::read_singular_text( options["verb"], {},
        "DamageInfoOrder.verb" );
    return definition;
}

std::shared_ptr<vehicle_part_category_definition_data> build_vehicle_part_category(
    const sol::table &options )
{
    auto definition = std::make_shared<vehicle_part_category_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = detail::read_singular_text( options["name"], definition->id,
        "VehiclePartCategory.name" );
    definition->short_name = detail::read_singular_text_or( options["short_name"],
        definition->name, "VehiclePartCategory.short_name" );
    definition->priority = options.get_or<std::int64_t>( "priority", 0 );
    return definition;
}

std::shared_ptr<named_color_definition_data> build_named_color(
    const sol::table &options )
{
    auto definition = std::make_shared<named_color_definition_data>();
    definition->name = options.get_or( "name", std::string() );
    definition->id = definition->name;
    definition->red = options.get_or<std::int64_t>( "red", 0 );
    definition->green = options.get_or<std::int64_t>( "green", 0 );
    definition->blue = options.get_or<std::int64_t>( "blue", 0 );
    definition->alpha = options.get_or<std::int64_t>( "alpha", 255 );
    return definition;
}

std::shared_ptr<rotatable_symbol_definition_data> build_rotatable_symbol(
    const sol::table &options )
{
    auto definition = std::make_shared<rotatable_symbol_definition_data>();
    const sol::optional<sol::table> symbols =
        options.get<sol::optional<sol::table>>( "symbols" );
    if( !symbols ) {
        throw std::runtime_error( "rotatable symbols require a symbols array" );
    }
    const std::size_t count = require_dense_array(
                                  *symbols, "rotatable symbols", 2, 4 );
    if( count != 2 && count != 4 ) {
        throw std::runtime_error( "rotatable symbols require two or four symbols" );
    }
    definition->symbols.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const std::string symbol = symbols->raw_get<std::string>( index );
        const utf8_wrapper wrapped( symbol );
        if( wrapped.size() != 1 ) {
            throw std::runtime_error(
                "rotatable symbols must be single Unicode codepoints" );
        }
        definition->symbols.push_back( wrapped.at( 0 ) );
    }
    definition->key = utf32_to_utf8( definition->symbols.front() );
    definition->id = definition->key;
    return definition;
}

std::shared_ptr<ascii_art_definition_data> build_ascii_art(
    const sol::table &options )
{
    auto definition = std::make_shared<ascii_art_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<limb_score_definition_data> build_limb_score(
    const sol::table &options )
{
    auto definition = std::make_shared<limb_score_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = options.get_or( "name", definition->id );
    definition->affected_by_wounds = options.get_or( "affected_by_wounds", true );
    definition->affected_by_encumbrance =
        options.get_or( "affected_by_encumbrance", true );
    return definition;
}

std::shared_ptr<hit_range_definition_data> build_hit_range(
    const sol::table &options )
{
    auto definition = std::make_shared<hit_range_definition_data>();
    const sol::optional<sol::table> values =
        options.get<sol::optional<sol::table>>( "even_good" );
    if( !values ) {
        throw std::runtime_error( "hit range requires an even_good array" );
    }
    const std::size_t count = require_dense_array( *values, "hit range", 1, 4096 );
    definition->even_good.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        definition->even_good.push_back( values->raw_get<std::int64_t>( index ) );
    }
    return definition;
}

std::shared_ptr<bash_damage_profile_definition_data> build_bash_damage_profile(
    const sol::table &options )
{
    auto definition = std::make_shared<bash_damage_profile_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<clothing_mod_definition_data> build_clothing_mod(
    const sol::table &options )
{
    auto definition = std::make_shared<clothing_mod_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->flag = options.get_or( "flag", std::string() );
    definition->material_item = options.get_or( "material_item", std::string() );
    definition->apply_prompt = options.get_or( "apply_prompt", std::string() );
    definition->remove_prompt = options.get_or( "remove_prompt", std::string() );
    definition->restricted = options.get_or( "restricted", false );
    return definition;
}

std::shared_ptr<overmap_land_use_code_definition_data> build_overmap_land_use_code(
    const sol::table &options )
{
    auto definition = std::make_shared<overmap_land_use_code_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->code = options.get_or<std::int64_t>( "code", 0 );
    definition->name = options.get_or( "name", definition->id );
    definition->description = options.get_or( "description", std::string() );
    definition->color = options.get_or( "color", std::string( "black" ) );
    const std::string symbol = options.get_or( "symbol", std::string() );
    const utf8_wrapper wrapped( symbol );
    if( wrapped.size() != 1 ) {
        throw std::runtime_error(
            "overmap land-use codes require one Unicode symbol" );
    }
    definition->symbol = wrapped.at( 0 );
    return definition;
}

std::shared_ptr<overmap_vision_definition_data> build_overmap_vision(
    const sol::table &options )
{
    auto definition = std::make_shared<overmap_vision_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<overmap_location_definition_data> build_overmap_location(
    const sol::table &options )
{
    auto definition = std::make_shared<overmap_location_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    const auto read_list = [&options]( const char *key, std::vector<std::string> &target ) {
        const sol::object option = options.raw_get<sol::object>( key );
        if( !option.valid() || option.get_type() == sol::type::nil ) {
            return;
        }
        const sol::table entries = option.as<sol::table>();
        const std::size_t count = require_dense_array( entries, key, 0,
            std::numeric_limits<std::size_t>::max() );
        for( std::size_t i = 1; i <= count; ++i ) {
            const std::string val = entries.raw_get<std::string>( i );
            if( val.empty() ) {
                throw std::runtime_error( "overmap-location entry cannot be empty" );
            }
            target.push_back( val );
        }
    };
    read_list( "terrains", definition->terrains );
    read_list( "flags", definition->terrain_flags );
    return definition;
}

std::shared_ptr<map_extra_collection_definition_data> build_map_extra_collection(
    const sol::table &options )
{
    auto definition = std::make_shared<map_extra_collection_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->chance = options.get_or<std::int64_t>( "chance", 0 );
    return definition;
}

std::shared_ptr<vehicle_group_definition_data> build_vehicle_group(
    const sol::table &options )
{
    auto definition = std::make_shared<vehicle_group_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<vehicle_placement_definition_data> build_vehicle_placement(
    const sol::table &options )
{
    auto definition = std::make_shared<vehicle_placement_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    if( const sol::optional<sol::table> locations =
            options.get<sol::optional<sol::table>>( "locations" ) ) {
        const std::size_t count = require_dense_array(
                                      *locations, "vehicle placement locations", 1, 1024 );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::table loc_opt = locations->raw_get<sol::table>( index );
            if( definition->locations.size() >= 1024 ) {
                throw std::runtime_error( "vehicle placement exceeds the Platform location limit" );
            }
            const auto [x_min, x_max] = vehicle_coordinate_range(
                                            loc_opt.raw_get<sol::object>( "x" ), "x" );
            const auto [y_min, y_max] = vehicle_coordinate_range(
                                            loc_opt.raw_get<sol::object>( "y" ), "y" );
            vehicle_placement_location_definition_data value;
            value.x_min = x_min;
            value.x_max = x_max;
            value.y_min = y_min;
            value.y_max = y_max;
            value.facings = vehicle_facing_values( loc_opt.raw_get<sol::object>( "facings" ) );
            definition->locations.push_back( std::move( value ) );
        }
    }
    return definition;
}

std::shared_ptr<vehicle_spawn_definition_data> build_vehicle_spawn(
    const sol::table &options )
{
    auto definition = std::make_shared<vehicle_spawn_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<fault_group_definition_data> build_fault_group(
    const sol::table &options )
{
    auto definition = std::make_shared<fault_group_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<explosion_light_definition_data> build_explosion_light(
    const sol::table &options )
{
    auto definition = std::make_shared<explosion_light_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

} // namespace cata::lua_platform::rt_core_detail

#endif // CATA_ENABLE_LUA_PLATFORM
