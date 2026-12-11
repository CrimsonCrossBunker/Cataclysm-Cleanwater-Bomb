#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_achievements.h"

extern "C" {
#include <lua.h>
}
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/achievement.h"
#include "domains/systems/calendar.h"
#include "domains/systems/enum_conversions.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"

#include "scripting/lua_platform/achievements/achievements_internal.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform::achievements_detail
{
namespace
{
std::string lowercase_ascii( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(),
    []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    return value;
}

void require_achievement_id(
    const script_game_id &id,
    const std::string &api_name )
{
    if( id.kind() != "achievement" ) {
        throw std::invalid_argument(
            api_name +
            " requires GameId<achievement>" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            api_name +
            " requires a valid GameId<achievement>" );
    }
}

bool require_boolean(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key )
{
    if( !value.is<bool>() ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' must be a boolean" );
    }
    return value.as<bool>();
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
        maximum_achievement_offset ) {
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

} // namespace

const achievement &resolve_achievement(
    const script_game_id &id,
    const std::string &api_name )
{
    require_achievement_id( id, api_name );
    return achievement_id( id.value() ).obj();
}

sol::table snapshot_achievement_definition(
    sol::state_view lua,
    const achievement &entry,
    const time_point &now )
{
    sol::table result = lua.create_table();
    result["id"] =
        script_game_id(
            "achievement", entry.id.str() );
    result["name"] =
        entry.name().translated();
    result["description"] =
        entry.description().translated();
    result["conduct"] =
        entry.is_conduct();
    result["manually_given"] =
        entry.is_manually_given();
    result["requirements"] =
        entry.requirement_count();
    result["loaded"] =
        entry.was_loaded;

    const std::size_t hidden_returned =
        std::min<std::size_t>(
            entry.hidden_by().size(),
            maximum_nested_values );
    sol::table hidden_items =
        lua.create_table(
            static_cast<int>(
                hidden_returned ), 0 );
    for( std::size_t index = 0;
         index < hidden_returned;
         ++index ) {
        hidden_items[index + 1] =
            script_game_id(
                "achievement",
                entry.hidden_by()[index].str() );
    }
    sol::table hidden = lua.create_table();
    hidden["items"] =
        std::move( hidden_items );
    hidden["total"] =
        entry.hidden_by().size();
    hidden["returned"] =
        hidden_returned;
    hidden["truncated"] =
        hidden_returned <
        entry.hidden_by().size();
    result["hidden_by"] =
        std::move( hidden );

    const std::size_t source_returned =
        std::min<std::size_t>(
            entry.src.size(),
            maximum_nested_values );
    sol::table source_items =
        lua.create_table(
            static_cast<int>(
                source_returned ), 0 );
    for( std::size_t index = 0;
         index < source_returned;
         ++index ) {
        sol::table source =
            lua.create_table();
        source["achievement"] =
            script_game_id(
                "achievement",
                entry.src[index].first.str() );
        source["mod"] =
            entry.src[index].second.str();
        source_items[index + 1] =
            std::move( source );
    }
    sol::table sources =
        lua.create_table();
    sources["items"] =
        std::move( source_items );
    sources["total"] =
        entry.src.size();
    sources["returned"] =
        source_returned;
    sources["truncated"] =
        source_returned <
        entry.src.size();
    result["sources"] =
        std::move( sources );

    if( entry.time_constraint() ) {
        sol::table constraint =
            lua.create_table();
        constraint["target"] =
            script_time_point::from_native(
                entry.time_constraint()->
                target() );
        constraint["completion"] =
            io::enum_to_string(
                entry.time_constraint()->
                completed( now ) );
        constraint["becomes_false"] =
            entry.time_constraint()->
            becomes_false();
        constraint["text"] =
            entry.time_constraint()->
            ui_text(
                entry.is_conduct(), now );
        result["time_constraint"] =
            std::move( constraint );
    } else {
        result["time_constraint"] =
            sol::nil;
    }
    return result;
}

achievement_list_options read_list_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name )
{
    achievement_list_options result;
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
                    maximum_achievement_limit );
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
        } else if( key == "completion" ) {
            result.completion =
                require_string(
                    value, api_name, key );
            if( *result.completion != "pending" &&
                *result.completion != "completed" &&
                *result.completion != "failed" ) {
                throw std::invalid_argument(
                    api_name +
                    " option 'completion' must be pending, completed, or failed" );
            }
        } else if( key == "conduct" ) {
            result.conduct =
                require_boolean(
                    value, api_name, key );
        } else if( key == "manually_given" ) {
            result.manually_given =
                require_boolean(
                    value, api_name, key );
        } else if( key == "valid" ) {
            result.valid =
                require_boolean(
                    value, api_name, key );
        } else {
            throw std::invalid_argument(
                api_name +
                " received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

std::vector<const achievement *>
matching_achievements(
    const ccb::sim::WorldRuntime *world,
    const achievement_list_options &options,
    const bool include_live_filters,
    const std::unordered_set <
    achievement_id > &valid_ids )
{
    const std::string query =
        lowercase_ascii(
            options.query );
    std::vector<const achievement *> result;
    for( const achievement &entry :
         achievement::get_all() ) {
        if( !query.empty() &&
            lowercase_ascii(
                entry.id.str() ).find(
                query ) ==
            std::string::npos &&
            lowercase_ascii(
                entry.name().translated() ).find(
                query ) ==
            std::string::npos ) {
            continue;
        }
        if( options.conduct &&
            entry.is_conduct() !=
            *options.conduct ) {
            continue;
        }
        if( options.manually_given &&
            entry.is_manually_given() !=
            *options.manually_given ) {
            continue;
        }
        if( include_live_filters ) {
            const bool valid =
                valid_ids.count(
                    entry.id ) != 0;
            if( options.valid &&
                valid != *options.valid ) {
                continue;
            }
            if( options.completion &&
                ( world == nullptr || world->achievements() == nullptr ||
                  io::enum_to_string(
                      world->achievements()->is_completed( entry.id ) ) !=
                  *options.completion ) ) {
                continue;
            }
        }
        result.push_back( &entry );
    }
    std::sort(
        result.begin(), result.end(),
        []( const achievement * lhs,
    const achievement * rhs ) {
        return lhs->id.str() <
               rhs->id.str();
    } );
    return result;
}

sol::table list_achievement_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested,
    const time_point &now )
{
    const achievement_list_options options =
        read_list_options(
            requested,
            "services.achievements.definitions" );
    if( options.completion ||
        options.valid ) {
        throw std::invalid_argument(
            "services.achievements.definitions does not accept live-state filters" );
    }
    const std::unordered_set <
    achievement_id > empty_valid;
    const std::vector <
    const achievement * > matches =
        matching_achievements(
            nullptr, options, false,
            empty_valid );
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
            snapshot_achievement_definition(
                state, *matches[index], now );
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

sol::table get_achievement_definition(
    sol::this_state lua,
    const script_game_id &id,
    const time_point &now )
{
    return snapshot_achievement_definition(
               sol::state_view( lua ),
               resolve_achievement(
                   id,
                   "services.achievements.definition" ),
               now );
}


} // namespace cata::lua_platform::achievements_detail

#endif // CATA_ENABLE_LUA_PLATFORM
