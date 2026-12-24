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
#include "domains/map/map.h"

enum class veh_spawn_status : int;

#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/vehicles/vehicles_internal.h"
namespace cata::lua_platform::vehicles_detail
{
part_options read_part_options(
    const sol::optional<sol::table> &requested )
{
    part_options result;
    if( requested ) {
        result.offset = requested->get_or(
                            "offset", result.offset );
        result.limit = requested->get_or(
                           "limit", result.limit );
        result.include_fake = requested->get_or(
                                  "include_fake",
                                  result.include_fake );
        result.include_removed = requested->get_or(
                                     "include_removed",
                                     result.include_removed );
    }
    if( result.offset < 0 ||
        result.offset > maximum_part_offset ) {
        throw std::invalid_argument(
            "services.vehicles.parts offset "
            "must be within 0..1000000" );
    }
    if( result.limit < 0 ) {
        throw std::invalid_argument(
            "services.vehicles.parts limit cannot be negative" );
    }
    result.limit = std::min(
                       result.limit, maximum_part_limit );
    return result;
}

namespace
{

void populate_part_tire_snapshot(
    sol::state_view lua, const vpart_info &definition, sol::table &result )
{
    if( !definition.wheel_info || !definition.wheel_info->tire ) {
        return;
    }
    const vpslot_tire &spec = *definition.wheel_info->tire;
    sol::table tire = lua.create_table();
    tire["width_mm"] = spec.width_mm;
    tire["aspect_ratio"] = spec.aspect_ratio;
    tire["rim_diameter_in"] = spec.rim_diameter_in;
    tire["type"] = spec.type;
    tire["overall_diameter_m"] = spec.diameter_m();
    tire["rolling_coefficient"] = spec.rolling_coefficient;
    tire["dry_grip"] = spec.dry_grip;
    tire["wet_grip"] = spec.wet_grip;
    tire["offroad_grip"] = spec.offroad_grip;
    tire["ice_grip"] = spec.ice_grip;
    result["tire"] = std::move( tire );
}

void populate_part_engine_snapshot(
    sol::state_view lua, const vehicle &entry, const vehicle_part &part,
    const vpart_info &definition, sol::table &result )
{
    if( !definition.engine_info ) {
        return;
    }
    const vpslot_engine &spec = *definition.engine_info;
    sol::table engine = lua.create_table();
    engine["rated_shaft_power_watts"] = units::to_watt( definition.power );
    engine["displacement_ml"] = spec.displacement_ml;
    engine["rated_rpm"] = spec.rated_rpm;
    engine["idle_rpm"] = spec.idle_rpm;
    engine["redline_rpm"] = spec.redline_rpm;
    engine["continuous_rpm"] = spec.continuous_rpm;
    engine["peak_torque_nm"] = spec.peak_torque_nm;
    engine["peak_torque_rpm"] = spec.peak_torque_rpm;
    engine["rpm"] = entry.engine_rpm( part );
    if( spec.typical_acceleration ) {
        const engine_acceleration_reference &ref = *spec.typical_acceleration;
        sol::table reference = lua.create_table();
        reference["mass_kg"] = ref.mass_kg;
        reference["zero_to_100_kmh_seconds"] = ref.zero_to_100_kmh_seconds;
        reference["vehicle"] = ref.vehicle;
        reference["transmission"] = ref.transmission;
        reference["source"] = ref.source;
        engine["typical_acceleration"] = std::move( reference );
    }
    result["engine"] = std::move( engine );
}

void populate_part_transmission_snapshot(
    sol::state_view lua, const vpart_info &definition, sol::table &result )
{
    if( !definition.transmission_info ) {
        return;
    }
    const vpslot_transmission &box = *definition.transmission_info;
    sol::table gearbox = lua.create_table();
    gearbox["type"] = box.type;
    sol::table ratios = lua.create_table();
    for( std::size_t i = 0; i < box.ratios.size(); ++i ) {
        ratios[i + 1] = box.ratios[i];
    }
    gearbox["ratios"] = std::move( ratios );
    gearbox["final_drive"] = box.final_drive;
    gearbox["reverse_ratio"] = box.reverse_ratio;
    gearbox["efficiency"] = box.efficiency;
    gearbox["shift_seconds"] = box.shift_seconds;
    gearbox["cvt_min_ratio"] = box.cvt_min_ratio;
    gearbox["cvt_max_ratio"] = box.cvt_max_ratio;
    result["transmission"] = std::move( gearbox );
}

} // namespace

sol::table snapshot_live_part(
    sol::state_view lua, map &here, vehicle &entry,
    const int part_index,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    vehicle_part &part =
        entry.part( part_index );
    const vpart_info &definition =
        part.info();
    const tripoint_abs_ms position =
        here.get_abs(
            entry.bub_part_pos(
                here, part ) );
    sol::table result = lua.create_table();
    result["vehicle"] = make_vehicle_handle(
                            entry, runtime_generation, world_generation );
    // Index is diagnostic ordering only; the stable public identity is the
    // part's base-item UID plus its owning Vehicle handle.
    result["index"] = part_index;
    const std::optional<std::int64_t> stable_id =
        vehicle_part_stable_id( part );
    if( stable_id ) {
        result["part_uid"] = *stable_id;
    } else {
        result["part_uid"] = sol::nil;
    }
    if( !part.removed && !part.is_fake && stable_id ) {
        result["handle"] = make_vehicle_part_handle(
                               entry, part_index, runtime_generation,
                               world_generation );
    } else {
        result["handle"] = sol::nil;
    }
    result["id"] = script_game_id(
                       "vehicle_part",
                       definition.id.str() );
    result["location"] = script_game_id(
                             "vehicle_part_location",
                             definition.location.str() );
    result["name"] = part.name( false );
    sol::table mount = lua.create_table();
    mount["x"] = part.mount.x();
    mount["y"] = part.mount.y();
    result["mount"] = std::move( mount );
    result["position"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            position.raw() );
    result["variant"] = part.variant;
    result["direction_degrees"] = units::to_degrees( part.direction );
    result["hp"] = part.hp();
    result["durability"] =
        definition.durability;
    result["damage_percent"] =
        part.damage_percent();
    result["broken"] = part.is_broken();
    result["available"] =
        part.is_available();
    result["enabled"] = part.enabled;
    result["power_disabled"] =
        part.power_disabled;
    result["open"] = part.open;
    result["locked"] = part.locked;
    result["inside"] = part.inside;
    result["hidden"] = part.hidden;
    result["removed"] = part.removed;
    result["fake"] = part.is_fake;
    sol::table features = lua.create_table();
    features["engine"] = part.is_engine();
    features["light"] = part.is_light();
    features["fuel_store"] =
        part.is_fuel_store( false );
    features["tank"] = part.is_tank();
    features["battery"] = part.is_battery();
    features["reactor"] = part.is_reactor();
    features["turret"] = part.is_turret();
    features["seat"] = part.is_seat();
    features["wheel"] = part.is_wheel();
    result["features"] = std::move( features );
    populate_part_tire_snapshot( lua, definition, result );
    populate_part_engine_snapshot( lua, entry, part, definition, result );
    populate_part_transmission_snapshot( lua, definition, result );
    const itype_id ammo = part.ammo_current();
    if( ammo.is_null() ) {
        result["ammo"] = sol::nil;
    } else {
        sol::table ammo_state = lua.create_table();
        ammo_state["id"] =
            script_game_id( "item", ammo.str() );
        ammo_state["remaining"] =
            part.ammo_remaining();
        ammo_state["remaining_capacity"] =
            part.remaining_ammo_capacity();
        result["ammo"] =
            std::move( ammo_state );
    }
    return result;
}

sol::table list_live_parts(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const part_options options =
        read_part_options( requested );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    vehicle *entry = resolve_vehicle(
                         handle, runtime_generation,
                         world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    std::vector<int> indices;
    indices.reserve(
        static_cast<std::size_t>(
            entry->part_count() ) );
    for( int index = 0;
         index < entry->part_count(); ++index ) {
        const vehicle_part &part =
            entry->part( index );
        if( ( options.include_fake || !part.is_fake ) &&
            ( options.include_removed || !part.removed ) ) {
            indices.push_back( index );
        }
    }
    const std::size_t first = std::min<std::size_t>(
                                  options.offset, indices.size() );
    const std::size_t last = std::min<std::size_t>(
                                 first + options.limit,
                                 indices.size() );
    ccb::sim::WorldRuntime *const rt =
        entry->world() != nullptr ? entry->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    sol::table items = state.create_table(
                           static_cast<int>( last - first ), 0 );
    for( std::size_t index = first;
         index < last; ++index ) {
        items[index - first + 1] =
            snapshot_live_part(
                state, here, *entry,
                indices[index], runtime_generation,
                world_generation );
    }
    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["offset"] = options.offset;
    value["limit"] = options.limit;
    value["total"] = indices.size();
    value["returned"] = last - first;
    value["has_more"] = last < indices.size();
    value["include_fake"] =
        options.include_fake;
    value["include_removed"] =
        options.include_removed;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table list_vehicle_fuels(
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
    const std::map<itype_id, int> stored =
        entry->fuels_left();
    const std::map<itype_id, units::power> usage =
        entry->fuel_usage();
    std::set<itype_id> ids;
    for( const auto &fuel : stored ) {
        ids.insert( fuel.first );
    }
    for( const auto &fuel : usage ) {
        ids.insert( fuel.first );
    }
    const std::size_t returned = std::min(
                                     ids.size(),
                                     maximum_fuel_entries );
    ccb::sim::WorldRuntime *const rt =
        entry->world() != nullptr ? entry->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    std::size_t index = 0;
    for( const itype_id &id : ids ) {
        if( index >= returned ) {
            break;
        }
        sol::table value = state.create_table();
        value["id"] =
            script_game_id( "item", id.str() );
        value["remaining"] =
            entry->fuel_left( here, id );
        value["capacity"] =
            entry->fuel_capacity( here, id );
        const auto usage_entry = usage.find( id );
        value["basic_consumption_milliwatts"] =
            usage_entry == usage.end() ?
            0 : units::to_milliwatt(
                usage_entry->second );
        items[index + 1] = std::move( value );
        ++index;
    }
    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["total"] = ids.size();
    value["returned"] = returned;
    value["truncated"] = returned < ids.size();
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

void validate_vehicle_name( const std::string_view name )
{
    if( name.empty() ) {
        throw std::invalid_argument(
            "services.vehicles.rename name cannot be empty" );
    }
    if( name.size() > maximum_vehicle_name_bytes ) {
        throw std::invalid_argument(
            "services.vehicles.rename name exceeds 256 bytes" );
    }
    if( std::any_of(
    name.begin(), name.end(), []( const unsigned char ch ) {
    return ch < 0x20U || ch == 0x7fU;
} ) ) {
        throw std::invalid_argument(
            "services.vehicles.rename name cannot contain "
            "control characters" );
    }
}

sol::table rename_vehicle(
    sol::this_state lua, const game_handle &handle,
    const std::string &requested_name,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    validate_vehicle_name( requested_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    vehicle *entry = resolve_vehicle(
                         handle, runtime_generation,
                         world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::string before = entry->name;
    entry->name = requested_name;
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = entry->name;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table set_cruise_velocity(
    sol::this_state lua, const game_handle &handle,
    const int requested_velocity,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( requested_velocity < -maximum_requested_velocity ||
        requested_velocity > maximum_requested_velocity ) {
        throw std::invalid_argument(
            "services.vehicles.set_cruise_velocity velocity "
            "must be within -1000000..1000000" );
    }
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
    const int minimum =
        entry->max_reverse_velocity( here );
    const int maximum =
        entry->max_velocity( here );
    const int assigned =
        std::clamp(
            requested_velocity, minimum, maximum );
    const int before = entry->cruise_velocity;
    entry->cruise_velocity = assigned;
    sol::table value = state.create_table();
    value["requested"] = requested_velocity;
    value["minimum"] = minimum;
    value["maximum"] = maximum;
    value["clamped"] =
        requested_velocity != assigned;
    value["before"] = before;
    value["after"] = assigned;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

stop_options read_stop_options(
    const sol::optional<sol::table> &requested )
{
    stop_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.vehicles.stop option keys must be strings" );
        }
        const std::string key =
            entry.first.as<std::string>();
        if( key != "motion" && key != "engines" &&
            key != "autopilot" ) {
            throw std::invalid_argument(
                "services.vehicles.stop received unknown option '" +
                key + "'" );
        }
        if( !entry.second.is<bool>() ) {
            throw std::invalid_argument(
                "services.vehicles.stop option '" + key +
                "' must be a boolean" );
        }
        const bool enabled = entry.second.as<bool>();
        if( key == "motion" ) {
            result.motion = enabled;
        } else if( key == "engines" ) {
            result.engines = enabled;
        } else {
            result.autopilot = enabled;
        }
    }
    if( !result.motion && !result.engines &&
        !result.autopilot ) {
        throw std::invalid_argument(
            "services.vehicles.stop requires at least one action" );
    }
    return result;
}

sol::table stop_vehicle(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const stop_options options =
        read_stop_options( requested );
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
    sol::table before =
        snapshot_live_vehicle(
            state, rt, here, *entry );
    if( options.motion ) {
        entry->stop( here );
        entry->cruise_velocity = 0;
    }
    if( options.engines ) {
        entry->stop_engines( here );
    }
    if( options.autopilot ) {
        entry->autopilot_on = false;
        entry->is_autodriving = false;
        entry->is_following = false;
        entry->is_patrolling = false;
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] =
        snapshot_live_vehicle(
            state, rt, here, *entry );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table set_vehicle_tracking(
    sol::this_state lua, const game_handle &handle,
    const bool enabled,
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
    const bool before = entry->tracking_on;
    if( before != enabled ) {
        entry->toggle_tracking();
    }
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = entry->tracking_on;
    value["changed"] = before != entry->tracking_on;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table set_vehicle_part_enabled(
    sol::this_state lua, const game_handle &vehicle_handle,
    const game_handle &part_handle, const bool enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    vehicle *entry = resolve_vehicle(
                         vehicle_handle, runtime_generation,
                         world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const native_handle_result<vehicle_part> resolved_part =
        part_handle.resolve_vehicle_part_for_vehicle(
            vehicle_handle, runtime_generation, world_generation );
    if( !resolved_part ) {
        return make_game_error_result( state, *resolved_part.error );
    }
    vehicle_part &part = *resolved_part.value;
    const int part_index = entry->index_of_part( &part, true );
    if( part_index < 0 ) {
        return make_game_error_result( state, {
            "stale_vehicle_part",
            "The exact VehiclePart is no longer owned by this Vehicle"
        } );
    }
    if( part.removed || part.is_fake ) {
        return make_game_error_result(
        state, game_handle_error{
            "invalid_part",
            "The requested vehicle part is removed or synthetic"
        } );
    }
    if( enabled && !part.is_available() ) {
        return make_game_error_result(
        state, game_handle_error{
            "unavailable",
            "The requested vehicle part cannot be enabled"
        } );
    }
    ccb::sim::WorldRuntime *const rt =
        entry->world() != nullptr ? entry->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    sol::table before =
        snapshot_live_part(
            state, here, *entry,
            part_index, runtime_generation,
            world_generation );
    bool changed = false;
    if( part.is_engine() ) {
        changed = entry->start_engine(
                      here, part, enabled );
        if( changed && enabled ) {
            entry->engine_on = true;
        } else if( changed ) {
            bool any_engine_enabled = false;
            for( int index = 0;
                 index < entry->part_count(); ++index ) {
                const vehicle_part &candidate =
                    entry->part( index );
                if( candidate.is_engine() &&
                    candidate.enabled &&
                    candidate.is_available() ) {
                    any_engine_enabled = true;
                    break;
                }
            }
            entry->engine_on =
                any_engine_enabled;
        }
    } else if( part.enabled != enabled ) {
        part.enabled = enabled;
        changed = true;
    }
    entry->refresh();
    const native_handle_result<vehicle_part> after_part =
        part_handle.resolve_vehicle_part_for_vehicle(
            vehicle_handle, runtime_generation, world_generation );
    sol::table value = state.create_table();
    value["changed"] = changed;
    value["before"] = std::move( before );
    value["vehicle"] = vehicle_handle;
    if( after_part ) {
        const int after_index = entry->index_of_part( after_part.value, true );
        if( after_index >= 0 ) {
            value["after"] = snapshot_live_part(
                                 state, here, *entry, after_index,
                                 runtime_generation, world_generation );
            value["part"] = make_vehicle_part_handle(
                                *entry, after_index, runtime_generation,
                                world_generation );
            value["part_stale"] = false;
        } else {
            value["after"] = sol::nil;
            value["part"] = sol::nil;
            value["part_stale"] = true;
        }
    } else {
        value["after"] = sol::nil;
        value["part"] = sol::nil;
        value["part_stale"] = true;
        value["part_error"] = after_part.error->code;
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

int prototype_value( const script_game_id &id, const bool post_cataclysm )
{
    require_vehicle_prototype_id( id, "services.vehicles.prototype_value" );
    const vehicle_prototype &prototype = vproto_id( id.value() ).obj();
    return prototype.blueprint ?
           vehicle_part_base_price( *prototype.blueprint, post_cataclysm ) : 0;
}

sol::table live_vehicle_value(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    bool post_cataclysm = true;
    bool include_liquid_engine_fuel = true;
    if( requested ) {
        post_cataclysm = requested->get_or( "post_cataclysm", post_cataclysm );
        include_liquid_engine_fuel = requested->get_or(
                                         "include_liquid_engine_fuel",
                                         include_liquid_engine_fuel );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    vehicle *entry = resolve_vehicle(
                         handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const int parts = vehicle_part_base_price( *entry, post_cataclysm );
    const int fuel = post_cataclysm && include_liquid_engine_fuel ?
                     vehicle_tank_fuel_price_postapoc( *entry ) : 0;
    sol::table value = state.create_table();
    value["parts_cents"] = parts;
    value["liquid_engine_fuel_cents"] = fuel;
    value["total_cents"] = parts + fuel;
    value["post_cataclysm"] = post_cataclysm;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::vehicles_detail

#endif // CATA_ENABLE_LUA_PLATFORM
