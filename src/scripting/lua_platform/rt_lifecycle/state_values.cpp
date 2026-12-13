#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "sim/world/world_runtime.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_values.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/safe_reference.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_character_tasks.h"
#include "scripting/lua_platform/lua_platform_hordes.h"
#include "scripting/lua_platform/lua_platform_overmap.h"
#include "scripting/lua_platform/lua_platform_trade.h"
#include "scripting/lua_platform/lua_platform_world.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/systems/path_info.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_state.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster_uid.h"
#include "domains/vehicles/vehicle_uid.h"
#include <cctype>
#include <cstddef>
#include <exception>
#include <functional>
#include <iterator>
#include <memory>
#include <system_error>
#include <unordered_map>
#include "scripting/lua_platform/lua_platform_sol.h"
#include "scripting/lua_platform/rt_lifecycle/rt_lifecycle_internal.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform::rt_lifecycle_detail
{
std::map<std::string, persistent_scope_record> orphan_character_records;
std::map<std::string, persistent_scope_record> orphan_world_records;
std::map<std::string, persistent_scope_record> &orphan_records(
    const std::string &scope )
{
    return scope == "character" ? orphan_character_records :
           orphan_world_records;
}

std::string_view persistent_task_participant_kind_name(
    const persistent_task_participant_kind kind )
{
    switch( kind ) {
        case persistent_task_participant_kind::character:
            return "character";
        case persistent_task_participant_kind::item:
            return "item";
        case persistent_task_participant_kind::monster:
            return "monster";
        case persistent_task_participant_kind::vehicle:
            return "vehicle";
    }
    return "";
}

std::optional<persistent_task_participant_kind> persistent_task_participant_kind_from_string(
    const std::string_view value )
{
    if( value == "character" ) {
        return persistent_task_participant_kind::character;
    }
    if( value == "item" ) {
        return persistent_task_participant_kind::item;
    }
    if( value == "monster" ) {
        return persistent_task_participant_kind::monster;
    }
    if( value == "vehicle" ) {
        return persistent_task_participant_kind::vehicle;
    }
    return std::nullopt;
}

bool valid_persistent_task_participant_role( const std::string_view role )
{
    if( role.empty() || role.size() > 32 ||
        !( std::isalpha( static_cast<unsigned char>( role.front() ) ) ||
           role.front() == '_' ) ) {
        return false;
    }
    return std::all_of( role.begin() + 1, role.end(), []( const char entry ) {
        return std::isalnum( static_cast<unsigned char>( entry ) ) || entry == '_';
    } );
}

std::int64_t nonnegative_turn_difference( const std::int64_t later,
        const std::int64_t earlier )
{
    if( earlier > later ) {
        return 0;
    }
    if( earlier < 0 && later > std::numeric_limits<std::int64_t>::max() + earlier ) {
        return std::numeric_limits<std::int64_t>::max();
    }
    return later - earlier;
}

persistent_value persistent_from_lua( const sol::object &value,
                                      const std::string &api_name,
                                      const bool allow_nested_maps )
{
    return script_persistent_value_from_lua(
               value, api_name, persistent_state_max_string_bytes, allow_nested_maps );
}

sol::object get_persistent_value( const persistent_state &store,
                                  sol::this_state lua,
                                  const std::string &key,
                                  const sol::optional<sol::object> &fallback )
{
    const auto found = store.find( key );
    if( found == store.end() ) {
        if( fallback && fallback->get_type() != sol::type::nil ) {
            static_cast<void>( persistent_from_lua( *fallback, "state.get fallback" ) );
        }
        return fallback.value_or( sol::make_object( lua, sol::lua_nil ) );
    }
    // Lua allocations can run finalizers that replace or erase the stored value.
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const persistent_value snapshot = found->second;
    return script_persistent_value_to_lua( lua, snapshot );
}

sol::table persistent_table( sol::state &lua, const persistent_state &values )
{
    sol::table result = lua.create_table();
    for( const auto &[key, value] : values ) {
        const std::string persistent_key = key;
        result[persistent_key] = script_persistent_value_to_lua(
                                     sol::state_view( lua.lua_state() ), value );
    }
    return result;
}

persistent_state persistent_table_from_lua( const sol::table &table,
        const std::string &api_name, const bool allow_nested_maps )
{
    persistent_state result;
    for( const auto &entry : table ) {
        const sol::object key = entry.first;
        if( !key.is<std::string>() ) {
            throw std::runtime_error( api_name + " payload keys must be strings" );
        }
        const std::string key_string = key.as<std::string>();
        cata::lua_platform::assign_persistent_value(
            result, key_string,
            persistent_from_lua( entry.second, api_name, allow_nested_maps ) );
    }
    return result;
}

persistent_state persistent_table_from_lua( const sol::optional<sol::table> &table,
        const std::string &api_name, const bool allow_nested_maps )
{
    return table ? persistent_table_from_lua( *table, api_name, allow_nested_maps ) : persistent_state{};
}

void write_typed_values( JsonOut &json, const persistent_state &values )
{
    std::vector<std::string> keys;
    keys.reserve( values.size() );
    for( const auto &[key, value] : values ) {
        static_cast<void>( value );
        keys.push_back( key );
    }
    std::sort( keys.begin(), keys.end() );
    json.start_object();
    for( const std::string &key : keys ) {
        json.member( key );
        json.start_object();
        detail::write_persistent_value( json, values.at( key ) );
        json.end_object();
    }
    json.end_object();
}

persistent_state read_typed_values( const JsonObject &values )
{
    persistent_state result;
    for( const JsonMember member : values ) {
        const std::string key = member.name();
        const JsonObject entry = member.get_object();
        assign_persistent_value( result, key, detail::read_persistent_value( entry ) );
    }
    values.allow_omitted_members();
    return result;
}

Character &state_character( runtime &owner )
{
    if( !owner.callback_character ) {
        if( owner.world_runtime == nullptr || owner.world_runtime->primary_avatar() == nullptr ) {
            throw std::runtime_error( "state.character requires an active world runtime" );
        }
        return owner.world_runtime->u();
    }
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character( *owner.callback_character, owner.handle_runtime(),
        detail::runtime_world_generation_storage(), error );
    if( !character ) {
        throw std::runtime_error( "state.character has no live callback character" );
    }
    return *character;
}

bool task_belongs_to_callback( runtime &owner, const persistent_task &task )
{
    if( task.owner != "character" ) {
        return true;
    }
    const auto identity = task.state_character_id ? task.state_character_id : task.actor_character_id;
    return !identity || *identity == state_character( owner ).getID();
}

persistent_state &state_values( runtime &owner, persistent_state runtime::*member )
{
    return member == &runtime::character_state ?
           state_character( owner ).identity().lua_character_state.for_mod( owner.mod_id ) : owner.*member;
}

} // namespace cata::lua_platform::rt_lifecycle_detail

