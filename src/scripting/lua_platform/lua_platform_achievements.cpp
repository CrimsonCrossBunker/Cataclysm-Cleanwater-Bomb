#if CATA_ENABLE_LUA_PLATFORM

#include "lua_platform_achievements.h"

extern "C" {
#include <lua.h>
}
#include <translation.h>
#include <type_id.h>
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "achievement.h"
#include "calendar.h"
#include "enum_conversions.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_handle.h"

#include "scripting/lua_platform/achievements/achievements_internal.h"
#include "game.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform
{

using namespace achievements_detail;

namespace
{
std::unordered_set<achievement_id>
valid_achievement_ids()
{
    std::unordered_set<achievement_id> result;
    for( const achievement *entry :
         ( *g->runtime().achievements() ).
         valid_achievements() ) {
        if( entry != nullptr ) {
            result.insert( entry->id );
        }
    }
    return result;
}

sol::table snapshot_achievement_state(
    sol::state_view lua,
    const achievement &entry,
    const std::unordered_set <
    achievement_id > &valid_ids )
{
    achievements_tracker &tracker =
        ( *g->runtime().achievements() );
    sol::table result =
        snapshot_achievement_definition(
            lua, entry, calendar::now( tracker.world() ) );
    const bool valid =
        valid_ids.count( entry.id ) != 0;
    const achievement_completion completion =
        tracker.is_completed(
            entry.id );
    result["valid"] = valid;
    result["completion"] =
        io::enum_to_string(
            completion );
    result["pending"] =
        completion ==
        achievement_completion::pending;
    result["completed"] =
        completion ==
        achievement_completion::completed;
    result["failed"] =
        completion ==
        achievement_completion::failed;
    result["hidden"] =
        tracker.is_hidden( &entry );
    if( valid ) {
        result["ui_text"] =
            tracker.ui_text_for(
                &entry );
    } else {
        result["ui_text"] =
            sol::nil;
    }
    return result;
}

sol::table list_achievement_states(
    sol::this_state lua,
    const sol::optional<sol::table> &requested )
{
    const achievement_list_options options =
        read_list_options(
            requested,
            "services.achievements.list" );
    const std::unordered_set <
    achievement_id > valid_ids =
        valid_achievement_ids();
    const std::vector <
    const achievement * > matches =
        matching_achievements(
            options, true,
            valid_ids );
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
            snapshot_achievement_state(
                state, *matches[index],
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
    value["enabled"] =
        ( *g->runtime().achievements() ).
        is_enabled();
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   std::move( value ) ) );
}

sol::table get_achievement_state(
    sol::this_state lua,
    const script_game_id &id )
{
    const achievement &entry =
        resolve_achievement(
            id,
            "services.achievements.get" );
    const std::unordered_set <
    achievement_id > valid_ids =
        valid_achievement_ids();
    sol::state_view state( lua );
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   snapshot_achievement_state(
                       state, entry,
                       valid_ids ) ) );
}

sol::table set_achievements_enabled(
    sol::this_state lua,
    const bool enabled )
{
    achievements_tracker &tracker =
        ( *g->runtime().achievements() );
    const bool before =
        tracker.is_enabled();
    tracker.set_enabled( enabled );
    sol::state_view state( lua );
    sol::table value =
        state.create_table();
    value["before"] = before;
    value["after"] =
        tracker.is_enabled();
    value["changed"] =
        before !=
        tracker.is_enabled();
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   std::move( value ) ) );
}

achievement_completion read_completion(
    const std::string &completion,
    const std::string &api_name )
{
    if( completion == "completed" ) {
        return achievement_completion::completed;
    }
    if( completion == "failed" ) {
        return achievement_completion::failed;
    }
    throw std::invalid_argument(
        api_name +
        " completion must be completed or failed" );
}

