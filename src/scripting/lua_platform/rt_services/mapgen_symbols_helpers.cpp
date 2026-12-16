#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "scripting/lua_platform/lua_platform_mapgen.h"
#include "domains/worldgen/mapgen.h"
#include "domains/systems/mapgendata.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"

namespace cata::lua_platform::rt_services_detail
{

using detail::callback_scope;

bool platform_declarative_mapgen_matches(
    const runtime::declarative_mapgen_definition &definition,
    const mapgendata &data, const bool primary )
{
    if( definition.primary != primary || data.zlevel() < definition.z_min ||
        data.zlevel() > definition.z_max ) {
        return false;
    }
    if( definition.terrain_ids.empty() ) {
        return true;
    }
    const std::string terrain_id = data.terrain_type().id().str();
    return std::binary_search( definition.terrain_ids.begin(),
                               definition.terrain_ids.end(), terrain_id );
}

std::uint64_t platform_mapgen_seed(
    const runtime &owner, const mapgendata &data,
    const std::string_view salt )
{
    std::uint64_t seed = fnv1a( owner.mod_id );
    seed = fnv1a( data.terrain_type().id().str(), seed );
    seed = fnv1a( std::to_string( data.pos().x() ), seed );
    seed = fnv1a( std::to_string( data.pos().y() ), seed );
    seed = fnv1a( std::to_string( data.pos().z() ), seed );
    seed = fnv1a( salt, seed );
    if( owner.world_runtime != nullptr && owner.world_runtime->sim_ops() != nullptr ) {
        seed ^= static_cast<std::uint64_t>( owner.world_runtime->sim_ops()->seed() );
    }
    return seed;
}

void merge_platform_mapgen_palette(
    const runtime &owner, const std::string &id,
    std::map<std::string, sol::object> &symbols,
    std::set<std::string> &active )
{
    const auto found = owner.mapgen_palettes.find( id );
    if( found == owner.mapgen_palettes.end() ) {
        throw std::runtime_error( "missing mapgen palette '" + id + "'" );
    }
    if( !active.insert( id ).second ) {
        throw std::runtime_error( "mapgen palette inheritance cycle at '" + id + "'" );
    }
    for( const std::string &parent : found->second.parents ) {
        merge_platform_mapgen_palette( owner, parent, symbols, active );
    }
    active.erase( id );
    for( const auto &entry : found->second.symbols ) {
        symbols[entry.first] = entry.second;
    }
}

sol::object select_platform_mapgen_value(
    const std::shared_ptr<cata::lua_platform::script_mapgen_context> &context,
    const sol::object &source, const std::string_view label )
{
    if( source.get_type() == sol::type::string ) {
        return source;
    }
    if( source.get_type() != sol::type::table ) {
        throw std::invalid_argument( std::string( label ) +
                                     " must be a string or choices array" );
    }
    const sol::table choices = source.as<sol::table>();
    const std::size_t count = require_dense_array( choices, label, 1, 1024 );
    std::vector<std::pair<sol::object, std::int64_t>> weighted;
    weighted.reserve( count );
    std::int64_t total = 0;
    for( std::size_t index = 1; index <= count; ++index ) {
        sol::object value = choices.raw_get<sol::object>( index );
        std::int64_t weight = 1;
        if( value.get_type() == sol::type::table ) {
            const sol::table weighted_value = value.as<sol::table>();
            const sol::object raw_value = weighted_value.raw_get<sol::object>( "value" );
            const sol::object raw_weight = weighted_value.raw_get<sol::object>( "weight" );
            if( raw_value.valid() && raw_value.get_type() != sol::type::nil ) {
                validate_platform_mapgen_descriptor_keys(
                    weighted_value, { "value", "weight" }, "weighted choice" );
                value = raw_value;
                if( raw_weight.valid() && raw_weight.get_type() != sol::type::nil ) {
                    if( !raw_weight.is<lua_Integer>() ) {
                        throw std::invalid_argument(
                            std::string( label ) + " weight must be an integer" );
                    }
                    weight = raw_weight.as<std::int64_t>();
                }
            } else {
                require_dense_array( weighted_value, "mapgen weighted choice", 2, 2 );
                value = weighted_value.raw_get<sol::object>( 1 );
                const sol::object raw_tuple_weight =
                    weighted_value.raw_get<sol::object>( 2 );
                if( !raw_tuple_weight.is<lua_Integer>() ) {
                    throw std::invalid_argument(
                        std::string( label ) + " weight must be an integer" );
                }
                weight = raw_tuple_weight.as<std::int64_t>();
            }
        }
        if( value.get_type() != sol::type::string || weight <= 0 ||
            weight > 1000000 || total > 1000000000 - weight ) {
            throw std::invalid_argument( std::string( label ) +
                                         " contains an invalid weighted choice" );
        }
        total += weight;
        weighted.emplace_back( std::move( value ), weight );
    }
    std::int64_t roll = context->random_int( 1, static_cast<int>( total ) );
    for( const auto &entry : weighted ) {
        roll -= entry.second;
        if( roll <= 0 ) {
            return entry.first;
        }
    }
    throw std::runtime_error( "mapgen weighted choice failed to select a value" );
}

// Own the Lua reference across reentrant mapgen callbacks.
void invoke_platform_mapgen_callback(
    // NOLINTNEXTLINE(performance-unnecessary-value-param)
    runtime &owner, sol::protected_function callback,
    const std::shared_ptr<cata::lua_platform::script_mapgen_context> &context,
    const std::optional<int> x,
    const std::optional<int> y,
    const std::string &glyph )
{
    if( owner.callback_depth >= 16 ) {
        throw std::runtime_error( "mapgen callback recursion limit reached" );
    }
    callback_scope scope( owner );
    platform_mapgen_callback_write_scope mapgen_write_scope;
    sol::protected_function_result result = x && y ?
                                            callback( context, *x, *y, glyph ) : callback( context );
    if( !result.valid() ) {
        const sol::error error = result;
        throw std::runtime_error( error.what() );
    }
}

sol::object platform_mapgen_field(
    const sol::table &descriptor, const std::string_view name )
{
    return descriptor.raw_get<sol::object>( std::string( name ) );
}

std::string platform_mapgen_string(
    const sol::table &descriptor, const std::string_view name,
    const std::string &fallback )
{
    const sol::object value = platform_mapgen_field( descriptor, name );
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return fallback;
    }
    if( value.get_type() != sol::type::string ) {
        throw std::invalid_argument( "mapgen symbol '" + std::string( name ) +
                                     "' must be a string" );
    }
    return value.as<std::string>();
}

