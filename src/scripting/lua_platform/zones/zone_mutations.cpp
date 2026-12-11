#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_zones.h"

#include "domains/map/point.h"
#include "domains/systems/type_id.h"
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

#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"

#include "scripting/lua_platform/zones/zones_internal.h"
#include "sim/world/world_runtime.h"
namespace cata::lua_platform::zones_detail
{
sol::table rename_zone(
    sol::this_state lua,
    const script_zone_token &token,
    const std::string &requested_name,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    validate_zone_name(
        requested_name,
        "services.zones.rename" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    zone_data *entry = resolve_zone(
                           token,
                           runtime_generation,
                           world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }
    if( entry->get_is_vehicle() ) {
        return make_game_error_result(
        state, {
            "unsupported_vehicle_mutation",
            "Vehicle zones are read-only and cannot be mutated through services.zones"
        } );
    }
    script_zone_token future = token;
    future.name = requested_name;
    if( duplicate_zone_exists(
            runtime_generation.world_runtime(),
            future, entry ) ) {
        return make_game_error_result(
        state, {
            "duplicate_zone",
            "Renaming would duplicate another native zone"
        } );
    }
    const std::string before =
        entry->get_name();
    zone_manager *const zm = runtime_generation.world_runtime()->zones();
    const bool changed = zm != nullptr &&
        entry->set_name(
            *zm, requested_name );
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] =
        entry->get_name();
    value["changed"] = changed;
    value["zone"] =
        snapshot_zone(
            state, *entry,
            runtime_generation,
            world_generation );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table set_zone_enabled(
    sol::this_state lua,
    const script_zone_token &token,
    const bool enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    zone_data *entry = resolve_zone(
                           token,
                           runtime_generation,
                           world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }
    if( entry->get_is_vehicle() ) {
        return make_game_error_result(
        state, {
            "unsupported_vehicle_mutation",
            "Vehicle zones are read-only and cannot be mutated through services.zones"
        } );
    }
    const bool before_enabled =
        entry->get_enabled();
    const bool before_temporary =
        entry->get_temporarily_disabled();
    if( zone_manager *const zm = runtime_generation.world_runtime()->zones() ) {
        entry->set_enabled( *zm, enabled );
        entry->set_temporary_disabled( *zm, false );
    }
    recache_zone_state(
        runtime_generation.world_runtime(),
        entry->get_is_vehicle() );

    sol::table value = state.create_table();
    value["before"] = before_enabled;
    value["after"] =
        entry->get_enabled();
    value["temporary_before"] =
        before_temporary;
    value["temporary_after"] =
        entry->get_temporarily_disabled();
    value["changed"] =
        before_enabled !=
        entry->get_enabled() ||
        before_temporary !=
        entry->get_temporarily_disabled();
    value["zone"] =
        snapshot_zone(
            state, *entry,
            runtime_generation,
            world_generation );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table set_zone_temporary_disabled(
    sol::this_state lua,
    const script_zone_token &token,
    const bool disabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    zone_data *entry = resolve_zone(
                           token,
                           runtime_generation,
                           world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }
    if( entry->get_is_vehicle() ) {
        return make_game_error_result(
        state, {
            "unsupported_vehicle_mutation",
            "Vehicle zones are read-only and cannot be mutated through services.zones"
        } );
    }
    const bool before_enabled =
        entry->get_enabled();
    const bool before_temporary =
        entry->get_temporarily_disabled();
    if( zone_manager *const zm = runtime_generation.world_runtime()->zones() ) {
        entry->set_enabled( *zm, !disabled );
        entry->set_temporary_disabled( *zm, disabled );
    }
    recache_zone_state(
        runtime_generation.world_runtime(),
        entry->get_is_vehicle() );

    sol::table value = state.create_table();
    value["before"] =
        before_temporary;
    value["after"] =
        entry->get_temporarily_disabled();
    value["enabled_before"] =
        before_enabled;
    value["enabled_after"] =
        entry->get_enabled();
    value["changed"] =
        before_enabled !=
        entry->get_enabled() ||
        before_temporary !=
        entry->get_temporarily_disabled();
    value["zone"] =
        snapshot_zone(
            state, *entry,
            runtime_generation,
            world_generation );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table set_zone_position(
    sol::this_state lua,
    const script_zone_token &token,
    const script_tripoint_coord &requested_start,
    const script_tripoint_coord &requested_end,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    zone_data *entry = resolve_zone(
                           token,
                           runtime_generation,
                           world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }
    if( entry->get_is_vehicle() ) {
        return make_game_error_result(
        state, {
            "unsupported_vehicle_mutation",
            "Vehicle zones are read-only and cannot be mutated through services.zones"
        } );
    }

    sol::table value = state.create_table();
    script_zone_token future = token;
    bool changed = false;
    if( entry->get_is_personal() ) {
        const std::pair <
        tripoint_rel_ms, tripoint_rel_ms > bounds =
            normalize_zone_bounds(
                require_relative_ms(
                    requested_start,
        "services.zones.set_position" ),
                require_relative_ms(
                    requested_end,
        "services.zones.set_position" ),
        "services.zones.set_position" );
        future.personal_start =
            bounds.first;
        future.personal_end =
            bounds.second;
        if( duplicate_zone_exists(
                runtime_generation.world_runtime(),
                future, entry ) ) {
            return make_game_error_result(
            state, {
                "duplicate_zone",
                "Moving would duplicate another native zone"
            } );
        }
        const tripoint_rel_ms before_start =
            entry->get_personal_start_point();
        const tripoint_rel_ms before_end =
            entry->get_personal_end_point();
        changed =
            before_start != bounds.first ||
            before_end != bounds.second;
        if( zone_manager *const zm = runtime_generation.world_runtime()->zones() ) {
            entry->set_position( *zm, bounds );
        }
        value["before_start"] =
            script_tripoint_coord::from_native(
                coords::origin::relative,
                coords::scale::map_square,
                before_start.raw() );
        value["before_end"] =
            script_tripoint_coord::from_native(
                coords::origin::relative,
                coords::scale::map_square,
                before_end.raw() );
        value["after_start"] =
            script_tripoint_coord::from_native(
                coords::origin::relative,
                coords::scale::map_square,
                entry->get_personal_start_point().raw() );
        value["after_end"] =
            script_tripoint_coord::from_native(
                coords::origin::relative,
                coords::scale::map_square,
                entry->get_personal_end_point().raw() );
    } else {
        const std::pair <
        tripoint_abs_ms, tripoint_abs_ms > bounds =
            normalize_zone_bounds(
                require_absolute_ms(
                    requested_start,
        "services.zones.set_position" ),
                require_absolute_ms(
                    requested_end,
        "services.zones.set_position" ),
        "services.zones.set_position" );
        future.start =
            bounds.first;
        future.end =
            bounds.second;
        if( duplicate_zone_exists(
                runtime_generation.world_runtime(),
                future, entry ) ) {
            return make_game_error_result(
            state, {
                "duplicate_zone",
                "Moving would duplicate another native zone"
            } );
        }
        const tripoint_abs_ms before_start =
            entry->get_start_point();
        const tripoint_abs_ms before_end =
            entry->get_end_point();
        changed =
            before_start != bounds.first ||
            before_end != bounds.second;
        if( zone_manager *const zm = runtime_generation.world_runtime()->zones() ) {
            entry->set_position( *zm, bounds );
        }
        value["before_start"] =
            script_tripoint_coord::from_native(
                coords::origin::abs,
                coords::scale::map_square,
                before_start.raw() );
        value["before_end"] =
            script_tripoint_coord::from_native(
                coords::origin::abs,
                coords::scale::map_square,
                before_end.raw() );
        value["after_start"] =
            script_tripoint_coord::from_native(
                coords::origin::abs,
                coords::scale::map_square,
                entry->get_start_point().raw() );
        value["after_end"] =
            script_tripoint_coord::from_native(
                coords::origin::abs,
                coords::scale::map_square,
                entry->get_end_point().raw() );
    }
    value["changed"] = changed;
    value["zone"] =
        snapshot_zone(
            state, *entry,
            runtime_generation,
            world_generation );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table remove_zone(
    sol::this_state lua,
    const script_zone_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    zone_data *entry = resolve_zone(
                           token,
                           runtime_generation,
                           world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }
    if( entry->get_is_vehicle() ) {
        return make_game_error_result(
        state, {
            "unsupported_vehicle_mutation",
            "Vehicle zones are read-only and cannot be mutated through services.zones"
        } );
    }
    sol::table removed =
        snapshot_zone(
            state, *entry,
            runtime_generation,
            world_generation );
    const ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr || world->zones() == nullptr ) {
        return make_game_error_result(
        state, {
            "unavailable", "No active zone manager is available"
        } );
    }
    const bool vehicle =
        entry->get_is_vehicle();
    if( !world->zones()->remove(
            *entry ) ) {
        return make_game_error_result(
        state, {
            "remove_failed",
            "The native zone could not be removed"
        } );
    }
    if( !vehicle ) {
        world->zones()->
        cache_data();
    }
    sol::table value = state.create_table();
    value["removed"] = true;
    value["zone"] =
        std::move( removed );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

std::vector<zone_match> matching_zones(
    const ccb::sim::WorldRuntime *world,
    const zone_list_options &options,
    const std::optional<tripoint_abs_ms> &position )
{
    if( world == nullptr || world->zones() == nullptr ) {
        return {};
    }
    const std::string query =
        lowercase_ascii( options.query );
    std::vector<zone_manager::ref_zone_data> zones =
        world->zones()->get_zones(
            options.faction );
    std::vector<zone_match> result;
    result.reserve( zones.size() );
    for( zone_data &entry : zones ) {
        if( invalid_native_zone_state(
                entry.get_is_personal(), entry.get_is_vehicle() ) ) {
            continue;
        }
        if( options.type &&
            entry.get_type() !=
            *options.type ) {
            continue;
        }
        if( options.kind &&
            zone_kind(
                entry.get_is_personal(),
                entry.get_is_vehicle() ) != *options.kind ) {
            continue;
        }
        if( position &&
            !entry.has_inside( *position ) ) {
            continue;
        }
        if( !query.empty() &&
            lowercase_ascii(
                entry.get_name() ).find(
                query ) == std::string::npos &&
            lowercase_ascii(
                entry.get_type().str() ).find(
                query ) == std::string::npos ) {
            continue;
        }
        result.push_back( { &entry } );
    }
    std::stable_sort(
        result.begin(), result.end(),
    []( const zone_match & lhs, const zone_match & rhs ) {
        const zone_data &lhs_zone = *lhs.zone;
        const zone_data &rhs_zone = *rhs.zone;
        const tripoint_abs_ms lhs_start =
            lhs_zone.get_start_point();
        const tripoint_abs_ms lhs_end =
            lhs_zone.get_end_point();
        const tripoint_abs_ms rhs_start =
            rhs_zone.get_start_point();
        const tripoint_abs_ms rhs_end =
            rhs_zone.get_end_point();
        return std::make_tuple(
                   zone_kind(
                       lhs_zone.get_is_personal(),
                       lhs_zone.get_is_vehicle() ),
                   lhs_zone.get_faction().str(),
                   lhs_zone.get_type().str(),
                   lhs_zone.get_name(),
                   lhs_start.x(),
                   lhs_start.y(),
                   lhs_start.z(),
                   lhs_end.x(),
                   lhs_end.y(),
                   lhs_end.z() ) <
               std::make_tuple(
                   zone_kind(
                       rhs_zone.get_is_personal(),
                       rhs_zone.get_is_vehicle() ),
                   rhs_zone.get_faction().str(),
                   rhs_zone.get_type().str(),
                   rhs_zone.get_name(),
                   rhs_start.x(),
                   rhs_start.y(),
                   rhs_start.z(),
                   rhs_end.x(),
                   rhs_end.y(),
                   rhs_end.z() );
    } );
    return result;
}

sol::table list_zone_matches(
    sol::this_state lua,
    const zone_list_options &options,
    const std::optional<tripoint_abs_ms> &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::vector<zone_match> matches =
        matching_zones( runtime_generation.world_runtime(), options, position );
    const std::size_t first =
        std::min<std::size_t>(
            options.offset, matches.size() );
    const std::size_t last =
        std::min<std::size_t>(
            first + options.limit,
            matches.size() );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>(
                               last - first ), 0 );
    for( std::size_t index = first;
         index < last; ++index ) {
        items[index - first + 1] =
            snapshot_zone(
                state, *matches[index].zone,
                runtime_generation,
                world_generation );
    }
    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["faction"] =
        script_game_id(
            "faction",
            options.faction.str() );
    value["offset"] = options.offset;
    value["limit"] = options.limit;
    value["total"] = matches.size();
    value["returned"] = last - first;
    value["has_more"] =
        last < matches.size();
    if( position ) {
        value["position"] =
            script_tripoint_coord::from_native(
                coords::origin::abs,
                coords::scale::map_square,
                position->raw() );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table list_zones(
    sol::this_state lua,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    return list_zone_matches(
               lua,
               read_zone_list_options(
                   requested, "services.zones.list" ),
               std::nullopt,
               runtime_generation,
               world_generation );
}

sol::table zones_at(
    sol::this_state lua,
    const script_tripoint_coord &position,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    return list_zone_matches(
               lua,
               read_zone_list_options(
                   requested, "services.zones.at" ),
               require_absolute_ms(
                   position, "services.zones.at" ),
               runtime_generation,
               world_generation );
}

sol::table get_zone(
    sol::this_state lua,
    const script_zone_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    zone_data *entry = resolve_zone(
                           token,
                           runtime_generation,
                           world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_zone(
                       state, *entry,
                       runtime_generation,
                       world_generation ) ) );
}

sol::table zone_contains(
    sol::this_state lua,
    const script_zone_token &token,
    const script_tripoint_coord &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const tripoint_abs_ms native_position =
        require_absolute_ms(
            position, "services.zones.contains" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    zone_data *entry = resolve_zone(
                           token,
                           runtime_generation,
                           world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   entry->has_inside(
                       native_position ) ) );
}

} // namespace cata::lua_platform::zones_detail

#endif // CATA_ENABLE_LUA_PLATFORM
