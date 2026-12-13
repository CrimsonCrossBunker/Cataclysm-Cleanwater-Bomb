#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <fmt/args.h>
#include <fmt/printf.h>

#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_platform_mapgen.h"
#include "domains/systems/messages.h"
#include "domains/systems/translation.h"

namespace cata::lua_platform::rt_services_detail
{

using detail::require_live_runtime;

namespace
{

std::string format_platform_text( const std::weak_ptr<runtime> &weak, const std::string &text,
                                  const sol::table &arguments )
{
    require_live_runtime( weak, "services.format" );
    if( text.find( '\0' ) != std::string::npos ) {
        throw std::runtime_error( "format text must not contain NUL" );
    }
    const std::size_t count = require_dense_array( arguments, "services.format arguments",
        0, std::numeric_limits<std::size_t>::max() );
    fmt::dynamic_format_arg_store<fmt::printf_context> values;
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object value = arguments.raw_get<sol::object>( index );
        switch( value.get_type() ) {
            case sol::type::string: {
                const std::string argument = value.as<std::string>();
                if( argument.find( '\0' ) != std::string::npos ) {
                    throw std::runtime_error( "format arguments must not contain NUL" );
                }
                values.push_back( argument );
                break;
            }
            case sol::type::number:
                if( value.is<lua_Integer>() ) {
                    values.push_back( value.as<lua_Integer>() );
                } else {
                    values.push_back( value.as<double>() );
                }
                break;
            case sol::type::boolean:
                values.push_back( value.as<bool>() );
                break;
            default:
                throw std::runtime_error( "format arguments must be strings, numbers or booleans" );
        }
    }
    // Use the native printf parser, including positional translation arguments.
    // Let format errors become recoverable Lua errors rather than debug popups.
    return fmt::vsprintf( fmt::string_view( text ), values );
}

std::string translate_platform_plural( const std::weak_ptr<runtime> &weak,
                                       const std::string &singular,
                                       const std::string &plural,
                                       const std::int64_t count,
                                       const sol::optional<std::string> &context )
{
    require_live_runtime( weak, "services.translate_plural" );
    require_translation_text( singular );
    require_translation_text( plural );
    if( context ) {
        require_translation_text( *context );
    }
    const std::size_t native_count = static_cast<std::size_t>( count );
    if( count < 0 || static_cast<std::uint64_t>( native_count ) !=
        static_cast<std::uint64_t>( count ) ) {
        throw std::runtime_error( "translation count is outside the native nonnegative range" );
    }
#if defined(LOCALIZE)
    TranslationManager &manager = TranslationManager::GetInstance();
    return context ? manager.TranslatePluralWithContext( context->c_str(), singular.c_str(),
            plural.c_str(), native_count ) : manager.TranslatePlural( singular.c_str(),
                    plural.c_str(), native_count );
#else
    return count == 1 ? singular : plural;
#endif
}

void register_platform_mapgen_handler( const std::weak_ptr<runtime> &weak,
                                       const std::string &handler_id,
                                       const sol::optional<sol::table> &options,
                                       const bool primary,
                                       const std::string_view api_name )
{
    const std::shared_ptr<runtime> owner = weak.lock();
    if( !owner ) {
        throw std::runtime_error( "stale Platform runtime" );
    }
    if( handler_id.empty() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " requires a handler id" );
    }
    runtime::mapgen_registration registration;
    registration.handler_id = handler_id;
    registration.primary = primary;
    if( options ) {
        if( const sol::optional<int> z_min =
                options->get<sol::optional<int>>( "z_min" ) ) {
            registration.z_min = *z_min;
        }
        if( const sol::optional<int> z_max =
                options->get<sol::optional<int>>( "z_max" ) ) {
            registration.z_max = *z_max;
        }
        const sol::object terrain_ids = options->raw_get<sol::object>(
                                            "terrain_ids" );
        if( terrain_ids.valid() && terrain_ids.get_type() != sol::type::nil ) {
            if( terrain_ids.get_type() != sol::type::table ) {
                throw std::invalid_argument(
                    "mapgen terrain_ids must be a dense string array" );
            }
            const sol::table values = terrain_ids.as<sol::table>();
            const std::size_t count = require_dense_array(
                                          values, "mapgen terrain_ids", 1, 256 );
            registration.terrain_ids.reserve( count );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object entry = values.raw_get<sol::object>( index );
                if( entry.get_type() != sol::type::string ) {
                    throw std::invalid_argument(
                        "mapgen terrain_ids must contain only strings" );
                }
                registration.terrain_ids.push_back( entry.as<std::string>() );
            }
            std::sort( registration.terrain_ids.begin(),
                       registration.terrain_ids.end() );
            if( std::adjacent_find( registration.terrain_ids.begin(),
                                    registration.terrain_ids.end() ) !=
                registration.terrain_ids.end() ) {
                throw std::invalid_argument(
                    "mapgen terrain_ids cannot contain duplicates" );
            }
        }
    }
    if( registration.z_min > registration.z_max ) {
        throw std::invalid_argument( "mapgen z_min cannot exceed z_max" );
    }
    owner->mapgen_handlers.push_back( std::move( registration ) );
}

