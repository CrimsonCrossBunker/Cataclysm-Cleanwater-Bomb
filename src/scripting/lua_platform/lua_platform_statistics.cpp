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

namespace cata::lua_platform
{
using namespace statistics_detail;

namespace
{
sol::table snapshot_transformation_definition(
    sol::state_view lua,
    const event_transformation &entry )
{
    sol::table result =
        lua.create_table();
    result["id"] =
        script_game_id(
            "event_transformation",
            entry.id.str() );
    result["monotonicity"] =
        monotonicity_name(
            entry.monotonicity() );
    result["loaded"] =
        entry.was_loaded;
    result["sources"] =
        snapshot_sources(
            lua, entry.src );

    const event_fields_type fields =
        entry.fields();
    std::vector<std::pair<
    std::string, cata_variant_type>>
                                  ordered_fields(
                                      fields.begin(), fields.end() );
    std::sort(
        ordered_fields.begin(),
        ordered_fields.end(),
        []( const auto & lhs,
    const auto & rhs ) {
        return lhs.first <
               rhs.first;
    } );
    const std::size_t returned =
        std::min<std::size_t>(
            ordered_fields.size(),
            maximum_nested_values );
    sol::table field_items =
        lua.create_table(
            static_cast<int>(
                returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        sol::table field =
            lua.create_table();
        field["name"] =
            ordered_fields[index].first;
        field["type"] =
            io::enum_to_string(
                ordered_fields[index].
                second );
        field_items[index + 1] =
            std::move( field );
    }
    sol::table field_page =
        lua.create_table();
    field_page["items"] =
        std::move( field_items );
    field_page["total"] =
        ordered_fields.size();
    field_page["returned"] =
        returned;
    field_page["truncated"] =
        returned <
        ordered_fields.size();
    result["fields"] =
        std::move( field_page );
    return result;
}

std::vector<const event_transformation *>
matching_transformations(
    const std::string &requested_query )
{
    const std::string query =
        lowercase_ascii(
            requested_query );
    std::vector <
    const event_transformation * > result;
    for( const event_transformation &entry :
         event_transformation::get_all() ) {
        if( query.empty() ||
            lowercase_ascii(
                entry.id.str() ).find(
                query ) !=
            std::string::npos ) {
            result.push_back( &entry );
        }
    }
    std::sort(
        result.begin(), result.end(),
        []( const event_transformation * lhs,
    const event_transformation * rhs ) {
        return lhs->id.str() <
               rhs->id.str();
    } );
    return result;
}

void require_transformation_id(
    const script_game_id &id,
    const std::string &api_name )
{
    if( id.kind() !=
        "event_transformation" ||
        !id.is_valid() ) {
        throw std::invalid_argument(
            api_name +
            " requires a valid GameId<event_transformation>" );
    }
}

const event_transformation &
resolve_transformation(
    const script_game_id &id,
    const std::string &api_name )
{
    require_transformation_id(
        id, api_name );
    return string_id <
           event_transformation > (
               id.value() ).obj();
}

sol::table list_transformations(
    sol::this_state lua,
    const sol::optional<sol::table> &requested )
{
    const page_options options =
        read_page_options(
            requested,
            "services.statistics.transformations" );
    const std::vector <
    const event_transformation * > matches =
        matching_transformations(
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
            snapshot_transformation_definition(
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

std::string event_partition_key(
    const event_multiset::summaries_type::
    value_type &entry )
{
    std::string result;
    for( const auto &field :
         entry.first ) {
        result += field.first;
        result += '\x1f';
        result +=
            io::enum_to_string(
                field.second.type() );
        result += '\x1f';
        result +=
            field.second.get_string();
        result += '\x1e';
    }
    return result;
}

sol::table snapshot_event_partition(
    sol::state_view lua,
    const event_multiset::summaries_type::
    value_type &entry )
{
    sol::table result =
        lua.create_table();
    result["count"] =
        entry.second.count;
    result["first"] =
        script_time_point::from_native(
            entry.second.first );
    result["last"] =
        script_time_point::from_native(
            entry.second.last );
    sol::table data =
        lua.create_table();
    for( const auto &field :
         entry.first ) {
        data[field.first] =
            snapshot_variant(
                lua, field.second );
    }
    result["data"] =
        std::move( data );
    return result;
}

sol::table snapshot_event_multiset(
    sol::state_view lua,
    const event_multiset &events,
    const page_options &options )
{
    using summary_entry =
        event_multiset::summaries_type::
        value_type;
    std::vector<const summary_entry *>
    partitions;
    partitions.reserve(
        events.counts().size() );
    for( const summary_entry &entry :
         events.counts() ) {
        partitions.push_back( &entry );
    }
    std::sort(
        partitions.begin(),
        partitions.end(),
        []( const summary_entry * lhs,
    const summary_entry * rhs ) {
        return event_partition_key(
                   *lhs ) <
               event_partition_key(
                   *rhs );
    } );
    const std::size_t first =
        std::min<std::size_t>(
            options.offset,
            partitions.size() );
    const std::size_t last =
        std::min<std::size_t>(
            first + options.limit,
            partitions.size() );
    sol::table items =
        lua.create_table(
            static_cast<int>(
                last - first ), 0 );
    for( std::size_t index = first;
         index < last; ++index ) {
        items[index - first + 1] =
            snapshot_event_partition(
                lua, *partitions[index] );
    }
    sol::table result =
        lua.create_table();
    result["items"] =
        std::move( items );
    result["offset"] =
        options.offset;
    result["limit"] =
        options.limit;
    result["total"] =
        partitions.size();
    result["returned"] =
        last - first;
    result["has_more"] =
        last < partitions.size();
    result["event_count"] =
        events.count();
    return result;
}

sol::table get_transformation(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const sol::optional<sol::table> &requested )
{
    const event_transformation &entry =
        resolve_transformation(
            id,
            "services.statistics.transformation" );
    const page_options options =
        read_page_options(
            requested,
            "services.statistics.transformation" );
    sol::state_view state( lua );
    if( world == nullptr || world->stats() == nullptr ) {
        return make_game_error_result(
        state, { "unavailable", "Statistics require an active world" } );
    }
    event_multiset events =
        world->stats()->get_events(
            entry.id );
    sol::table value =
        snapshot_transformation_definition(
            state, entry );
    value["events"] =
        snapshot_event_multiset(
            state, events,
            options );
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   std::move( value ) ) );
}

event_type resolve_event_type(
    const std::string &name,
    const std::string &api_name )
{
    if( !io::enum_is_valid <
        event_type > ( name ) ) {
        throw std::invalid_argument(
            api_name +
        " received an unknown native event type" );
    }
    return io::string_to_enum <
           event_type > ( name );
}

sol::table snapshot_event_type(
    sol::state_view lua,
    const ccb::sim::WorldRuntime *world,
    const event_type type )
{
    sol::table result =
        lua.create_table();
    result["name"] =
        io::enum_to_string(
            type );
    const cata::event::fields_type fields =
        cata::event::get_fields(
            type );
    std::vector<std::pair<
    std::string, cata_variant_type>>
                                  ordered_fields(
                                      fields.begin(), fields.end() );
    std::sort(
        ordered_fields.begin(),
        ordered_fields.end(),
        []( const auto & lhs,
    const auto & rhs ) {
        return lhs.first <
               rhs.first;
    } );
    sol::table field_items =
        lua.create_table(
            static_cast<int>(
                ordered_fields.size() ), 0 );
    for( std::size_t index = 0;
         index < ordered_fields.size();
         ++index ) {
        sol::table field =
            lua.create_table();
        field["name"] =
            ordered_fields[index].first;
        field["type"] =
            io::enum_to_string(
                ordered_fields[index].
                second );
        field_items[index + 1] =
            std::move( field );
    }
    result["fields"] =
        std::move( field_items );
    result["count"] =
        world != nullptr && world->stats() != nullptr ?
        world->stats()->get_events( type ).count() : 0;
    return result;
}

sol::table list_event_types(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const sol::optional<sol::table> &requested )
{
    const page_options options =
        read_page_options(
            requested,
            "services.statistics.event_types" );
    const std::string query =
        lowercase_ascii(
            options.query );
    std::vector<event_type> matches;
    for( int raw = 0;
         raw < static_cast<int>(
             event_type::
             num_event_types );
         ++raw ) {
        const event_type type =
            static_cast<event_type>(
                raw );
        if( query.empty() ||
            lowercase_ascii(
                io::enum_to_string(
                    type ) ).find(
                query ) !=
            std::string::npos ) {
            matches.push_back( type );
        }
    }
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
            snapshot_event_type(
                state, world, matches[index] );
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

sol::table get_event_history(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const std::string &name,
    const sol::optional<sol::table> &requested )
{
    const event_type type =
        resolve_event_type(
            name,
            "services.statistics.event" );
    const page_options options =
        read_page_options(
            requested,
            "services.statistics.event" );
    if( !options.query.empty() ) {
        throw std::invalid_argument(
            "services.statistics.event does not accept option 'query'" );
    }
    sol::state_view state( lua );
    if( world == nullptr || world->stats() == nullptr ) {
        return make_game_error_result(
        state, { "unavailable", "Statistics require an active world" } );
    }
    sol::table value =
        snapshot_event_type(
            state, world, type );
    value["events"] =
        snapshot_event_multiset(
            state,
            world->stats()->get_events(
                type ),
            options );
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   std::move( value ) ) );
}

std::unordered_set<string_id<score>>
valid_score_ids( const ccb::sim::WorldRuntime *world )
{
    std::unordered_set <
    string_id<score >> result;
    if( world == nullptr || world->stats() == nullptr ) {
        return result;
    }
    for( const score *entry :
         world->stats()->valid_scores() ) {
        if( entry != nullptr ) {
            result.insert( entry->id );
        }
    }
    return result;
}

sol::table snapshot_score(
    sol::state_view lua,
    const ccb::sim::WorldRuntime *world,
    const score &entry,
    const std::unordered_set <
    string_id<score >> &valid_ids )
{
    sol::table result =
        lua.create_table();
    result["id"] =
        script_game_id(
            "score", entry.id.str() );
    result["description"] =
        entry.description(
            *world->stats() );
    result["value"] =
        snapshot_variant(
            lua, entry.value(
                *world->stats() ) );
    result["valid"] =
        valid_ids.count(
            entry.id ) != 0;
    result["loaded"] =
        entry.was_loaded;
    result["sources"] =
        snapshot_sources(
            lua, entry.src );
    return result;
}

std::vector<const score *> matching_scores(
    const std::string &requested_query )
{
    const std::string query =
        lowercase_ascii(
            requested_query );
    std::vector<const score *> result;
    for( const score &entry :
         score::get_all() ) {
        if( query.empty() ||
            lowercase_ascii(
                entry.id.str() ).find(
                query ) !=
            std::string::npos ) {
            result.push_back( &entry );
        }
    }
    std::sort(
        result.begin(), result.end(),
        []( const score * lhs,
    const score * rhs ) {
        return lhs->id.str() <
               rhs->id.str();
    } );
    return result;
}

sol::table list_scores(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const sol::optional<sol::table> &requested )
{
    const page_options options =
        read_page_options(
            requested,
            "services.statistics.scores" );
    sol::state_view state( lua );
    if( world == nullptr || world->stats() == nullptr ) {
        return make_game_error_result(
        state, { "unavailable", "Statistics require an active world" } );
    }
    const std::vector <
    const score * > matches =
        matching_scores(
            options.query );
    const std::size_t first =
        std::min<std::size_t>(
            options.offset,
            matches.size() );
    const std::size_t last =
        std::min<std::size_t>(
            first + options.limit,
            matches.size() );
    const std::unordered_set <
    string_id<score >> valid_ids =
                        valid_score_ids( world );
    sol::table items =
        state.create_table(
            static_cast<int>(
                last - first ), 0 );
    for( std::size_t index = first;
         index < last; ++index ) {
        items[index - first + 1] =
            snapshot_score(
                state, world, *matches[index],
                valid_ids );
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

sol::table get_score(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id )
{
    if( id.kind() != "score" ||
        !id.is_valid() ) {
        throw std::invalid_argument(
            "services.statistics.score requires a valid GameId<score>" );
    }
    sol::state_view state( lua );
    if( world == nullptr || world->stats() == nullptr ) {
        return make_game_error_result(
        state, { "unavailable", "Statistics require an active world" } );
    }
    const score &entry =
        string_id<score>(
            id.value() ).obj();
    const std::unordered_set <
    string_id<score >> valid_ids =
                        valid_score_ids( world );
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   snapshot_score(
                       state, world, entry,
                       valid_ids ) ) );
}

} // namespace

void install_statistics_api(
    sol::table &services,
    std::function<void()> require_read,
    std::function<ccb::sim::WorldRuntime *()> world_runtime )
{
    sol::state_view lua(
        services.lua_state() );
    sol::table statistics =
        lua.create_table();
    statistics.set_function(
        "definitions",
        [require_read]( sol::this_state state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_statistic_definitions(
                   state, options );
    } );
    statistics.set_function(
        "definition",
        [require_read]( sol::this_state state,
    const script_game_id & id ) {
        require_read();
        return get_statistic_definition(
                   state, id );
    } );
    statistics.set_function(
        "values",
        [require_read, world_runtime]( sol::this_state state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_statistic_values(
                   state, world_runtime ? world_runtime() : nullptr, options );
    } );
    statistics.set_function(
        "value",
        [require_read, world_runtime]( sol::this_state state,
    const script_game_id & id ) {
        require_read();
        return get_statistic_value(
                   state, world_runtime ? world_runtime() : nullptr, id );
    } );
    statistics.set_function(
        "transformations",
        [require_read]( sol::this_state state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_transformations(
                   state, options );
    } );
    statistics.set_function(
        "transformation",
        [require_read, world_runtime]( sol::this_state state,
                         const script_game_id & id,
    const sol::optional<sol::table> &options ) {
        require_read();
        return get_transformation(
                   state, world_runtime ? world_runtime() : nullptr, id, options );
    } );
    statistics.set_function(
        "event_types",
        [require_read, world_runtime]( sol::this_state state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_event_types(
                   state, world_runtime ? world_runtime() : nullptr, options );
    } );
    statistics.set_function(
        "event",
        [require_read, world_runtime]( sol::this_state state,
                         const std::string & name,
    const sol::optional<sol::table> &options ) {
        require_read();
        return get_event_history(
                   state, world_runtime ? world_runtime() : nullptr, name, options );
    } );
    statistics.set_function(
        "scores",
        [require_read, world_runtime]( sol::this_state state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_scores(
                   state, world_runtime ? world_runtime() : nullptr, options );
    } );
    statistics.set_function(
        "score",
        [require_read, world_runtime]( sol::this_state state,
    const script_game_id & id ) {
        require_read();
        return get_score(
                   state, world_runtime ? world_runtime() : nullptr, id );
    } );
    services["statistics"] =
        std::move( statistics );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
