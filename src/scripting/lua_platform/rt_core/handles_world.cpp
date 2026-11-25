#include "scripting/lua_platform/rt_core/rt_core_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::rt_core_detail
{

static std::vector<std::string> terrain_transform_string_array(
    const sol::table &options, const std::string &key )
{
    const sol::optional<sol::table> values =
        options.get<sol::optional<sol::table>>( key );
    if( !values ) {
        return {};
    }
    const std::size_t count = require_dense_array(
                                  *values, "terrain transform " + key, 0, 1024 );
    std::vector<std::string> result;
    result.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object value = values->raw_get<sol::object>( index );
        if( !value.is<std::string>() ) {
            throw std::runtime_error( "terrain transform " + key +
                                      " must contain strings" );
        }
        result.push_back( value.as<std::string>() );
    }
    return result;
}

void terrain_transform_rule( const std::shared_ptr<owner_token> &token,
                             terrain_transform_definition_data &def,
                             const std::string &kind, const sol::table &options )
{
    require_building_handle( token, def, "terrain transform" );
    if( def.rules.size() >= 4096 ) {
        throw std::runtime_error( "terrain transform exceeds the Platform rule limit" );
    }
    terrain_transform_rule_definition_data value;
    value.kind = kind;
    value.inputs = terrain_transform_string_array( options, "inputs" );
    value.flags = terrain_transform_string_array( options, "flags" );
    const std::vector<std::string> optional_ids =
        terrain_transform_string_array( options, "optional_ids" );
    value.optional_ids.insert( optional_ids.begin(), optional_ids.end() );
    value.message = detail::read_singular_text( options["message"], {}, "terrain transform message" );
    value.message_good = options.get_or( "message_good", true );
    const sol::optional<sol::table> results =
        options.get<sol::optional<sol::table>>( "results" );
    if( !results ) {
        throw std::runtime_error( "terrain transform rule requires results" );
    }
    parse_weighted_table_entries(
        *results, "terrain transform results", value.results );
    def.rules.push_back( std::move( value ) );
}

void post_process_generator_stage( const std::shared_ptr<owner_token> &token,
                                   post_process_generator_definition_data &def,
                                   const std::string &kind,
                                   const sol::optional<sol::table> &options )
{
    require_building_handle( token, def, "post-process generator" );
    if( def.stages.size() >= 1024 ) {
        throw std::runtime_error(
            "post-process generator exceeds the Platform stage limit" );
    }
    post_process_stage_definition_data value;
    value.kind = kind;
    if( options ) {
        value.attempts = options->get_or<std::int64_t>( "attempts", 0 );
        value.chance = options->get_or<std::int64_t>( "chance", 0 );
        value.min_intensity = options->get_or<std::int64_t>( "min_intensity", 0 );
        value.max_intensity = options->get_or<std::int64_t>( "max_intensity", 0 );
        value.scaling_days_start =
            options->get_or<std::int64_t>( "scaling_days_start", 0 );
        value.scaling_days_end =
            options->get_or<std::int64_t>( "scaling_days_end", 0 );
        value.scope = options->get_or( "scope", std::string( "omt" ) );
    }
    def.stages.push_back( std::move( value ) );
}

void overmap_connection_subtype( const std::shared_ptr<owner_token> &token,
                                 overmap_connection_definition_data &def,
                                 const std::string &terrain, const std::int64_t basic_cost,
                                 const sol::table &locations, const bool orthogonal,
                                 const bool perpendicular_crossing )
{
    require_building_handle( token, def, "overmap connection" );
    if( terrain.empty() || basic_cost < 0 ) {
        throw std::runtime_error(
            "overmap connection subtypes require a terrain and a "
            "non-negative basic cost" );
    }
    const std::size_t location_count = require_dense_array(
                                           locations, "overmap connection subtype locations", 0, 4096 );
    overmap_connection_subtype_definition_data subtype;
    subtype.terrain = terrain;
    subtype.basic_cost = basic_cost;
    subtype.orthogonal = orthogonal;
    subtype.perpendicular_crossing = perpendicular_crossing;
    for( std::size_t index = 1; index <= location_count; ++index ) {
        const std::string location = locations.raw_get<std::string>( index );
        if( location.empty() ) {
            throw std::runtime_error(
                "overmap connection subtype locations cannot be empty" );
        }
        subtype.locations.push_back( location );
    }
    def.subtypes.push_back( std::move( subtype ) );
}