void install_mapgen_and_tileset_services( sol::state &lua, sol::table &services,
        const std::weak_ptr<runtime> &weak )
{
    sol::table mapgen = lua.create_table();
    mapgen.set_function( "on_generate", [weak](
                             const std::string & handler_id, const sol::optional<sol::table> &options ) {
        register_platform_mapgen_handler( weak, handler_id, options, true,
                                          "services.mapgen.on_generate" );
    } );
    mapgen.set_function( "on_postprocess", [weak](
                             const std::string & handler_id, const sol::optional<sol::table> &options ) {
        register_platform_mapgen_handler( weak, handler_id, options, false,
                                          "services.mapgen.on_postprocess" );
    } );
    mapgen.set_function( "register_palette", [weak]( const sol::table & descriptor ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner ) {
            throw std::runtime_error( "stale Platform runtime" );
        }
        return register_platform_mapgen_palette( *owner, descriptor );
    } );
    mapgen.set_function( "define", [weak]( const sol::table & descriptor ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner ) {
            throw std::runtime_error( "stale Platform runtime" );
        }
        return register_platform_declarative_mapgen( *owner, descriptor );
    } );
    mapgen.set_function( "limits", []( sol::this_state state ) {
        sol::state_view lua_state( state );
        return lua_state.create_table_with(
                   "palettes", 4096,
                   "definitions", 4096,
                   "symbols_per_palette", 4096,
                   "palettes_per_definition", 256,
                   "terrain_ids_per_definition", 4096,
                   "width", cata::lua_platform::script_mapgen_context::map_width,
                   "height", cata::lua_platform::script_mapgen_context::map_height );
    } );
    services["mapgen"] = std::move( mapgen );

    sol::table tileset = lua.create_table();
    tileset.set_function( "register", [weak]( const sol::table & descriptor ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner ) {
            throw std::runtime_error( "stale Platform runtime" );
        }
        return register_platform_tileset( *owner, descriptor );
    } );
    tileset.set_function( "limits", []( sol::this_state state ) {
        sol::state_view lua_state( state );
        return lua_state.create_table_with(
                   "definitions", 256,
                   "atlases_per_definition", 64,
                   "tiles_per_atlas", 65536,
                   "ids_per_tile", 256,
                   "variations_per_layer", 1024,
                   "additional_tiles_per_tile", 256,
                   "overlay_entries_per_definition", 4096 );
    } );
    services["tileset"] = std::move( tileset );
}

} // namespace

void install_services_core( sol::state &lua, sol::table &services,
                            const service_install_context &ctx )
{
    const std::weak_ptr<runtime> &weak = ctx.weak;
    services.set_function( "format", [weak]( const std::string & text,
            const sol::table & arguments ) -> std::string {
        return format_platform_text( weak, text, arguments );
    } );
    services.set_function( "translate", [weak]( const std::string & text,
            const sol::optional<std::string> &context ) -> std::string {
        require_live_runtime( weak, "services.translate" );
        if( !context )
        {
            // Match native translation objects, including empty text and
            // embedded NUL. LOCALIZE's catalog lookup uses the C-string prefix;
            // disabled localization preserves the complete source bytes.
            return to_translation( text ).translated();
        }
        // Native contextual translation skips empty raw text and passes
        // C-string prefixes to pgettext even with localization disabled.
        return translation::to_translation( *context, text ).translated();
    } );
    services.set_function( "translate_plural", [weak]( const std::string & singular,
            const std::string & plural, const std::int64_t count,
            const sol::optional<std::string> &context ) -> std::string {
        return translate_platform_plural( weak, singular, plural, count, context );
    } );
    services.set_function( "message", [weak]( const std::string & message ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "services are only available after world_ready" );
        }
        require_hook_purity( owner.get(), "services.message" );
        ccb::sim::messages::push( owner->world_runtime, message );
    } );
    services.set_function( "diagnostic", [weak]( const std::string & message ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready || owner->callback_depth <= 0 ) {
            throw std::runtime_error( "services.diagnostic requires an active world callback" );
        }
        debugmsg( "%s", message );
    } );
    services.set_function( "turn", [weak]() {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "services are only available after world_ready" );
        }
        return to_turn<std::int64_t>( calendar::now( owner->world_runtime ) );
    } );
    services.set_function( "turn_native_int", [weak]() {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "services are only available after world_ready" );
        }
        return to_turn<int>( calendar::now( owner->world_runtime ) );
    } );
    install_mapgen_and_tileset_services( lua, services, weak );
}

} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