std::int64_t platform_mapgen_integer(
    const sol::table &descriptor, const std::string_view name,
    const std::int64_t fallback, const std::int64_t minimum,
    const std::int64_t maximum )
{
    const sol::object value = platform_mapgen_field( descriptor, name );
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return fallback;
    }
    if( !value.is<lua_Integer>() ) {
        throw std::invalid_argument( "mapgen symbol '" + std::string( name ) +
                                     "' must be an integer" );
    }
    const std::int64_t result = value.as<std::int64_t>();
    if( result < minimum || result > maximum ) {
        throw std::invalid_argument( "mapgen symbol '" + std::string( name ) +
                                     "' is outside its supported range" );
    }
    return result;
}

double platform_mapgen_number(
    const sol::table &descriptor, const std::string_view name,
    const double fallback, const double minimum, const double maximum )
{
    const sol::object value = platform_mapgen_field( descriptor, name );
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return fallback;
    }
    if( value.get_type() != sol::type::number ) {
        throw std::invalid_argument( "mapgen symbol '" + std::string( name ) +
                                     "' must be a number" );
    }
    const double result = value.as<double>();
    if( !std::isfinite( result ) || result < minimum || result > maximum ) {
        throw std::invalid_argument( "mapgen symbol '" + std::string( name ) +
                                     "' is outside its supported range" );
    }
    return result;
}

bool platform_mapgen_boolean(
    const sol::table &descriptor, const std::string_view name,
    const bool fallback )
{
    const sol::object value = platform_mapgen_field( descriptor, name );
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return fallback;
    }
    if( value.get_type() != sol::type::boolean ) {
        throw std::invalid_argument( "mapgen symbol '" + std::string( name ) +
                                     "' must be a boolean" );
    }
    return value.as<bool>();
}

sol::table platform_mapgen_table(
    const sol::object &source, const std::string_view label )
{
    if( source.get_type() != sol::type::table ) {
        throw std::invalid_argument( std::string( label ) + " must be a table" );
    }
    return source.as<sol::table>();
}