void overmap_vision_appearance( const std::shared_ptr<owner_token> &token,
                                overmap_vision_definition_data &def,
                                const sol::table &options )
{
    require_building_handle( token, def, "overmap vision" );
    overmap_vision_level_definition_data level;
    level.name = options.get_or( "name", std::string() );
    level.color = options.get_or( "color", std::string( "black" ) );
    level.looks_like = options.get_or( "looks_like", std::string() );
    const std::string symbol = options.get_or( "symbol", std::string() );
    const utf8_wrapper wrapped( symbol );
    if( level.name.empty() || wrapped.size() != 1 ) {
        throw std::runtime_error(
            "overmap-vision appearance needs a name and one Unicode symbol" );
    }
    level.symbol = wrapped.at( 0 );
    def.levels.push_back( std::move( level ) );
}

void overmap_vision_blend_adjacent( const std::shared_ptr<owner_token> &token,
                                    overmap_vision_definition_data &def )
{
    require_building_handle( token, def, "overmap vision" );
    overmap_vision_level_definition_data level;
    level.blends_adjacent = true;
    def.levels.push_back( std::move( level ) );
}

void overmap_location_terrain( const std::shared_ptr<owner_token> &token,
                               overmap_location_definition_data &def,
                               const std::string &terrain_id )
{
    require_building_handle( token, def, "overmap location" );
    if( terrain_id.empty() ) {
        throw std::runtime_error( "overmap-location terrain id cannot be empty" );
    }
    def.terrains.push_back( terrain_id );
}

void overmap_location_terrain_flag( const std::shared_ptr<owner_token> &token,
                                    overmap_location_definition_data &def,
                                    const std::string &flag )
{
    require_building_handle( token, def, "overmap location" );
    if( flag.empty() ) {
        throw std::runtime_error( "overmap-location terrain flag cannot be empty" );
    }
    def.terrain_flags.push_back( flag );
}

void map_extra_collection_extra( const std::shared_ptr<owner_token> &token,
                                 map_extra_collection_definition_data &def,
                                 const std::string &extra_id, const std::int64_t weight )
{
    require_building_handle( token, def, "map-extra collection" );
    if( extra_id.empty() || weight <= 0 ) {
        throw std::runtime_error( "map-extra collection entries need an id and positive weight" );
    }
    def.entries.emplace_back( extra_id, weight );
}

void weather_type_duration( const std::shared_ptr<owner_token> &token,
                            weather_type_definition_data &def,
                            const std::int64_t minimum_turns, const std::int64_t maximum_turns )
{
    require_building_handle( token, def, "weather type" );
    def.minimum_duration_turns = minimum_turns;
    def.maximum_duration_turns = maximum_turns;
}

void weather_type_animation( const std::shared_ptr<owner_token> &token,
                             weather_type_definition_data &def,
                             const sol::table &options )
{
    require_building_handle( token, def, "weather type" );
    def.has_animation = true;
    def.animation_factor = options.get_or( "factor", 0.0 );
    def.animation_color = options.get_or( "color", std::string( "white" ) );
    def.animation_symbol = options.get_or( "symbol", std::string() );
}

void weather_type_requires( const std::shared_ptr<owner_token> &token,
                            weather_type_definition_data &def,
                            const std::string &weather_id )
{
    require_building_handle( token, def, "weather type" );
    def.required_weathers.push_back( weather_id );
}

void weather_type_tint( const std::shared_ptr<owner_token> &token,
                        weather_type_definition_data &def,
                        const sol::table &options )
{
    require_building_handle( token, def, "weather type" );
    def.tint_color = { options.get_or<std::int64_t>( "red", 0 ),
                       options.get_or<std::int64_t>( "green", 0 ),
                       options.get_or<std::int64_t>( "blue", 0 )
                     };
    def.tint_strength = options.get_or( "strength", 1.0 );
}

