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
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_price.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"

enum class veh_spawn_status : int;

#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/vehicles/vehicles_internal.h"
namespace cata::lua_platform::vehicles_detail
{
sol::table is_player_controlling_vehicle(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    vehicle *entry = resolve_vehicle(
                         handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    ccb::sim::WorldRuntime *const rt =
        entry->world() != nullptr ? entry->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ||
        rt->primary_avatar() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    const map &here = rt->current_map();
    return make_game_value_result(
               state, sol::make_object(
                   state, entry->player_in_control( here, rt->u() ) ) );
}

vehicle_spawn_options read_vehicle_spawn_options(
    const sol::optional<sol::table> &requested )
{
    vehicle_spawn_options result;
    if( requested ) {
        result.rotation_degrees = requested->get_or(
                                      "rotation_degrees", result.rotation_degrees );
        result.fuel_percent = requested->get_or(
                                  "fuel_percent", result.fuel_percent );
        result.status = requested->get_or( "status", result.status );
        result.merge_wrecks = requested->get_or(
                                  "merge_wrecks", result.merge_wrecks );
        const sol::object owner = requested->raw_get<sol::object>( "owner" );
        if( owner.valid() && owner.get_type() != sol::type::nil ) {
            if( !owner.is<script_game_id>() ) {
                throw std::invalid_argument(
                    "services.vehicles.spawn owner must be a GameId<faction>" );
            }
            const script_game_id &id = owner.as<script_game_id>();
            if( id.kind() != "faction" || !id.is_valid() ) {
                throw std::invalid_argument(
                    "services.vehicles.spawn owner must be a valid GameId<faction>" );
            }
            result.owner = faction_id( id.value() );
        }
    }
    if( result.rotation_degrees < -360 || result.rotation_degrees > 360 ) {
        throw std::invalid_argument(
            "services.vehicles.spawn rotation_degrees must be within -360..360" );
    }
    if( result.fuel_percent < minimum_spawn_fuel ||
        result.fuel_percent > maximum_spawn_fuel ) {
        throw std::invalid_argument(
            "services.vehicles.spawn fuel_percent must be within -1..100" );
    }
    if( result.status < -1 || result.status > 2 ) {
        throw std::invalid_argument(
            "services.vehicles.spawn status must be within -1..2" );
    }
    return result;
}

sol::table spawn_vehicle(
    sol::this_state lua, const script_game_id &prototype,
    const script_tripoint_coord &position,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_vehicle_prototype_id( prototype, "services.vehicles.spawn" );
    const vehicle_spawn_options options = read_vehicle_spawn_options( requested );
    sol::state_view state( lua );
    ccb::sim::WorldRuntime *const rt = runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    const tripoint_bub_ms local = require_loaded_position(
                                      here, position, "services.vehicles.spawn" );
    vehicle *created = here.add_vehicle(
                           vproto_id( prototype.value() ), local,
                           units::from_degrees( options.rotation_degrees ),
                           options.fuel_percent,
                           static_cast<veh_spawn_status>( options.status ),
                           options.merge_wrecks, true );
    if( created == nullptr ) {
        return make_game_error_result(
                   state, { "blocked", "The vehicle could not be placed at the requested position" } );
    }
    if( options.owner ) {
        created->set_owner( *options.owner );
        created->remove_old_owner();
    }
    sol::table value = state.create_table();
    value["handle"] = make_vehicle_handle(
                          *created, runtime_generation, world_generation );
    value["vehicle"] = snapshot_live_vehicle( state, rt, here, *created );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table destroy_live_vehicle(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    vehicle *entry = resolve_vehicle(
                         handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( !entry->boarded_parts().empty() ) {
        return make_game_error_result(
                   state, { "blocked", "The vehicle cannot be destroyed while occupied" } );
    }
    sol::table value = state.create_table();
    value["name"] = entry->disp_name();
    value["position"] = script_tripoint_coord::from_native(
                            coords::origin::abs, coords::scale::map_square,
                            entry->pos_abs().raw() );
    ccb::sim::WorldRuntime *const rt =
        entry->world() != nullptr ? entry->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    retire_vehicle_handle_identity( *entry );
    here.destroy_vehicle( entry );
    value["destroyed"] = true;
    value["handle_stale"] = true;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_vehicle_owner(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &owner,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( owner.kind() != "faction" || !owner.is_valid() ) {
        throw std::invalid_argument(
            "services.vehicles.set_owner requires a valid GameId<faction>" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    vehicle *entry = resolve_vehicle(
                         handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table value = state.create_table();
    value["before"] = entry->get_owner().is_null() ? sol::make_object( state, sol::nil ) :
                      sol::make_object( state, script_game_id(
                                            "faction", entry->get_owner().str() ) );
    entry->set_owner( faction_id( owner.value() ) );
    entry->remove_old_owner();
    value["after"] = owner;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table vehicle_has_part_flag(
    sol::this_state lua, const game_handle &handle,
    const std::string &flag, const bool enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( flag.empty() ||
        flag.size() > maximum_vehicle_part_flag_bytes ||
        std::any_of( flag.begin(), flag.end(),
    []( const unsigned char ch ) {
    return ch < 0x20U || ch == 0x7fU;
} ) ) {
        throw std::invalid_argument(
            "services.vehicles.has_part_flag requires 1 to 128 non-control bytes" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const vehicle *entry = resolve_vehicle(
                               handle, runtime_generation,
                               world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, entry->has_part( flag, enabled ) ) );
}

void mark_vehicle_for_service( ccb::sim::WorldRuntime *world,
                               vehicle &target, const double repair_multiplier,
                               const double install_multiplier )
{
    ccb::sim::WorldRuntime *const rt = target.world() != nullptr ? target.world() : world;
    if( rt != nullptr && rt->active_map_context() != nullptr ) {
        for( wrapped_vehicle &wrapped : rt->current_map().get_vehicles() ) {
            if( wrapped.v != nullptr ) {
                wrapped.v->remove_value( vehicle_service_target );
            }
        }
    }
    target.set_value( vehicle_service_target, "yes" );
    static_cast<void>( repair_multiplier );
    static_cast<void>( install_multiplier );
}

std::string npc_value_string( const npc &mechanic, const std::string &key )
{
    const diag_value *value = mechanic.maybe_get_value( key );
    return value == nullptr ? std::string() : value->to_string();
}

int npc_value_integer( const npc &mechanic, const std::string &key )
{
    const diag_value *value = mechanic.maybe_get_value( key );
    return value != nullptr && value->is_dbl() ? static_cast<int>( value->dbl() ) : 0;
}

sol::table full_repair_quote_value( sol::state_view state, const npc &mechanic )
{
    sol::table value = state.create_table();
    value["status"] = npc_value_string( mechanic, "vehicle_full_repair_status" );
    value["vehicle_name"] = npc_value_string(
                                mechanic, "vehicle_full_repair_vehicle_name" );
    value["part_count"] = npc_value_integer(
                              mechanic, "vehicle_full_repair_part_count" );
    value["cost_cents"] = npc_value_integer(
                              mechanic, "vehicle_full_repair_cost" );
    value["cost_text"] = npc_value_string(
                             mechanic, "vehicle_full_repair_cost_text" );
    value["time_turns"] = npc_value_integer(
                              mechanic, "vehicle_full_repair_time" );
    value["time_text"] = npc_value_string(
                             mechanic, "vehicle_full_repair_time_text" );
    return value;
}

std::pair<vehicle *, npc *> resolve_vehicle_service(
    const game_handle &vehicle_handle, const game_handle &mechanic_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error )
{
    vehicle *target = resolve_vehicle(
                          vehicle_handle, runtime_generation, world_generation, error );
    if( target == nullptr ) {
        return { nullptr, nullptr };
    }
    npc *mechanic = resolve_mechanic(
                        mechanic_handle, runtime_generation, world_generation, error );
    return { target, mechanic };
}

sol::table quote_full_repair(
    sol::this_state lua, const game_handle &vehicle_handle,
    const game_handle &mechanic_handle, const double repair_multiplier,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( !std::isfinite( repair_multiplier ) || repair_multiplier <= 0.0 ||
        repair_multiplier > 1000.0 ) {
        throw std::invalid_argument(
            "services.vehicles.quote_full_repair multiplier must be within (0, 1000]" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const auto [target, mechanic] = resolve_vehicle_service(
                                        vehicle_handle, mechanic_handle,
                                        runtime_generation, world_generation, error );
    if( target == nullptr || mechanic == nullptr ) {
        return make_game_error_result( state, *error );
    }
    mark_vehicle_for_service(
        runtime_generation.world_runtime(), *target, repair_multiplier, 1.0 );
    mechanic->set_value( vehicle_repair_multiplier, repair_multiplier );
    talk_function::quote_vehicle_full_repair( *mechanic );
    return make_game_value_result(
               state, sol::make_object(
                   state, full_repair_quote_value( state, *mechanic ) ) );
}

sol::table start_full_repair(
    sol::this_state lua, const game_handle &vehicle_handle,
    const game_handle &mechanic_handle, const double repair_multiplier,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::table quoted = quote_full_repair(
                            lua, vehicle_handle, mechanic_handle, repair_multiplier,
                            runtime_generation, world_generation );
    if( !quoted.get_or( "ok", false ) ) {
        return quoted;
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *mechanic = resolve_mechanic(
                        mechanic_handle, runtime_generation, world_generation, error );
    if( mechanic == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const int cost = npc_value_integer( *mechanic, "vehicle_full_repair_cost" );
    if( npc_value_string( *mechanic, "vehicle_full_repair_status" ) != "quoted" || cost <= 0 ) {
        return quoted;
    }
    if( !npc_trading::pay_npc( *mechanic, cost ) ) {
        sol::table value = full_repair_quote_value( state, *mechanic );
        value["status"] = "payment_cancelled";
        return make_game_value_result(
                   state, sol::make_object( state, std::move( value ) ) );
    }
    talk_function::start_vehicle_full_repair( *mechanic );
    return make_game_value_result(
               state, sol::make_object(
                   state, full_repair_quote_value( state, *mechanic ) ) );
}

sol::table open_part_service(
    sol::this_state lua, const game_handle &vehicle_handle,
    const game_handle &mechanic_handle, const double repair_multiplier,
    const double install_multiplier,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( !std::isfinite( repair_multiplier ) || repair_multiplier <= 0.0 ||
        repair_multiplier > 1000.0 || !std::isfinite( install_multiplier ) ||
        install_multiplier <= 0.0 || install_multiplier > 1000.0 ) {
        throw std::invalid_argument(
            "services.vehicles.open_part_service multipliers must be within (0, 1000]" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const auto [target, mechanic] = resolve_vehicle_service(
                                        vehicle_handle, mechanic_handle,
                                        runtime_generation, world_generation, error );
    if( target == nullptr || mechanic == nullptr ) {
        return make_game_error_result( state, *error );
    }
    mark_vehicle_for_service(
        runtime_generation.world_runtime(), *target, repair_multiplier, install_multiplier );
    mechanic->set_value( vehicle_repair_multiplier, repair_multiplier );
    mechanic->set_value( vehicle_install_multiplier, install_multiplier );
    talk_function::select_vehicle_part_service( *mechanic );
    sol::table value = state.create_table();
    value["status"] = npc_value_string( *mechanic, "vehicle_part_service_status" );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table list_loaded_vehicles(
    sol::this_state lua,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    std::optional<tripoint_abs_ms> requested_center;
    std::optional<int> radius;
    std::optional<int> z_min;
    std::optional<int> z_max;
    if( requested ) {
        const sol::object center_obj = requested->raw_get<sol::object>( "center" );
        if( center_obj.valid() && center_obj.get_type() != sol::type::nil ) {
            if( !center_obj.is<script_tripoint_coord>() ) {
                throw std::invalid_argument(
                    "services.vehicles.loaded center must be an absolute map-square Tripoint" );
            }
            const script_tripoint_coord &coord = center_obj.as<script_tripoint_coord>();
            if( coord.native_origin() != coords::origin::abs ||
                coord.native_scale() != coords::scale::map_square ) {
                throw std::invalid_argument(
                    "services.vehicles.loaded center must be an absolute map-square Tripoint" );
            }
            requested_center = tripoint_abs_ms( coord.to_native() );
        }
        if( const auto r = requested->get<sol::optional<int>>( "radius" ) ) {
            if( *r < 0 ) {
                throw std::invalid_argument( "services.vehicles.loaded radius cannot be negative" );
            }
            radius = *r;
        }
        if( const auto min_z = requested->get<sol::optional<int>>( "z_min" ) ) {
            z_min = *min_z;
        }
        if( const auto max_z = requested->get<sol::optional<int>>( "z_max" ) ) {
            z_max = *max_z;
        }
    }
    sol::state_view state( lua );
    ccb::sim::WorldRuntime *const rt = runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ||
        ( !requested_center && rt->primary_avatar() == nullptr ) ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    const tripoint_abs_ms center_abs =
        requested_center ? *requested_center : rt->u().pos_abs();
    sol::table items = state.create_table();
    std::size_t count = 0;
    for( wrapped_vehicle &elem : rt->current_map().get_vehicles() ) {
        if( elem.v == nullptr ) {
            continue;
        }
        vehicle &veh = *elem.v;
        const tripoint_abs_ms pos_abs = veh.pos_abs();
        if( z_min && pos_abs.z() < *z_min ) {
            continue;
        }
        if( z_max && pos_abs.z() > *z_max ) {
            continue;
        }
        if( radius && rl_dist( center_abs, pos_abs ) > *radius ) {
            continue;
        }
        ++count;
        sol::table entry = state.create_table();
        entry["handle"] = make_vehicle_handle( veh, runtime_generation, world_generation );
        entry["position"] = script_tripoint_coord::from_native(
                                coords::origin::abs, coords::scale::map_square, pos_abs.raw() );
        entry["name"] = veh.disp_name();
        items[count] = std::move( entry );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = count;
    return make_game_value_result( state, sol::make_object( state, std::move( result ) ) );
}

sol::table teleport_live_vehicle(
    sol::this_state lua,
    const game_handle &handle,
    const script_tripoint_coord &destination,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( destination.native_origin() != coords::origin::abs ||
        destination.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            "services.vehicles.teleport destination requires an absolute map-square Tripoint" );
    }
    const bool force = requested ? requested->get_or( "force", false ) : false;
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    vehicle *entry = resolve_vehicle(
                         handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const tripoint_abs_ms before = entry->pos_abs();
    const tripoint_abs_ms target( destination.to_native() );
    const bool moved = teleport::teleport_vehicle( *entry, target, force );
    if( moved ) {
        translate_vehicle_linked_items( *entry, entry->pos_abs() - before );
    }
    const tripoint_abs_ms after = entry->pos_abs();
    sol::table value = state.create_table();
    value["moved"] = moved;
    value["before"] = script_tripoint_coord::from_native(
                          coords::origin::abs, coords::scale::map_square, before.raw() );
    value["after"] = script_tripoint_coord::from_native(
                         coords::origin::abs, coords::scale::map_square, after.raw() );
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::vehicles_detail

#endif // CATA_ENABLE_LUA_PLATFORM
