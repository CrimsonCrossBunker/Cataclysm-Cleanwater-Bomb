#include "scripting/lua_platform/rt_core/rt_core_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::rt_core_detail
{

namespace
{

std::optional<color_grading_mask> read_map_color_grading_mask(
    const sol::table &options, const char *context )
{
    std::optional<color_grading_mask> mask = color_grading_mask_from_lua(
                options["color_grading_mask"], std::string( context ) + " color_grading_mask" );
    if( mask && mask->opacity != 1.0f ) {
        throw std::invalid_argument(
            std::string( context ) + " color_grading_mask does not support transparency" );
    }
    return mask;
}

} // namespace

std::shared_ptr<addiction_type_definition_data> build_addiction_type(
    const sol::table &options )
{
    auto definition = std::make_shared<addiction_type_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = options.get_or( "name", std::string() );
    definition->type_name = options.get_or( "type_name", std::string() );
    definition->description = options.get_or( "description", std::string() );
    definition->craving_morale = options.get_or( "craving_morale", std::string() );
    if( const sol::optional<std::int64_t> sated = options.get<sol::optional<std::int64_t>>
        ( "sated_turns" ) ) {
        if( *sated < 0 || *sated > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument( "addiction type sated_turns must be a non-negative 32-bit integer" );
        }
        definition->sated_turns = *sated;
    }
    if( const sol::optional<sol::table> effects =
            options.get<sol::optional<sol::table>>( "satisfying_effects" ) ) {
        const std::size_t count = require_dense_array(
                                      *effects, "addiction satisfying_effects", 0, 256 );
        definition->satisfying_effects.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object entry = effects->raw_get<sol::object>( index );
            if( !entry.is<std::string>() ) {
                throw std::invalid_argument( "addiction satisfying_effects entries must be strings" );
            }
            definition->satisfying_effects.push_back( entry.as<std::string>() );
        }
    }
    return definition;
}

std::shared_ptr<character_modifier_definition_data> build_character_modifier(
    const sol::table &options )
{
    auto definition = std::make_shared<character_modifier_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->description = options.get_or( "description", std::string() );
    definition->operation = options.get_or( "operation", std::string( "multiply" ) );
    return definition;
}

std::shared_ptr<start_location_definition_data> build_start_location(
    const sol::table &options )
{
    auto definition = std::make_shared<start_location_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = detail::read_singular_text(
                           options.get<sol::object>( "name" ), {}, "start location name" );
    return definition;
}

std::shared_ptr<climbing_aid_definition_data> build_climbing_aid(
    const sol::table &options )
{
    auto definition = std::make_shared<climbing_aid_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->slip_chance_modifier = options.get_or<std::int64_t>(
                                           "slip_chance_modifier", 0 );
    return definition;
}

std::shared_ptr<weather_type_definition_data> build_weather_type(
    const sol::table &options )
{
    auto definition = std::make_shared<weather_type_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = detail::read_singular_text( options["name"], {}, "WeatherType.name" );
    definition->color = options.get_or( "color", std::string( "white" ) );
    definition->map_color = options.get_or( "map_color", std::string( "white" ) );
    definition->symbol = options.get_or( "symbol", std::string( "%" ) );
    definition->sun_symbol = options.get_or( "sun_symbol", std::string( "☼" ) );
    definition->ranged_penalty = options.get_or<std::int64_t>( "ranged_penalty", 0 );
    definition->sight_penalty = options.get_or( "sight_penalty", 1.0 );
    definition->light_modifier = options.get_or<std::int64_t>( "light_modifier", 0 );
    definition->temperature_delta_kelvin = options.get_or( "temperature_delta_kelvin", 0.0 );
    definition->light_multiplier = options.get_or( "light_multiplier", 1.0 );
    definition->sun_multiplier = options.get_or( "sun_multiplier", 1.0 );
    definition->sound_attenuation = options.get_or<std::int64_t>( "sound_attenuation", 0 );
    definition->dangerous = options.get_or( "dangerous", false );
    definition->precipitation = options.get_or( "precipitation", std::string( "none" ) );
    definition->rains = options.get_or( "rains", false );
    definition->tiles_animation = options.get_or( "tiles_animation", std::string() );
    definition->sound_category = options.get_or( "sound_category", std::string( "silent" ) );
    definition->priority = options.get_or<std::int64_t>( "priority", 0 );
    return definition;
}

