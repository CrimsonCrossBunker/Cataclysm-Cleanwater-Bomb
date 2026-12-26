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
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_price.h"
#include "domains/map/map.h"

enum class veh_spawn_status : int;

#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/vehicles/vehicles_internal.h"
namespace cata::lua_platform::vehicles_detail
{
const std::string vehicle_service_target = "vehicle_part_repair_target";

const std::string vehicle_repair_multiplier = "vehicle_part_repair_price_multiplier";

const std::string vehicle_install_multiplier = "vehicle_part_install_price_multiplier";

std::string lowercase_ascii( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(),
    []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    return value;
}

definition_options read_definition_options(
    const sol::optional<sol::table> &requested )
{
    definition_options result;
    if( requested ) {
        result.offset = requested->get_or(
                            "offset", result.offset );
        result.limit = requested->get_or(
                           "limit", result.limit );
        result.query = requested->get_or(
                           "query", result.query );
    }
    if( result.offset < 0 ||
        result.offset > maximum_definition_offset ) {
        throw std::invalid_argument(
            "services.vehicles.definitions offset "
            "must be within 0..1000000" );
    }
    if( result.limit < 0 ) {
        throw std::invalid_argument(
            "services.vehicles.definitions limit cannot be negative" );
    }
    result.limit = std::min(
                       result.limit, maximum_definition_limit );
    if( result.query.size() > maximum_query_bytes ) {
        throw std::invalid_argument(
            "services.vehicles.definitions query exceeds 128 bytes" );
    }
    return result;
}

void require_vehicle_prototype_id(
    const script_game_id &id, const std::string_view api_name )
{
    if( id.kind() != "vehicle_prototype" ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires GameId<vehicle_prototype>" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid GameId<vehicle_prototype>" );
    }
}

sol::table snapshot_prototype_parts(
    sol::state_view lua,
    const std::vector<vehicle_prototype::part_def> &parts )
{
    const std::size_t returned = std::min(
                                     parts.size(),
                                     maximum_prototype_parts );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        const vehicle_prototype::part_def &part =
            parts[index];
        sol::table value = lua.create_table();
        value["id"] = script_game_id(
                          "vehicle_part", part.part.str() );
        sol::table mount = lua.create_table();
        mount["x"] = part.pos.x();
        mount["y"] = part.pos.y();
        value["mount"] = std::move( mount );
        value["variant"] = part.variant;
        value["with_ammo"] = part.with_ammo;
        if( part.fuel.is_null() ) {
            value["fuel"] = sol::nil;
        } else {
            value["fuel"] = script_game_id(
                                "item", part.fuel.str() );
        }
        items[index + 1] = std::move( value );
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = parts.size();
    result["returned"] = returned;
    result["truncated"] = returned < parts.size();
    return result;
}

sol::table snapshot_definition(
    sol::state_view lua, const vehicle_prototype &definition )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "vehicle_prototype",
                       definition.id.str() );
    result["name"] = definition.name.translated();
    result["parts"] =
        snapshot_prototype_parts(
            lua, definition.parts );
    result["item_spawn_count"] =
        definition.item_spawns.size();
    result["zone_count"] =
        definition.zone_defs.size();
    result["has_blueprint"] =
        static_cast<bool>( definition.blueprint );
    if( definition.color_palette.is_null() ) {
        result["color_palette"] = sol::nil;
    } else {
        result["color_palette"] = script_game_id(
                                      "vehicle_palette",
                                      definition.color_palette.str() );
    }
    return result;
}