namespace cata::lua_platform
{
using namespace rt_lifecycle_detail;

bool detail::migrate_task_payload( runtime &owner, persistent_task &task,
                                   std::string &error )
{
    // Metadata/result conversion can also allocate Lua objects and run GC.
    // Keep the task container stable for the entire migration transaction.
    restore_on_out_of_scope restore_task_migration_active( owner.task_migration_active );
    owner.task_migration_active = true;
    const auto handler = owner.handlers.find( task.handler_id );
    if( handler == owner.handlers.end() ) {
        error = "missing handler '" + task.handler_id + "'";
        return false;
    }
    const int target_version = handler->second.payload_version;
    persistent_task candidate = task;
    std::set<int> visited;
    while( candidate.payload_version != target_version ) {
        if( !visited.insert( candidate.payload_version ).second ) {
            error = "payload migration cycle at version " +
                    std::to_string( candidate.payload_version );
            return false;
        }
        const auto by_handler = owner.task_migrations.find( task.handler_id );
        if( by_handler == owner.task_migrations.end() ) {
            error = "no payload migration registered from version " +
                    std::to_string( candidate.payload_version );
            return false;
        }
        const auto transition = by_handler->second.find( candidate.payload_version );
        if( transition == by_handler->second.end() ) {
            error = "no payload migration registered from version " +
                    std::to_string( candidate.payload_version );
            return false;
        }

        sol::table metadata = owner.lua->create_table();
        metadata["task_id"] = static_cast<std::int64_t>( candidate.id );
        metadata["handler_id"] = candidate.handler_id;
        metadata["owner"] = candidate.owner;
        metadata["interval_turns"] = candidate.interval_turns;
        metadata["from_version"] = candidate.payload_version;
        metadata["to_version"] = transition->second.target_version;
        sol::protected_function callback = transition->second.callback;
        const sol::protected_function_result result = callback(
                persistent_table( *owner.lua, candidate.payload ), metadata );
        if( !result.valid() ) {
            const sol::error callback_error = result;
            error = callback_error.what();
            return false;
        }
        if( result.return_count() == 0 || result.get_type() != sol::type::table ) {
            error = "payload migration must return a state table";
            return false;
        }
        try {
            candidate.payload = persistent_table_from_lua(
                                    result.get<sol::table>(), "runtime.migrate_task_payload" );
        } catch( const std::exception &exception ) {
            error = exception.what();
            return false;
        }
        candidate.payload_version = transition->second.target_version;
    }
    task = std::move( candidate );
    error.clear();
    return true;
}

void detail::clear_orphan_runtime_records()
{
    orphan_character_records.clear();
    orphan_world_records.clear();
}

detail::callback_scope::callback_scope( runtime &owner, Character *character ) :
    callback_scope( owner )
{
    // Actorless native callbacks inherit their enclosing/lifecycle context.
    // An explicitly bound actor that later expires remains bound and must fail.
    if( character ) {
        owner_.callback_character = platform_creature_handle( owner, *character );
    }
}

detail::callback_scope::callback_scope( runtime &owner, const game_handle &character ) :
    callback_scope( owner )
{
    owner_.callback_character = character;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