sol::table report_manual_achievement(
    sol::this_state lua,
    const script_game_id &id,
    const std::string &requested_completion )
{
    const achievement &entry =
        resolve_achievement(
            id,
            "services.achievements.report" );
    const achievement_completion completion =
        read_completion(
            requested_completion,
            "services.achievements.report" );
    sol::state_view state( lua );
    if( !entry.is_manually_given() ) {
        return make_game_error_result(
        state, {
            "not_manual",
            "Only manually-given achievements can be reported by Lua"
        } );
    }
    const std::unordered_set <
    achievement_id > valid_ids =
        valid_achievement_ids();
    if( !valid_ids.count(
            entry.id ) ) {
        return make_game_error_result(
        state, {
            "not_active",
            "The achievement was not present when this game started"
        } );
    }
    achievements_tracker &tracker =
        ( *g->runtime().achievements() );
    if( tracker.is_completed(
            entry.id ) !=
        achievement_completion::pending ) {
        return make_game_error_result(
        state, {
            "not_pending",
            "The achievement is no longer pending"
        } );
    }
    if( !tracker.report_manual_achievement(
            entry, completion ) ) {
        return make_game_error_result(
        state, {
            "report_failed",
            "The achievement tracker rejected the requested completion"
        } );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   snapshot_achievement_state(
                       state, entry,
                       valid_ids ) ) );
}

sol::table reset_manual_achievement(
    sol::this_state lua,
    const script_game_id &id )
{
    const achievement &entry =
        resolve_achievement(
            id,
            "services.achievements.reset" );
    sol::state_view state( lua );
    if( !entry.is_manually_given() ) {
        return make_game_error_result(
        state, {
            "not_manual",
            "Only manually-given achievements can be reset by Lua"
        } );
    }
    const achievement_completion before =
        ( *g->runtime().achievements() ).
        is_completed(
            entry.id );
    if( !( *g->runtime().achievements() ).
        reset_manual_achievement(
            entry ) ) {
        return make_game_error_result(
        state, {
            "reset_failed",
            "The achievement is not active in this game"
        } );
    }
    const std::unordered_set <
    achievement_id > valid_ids =
        valid_achievement_ids();
    sol::table value =
        state.create_table();
    value["before"] =
        io::enum_to_string(
            before );
    value["after"] =
        io::enum_to_string(
            ( *g->runtime().achievements() ).
            is_completed(
                entry.id ) );
    value["changed"] =
        before !=
        ( *g->runtime().achievements() ).
        is_completed(
            entry.id );
    value["achievement"] =
        snapshot_achievement_state(
            state, entry,
            valid_ids );
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   std::move( value ) ) );
}

} // namespace

void install_achievement_api(
    sol::table &services,
    std::function<void()> require_read,
    std::function<void()> require_write,
    std::function<time_point()> current_time )
{
    sol::state_view lua(
        services.lua_state() );
    sol::table achievements =
        lua.create_table();
    achievements.set_function(
        "definitions",
        [require_read, current_time]( sol::this_state state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_achievement_definitions(
                   state, options, current_time ? current_time() : calendar::turn_zero );
    } );
    achievements.set_function(
        "definition",
        [require_read, current_time]( sol::this_state state,
    const script_game_id & id ) {
        require_read();
        return get_achievement_definition(
                   state, id, current_time ? current_time() : calendar::turn_zero );
    } );
    achievements.set_function(
        "list",
        [require_read]( sol::this_state state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_achievement_states(
                   state, options );
    } );
    achievements.set_function(
        "get",
        [require_read]( sol::this_state state,
    const script_game_id & id ) {
        require_read();
        return get_achievement_state(
                   state, id );
    } );
    achievements.set_function(
        "set_enabled",
        [require_write]( sol::this_state state,
    const bool enabled ) {
        require_write();
        return set_achievements_enabled(
                   state, enabled );
    } );
    achievements.set_function(
        "report",
        [require_write]( sol::this_state state,
                         const script_game_id & id,
    const std::string & completion ) {
        require_write();
        return report_manual_achievement(
                   state, id,
                   completion );
    } );
    achievements.set_function(
        "reset",
        [require_write]( sol::this_state state,
    const script_game_id & id ) {
        require_write();
        return reset_manual_achievement(
                   state, id );
    } );
    services["achievements"] =
        std::move( achievements );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