std::vector<const vehicle_prototype *> matching_definitions(
    const std::string &requested_query )
{
    const std::string query = lowercase_ascii( requested_query );
    const std::vector<vehicle_prototype> &all =
        vehicles::get_all_prototypes();
    std::vector<const vehicle_prototype *> result;
    result.reserve( all.size() );
    for( const vehicle_prototype &definition : all ) {
        if( query.empty() ||
            lowercase_ascii(
                definition.id.str() ).find( query ) !=
            std::string::npos ||
            lowercase_ascii(
                definition.name.translated() ).find( query ) !=
            std::string::npos ) {
            result.push_back( &definition );
        }
    }
    std::sort(
        result.begin(), result.end(),
        []( const vehicle_prototype * lhs,
    const vehicle_prototype * rhs ) {
        // IDs retain byte order independently of the UI locale.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return lhs->id.str() < rhs->id.str();
    } );
    return result;
}

sol::table list_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested )
{
    const definition_options options =
        read_definition_options( requested );
    const std::vector<const vehicle_prototype *> definitions =
        matching_definitions( options.query );
    const std::size_t first = std::min<std::size_t>(
                                  options.offset, definitions.size() );
    const std::size_t last = std::min<std::size_t>(
                                 first + options.limit,
                                 definitions.size() );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( last - first ), 0 );
    for( std::size_t index = first; index < last; ++index ) {
        items[index - first + 1] =
            snapshot_definition(
                state, *definitions[index] );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["offset"] = options.offset;
    result["limit"] = options.limit;
    result["total"] = definitions.size();
    result["returned"] = last - first;
    result["has_more"] = last < definitions.size();
    return result;
}

sol::table get_definition(
    sol::this_state lua, const script_game_id &id )
{
    require_vehicle_prototype_id(
        id, "services.vehicles.definition" );
    return snapshot_definition(
               sol::state_view( lua ),
               vproto_id( id.value() ).obj() );
}

vehicle *resolve_vehicle(
    const game_handle &handle, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error )
{
    const native_handle_result<vehicle> resolved =
        handle.resolve_vehicle(
            runtime_generation, world_generation );
    if( !resolved ) {
        error = resolved.error;
        return nullptr;
    }
    return resolved.value;
}

npc *resolve_mechanic(
    const game_handle &handle, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error )
{
    const native_handle_result<Creature> resolved =
        handle.resolve_creature( runtime_generation, world_generation );
    if( !resolved ) {
        error = resolved.error;
        return nullptr;
    }
    npc *result = resolved.value->as_npc();
    if( result == nullptr ) {
        error = game_handle_error{
            "wrong_subtype", "The requested character is not an NPC"
        };
    }
    return result;
}

game_handle make_vehicle_handle(
    vehicle &entry, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const tripoint_abs_ms position = entry.pos_abs();
    game_handle_locator locator;
    locator.scope = "map_vehicle";
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();
    return game_handle::from_vehicle(
               entry, std::move( locator ), runtime_generation,
               world_generation );
}

std::optional<std::int64_t> vehicle_part_stable_id(
    const vehicle_part &part )
{
    const std::int64_t uid = part.get_base().uid().get_value();
    return uid > 0 ? std::optional<std::int64_t>( uid ) : std::nullopt;
}

game_handle make_vehicle_part_handle(
    vehicle &entry, const int part_index,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    vehicle_part &part = entry.part( part_index );
    const std::optional<std::int64_t> stable_id =
        vehicle_part_stable_id( part );
    if( !stable_id ) {
        return game_handle();
    }
    const tripoint_abs_ms position = entry.pos_abs();
    game_handle_locator locator;
    locator.scope = "vehicle_part";
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();
    locator.path = { part.mount.x(), part.mount.y() };
    return game_handle::from_vehicle_part(
               part, entry, std::move( locator ), runtime_generation,
               world_generation );
}

