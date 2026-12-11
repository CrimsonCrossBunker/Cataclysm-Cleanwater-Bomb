#include "scripting/lua_platform/rt_hooks/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "sim/world/world_runtime.h"

namespace cata::lua_platform::detail
{

std::optional<bool> invoke_widget_condition_handler(
    const std::string_view mod_id, const std::string_view widget_id_value,
    const std::string_view clause_id, const std::string_view handler_id,
    const std::string_view bodypart )
{
    const std::shared_ptr<runtime> owner = find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first widget condition unavailable for '"
                                    << mod_id << ':' << handler_id << "'";
        return std::nullopt;
    }
    sol::table payload = platform_callback_payload( *owner, {
        {
            "avatar", owner->world_runtime != nullptr ?
            static_cast<const Character *>( owner->world_runtime->primary_avatar() ) : nullptr
        },
        { "widget", std::string( widget_id_value ) },
        { "clause", std::string( clause_id ) },
        { "bodypart", std::string( bodypart ) }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first widget condition '"
                                    << mod_id << ':' << handler_id
                                    << "' must return exactly one boolean";
        return std::nullopt;
    }
    return result.get<bool>();
}

std::optional<widget_custom_handler_result> invoke_widget_custom_handler(
    const std::string_view mod_id, const std::string_view widget_id_value,
    const std::string_view handler_id, const Character &subject )
{
    const std::shared_ptr<runtime> owner = find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first custom widget unavailable for '"
                                    << mod_id << ':' << handler_id << "'";
        return std::nullopt;
    }
    sol::table payload = platform_callback_payload( *owner, {
        { "avatar", static_cast<const Character *>( &subject ) },
        { "widget", std::string( widget_id_value ) }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::table ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first custom widget '"
                                    << mod_id << ':' << handler_id
                                    << "' must return exactly one value/range table";
        return std::nullopt;
    }
    const sol::table values = result.get<sol::table>();
    const auto read_integer = [&values]( const char *key, const int fallback ) {
        const sol::object value = values.raw_get<sol::object>( key );
        if( value.get_type() == sol::type::nil ) {
            return fallback;
        }
        if( !value.is<lua_Integer>() ) {
            throw std::runtime_error( std::string( "custom widget field '" ) + key +
                                      "' must be an integer" );
        }
        const std::int64_t raw = value.as<std::int64_t>();
        if( !fits_native_int( raw ) ) {
            throw std::runtime_error( std::string( "custom widget field '" ) + key +
                                      "' is outside the native range" );
        }
        return static_cast<int>( raw );
    };
    try {
        widget_custom_handler_result value;
        value.value = read_integer( "value", 0 );
        value.minimum = read_integer( "minimum", std::numeric_limits<int>::min() );
        value.normal_minimum = read_integer( "normal_minimum", value.minimum );
        value.normal_maximum = read_integer( "normal_maximum", value.normal_minimum );
        value.maximum = read_integer( "maximum", std::numeric_limits<int>::max() );
        const bool no_normal_band = value.normal_minimum == std::numeric_limits<int>::min() &&
                                    value.normal_maximum == std::numeric_limits<int>::max();
        if( value.minimum > value.maximum || ( !no_normal_band &&
                                               ( value.minimum > value.normal_minimum || value.normal_minimum > value.normal_maximum ||
                                                       value.normal_maximum > value.maximum ) ) ) {
            throw std::runtime_error( "custom widget range must be monotonically increasing" );
        }
        return value;
    } catch( const std::exception &exception ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first custom widget '"
                                    << mod_id << ':' << handler_id
                                    << "' returned invalid data: " << exception.what();
        return std::nullopt;
    }
}

std::optional<bool> invoke_enchantment_condition_handler(
    const std::string_view mod_id, const std::string_view enchantment,
    const std::string_view scope, const std::string_view target,
    const std::string_view handler_id, const const_dialogue &dialogue,
    const std::optional<enchantment_character_inputs> &load_character_inputs,
    const std::optional<enchantment_vision_target_inputs> &target_inputs )
{
    const std::shared_ptr<runtime> owner = find_active_runtime( mod_id );
    if( !owner || ( !owner->world_is_ready && !load_character_inputs && !target_inputs ) ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first enchantment condition unavailable for '"
                                    << mod_id << ':' << handler_id << "'";
        return std::nullopt;
    }
    sol::table payload = enchantment_handler_payload(
                             *owner, dialogue, enchantment, scope, target, std::string_view(),
                             owner->world_is_ready );
    if( load_character_inputs ) {
        payload["character_inputs"] = collect_enchantment_character_inputs( *owner, dialogue,
            *load_character_inputs );
    }
    if( target_inputs ) {
        payload["target_inputs"] = collect_enchantment_vision_target( *owner, dialogue,
            *target_inputs );
    }
    sol::protected_function callback = handler->second.callback;
    callback_scope callback_guard( *owner, load_character_inputs.has_value() ||
                                   target_inputs.has_value() );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first enchantment condition '"
                                    << mod_id << ':' << handler_id
                                    << "' must return exactly one boolean";
        return std::nullopt;
    }
    return result.get<bool>();
}

