#if CATA_ENABLE_LUA_PLATFORM

#include "lua_platform_hordes.h"

#include <enums.h>
extern "C" {
#include <lua.h>
}
#include <map_scale_constants.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "coordinates.h"
#include "horde_entity.h"
#include "horde_map.h"
#include "lua_platform_bindings_coords.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_handle.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "point.h"
#include "type_id.h"

#include "scripting/lua_platform/hordes/hordes_internal.h"

namespace cata::lua_platform
{
using namespace hordes_detail;

void reset_horde_tokens() noexcept
{
    std::shared_ptr<horde_token_owner> &owner =
        active_horde_token_owner();
    if( owner ) {
        owner->retire();
    }
    const std::size_t next_generation =
        !owner ||
        owner->generation() == std::numeric_limits<std::size_t>::max() ?
        initial_horde_token_owner_generation : owner->generation() + 1;
    owner = std::make_shared<horde_token_owner>( next_generation );
}

void install_horde_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    lua.new_usertype<horde_entity_token>(
        "HordeEntityToken", sol::no_constructor,
        "position",
        sol::property(
            &horde_entity_token::position ),
        "monster",
        sol::property(
            &horde_entity_token::monster ),
        "runtime_generation",
        sol::property(
            &horde_entity_token::runtime_generation ),
        "world_generation",
        sol::property(
            &horde_entity_token::world_generation ),
        "owner_generation",
        sol::property(
            &horde_entity_token::owner_generation ),
        "identity_generation",
        sol::property(
            &horde_entity_token::identity_generation ),
        "is_valid",
        [current_runtime_generation,
         current_world_generation,
         require_read](
    const horde_entity_token & token ) {
        require_read();
        std::optional<game_handle_error> error;
        return resolve_entity_token(
                   token,
                   current_runtime_generation(),
                   current_world_generation(),
                   error ).has_value();
    },
    sol::meta_function::to_string,
    &horde_entity_token::to_string,
    sol::meta_function::equal_to,
    []( const horde_entity_token & lhs,
        const horde_entity_token & rhs ) {
        return lhs == rhs;
    } );
    lua.new_usertype<legacy_horde_token>(
        "LegacyHordeToken", sol::no_constructor,
        "position",
        sol::property(
            &legacy_horde_token::position ),
        "group",
        sol::property(
            &legacy_horde_token::group ),
        "runtime_generation",
        sol::property(
            &legacy_horde_token::runtime_generation ),
        "world_generation",
        sol::property(
            &legacy_horde_token::world_generation ),
        "owner_generation",
        sol::property(
            &legacy_horde_token::owner_generation ),
        "identity_generation",
        sol::property(
            &legacy_horde_token::identity_generation ),
        "is_valid",
        [current_runtime_generation,
         current_world_generation,
         require_read](
    const legacy_horde_token & token ) {
        require_read();
        std::optional<game_handle_error> error;
        return resolve_legacy_token(
                   token,
                   current_runtime_generation(),
                   current_world_generation(),
                   error ) != nullptr;
    },
    sol::meta_function::to_string,
    &legacy_horde_token::to_string,
    sol::meta_function::equal_to,
    []( const legacy_horde_token & lhs,
        const legacy_horde_token & rhs ) {
        return lhs == rhs;
    } );

    sol::table hordes = lua.create_table();
    hordes.set_function(
        "limits",
    [require_read]( sol::this_state lua_state ) {
        require_read();
        return horde_limits( lua_state );
    } );
    hordes.set_function(
        "definitions",
        [require_read](
            sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_group_definitions(
                   lua_state, options );
    } );
    hordes.set_function(
        "definition",
        [require_read](
            sol::this_state lua_state,
            const script_game_id & id,
    const sol::optional<sol::table> &options ) {
        require_read();
        return get_group_definition(
                   lua_state, id, options );
    } );
    hordes.set_function(
        "monsters",
        [require_read](
            sol::this_state lua_state,
            const script_game_id & id,
            const sol::optional<bool> &recursive,
    const sol::optional<sol::table> &options ) {
        require_read();
        return group_monsters(
                   lua_state, id,
                   recursive.value_or( false ),
                   options );
    } );
    hordes.set_function(
        "contains",
        [require_read](
            const script_game_id & group,
    const script_game_id & monster ) {
        require_read();
        return group_contains(
                   group, monster );
    } );
    hordes.set_function(
        "entities",
        [current_runtime_generation,
         current_world_generation,
         require_read](
            sol::this_state lua_state,
            const script_tripoint_coord & center,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_entities(
                   lua_state, center, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    hordes.set_function(
        "entity",
        [current_runtime_generation,
         current_world_generation,
         require_read](
            sol::this_state lua_state,
    const horde_entity_token & token ) {
        require_read();
        return get_entity(
                   lua_state, token,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    hordes.set_function(
        "legacy_groups",
        [current_runtime_generation,
         current_world_generation,
         require_read](
            sol::this_state lua_state,
            const script_tripoint_coord & center,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_legacy_groups(
                   lua_state, center, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    hordes.set_function(
        "legacy_group",
        [current_runtime_generation,
         current_world_generation,
         require_read](
            sol::this_state lua_state,
    const legacy_horde_token & token ) {
        require_read();
        return get_legacy_group(
                   lua_state, token,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    hordes.set_function(
        "summary",
        [require_read](
            sol::this_state lua_state,
    const script_tripoint_coord & position ) {
        require_read();
        return horde_summary(
                   lua_state, position );
    } );
    hordes.set_function(
        "spawn_entity",
        [current_runtime_generation,
         current_world_generation,
         require_write](
            sol::this_state lua_state,
            const script_tripoint_coord & position,
    const script_game_id & monster ) {
        require_write();
        return spawn_entity(
                   lua_state, position, monster,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    hordes.set_function(
        "alert_entity",
        [current_runtime_generation,
         current_world_generation,
         require_write](
            sol::this_state lua_state,
            const horde_entity_token & token,
            const script_tripoint_coord & destination,
    const int intensity ) {
        require_write();
        return alert_entity(
                   lua_state, token,
                   destination, intensity,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    hordes.set_function(
        "broadcast_signal",
        [require_write](
            sol::this_state lua_state,
            const script_tripoint_coord & center,
    const sol::object & signal_power ) {
        require_write();
        return broadcast_signal(
                   lua_state, center, signal_power );
    } );
    hordes.set_function(
        "remove_entity",
        [current_runtime_generation,
         current_world_generation,
         require_write](
            sol::this_state lua_state,
    const horde_entity_token & token ) {
        require_write();
        return remove_entity(
                   lua_state, token,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    hordes.set_function(
        "spawn_legacy_group",
        [current_runtime_generation,
         current_world_generation,
         require_write](
            sol::this_state lua_state,
    const sol::table & options ) {
        require_write();
        return spawn_legacy_group(
                   lua_state, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    hordes.set_function(
        "update_legacy_group",
        [current_runtime_generation,
         current_world_generation,
         require_write](
            sol::this_state lua_state,
            const legacy_horde_token & token,
    const sol::table & options ) {
        require_write();
        return update_legacy_group(
                   lua_state, token, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    hordes.set_function(
        "remove_legacy_group",
        [current_runtime_generation,
         current_world_generation,
         require_write](
            sol::this_state lua_state,
    const legacy_horde_token & token ) {
        require_write();
        return remove_legacy_group(
                   lua_state, token,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    services["hordes"] = std::move( hordes );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