tripoint_bub_ms require_loaded_position(
    map &here, const script_tripoint_coord &position,
    const std::string_view api_name )
{
    if( position.native_origin() != coords::origin::abs ||
        position.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires an absolute map-square Tripoint" );
    }
    const tripoint_abs_ms absolute( position.to_native() );
    const tripoint_abs_ms map_origin =
        here.get_abs( tripoint_bub_ms( 0, 0, 0 ) );
    // Wide coordinate calculations must retain all 64 bits before native conversion.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const std::int64_t local_x = static_cast<std::int64_t>( absolute.x() ) -
                                 map_origin.x();
    const std::int64_t local_y = static_cast<std::int64_t>( absolute.y() ) -
                                 map_origin.y();
    if( local_x < std::numeric_limits<int>::min() ||
        local_x > std::numeric_limits<int>::max() ||
        local_y < std::numeric_limits<int>::min() ||
        local_y > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " position is outside the active map's native coordinate range" );
    }
    if( !here.inbounds( absolute ) ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " position is outside the active map" );
    }
    return here.get_bub( absolute );
}

sol::table snapshot_motion(
    sol::state_view lua, map &here, const vehicle &entry )
{
    sol::table result = lua.create_table();
    result["velocity"] = entry.velocity;
    result["average_velocity"] = entry.avg_velocity;
    result["cruise_velocity"] = entry.cruise_velocity;
    result["vertical_velocity"] =
        entry.vertical_velocity;
    result["forward_velocity"] =
        entry.forward_velocity();
    result["maximum_velocity"] =
        entry.max_velocity( here );
    result["maximum_reverse_velocity"] =
        entry.max_reverse_velocity( here );
    result["safe_velocity"] =
        entry.safe_velocity( here );
    result["acceleration"] =
        entry.acceleration( here );
    result["transmission_gear"] = entry.transmission_gear;
    result["transmission_type"] = entry.transmission().type;
    result["engine_load"] = entry.engine_load;
    result["drive_layout"] = entry.drive_layout();
    result["shaft_power_watts"] = units::to_watt( ccb::domains::vehicles::kinematics::total_power(
                                      entry, here ) );
    result["wheel_power_watts"] = units::to_watt( entry.wheel_power( here ) );
    result["driveline_efficiency"] = entry.driveline_efficiency() *
                                     ( entry.uses_road_transmission() ? entry.transmission().efficiency : 1.0 );
    result["moving"] = entry.is_moving();
    result["skidding"] = entry.skidding;
    result["facing"] = script_unit_value::from(
                           "angle",
                           units::to_degrees(
                               entry.face.dir() ),
                           "degree" );
    result["turn_direction"] =
        script_unit_value::from(
            "angle",
            units::to_degrees(
                entry.turn_dir ),
            "degree" );
    return result;
}

sol::table snapshot_lift(
    sol::state_view lua, map &here, const vehicle &entry )
{
    const units::mass total_mass =
        entry.total_mass( here );
    const double weight_newtons =
        units::to_kilogram( total_mass ) * 9.8;
    const double rotor_lift =
        entry.lift_thrust_of_rotorcraft(
            here, true );
    const double safe_rotor_lift =
        entry.lift_thrust_of_rotorcraft(
            here, true, true );
    const double balloon_lift =
        entry.total_balloon_lift();
    const double maximum_lift =
        std::max( rotor_lift, balloon_lift );

    sol::table result = lua.create_table();
    result["mass"] =
        script_unit_value::from_canonical_integer(
            "mass", "milligram",
            units::to_milligram( total_mass ) );
    result["weight_newtons"] = weight_newtons;
    result["rotor_lift_newtons"] = rotor_lift;
    result["safe_rotor_lift_newtons"] =
        safe_rotor_lift;
    result["balloon_lift_newtons"] =
        balloon_lift;
    result["maximum_lift_newtons"] =
        maximum_lift;
    result["lift_margin_newtons"] =
        maximum_lift - weight_newtons;
    result["sufficient_rotor_lift"] =
        entry.has_sufficient_rotorlift( here );
    result["sufficient_balloon_lift"] =
        entry.has_sufficient_balloonlift( here );
    result["rotorcraft"] =
        entry.is_rotorcraft( here );
    result["airship"] =
        entry.is_airship( here );
    result["flying"] =
        entry.is_flying_in_air();
    result["flyable"] =
        entry.is_flyable();
    return result;
}