// Coordinates mirror the authored mapgen callback arguments.
// NOLINTNEXTLINE(cata-xy)
void apply_platform_mapgen_computer(
    runtime &owner,
    const std::shared_ptr<cata::lua_platform::script_mapgen_context> &context,
    const sol::object &source, const int x, const int y )
{
    const sol::table descriptor = platform_mapgen_table(
                                      source, "mapgen symbol computer" );
    validate_platform_mapgen_descriptor_keys(
    descriptor, {
        "name", "security", "access_denied", "mission_target", "options",
        "failures", "eocs", "chat_topics", "on_access", "access_handler"
    },
    "symbol computer" );
    const std::vector<std::string> eocs = platform_mapgen_string_array(
            platform_mapgen_field( descriptor, "eocs" ),
            "mapgen computer eocs", 256, true, false );
    if( !eocs.empty() ) {
        throw std::invalid_argument(
            "mapgen computer 'eocs' has been retired; use 'access_handler' with ccb_hooks instead" );
    }
    const std::string name = platform_mapgen_string( descriptor, "name" );
    const int security = static_cast<int>( platform_mapgen_integer(
            descriptor, "security", 0, -1000000, 1000000 ) );
    context->place_computer(
        x, y, name, security,
        platform_mapgen_string( descriptor, "access_denied" ),
        platform_mapgen_boolean( descriptor, "mission_target", false ) );

    const sol::object options = platform_mapgen_field( descriptor, "options" );
    if( options.valid() && options.get_type() != sol::type::nil ) {
        const sol::table values = platform_mapgen_table(
                                      options, "mapgen computer options" );
        const std::size_t count = require_dense_array(
                                      values, "mapgen computer options", 0, 256 );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::table option = platform_mapgen_table(
                                          values.raw_get<sol::object>( index ),
                                          "mapgen computer option" );
            validate_platform_mapgen_descriptor_keys(
                option, { "name", "action", "security" },
                "symbol computer option" );
            context->add_computer_option(
                x, y, platform_mapgen_string( option, "name" ),
                platform_mapgen_string( option, "action" ),
                static_cast<int>( platform_mapgen_integer(
                                      option, "security", 0, -1000000, 1000000 ) ) );
        }
    }
    for( const std::string &failure : platform_mapgen_string_array(
             platform_mapgen_field( descriptor, "failures" ),
             "mapgen computer failures", 256, true, false ) ) {
        context->add_computer_failure( x, y, failure );
    }
    const std::string on_access = platform_mapgen_string(
                                      descriptor, "on_access" );
    const std::string access_handler = platform_mapgen_string(
                                           descriptor, "access_handler" );
    if( !on_access.empty() && !access_handler.empty() &&
        on_access != access_handler ) {
        throw std::invalid_argument(
            "mapgen computer on_access and access_handler must identify the same handler" );
    }
    const std::string &handler_id = on_access.empty() ? access_handler : on_access;
    if( !handler_id.empty() ) {
        if( owner.handlers.count( handler_id ) == 0 ) {
            throw std::invalid_argument(
                "mapgen computer references missing handler '" + handler_id + "'" );
        }
        context->set_computer_access_handler( x, y, handler_id );
    }
    for( const std::string &topic : platform_mapgen_string_array(
             platform_mapgen_field( descriptor, "chat_topics" ),
             "mapgen computer chat topics", 256, true, false ) ) {
        context->add_computer_chat_topic( x, y, topic );
    }
}

// Coordinates mirror the authored mapgen callback arguments.
// NOLINTNEXTLINE(cata-xy)
void apply_platform_mapgen_sealed_item(
    const std::shared_ptr<cata::lua_platform::script_mapgen_context> &context,
    const sol::object &source, const int x, const int y )
{
    const sol::table descriptor = platform_mapgen_table(
                                      source, "mapgen symbol sealed_item" );
    validate_platform_mapgen_descriptor_keys(
    descriptor, {
        "furniture", "item", "quantity", "charges", "item_group",
        "item_group_chance", "faction"
    }, "symbol sealed_item" );
    context->place_sealed_item(
        x, y, platform_mapgen_string( descriptor, "furniture" ),
        platform_mapgen_string( descriptor, "item" ),
        static_cast<int>( platform_mapgen_integer(
                              descriptor, "quantity", 1, 0, 10000 ) ),
        static_cast<int>( platform_mapgen_integer(
                              descriptor, "charges", 0, 0, 1000000000 ) ),
        platform_mapgen_string( descriptor, "item_group" ),
        static_cast<int>( platform_mapgen_integer(
                              descriptor, "item_group_chance", 100, 1, 100 ) ),
        platform_mapgen_string( descriptor, "faction" ) );
}

// Coordinates mirror the authored mapgen callback arguments.
// NOLINTNEXTLINE(cata-xy)
[[noreturn]] void apply_platform_mapgen_zone(
    const std::shared_ptr<cata::lua_platform::script_mapgen_context> &context,
    const sol::object &source, const int x, const int y )
{
    const sol::table descriptor = platform_mapgen_table(
                                      source, "mapgen symbol zone" );
    validate_platform_mapgen_descriptor_keys(
        descriptor, { "type", "faction", "name", "filter" },
        "symbol zone" );
    context->place_zone(
        x, y, x, y, platform_mapgen_string( descriptor, "type" ),
        platform_mapgen_string( descriptor, "faction" ),
        platform_mapgen_string( descriptor, "name" ),
        platform_mapgen_string( descriptor, "filter" ) );
}


} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
