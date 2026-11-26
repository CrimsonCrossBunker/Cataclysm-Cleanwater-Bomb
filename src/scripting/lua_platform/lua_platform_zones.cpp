#if CATA_ENABLE_LUA_PLATFORM

#include "lua_platform_zones.h"

#include <point.h>
#include <type_id.h>
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "clzones.h"
#include "coordinates.h"
#include "lua_platform_bindings_coords.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_handle.h"

#include "scripting/lua_platform/zones/zones_internal.h"

namespace cata::lua_platform
{
using namespace zones_detail;


void install_zone_api(
    sol::state &lua, sol::table &services,
    std::function<game_handle_runtime()> current_runtime_generation,
    std::function<std::size_t()> current_world_generation,
    std::function<void()> require_read,
    std::function<void()> require_write )
{
    lua.new_usertype<script_zone_token>(
        "ZoneToken", sol::no_constructor,
        "faction",
        sol::property(
    []( const script_zone_token & self ) {
        return script_game_id(
                   "faction", self.faction );
    } ),
    "type", sol::property(
    []( const script_zone_token & self ) {
        return script_game_id(
                   "zone", self.type );
    } ),
    "name", sol::property(
    []( const script_zone_token & self ) {
        return self.name;
    } ),
    "start", sol::property(
    []( const script_zone_token & self ) {
        return script_tripoint_coord::from_native(
                   coords::origin::abs,
                   coords::scale::map_square,
                   self.start.raw() );
    } ),
    "end", sol::property(
    []( const script_zone_token & self ) {
        return script_tripoint_coord::from_native(
                   coords::origin::abs,
                   coords::scale::map_square,
                   self.end.raw() );
    } ),
    "relative_start", sol::property(
        []( const script_zone_token & self )
    -> sol::optional<script_tripoint_coord> {
        if( !self.personal )
    {
        return sol::nullopt;
    }
    return script_tripoint_coord::from_native(
        coords::origin::relative,
        coords::scale::map_square,
        self.personal_start.raw() );
    } ),
    "relative_end", sol::property(
        []( const script_zone_token & self )
    -> sol::optional<script_tripoint_coord> {
        if( !self.personal )
    {
        return sol::nullopt;
    }
    return script_tripoint_coord::from_native(
        coords::origin::relative,
        coords::scale::map_square,
        self.personal_end.raw() );
    } ),
    "personal", sol::property(
    []( const script_zone_token & self ) {
        return self.personal;
    } ),
    "vehicle", sol::property(
    []( const script_zone_token & self ) {
        return self.vehicle;
    } ),
    "kind", sol::property(
    []( const script_zone_token & self ) {
        return zone_kind(
                   self.personal, self.vehicle );
    } ),
    "is_valid",
    [current_runtime_generation, current_world_generation, require_read](
        const script_zone_token & self ) {
        require_read();
        std::optional<game_handle_error> error;
        return resolve_zone(
                   self,
                   current_runtime_generation(),
                   current_world_generation(),
                   error ) != nullptr;
    },
    "status",
    [current_runtime_generation, current_world_generation, require_read](
        sol::this_state lua_state,
        const script_zone_token & self ) {
        require_read();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        if( resolve_zone(
                self,
                current_runtime_generation(),
                current_world_generation(),
                error ) == nullptr ) {
            return make_game_error_result(
                       state, *error );
        }
        sol::table value = state.create_table();
        value["faction"] =
            script_game_id(
                "faction", self.faction );
        value["type"] =
            script_game_id(
                "zone", self.type );
        value["name"] = self.name;
        value["vehicle"] = self.vehicle;
        value["kind"] =
            zone_kind(
                self.personal, self.vehicle );
        return make_game_value_result(
                   state, sol::make_object(
                       state, std::move( value ) ) );
    } );

    sol::table zones = lua.create_table();
    zones.set_function(
        "types",
        [require_read]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_zone_types(
                   lua_state, options );
    } );
    zones.set_function(
        "type",
        [require_read]( sol::this_state lua_state,
    const script_game_id & id ) {
        require_read();
        return get_zone_type(
                   lua_state, id );
    } );
    zones.set_function(
        "list",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_zones(
                   lua_state, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    zones.set_function(
        "at",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const script_tripoint_coord & position,
    const sol::optional<sol::table> &options ) {
        require_read();
        return zones_at(
                   lua_state, position, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    zones.set_function(
        "get",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
    const script_zone_token & token ) {
        require_read();
        return get_zone(
                   lua_state, token,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    zones.set_function(
        "contains",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const script_zone_token & token,
    const script_tripoint_coord & position ) {
        require_read();
        return zone_contains(
                   lua_state, token, position,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    zones.set_function(
        "create",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state,
    const sol::table & options ) {
        require_write();
        return create_zone(
                   lua_state, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    zones.set_function(
        "rename",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state,
            const script_zone_token & token,
    const std::string & name ) {
        require_write();
        return rename_zone(
                   lua_state, token, name,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    zones.set_function(
        "set_enabled",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state,
            const script_zone_token & token,
    const bool enabled ) {
        require_write();
        return set_zone_enabled(
                   lua_state, token, enabled,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    zones.set_function(
        "set_temporary_disabled",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state,
            const script_zone_token & token,
    const bool disabled ) {
        require_write();
        return set_zone_temporary_disabled(
                   lua_state, token, disabled,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    zones.set_function(
        "set_position",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state,
            const script_zone_token & token,
            const script_tripoint_coord & start,
    const script_tripoint_coord & end ) {
        require_write();
        return set_zone_position(
                   lua_state, token, start, end,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    zones.set_function(
        "remove",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state,
    const script_zone_token & token ) {
        require_write();
        return remove_zone(
                   lua_state, token,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    services["zones"] = std::move( zones );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