void weather_type_passive_effect( const std::shared_ptr<owner_token> &token,
                                  weather_type_definition_data &def,
                                  const sol::table &options )
{
    require_building_handle( token, def, "weather type" );
    weather_passive_effect_definition_data value;
    value.effect = options.get_or( "effect", std::string() );
    value.minimum_duration_turns = options.get_or<std::int64_t>(
                                       "minimum_duration_turns", 1 );
    value.maximum_duration_turns = options.get_or<std::int64_t>(
                                       "maximum_duration_turns", value.minimum_duration_turns );
    value.intensity = options.get_or<std::int64_t>( "intensity", 1 );
    value.body_part = options.get_or( "body_part", std::string() );
    value.environmental = options.get_or( "environmental", true );
    value.immune_in_vehicle = options.get_or( "immune_in_vehicle", false );
    value.immune_inside_vehicle = options.get_or( "immune_inside_vehicle", false );
    value.immune_outside_vehicle = options.get_or( "immune_outside_vehicle", false );
    value.chance_in_vehicle = options.get_or<std::int64_t>( "chance_in_vehicle", 0 );
    value.chance_inside_vehicle = options.get_or<std::int64_t>(
                                      "chance_inside_vehicle", 0 );
    value.chance_outside_vehicle = options.get_or<std::int64_t>(
                                       "chance_outside_vehicle", 0 );
    value.message = detail::read_singular_text( options["message"], {},
        "WeatherType.passive_effect.message" );
    value.npc_message = detail::read_singular_text( options["npc_message"], {},
        "WeatherType.passive_effect.npc_message" );
    const sol::optional<sol::table> resistance =
        options.get<sol::optional<sol::table>>( "environmental_resistance" );
    if( resistance ) {
        for( const auto &entry : *resistance ) {
            const bp_type part = io::string_to_enum<bp_type>( entry.first.as<std::string>() );
            const std::int64_t threshold = entry.second.as<std::int64_t>();
            if( threshold < std::numeric_limits<int>::min() ||
                threshold > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "weather protection threshold is outside the native integer range" );
            }
            value.environmental_resistance.emplace_back( part, static_cast<int>( threshold ) );
        }
        std::sort( value.environmental_resistance.begin(), value.environmental_resistance.end() );
    }
    def.passive_effects.push_back( std::move( value ) );
}

void weather_type_condition( const std::shared_ptr<owner_token> &token,
                             weather_type_definition_data &def,
                             const std::string &handler_id )
{
    require_building_handle( token, def, "weather type" );
    def.condition_handler = handler_id;
}

void weather_type_debug_actions( const std::shared_ptr<owner_token> &token,
                                 weather_type_definition_data &def,
                                 const sol::table &options )
{
    require_building_handle( token, def, "weather type" );
    def.debug_enter_handler = options.get_or( "enter_handler", std::string() );
    def.debug_leave_handler = options.get_or( "leave_handler", std::string() );
}

void trap_flag( const std::shared_ptr<owner_token> &token,
                trap_definition_data &def, const std::string &value )
{
    require_building_handle( token, def, "trap" );
    if( value.empty() ) {
        throw std::runtime_error( "trap flag id cannot be empty" );
    }
    def.flags.insert( value );
}

void trap_drop( const std::shared_ptr<owner_token> &token,
                trap_definition_data &def, const std::string &item,
                const sol::optional<std::int64_t> &quantity,
                const sol::optional<std::int64_t> &charges )
{
    require_building_handle( token, def, "trap" );
    if( item.empty() ) {
        throw std::runtime_error( "trap drop item id cannot be empty" );
    }
    def.drops.emplace_back( item, quantity.value_or( 1 ), charges.value_or( 1 ) );
}

void trap_on_trigger( const std::shared_ptr<owner_token> &token,
                      trap_definition_data &def, const std::string &handler_id )
{
    require_building_handle( token, def, "trap" );
    if( handler_id.empty() ) {
        throw std::runtime_error( "trap trigger handler id cannot be empty" );
    }
    def.trigger_handler = handler_id;
}

void construction_requires_skill( const std::shared_ptr<owner_token> &token,
                                  construction_definition_data &def,
                                  const std::string &skill, const std::int64_t level )
{
    require_building_handle( token, def, "construction" );
    if( skill.empty() || level < 0 ) {
        throw std::runtime_error( "construction skill requirement must be non-negative" );
    }
    def.required_skills.emplace_back( skill, level );
}

void construction_using_requirement( const std::shared_ptr<owner_token> &token,
                                     construction_definition_data &def,
                                     const std::string &requirement,
                                     const std::int64_t multiplier )
{
    require_building_handle( token, def, "construction" );
    if( requirement.empty() || multiplier <= 0 ) {
        throw std::runtime_error( "construction requirement multiplier must be positive" );
    }
    def.reqs_using.emplace_back( requirement, multiplier );
}

void construction_precheck( const std::shared_ptr<owner_token> &token,
                            construction_definition_data &def,
                            const std::string &name )
{
    require_building_handle( token, def, "construction" );
    if( name.empty() ) {
        throw std::runtime_error( "construction precondition cannot be empty" );
    }
    def.preconditions.push_back( name );
}

