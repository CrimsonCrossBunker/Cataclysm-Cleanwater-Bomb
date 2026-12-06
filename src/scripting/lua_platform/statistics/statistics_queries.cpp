#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_statistics.h"

#include "domains/character/character_id.h"
#include "domains/systems/hash_utils.h"
extern "C" {
#include <lua.h>
}
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <map>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/cata_variant.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_statistics.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/map/point.h"
#include "domains/systems/stats_tracker.h"

#include "scripting/lua_platform/statistics/statistics_internal.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform::statistics_detail
{
namespace
{
sol::table snapshot_statistic_definition(
    sol::state_view lua,
    const event_statistic &entry )
{
    sol::table result =
        lua.create_table();
    result["id"] =
        script_game_id(
            "event_statistic",
            entry.id.str() );
    result["description"] =
        entry.description().
        translated();
    result["type"] =
        io::enum_to_string(
            entry.type() );
    result["monotonicity"] =
        monotonicity_name(
            entry.monotonicity() );
    result["loaded"] =
        entry.was_loaded;
    result["sources"] =
        snapshot_sources(
            lua, entry.src );
    return result;
}

std::vector<const event_statistic *>
matching_statistics(
    const std::string &requested_query )
{
    const std::string query =
        lowercase_ascii(
            requested_query );
    std::vector <
    const event_statistic * > result;
    for( const event_statistic &entry :
         event_statistic::get_all() ) {
        if( query.empty() ||
            lowercase_ascii(
                entry.id.str() ).find(
                query ) !=
            std::string::npos ||
            lowercase_ascii(
                entry.description().
                translated() ).find(
                query ) !=
            std::string::npos ) {
            result.push_back( &entry );
        }
    }
    std::sort(
        result.begin(), result.end(),
        []( const event_statistic * lhs,
    const event_statistic * rhs ) {
        return lhs->id.str() <
               rhs->id.str();
    } );
    return result;
}

void require_statistic_id(
    const script_game_id &id,
    const std::string &api_name )
{
    if( id.kind() !=
        "event_statistic" ||
        !id.is_valid() ) {
        throw std::invalid_argument(
            api_name +
            " requires a valid GameId<event_statistic>" );
    }
}

const event_statistic &resolve_statistic(
    const script_game_id &id,
    const std::string &api_name )
{
    require_statistic_id(
        id, api_name );
    return string_id<event_statistic>(
               id.value() ).obj();
}

} // namespace

std::string lowercase_ascii( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(),
    []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    return value;
}

std::string monotonicity_name(
    const monotonically value )
{
    switch( value ) {
        case monotonically::constant:
            return "constant";
        case monotonically::increasing:
            return "increasing";
        case monotonically::decreasing:
            return "decreasing";
        case monotonically::unknown:
            return "unknown";
    }
    throw std::invalid_argument(
        "Unknown native statistic monotonicity" );
}

int require_integer(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key )
{
    if( !value.is<lua_Integer>() ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' must be an integer" );
    }
    const lua_Integer number =
        value.as<lua_Integer>();
    if( number < 0 ||
        number >
        maximum_catalog_offset ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' must be within 0..1000000" );
    }
    return static_cast<int>( number );
}

std::string require_string(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key )
{
    if( !value.is<std::string>() ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' must be a string" );
    }
    return value.as<std::string>();
}

page_options read_page_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name )
{
    page_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &option : *requested ) {
        const sol::object key_object =
            option.first;
        if( key_object.get_type() !=
            sol::type::string ) {
            throw std::invalid_argument(
                api_name +
                " option keys must be strings" );
        }
        const std::string key =
            key_object.as<std::string>();
        const sol::object value =
            option.second;
        if( key == "offset" ) {
            result.offset =
                require_integer(
                    value, api_name, key );
        } else if( key == "limit" ) {
            result.limit =
                std::min(
                    require_integer(
                        value, api_name, key ),
                    maximum_catalog_limit );
        } else if( key == "query" ) {
            result.query =
                require_string(
                    value, api_name, key );
            if( result.query.size() >
                maximum_query_bytes ) {
                throw std::invalid_argument(
                    api_name +
                    " option 'query' exceeds 128 bytes" );
            }
        } else {
            throw std::invalid_argument(
                api_name +
                " received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

sol::table snapshot_variant(
    sol::state_view lua,
    const cata_variant &value )
{
    sol::table result =
        lua.create_table();
    result["type"] =
        io::enum_to_string(
            value.type() );
    result["raw"] =
        value.get_string();
    result["valid"] =
        value.is_valid();
    switch( value.type() ) {
        case cata_variant_type::void_:
            result["value"] =
                sol::nil;
            break;
        case cata_variant_type::bool_:
            result["value"] =
                value.get<bool>();
            break;
        case cata_variant_type::int_:
            result["value"] =
                value.get<int>();
            break;
        case cata_variant_type::string:
            result["value"] =
                value.get<std::string>();
            break;
        case cata_variant_type::chrono_seconds:
            result["value"] =
                value.get <
                std::chrono::seconds > ().
                count();
            break;
        case cata_variant_type::character_id:
            result["value"] =
                value.get<character_id>().
                get_value();
            break;
        case cata_variant_type::point: {
            const point coordinate =
                value.get<point>();
            sol::table point_value =
                lua.create_table();
            point_value["x"] =
                coordinate.x;
            point_value["y"] =
                coordinate.y;
            result["value"] =
                std::move( point_value );
            break;
        }
        case cata_variant_type::tripoint: {
            const tripoint coordinate =
                value.get<tripoint>();
            sol::table point_value =
                lua.create_table();
            point_value["x"] =
                coordinate.x;
            point_value["y"] =
                coordinate.y;
            point_value["z"] =
                coordinate.z;
            result["value"] =
                std::move( point_value );
            break;
        }
        default:
            result["value"] =
                value.get_string();
            break;
    }
    return result;
}

sol::table snapshot_sources(
    sol::state_view lua,
    const std::vector<std::pair<
    string_id<event_statistic>,
    mod_id>> &sources )
{
    const std::size_t returned =
        std::min<std::size_t>(
            sources.size(),
            maximum_nested_values );
    sol::table items =
        lua.create_table(
            static_cast<int>(
                returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        sol::table source =
            lua.create_table();
        source["statistic"] =
            script_game_id(
                "event_statistic",
                sources[index].first.str() );
        source["mod"] =
            sources[index].second.str();
        items[index + 1] =
            std::move( source );
    }
    sol::table result =
        lua.create_table();
    result["items"] =
        std::move( items );
    result["total"] =
        sources.size();
    result["returned"] =
        returned;
    result["truncated"] =
        returned < sources.size();
    return result;
}

sol::table snapshot_sources(
    sol::state_view lua,
    const std::vector<std::pair<
    string_id<event_transformation>,
    mod_id>> &sources )
{
    const std::size_t returned =
        std::min<std::size_t>(
            sources.size(),
            maximum_nested_values );
    sol::table items =
        lua.create_table(
            static_cast<int>(
                returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        sol::table source =
            lua.create_table();
        source["transformation"] =
            script_game_id(
                "event_transformation",
                sources[index].first.str() );
        source["mod"] =
            sources[index].second.str();
        items[index + 1] =
            std::move( source );
    }
    sol::table result =
        lua.create_table();
    result["items"] =
        std::move( items );
    result["total"] =
        sources.size();
    result["returned"] =
        returned;
    result["truncated"] =
        returned < sources.size();
    return result;
}

sol::table snapshot_sources(
    sol::state_view lua,
    const std::vector<std::pair<
    string_id<score>,
    mod_id>> &sources )
{
    const std::size_t returned =
        std::min<std::size_t>(
            sources.size(),
            maximum_nested_values );
    sol::table items =
        lua.create_table(
            static_cast<int>(
                returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        sol::table source =
            lua.create_table();
        source["score"] =
            script_game_id(
                "score",
                sources[index].first.str() );
        source["mod"] =
            sources[index].second.str();
        items[index + 1] =
            std::move( source );
    }
    sol::table result =
        lua.create_table();
    result["items"] =
        std::move( items );
    result["total"] =
        sources.size();
    result["returned"] =
        returned;
    result["truncated"] =
        returned < sources.size();
    return result;
}

sol::table list_statistic_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested )
{
    const page_options options =
        read_page_options(
            requested,
            "services.statistics.definitions" );
    const std::vector <
    const event_statistic * > matches =
        matching_statistics(
            options.query );
    const std::size_t first =
        std::min<std::size_t>(
            options.offset,
            matches.size() );
    const std::size_t last =
        std::min<std::size_t>(
            first + options.limit,
            matches.size() );
    sol::state_view state( lua );
    sol::table items =
        state.create_table(
            static_cast<int>(
                last - first ), 0 );
    for( std::size_t index = first;
         index < last; ++index ) {
        items[index - first + 1] =
            snapshot_statistic_definition(
                state, *matches[index] );
    }
    sol::table result =
        state.create_table();
    result["items"] =
        std::move( items );
    result["offset"] =
        options.offset;
    result["limit"] =
        options.limit;
    result["total"] =
        matches.size();
    result["returned"] =
        last - first;
    result["has_more"] =
        last < matches.size();
    return result;
}

sol::table get_statistic_definition(
    sol::this_state lua,
    const script_game_id &id )
{
    return snapshot_statistic_definition(
               sol::state_view( lua ),
               resolve_statistic(
                   id,
                   "services.statistics.definition" ) );
}

sol::table list_statistic_values(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const sol::optional<sol::table> &requested )
{
    const page_options options =
        read_page_options(
            requested,
            "services.statistics.values" );
    sol::state_view state( lua );
    if( world == nullptr || world->stats() == nullptr ) {
        return make_game_error_result(
        state, { "unavailable", "Statistics require an active world" } );
    }
    const std::vector <
    const event_statistic * > matches =
        matching_statistics(
            options.query );
    const std::size_t first =
        std::min<std::size_t>(
            options.offset,
            matches.size() );
    const std::size_t last =
        std::min<std::size_t>(
            first + options.limit,
            matches.size() );
    sol::table items =
        state.create_table(
            static_cast<int>(
                last - first ), 0 );
    for( std::size_t index = first;
         index < last; ++index ) {
        sol::table entry =
            snapshot_statistic_definition(
                state, *matches[index] );
        entry["value"] =
            snapshot_variant(
                state,
                world->stats()->value_of(
                    matches[index]->id ) );
        items[index - first + 1] =
            std::move( entry );
    }
    sol::table value =
        state.create_table();
    value["items"] =
        std::move( items );
    value["offset"] =
        options.offset;
    value["limit"] =
        options.limit;
    value["total"] =
        matches.size();
    value["returned"] =
        last - first;
    value["has_more"] =
        last < matches.size();
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   std::move( value ) ) );
}

sol::table get_statistic_value(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id )
{
    const event_statistic &entry =
        resolve_statistic(
            id,
            "services.statistics.value" );
    sol::state_view state( lua );
    if( world == nullptr || world->stats() == nullptr ) {
        return make_game_error_result(
        state, { "unavailable", "Statistics require an active world" } );
    }
    sol::table value =
        snapshot_statistic_definition(
            state, entry );
    value["value"] =
        snapshot_variant(
            state,
            world->stats()->value_of(
                entry.id ) );
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   std::move( value ) ) );
}


} // namespace cata::lua_platform::statistics_detail

#endif // CATA_ENABLE_LUA_PLATFORM
