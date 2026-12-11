#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_vehicles.h"

#include "domains/creatures/creature.h"
#include "domains/items/item_uid.h"
#include "domains/map/point.h"
#include "domains/map/tileray.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/map/line.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/npc/npctalk.h"
#include "domains/npc/npctrade.h"
#include "domains/combat/teleport.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_price.h"

enum class veh_spawn_status : int;

#include "scripting/lua_platform/vehicles/vehicles_internal.h"

namespace cata::lua_platform
{
using namespace vehicles_detail;

namespace
{

void install_vehicle_query_api(
    sol::table &vehicles_api,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    vehicles_api.set_function(
        "definitions",
        [require_read]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_definitions( lua_state, options );
    } );
    vehicles_api.set_function(
        "definition",
        [require_read]( sol::this_state lua_state,
    const script_game_id & id ) {
        require_read();
        return get_definition( lua_state, id );
    } );
    vehicles_api.set_function(
        "get",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return get_live_vehicle(
                   lua_state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "parts",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_live_parts(
                   lua_state, handle, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "fuels",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return list_vehicle_fuels(
                   lua_state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "prototype_value",
        [require_read]( const script_game_id & id,
    const sol::optional<bool> &post_cataclysm ) {
        require_read();
        return prototype_value( id, post_cataclysm.value_or( true ) );
    } );
    vehicles_api.set_function(
        "value",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<sol::table> &options ) {
        require_read();
        return live_vehicle_value(
                   lua_state, handle, options, current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "is_player_controlling",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return is_player_controlling_vehicle(
                   lua_state, handle, current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "has_part_flag",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
            const std::string & flag,
    const sol::optional<bool> &enabled ) {
        require_read();
        return vehicle_has_part_flag(
                   lua_state, handle, flag,
                   enabled.value_or( false ),
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "loaded",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_loaded_vehicles(
                   lua_state, options,
                   current_runtime_generation(), current_world_generation() );
    } );
}

void install_vehicle_control_api(
    sol::table &vehicles_api,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    vehicles_api.set_function(
        "rename",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & name ) {
        require_write();
        return rename_vehicle(
                   lua_state, handle, name,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "set_cruise_velocity",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const int velocity ) {
        require_write();
        return set_cruise_velocity(
                   lua_state, handle, velocity,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "stop",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<sol::table> &options ) {
        require_write();
        return stop_vehicle(
                   lua_state, handle, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "set_tracking",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const bool enabled ) {
        require_write();
        return set_vehicle_tracking(
                   lua_state, handle, enabled,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "set_part_enabled",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & vehicle_handle,
    const game_handle & part_handle, const bool enabled ) {
        require_write();
        return set_vehicle_part_enabled(
                   lua_state, vehicle_handle, part_handle, enabled,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "spawn",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const script_game_id & prototype,
            const script_tripoint_coord & position,
    const sol::optional<sol::table> &options ) {
        require_write();
        return spawn_vehicle(
                   lua_state, prototype, position, options,
                   current_runtime_generation(), current_world_generation() );
    } );
    vehicles_api.set_function(
        "destroy",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return destroy_live_vehicle(
                   lua_state, handle, current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "set_owner",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & owner ) {
        require_write();
        return set_vehicle_owner(
                   lua_state, handle, owner, current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "teleport",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_tripoint_coord & destination,
    const sol::optional<sol::table> &options ) {
        require_write();
        return teleport_live_vehicle(
                   lua_state, handle, destination, options,
                   current_runtime_generation(), current_world_generation() );
    } );
}

void install_vehicle_service_api(
    sol::table &vehicles_api,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    vehicles_api.set_function(
        "quote_full_repair",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & vehicle_handle,
            const game_handle & mechanic_handle,
    const sol::optional<double> &repair_multiplier ) {
        require_write();
        return quote_full_repair(
                   lua_state, vehicle_handle, mechanic_handle,
                   repair_multiplier.value_or( 1.0 ), current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "start_full_repair",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & vehicle_handle,
            const game_handle & mechanic_handle,
    const sol::optional<double> &repair_multiplier ) {
        require_write();
        return start_full_repair(
                   lua_state, vehicle_handle, mechanic_handle,
                   repair_multiplier.value_or( 1.0 ), current_runtime_generation(),
                   current_world_generation() );
    } );
    vehicles_api.set_function(
        "open_part_service",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & vehicle_handle,
            const game_handle & mechanic_handle,
            const sol::optional<double> &repair_multiplier,
    const sol::optional<double> &install_multiplier ) {
        require_write();
        return open_part_service(
                   lua_state, vehicle_handle, mechanic_handle,
                   repair_multiplier.value_or( 1.0 ),
                   install_multiplier.value_or( 1.0 ),
                   current_runtime_generation(), current_world_generation() );
    } );
}

} // namespace


void install_vehicle_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    sol::table vehicles_api = lua.create_table();
    install_vehicle_query_api(
        vehicles_api, current_runtime_generation, current_world_generation, require_read );
    install_vehicle_control_api(
        vehicles_api, current_runtime_generation, current_world_generation, require_write );
    install_vehicle_service_api(
        vehicles_api, current_runtime_generation, current_world_generation, require_write );
    services["vehicles"] = std::move( vehicles_api );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