void construction_pre_terrain( const std::shared_ptr<owner_token> &token,
                               construction_definition_data &def,
                               const std::string &value )
{
    require_building_handle( token, def, "construction" );
    if( value.empty() ) {
        throw std::runtime_error( "construction pre-terrain id cannot be empty" );
    }
    def.pre_terrain.push_back( value );
}

void construction_pre_flag( const std::shared_ptr<owner_token> &token,
                            construction_definition_data &def,
                            const std::string &flag,
                            const sol::optional<bool> &force_terrain )
{
    require_building_handle( token, def, "construction" );
    if( flag.empty() ) {
        throw std::runtime_error( "construction pre-flag id cannot be empty" );
    }
    def.pre_flags.emplace_back( flag, force_terrain.value_or( false ) );
}

void construction_post_flag( const std::shared_ptr<owner_token> &token,
                             construction_definition_data &def,
                             const std::string &flag )
{
    require_building_handle( token, def, "construction" );
    if( flag.empty() ) {
        throw std::runtime_error( "construction post-flag id cannot be empty" );
    }
    def.post_flags.push_back( flag );
}

void furniture_flag( const std::shared_ptr<owner_token> &token,
                     furniture_definition_data &def, const std::string &value )
{
    require_building_handle( token, def, "furniture" );
    if( value.empty() ) {
        throw std::runtime_error( "furniture flag id cannot be empty" );
    }
    def.flags.insert( value );
}

void furniture_on_examine( const std::shared_ptr<owner_token> &token,
                           furniture_definition_data &def,
                           const std::string &handler_id,
                           const sol::optional<std::string> &name )
{
    require_building_handle( token, def, "furniture" );
    if( handler_id.empty() ) {
        throw std::runtime_error( "furniture examine handler id cannot be empty" );
    }
    def.examine_handler = handler_id;
    def.examine_name = name.value_or( std::string() );
}

void terrain_flag( const std::shared_ptr<owner_token> &token,
                   terrain_definition_data &def, const std::string &value )
{
    require_building_handle( token, def, "terrain" );
    if( value.empty() ) {
        throw std::runtime_error( "terrain flag id cannot be empty" );
    }
    def.flags.insert( value );
}

void terrain_on_examine( const std::shared_ptr<owner_token> &token,
                         terrain_definition_data &def,
                         const std::string &handler_id,
                         const sol::optional<std::string> &name )
{
    require_building_handle( token, def, "terrain" );
    if( handler_id.empty() ) {
        throw std::runtime_error( "terrain examine handler id cannot be empty" );
    }
    def.examine_handler = handler_id;
    def.examine_name = name.value_or( std::string() );
}

void gate_wall( const std::shared_ptr<owner_token> &token,
                gate_definition_data &def, const std::string &value )
{
    require_building_handle( token, def, "gate" );
    if( value.empty() ) {
        throw std::runtime_error( "gate wall id cannot be empty" );
    }
    def.walls.push_back( value );
}

void map_extra_flag( const std::shared_ptr<owner_token> &token,
                     map_extra_definition_data &def, const std::string &value )
{
    require_building_handle( token, def, "map extra" );
    if( value.empty() ) {
        throw std::runtime_error( "map-extra flag id cannot be empty" );
    }
    def.flags.insert( value );
}

void weather_gen_blacklist( const std::shared_ptr<owner_token> &token,
                            weather_generator_definition_data &def,
                            const std::string &value )
{
    require_building_handle( token, def, "weather generator" );
    if( value.empty() ) {
        throw std::runtime_error( "weather blacklist id cannot be empty" );
    }
    def.has_blacklist = true;
    def.weather_black_list.push_back( value );
}

void weather_gen_whitelist( const std::shared_ptr<owner_token> &token,
                            weather_generator_definition_data &def,
                            const std::string &value )
{
    require_building_handle( token, def, "weather generator" );
    if( value.empty() ) {
        throw std::runtime_error( "weather whitelist id cannot be empty" );
    }
    def.has_whitelist = true;
    def.weather_white_list.push_back( value );
}

void weather_gen_clear_blacklist( const std::shared_ptr<owner_token> &token,
                                  weather_generator_definition_data &def )
{
    require_building_handle( token, def, "weather generator" );
    def.has_blacklist = true;
    def.weather_black_list.clear();
}

void weather_gen_clear_whitelist( const std::shared_ptr<owner_token> &token,
                                  weather_generator_definition_data &def )
{
    require_building_handle( token, def, "weather generator" );
    def.has_whitelist = true;
    def.weather_white_list.clear();
}

} // namespace cata::lua_platform::rt_core_detail

#endif // CATA_ENABLE_LUA_PLATFORM