std::shared_ptr<event_transformation_definition_data> build_event_transformation(
    const sol::table &options )
{
    auto definition = std::make_shared<event_transformation_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->source = event_source_from_options( options );
    return definition;
}

std::shared_ptr<event_statistic_definition_data> build_event_statistic(
    const sol::table &options )
{
    auto definition = std::make_shared<event_statistic_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->statistic_type = options.get_or(
                                     "statistic_type",
                                     options.get_or( "stat_type", std::string() ) );
    definition->source = event_source_from_options( options );
    definition->field = options.get_or( "field", std::string() );
    definition->description = options.get_or( "description", std::string() );
    definition->description_plural = options.get_or(
                                         "description_plural", std::string() );
    return definition;
}

std::shared_ptr<relic_procgen_definition_data> build_relic_procgen(
    const sol::table &options )
{
    auto definition = std::make_shared<relic_procgen_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<attack_vector_definition_data> build_attack_vector(
    const sol::table &options )
{
    auto definition = std::make_shared<attack_vector_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->weapon = options.get_or( "weapon", false );
    definition->strict_limbs = options.get_or( "strict_limbs", false );
    definition->armor_bonus = options.get_or( "armor_bonus", true );
    definition->encumbrance_limit = options.get_or<std::int64_t>(
                                        "encumbrance_limit", 100 );
    definition->health_percent_limit = options.get_or<std::int64_t>(
                                           "health_percent_limit", 10 );
    return definition;
}

std::shared_ptr<trap_definition_data> build_trap(
    const sol::table &options )
{
    auto definition = std::make_shared<trap_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    const sol::object name = options["name"];
    if( !name.valid() || name.get_type() == sol::type::nil ) {
        throw std::runtime_error( "Trap.name is required" );
    }
    definition->name = detail::read_singular_text( name, {}, "Trap.name" );
    definition->color = options.get_or( "color", std::string() );
    definition->symbol = options.get_or( "symbol", std::string() );
    definition->visibility = options.get_or<std::int64_t>( "visibility", 1 );
    definition->avoidance = options.get_or<std::int64_t>( "avoidance", 0 );
    definition->difficulty = options.get_or<std::int64_t>( "difficulty", 0 );
    definition->action = options.get_or( "action", std::string() );
    definition->spell = options.get_or( "spell", std::string() );
    definition->trigger_handler = options.get_or(
                                      "on_trigger",
                                      options.get_or( "trigger_handler", std::string() ) );
    if( definition->action.empty() && !definition->trigger_handler.empty() ) {
        definition->action = "none";
    }
    definition->memorial_male = detail::read_singular_text( options["memorial_male"], {},
        "Trap.memorial_male" );
    definition->memorial_female = detail::read_singular_text( options["memorial_female"], {},
        "Trap.memorial_female" );
    definition->trigger_message_u = detail::read_singular_text( options["trigger_message_u"], {},
        "Trap.trigger_message_u" );
    definition->trigger_message_npc = detail::read_singular_text( options["trigger_message_npc"], {},
        "Trap.trigger_message_npc" );
    definition->trap_radius = options.get_or<std::int64_t>( "trap_radius", 0 );
    definition->benign = options.get_or( "benign", false );
    definition->always_invisible = options.get_or( "always_invisible", false );
    definition->funnel_radius = options.get_or<std::int64_t>( "funnel_radius", 0 );
    definition->comfort = options.get_or<std::int64_t>( "comfort", 0 );
    definition->trigger_weight_grams =
        options.get_or<std::int64_t>( "trigger_weight_grams", 500 );
    definition->sound_threshold_min =
        options.get_or<std::int64_t>( "sound_threshold_min", 0 );
    definition->sound_threshold_max =
        options.get_or<std::int64_t>( "sound_threshold_max", 0 );
    return definition;
}

std::shared_ptr<construction_definition_data> build_construction(
    const sol::table &options, items_content_transaction &item_content )
{
    auto definition = std::make_shared<construction_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->group = options.get_or( "group", std::string() );
    definition->category = options.get_or( "category", std::string() );
    definition->pre_note = options.get_or( "pre_note", std::string() );
    definition->post_terrain = options.get_or( "post_terrain", std::string() );
    definition->time_moves = options.get_or<std::int64_t>( "duration_moves", 0 );
    definition->activity_level = options.get_or( "activity_level", 1.0 );
    definition->byproducts = options.get_or( "byproducts", std::string() );
    const sol::object requirements = options["requirements"];
    if( requirements.valid() && requirements.get_type() != sol::type::nil ) {
        definition->inline_requirements = item_content.read_inline_requirement(
                                              requirements );
    }
    return definition;
}

std::shared_ptr<furniture_definition_data> build_furniture(
    const sol::table &options )
{
    auto definition = std::make_shared<furniture_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = detail::read_singular_text( options["name"], {}, "Furniture.name" );
    definition->description = detail::read_singular_text( options["description"], {},
        "Furniture.description" );
    definition->color = options.get_or( "color", std::string() );
    definition->color_grading = read_map_color_grading_mask( options, "Furniture" );
    definition->symbol = options.get_or( "symbol", std::string() );
    definition->looks_like = options.get_or( "looks_like", std::string() );
    definition->coverage = options.get_or<std::int64_t>( "coverage", 0 );
    definition->movecost = options.get_or<std::int64_t>( "move_cost_mod", 0 );
    definition->required_str = options.get_or<std::int64_t>( "required_str", 0 );
    definition->light_emitted = options.get_or<std::int64_t>( "light_emitted", 0 );
    definition->comfort = options.get_or<std::int64_t>( "comfort", 0 );
    if( const sol::optional<std::int64_t> volume = options["max_volume_ml"] ) {
        definition->max_volume_ml = *volume;
    }
    definition->mass_grams = options.get_or<std::int64_t>( "mass_grams", 0 );
    definition->keg_capacity_ml = options.get_or<std::int64_t>( "keg_capacity_ml", 0 );
    definition->transparent = options.get_or( "transparent", false );
    definition->open = options.get_or( "open", std::string() );
    definition->close = options.get_or( "close", std::string() );
    definition->lockpick_result = options.get_or( "lockpick_result", std::string() );
    definition->crafting_pseudo_item =
        options.get_or( "crafting_pseudo_item", std::string() );
    definition->deployed_item = options.get_or( "deployed_item", std::string() );
    definition->builtin_examine = options.get_or( "builtin_examine", std::string() );
    if( const auto multiplier = options.get<std::optional<double>>( "surgery_skill_multiplier" ) ) {
        if( !std::isfinite( *multiplier ) || *multiplier <= 0 ||
            *multiplier > std::numeric_limits<float>::max() ) {
            throw std::runtime_error( "furniture surgery skill multiplier must be a positive native number" );
        }
        definition->surgery_skill_multiplier = static_cast<float>( *multiplier );
    }
    if( const auto bash = options.get<std::optional<sol::table>>( "bash" ) ) {
        definition->bash = read_tile_bash( *bash );
    }
    definition->deconstruct_drops = options.get<std::optional<std::string>>( "deconstruct_drops" );
    definition->examine_handler = options.get_or(
                                      "on_examine",
                                      options.get_or( "examine_handler", std::string() ) );
    definition->examine_name = options.get_or( "examine_name", std::string() );
    return definition;
}

std::shared_ptr<terrain_definition_data> build_terrain(
    const sol::table &options )
{
    auto definition = std::make_shared<terrain_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->copy_from = options.get_or( "copy_from", std::string() );
    definition->name = detail::read_singular_text( options["name"], {}, "Terrain.name" );
    if( const sol::object description = options["description"];
        description.get_type() != sol::type::nil ) {
        definition->description = detail::read_singular_text( description, {}, "Terrain.description" );
    }
    definition->color = options.get_or( "color", std::string() );
    definition->color_grading = read_map_color_grading_mask( options, "Terrain" );
    definition->symbol = options.get_or( "symbol", std::string() );
    definition->looks_like = options.get<std::optional<std::string>>( "looks_like" );
    definition->coverage = options.get<std::optional<std::int64_t>>( "coverage" );
    definition->movecost = options.get<std::optional<std::int64_t>>( "move_cost" );
    definition->light_emitted = options.get<std::optional<std::int64_t>>( "light_emitted" );
    definition->comfort = options.get<std::optional<std::int64_t>>( "comfort" );
    definition->max_volume_ml = options.get<std::optional<std::int64_t>>( "max_volume_ml" );
    definition->heat_radiation = options.get<std::optional<std::int64_t>>( "heat_radiation" );
    definition->transparent = options.get<std::optional<bool>>( "transparent" );
    definition->open = options.get_or( "open", std::string() );
    definition->close = options.get_or( "close", std::string() );
    definition->transforms_into = options.get_or( "transforms_into", std::string() );
    definition->roof = options.get<std::optional<std::string>>( "roof" );
    definition->lockpick_result = options.get<std::optional<std::string>>( "lockpick_result" );
    definition->trap = options.get<std::optional<std::string>>( "trap" );
    const auto read_groups = [&options]( const char *key ) -> std::optional<std::vector<std::string>> {
        const auto groups = options.get<std::optional<sol::table>>( key );
        if( !groups )
        {
            return std::nullopt;
        }
        const std::size_t count = require_dense_array( *groups, key, 0, 1024 );
        std::vector<std::string> result;
        result.reserve( count );
        for( std::size_t index = 1; index <= count; ++index )
        {
            result.push_back( groups->raw_get<std::string>( index ) );
        }
        return result;
    };
    definition->connect_groups = read_groups( "connect_groups" );
    definition->connects_to = read_groups( "connects_to" );
    if( const auto rgb = options.get<std::optional<sol::table>>( "light_color" ) ) {
        require_dense_array( *rgb, "terrain light color", 3, 3 );
        std::array<int, 3> channels;
        for( std::size_t index = 0; index < channels.size(); ++index ) {
            const auto value = rgb->raw_get<std::int64_t>( index + 1 );
            if( value < 0 || value > 255 ) {
                throw std::runtime_error( "terrain light color requires RGB channels from 0 to 255" );
            }
            channels[index] = static_cast<int>( value );
        }
        definition->light_color = channels;
    }
    if( const auto bash = options.get<std::optional<sol::table>>( "bash" ) ) {
        definition->bash = read_tile_bash( *bash );
    }
    if( const auto shoot = options.get<std::optional<sol::table>>( "shoot" ) ) {
        definition->shoot = read_tile_shoot( *shoot );
    }
    definition->examine_handler = options.get_or(
                                      "on_examine",
                                      options.get_or( "examine_handler", std::string() ) );
    definition->examine_name = options.get_or( "examine_name", std::string() );
    return definition;
}

std::shared_ptr<gate_definition_data> build_gate(
    const sol::table &options )
{
    auto definition = std::make_shared<gate_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->door = options.get_or( "door", std::string() );
    definition->floor = options.get_or( "floor", std::string() );
    definition->pull_message = options.get_or( "pull_message", std::string() );
    definition->open_message = options.get_or( "open_message", std::string() );
    definition->close_message = options.get_or( "close_message", std::string() );
    definition->fail_message = options.get_or( "fail_message", std::string() );
    definition->moves = options.get_or<std::int64_t>( "moves", 0 );
    definition->bashing_damage = options.get_or<std::int64_t>( "bashing_damage", 0 );
    return definition;
}

std::shared_ptr<fault_definition_data> build_fault(
    const sol::table &options )
{
    auto definition = std::make_shared<fault_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->fault_type = options.get_or( "fault_type", std::string() );
    definition->name = options.get_or( "name", std::string() );
    definition->description = options.get_or( "description", std::string() );
    definition->item_prefix = options.get_or( "item_prefix", std::string() );
    definition->item_suffix = options.get_or( "item_suffix", std::string() );
    definition->message = options.get_or( "message", std::string() );
    // Legacy faults default to the "bad" display color.
    definition->color = options.get_or( "color", std::string( "bad" ) );
    definition->price_modifier = options.get_or( "price_modifier", 1.0 );
    definition->degradation_mod = options.get_or<std::int64_t>( "degradation_mod", 0 );
    definition->instant_damage = options.get_or<std::int64_t>( "instant_damage", 0 );
    definition->contact_area_mod = options.get_or( "contact_area_mod", 1.0 );
    definition->rolling_resistance_mod =
        options.get_or( "rolling_resistance_mod", 1.0 );
    // Legacy faults default to no vehicle move penalty.
    definition->vehicle_move_penalty_mod =
        options.get_or<std::int64_t>( "vehicle_move_penalty_mod", 0 );
    definition->encumbrance_mod_flat =
        options.get_or<std::int64_t>( "encumbrance_mod_flat", 0 );
    definition->encumbrance_mod_mult =
        options.get_or( "encumbrance_mod_mult", 1.0 );
    definition->affected_by_degradation =
        options.get_or( "affected_by_degradation", false );
    return definition;
}

std::shared_ptr<fault_fix_definition_data> build_fault_fix(
    const sol::table &options )
{
    auto definition = std::make_shared<fault_fix_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = options.get_or( "name", std::string() );
    definition->success_msg = options.get_or( "success_msg", std::string() );
    definition->time_seconds = options.get_or<std::int64_t>( "time_seconds", 0 );
    definition->mod_damage = options.get_or<std::int64_t>( "mod_damage", 0 );
    definition->mod_degradation =
        options.get_or<std::int64_t>( "mod_degradation", 0 );
    return definition;
}

std::shared_ptr<dream_definition_data> build_dream(
    const sol::table &options )
{
    auto definition = std::make_shared<dream_definition_data>();
    definition->category = options.get_or( "category", std::string() );
    definition->strength = options.get_or<std::int64_t>( "strength", 0 );
    return definition;
}

std::shared_ptr<achievement_definition_data> build_achievement(
    const sol::table &options )
{
    auto definition = std::make_shared<achievement_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = options.get_or( "name", std::string() );
    definition->description = options.get_or( "description", std::string() );
    definition->is_conduct = options.get_or( "is_conduct", false );
    return definition;
}

std::shared_ptr<achievement_definition_data> build_conduct(
    const sol::table &options )
{
    auto definition = std::make_shared<achievement_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = options.get_or( "name", std::string() );
    definition->description = options.get_or( "description", std::string() );
    definition->is_conduct = true;
    return definition;
}

std::shared_ptr<detail::platform_blacklist_data> build_blacklist(
    const sol::table &options )
{
    auto definition = std::make_shared<detail::platform_blacklist_data>();
    definition->kind = options.get_or( "kind", std::string() );
    definition->whitelist = options.get_or( "whitelist", false );
    definition->exclusive = options.get_or( "exclusive", false );
    if( definition->exclusive && ( definition->kind != "monster" || !definition->whitelist ) ) {
        throw std::runtime_error( "exclusive mode requires a monster whitelist" );
    }
    return definition;
}

std::shared_ptr<map_extra_definition_data> build_map_extra(
    const sol::table &options )
{
    auto definition = std::make_shared<map_extra_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = detail::read_singular_text( options["name"], {}, "MapExtra.name" );
    definition->description = detail::read_singular_text( options["description"], {},
        "MapExtra.description" );
    definition->generator_id = options.get_or( "generator_id", std::string() );
    definition->generator_method = io::string_to_enum<map_extra_method>(
                                       options.get_or( "generator_method", std::string( "null" ) ) );
    definition->visibility = io::string_to_enum<map_extra_visibility>(
                                 options.get_or( "autonote_visibility", std::string( "none" ) ) );
    if( definition->generator_method != map_extra_method::null && definition->generator_id.empty() ) {
        throw std::invalid_argument( "MapExtra generator_method requires a generator_id" );
    }
    if( const sol::optional<sol::table> levels =
            options.get<sol::optional<sol::table>>( "z_levels" ) ) {
        require_dense_array( *levels, "MapExtra.z_levels", 2, 2 );
        const lua_Integer minimum = levels->raw_get<lua_Integer>( 1 );
        const lua_Integer maximum = levels->raw_get<lua_Integer>( 2 );
        if( minimum > maximum || minimum < std::numeric_limits<int>::min() ||
            maximum > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument( "MapExtra.z_levels requires an ascending pair of integers" );
        }
        definition->z_levels.emplace( static_cast<int>( minimum ), static_cast<int>( maximum ) );
    }
    definition->symbol = options.get_or( "symbol", std::string() );
    definition->color = options.get_or( "color", std::string() );
    return definition;
}

std::shared_ptr<weather_generator_definition_data> build_weather_generator(
    const sol::table &options )
{
    auto definition = std::make_shared<weather_generator_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->inherits = options.get_or( "inherits", std::string() );
    const auto read_number = [&]( const char *field ) -> std::optional<double> {
        const sol::optional<double> value = options.get<sol::optional<double>>( field );
        return value ? std::optional<double>( *value ) : std::nullopt;
    };
    const auto read_integer = [&]( const char *field ) -> std::optional<std::int64_t> {
        const sol::optional<std::int64_t> value =
        options.get<sol::optional<std::int64_t>>( field );
        return value ? std::optional<std::int64_t>( *value ) : std::nullopt;
    };
    const sol::optional<std::string> climate_station =
        options.get<sol::optional<std::string>>( "climate_station" );
    if( climate_station ) {
        definition->climate_station = *climate_station;
    }
    definition->base_temperature = read_number( "base_temperature" );
    definition->base_humidity = read_number( "base_humidity" );
    definition->base_pressure = read_number( "base_pressure" );
    definition->base_wind = read_number( "base_wind" );
    definition->base_wind_distrib_peaks = read_integer( "base_wind_distrib_peaks" );
    definition->base_wind_season_variation = read_integer( "base_wind_season_variation" );
    definition->summer_temp_manual_mod = read_integer( "summer_temp_manual_mod" );
    definition->spring_temp_manual_mod = read_integer( "spring_temp_manual_mod" );
    definition->autumn_temp_manual_mod = read_integer( "autumn_temp_manual_mod" );
    definition->winter_temp_manual_mod = read_integer( "winter_temp_manual_mod" );
    definition->spring_humidity_manual_mod = read_integer( "spring_humidity_manual_mod" );
    definition->summer_humidity_manual_mod = read_integer( "summer_humidity_manual_mod" );
    definition->autumn_humidity_manual_mod = read_integer( "autumn_humidity_manual_mod" );
    definition->winter_humidity_manual_mod = read_integer( "winter_humidity_manual_mod" );
    return definition;
}

std::shared_ptr<detail::platform_migration_data> build_migration(
    const sol::table &options )
{
    auto definition = std::make_shared<detail::platform_migration_data>();
    definition->kind = options.get_or( "kind", std::string() );
    definition->from_id = options.get_or( "from", std::string() );
    definition->to_id = options.get_or( "to", std::string() );
    return definition;
}

std::shared_ptr<shopkeeper_blacklist_definition_data> build_shopkeeper(
    const sol::table &options, const std::string &kind )
{
    auto definition = std::make_shared<shopkeeper_blacklist_definition_data>();
    definition->kind = kind;
    definition->id = options.get_or( "id", std::string() );
    definition->message = detail::read_singular_text( options["message"], {}, "shopkeeper message" );
    definition->predicate = options.get_or( "predicate", std::string() );
    definition->default_rate = options.get_or<std::int64_t>(
                                   "default_rate", kind == "consumption" ? -1 : 0 );
    definition->junk_threshold_cents = options.get_or<std::int64_t>(
                                           "junk_threshold_cents", 1 );
    return definition;
}

std::shared_ptr<trait_group_definition_data> build_trait_group(
    const sol::table &options )
{
    auto definition = std::make_shared<trait_group_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<monster_adjustment_definition_data> build_monster_adjustment(
    const sol::table &options )
{
    auto definition = std::make_shared<monster_adjustment_definition_data>();
    definition->species = options.get_or( "species", std::string() );
    definition->stat = options.get_or( "stat", std::string() );
    definition->stat_adjust = options.get_or( "stat_adjust", 1.0 );
    definition->flag = options.get_or( "flag", std::string() );
    definition->flag_val = options.get_or( "flag_val", false );
    definition->special = options.get_or( "special", std::string() );
    return definition;
}

} // namespace cata::lua_platform::rt_core_detail

#endif // CATA_ENABLE_LUA_PLATFORM