sol::table snapshot_live_vehicle(
    sol::state_view lua, const ccb::sim::WorldRuntime *world,
    map &here, const vehicle &entry )
{
    const tripoint_abs_ms position =
        entry.pos_abs();
    const std::pair<int, int> battery =
        entry.connected_battery_power_level( here );
    sol::table result = lua.create_table();
    result["name"] = entry.name;
    result["display_name"] = entry.disp_name();
    result["prototype"] = script_game_id(
                              "vehicle_prototype",
                              entry.type.str() );
    result["position"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            position.raw() );
    result["parts"] = entry.part_count();
    result["real_parts"] =
        entry.part_count_real();
    result["unloaded_mass"] =
        script_unit_value::from_canonical_integer(
            "mass", "milligram",
            units::to_milligram(
                entry.unloaded_mass() ) );
    result["friendly_passengers"] =
        entry.get_passenger_count( false );
    result["hostile_passengers"] =
        entry.get_passenger_count( true );
    if( entry.owner.is_null() ) {
        result["owner"] = sol::nil;
    } else {
        result["owner"] = script_game_id(
                              "faction",
                              entry.owner.str() );
    }
    if( entry.old_owner.is_null() ) {
        result["old_owner"] = sol::nil;
    } else {
        result["old_owner"] = script_game_id(
                                  "faction",
                                  entry.old_owner.str() );
    }
    result["motion"] =
        snapshot_motion( lua, here, entry );
    result["lift"] =
        snapshot_lift( lua, here, entry );
    sol::table power = lua.create_table();
    power["battery_kilojoules"] =
        battery.first;
    power["battery_capacity_kilojoules"] =
        battery.second;
    power["battery_available"] =
        entry.is_battery_available( here );
    power["net_battery_milliwatts"] =
        units::to_milliwatt(
            entry.net_battery_charge_rate(
                here, true ) );
    result["power"] = std::move( power );
    sol::table state = lua.create_table();
    state["engine_on"] = entry.engine_on;
    state["tracking_on"] = entry.tracking_on;
    state["locked"] = entry.is_locked;
    state["alarm_on"] = entry.is_alarm_on;
    state["camera_on"] = entry.camera_on;
    state["autopilot_on"] =
        entry.autopilot_on;
    state["autodriving"] =
        entry.is_autodriving;
    state["following"] =
        entry.is_following;
    state["patrolling"] =
        entry.is_patrolling;
    state["precollision_on"] =
        entry.precollision_on;
    state["falling"] = entry.is_falling;
    const ccb::sim::WorldRuntime *const rt =
        world != nullptr ? world : ( here.world() != nullptr ? here.world() : entry.world() );
    Character *const player = rt != nullptr ? rt->primary_avatar() : nullptr;
    state["driven"] =
        player != nullptr && entry.player_in_control( here, *player );
    state["remote_controlled"] =
        player != nullptr && entry.remote_controlled( *player );
    state["driver_present"] =
        entry.has_driver( here );
    state["avatar_passenger"] =
        player != nullptr && entry.is_passenger( *player );
    state["watercraft"] =
        entry.is_watercraft();
    state["can_float"] =
        entry.can_float( here );
    state["floating"] =
        entry.is_watercraft() && entry.can_float( here );
    state["sinking"] =
        entry.is_in_water( true ) && !entry.can_float( here );
    state["on_rails"] =
        entry.can_use_rails( here );
    result["state"] = std::move( state );
    return result;
}

sol::table get_live_vehicle(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    vehicle *entry = resolve_vehicle(
                         handle, runtime_generation,
                         world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    ccb::sim::WorldRuntime *const rt =
        entry->world() != nullptr ? entry->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   snapshot_live_vehicle(
                       state, rt, here, *entry ) ) );
}

} // namespace cata::lua_platform::vehicles_detail

#endif // CATA_ENABLE_LUA_PLATFORM