std::optional<double> invoke_enchantment_number_handler(
    const std::string_view mod_id, const std::string_view enchantment,
    const std::string_view scope, const std::string_view target,
    const std::string_view part, const std::string_view handler_id,
    const const_dialogue &dialogue,
    const std::optional<std::vector<std::string>> &load_skills,
    const std::optional<std::vector<std::string>> &load_spell_levels,
    const std::optional<enchantment_character_inputs> &load_character_inputs )
{
    const std::shared_ptr<runtime> owner = find_active_runtime( mod_id );
    const bool load_inputs = load_skills || load_spell_levels || load_character_inputs;
    if( !owner || ( !owner->world_is_ready && !load_inputs ) ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first enchantment value unavailable for '"
                                    << mod_id << ':' << handler_id << "'";
        return std::nullopt;
    }
    sol::table payload = enchantment_handler_payload( *owner, dialogue, enchantment, scope,
        target, part, owner->world_is_ready );
    if( load_inputs && dialogue.has_alpha ) {
        const const_talker &speaker = *dialogue.const_actor( false );
        payload["stats"] = owner->lua->create_table_with(
                               "strength", speaker.str_cur(), "dexterity", speaker.dex_cur(),
                               "intelligence", speaker.int_cur(), "perception", speaker.per_cur() );
        if( load_skills ) {
            sol::table skills = owner->lua->create_table( 0, static_cast<int>( load_skills->size() ) );
            for( const std::string &skill : *load_skills ) {
                skills[skill] = speaker.get_skill_level( skill_id( skill ) );
            }
            payload["skills"] = std::move( skills );
        }
        if( load_spell_levels ) {
            sol::table levels = owner->lua->create_table( 0, static_cast<int>( load_spell_levels->size() ) );
            for( const std::string &spell : *load_spell_levels ) {
                levels[spell] = speaker.get_spell_level( spell_id( spell ) );
            }
            payload["spell_levels"] = std::move( levels );
        }
    }
    if( load_character_inputs ) {
        payload["character_inputs"] = collect_enchantment_character_inputs( *owner, dialogue,
            *load_character_inputs );
    }
    sol::protected_function callback = handler->second.callback;
    callback_scope callback_guard( *owner, load_inputs );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::number ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first enchantment value '"
                                    << mod_id << ':' << handler_id
                                    << "' must return exactly one finite number";
        return std::nullopt;
    }
    const double value = result.get<double>();
    if( !std::isfinite( value ) ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first enchantment value '"
                                    << mod_id << ':' << handler_id
                                    << "' returned a non-finite number";
        return std::nullopt;
    }
    return value;
}

} // namespace cata::lua_platform::detail

#endif // CATA_ENABLE_LUA_PLATFORM
