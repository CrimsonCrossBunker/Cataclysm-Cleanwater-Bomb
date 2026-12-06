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
bool require_boolean_option(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key )
{
    if( !value.is<bool>() ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' must be a boolean" );
    }
    return value.as<bool>();
}

std::string require_string_option(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key )
{
    if( !value.is<std::string>() ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' must be a string" );
    }
    return value.as<std::string>();
}

script_game_id require_id_option(
    const sol::object &value,
    const std::string &kind,
    const std::string &api_name,
    const std::string &key )
{
    if( !value.is<script_game_id>() ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' requires GameId<" + kind + ">" );
    }
    const script_game_id result =
        value.as<script_game_id>();
    require_id_kind(
        result, kind,
        api_name + " option '" + key + "'" );
    if( !result.is_valid() ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' requires a valid GameId<" +
            kind + ">" );
    }
    return result;
}

script_tripoint_coord require_coord_option(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key )
{
    if( !value.is<script_tripoint_coord>() ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' requires a Tripoint" );
    }
    return value.as<script_tripoint_coord>();
}

zone_create_options read_zone_create_options(
    const sol::table &requested )
{
    const std::string api_name =
        "services.zones.create";
    zone_create_options result;
    bool kind_seen = false;
    for( const auto &entry : requested ) {
        const sol::object key_object =
            entry.first;
        if( key_object.get_type() !=
            sol::type::string ) {
            throw std::invalid_argument(
                api_name +
                " option keys must be strings" );
        }
        const std::string key =
            key_object.as<std::string>();
        const sol::object value =
            entry.second;
        if( key == "name" ) {
            result.name =
                require_string_option(
                    value, api_name, key );
        } else if( key == "type" ) {
            result.type =
                zone_type_id(
                    require_id_option(
                        value, "zone",
                        api_name, key ).value() );
        } else if( key == "faction" ) {
            result.faction =
                faction_id(
                    require_id_option(
                        value, "faction",
                        api_name, key ).value() );
        } else if( key == "start" ) {
            result.start =
                require_coord_option(
                    value, api_name, key );
        } else if( key == "end" ) {
            result.end =
                require_coord_option(
                    value, api_name, key );
        } else if( key == "invert" ) {
            result.invert =
                require_boolean_option(
                    value, api_name, key );
        } else if( key == "enabled" ) {
            result.enabled =
                require_boolean_option(
                    value, api_name, key );
        } else if( key == "kind" ) {
            result.kind =
                require_string_option(
                    value, api_name, key );
            kind_seen = true;
            if( !valid_zone_kind( result.kind ) ) {
                throw std::invalid_argument(
                    api_name +
                    " option 'kind' must be one of 'global', 'personal', or 'vehicle'" );
            }
        } else if( key == "personal" ) {
            throw std::invalid_argument(
                api_name +
                " option 'personal' is no longer supported; use 'kind'" );
        } else {
            throw std::invalid_argument(
                api_name +
                " received unknown option '" +
                key + "'" );
        }
    }
    if( !kind_seen ) {
        throw std::invalid_argument(
            api_name +
            " requires option 'kind'" );
    }
    validate_zone_name(
        result.name, api_name );
    if( !result.type ) {
        throw std::invalid_argument(
            api_name +
            " requires option 'type'" );
    }
    if( !result.start || !result.end ) {
        throw std::invalid_argument(
            api_name +
            " requires options 'start' and 'end'" );
    }
    if( result.kind == "personal" &&
        !result.type->obj().can_be_personal ) {
        throw std::invalid_argument(
            api_name +
            " type does not support personal zones" );
    }
    return result;
}

sol::table snapshot_option_descriptions(
    sol::state_view lua, const zone_data &entry )
{
    const std::vector <
    std::pair<std::string, std::string >> descriptions =
                                           entry.options().get_descriptions();
    const std::size_t returned =
        std::min<std::size_t>(
            descriptions.size(),
            maximum_nested_values );
    sol::table items = lua.create_table(
                           static_cast<int>(
                               returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        sol::table description =
            lua.create_table();
        description["label"] =
            descriptions[index].first;
        description["value"] =
            descriptions[index].second;
        items[index + 1] =
            std::move( description );
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = descriptions.size();
    result["returned"] = returned;
    result["truncated"] =
        returned < descriptions.size();
    return result;
}

sol::table snapshot_zone(
    sol::state_view lua, zone_data &entry,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( invalid_native_zone_state(
            entry.get_is_personal(), entry.get_is_vehicle() ) ) {
        throw std::runtime_error(
            "Cannot snapshot a zone that is both personal and vehicle" );
    }
    sol::table result = lua.create_table();
    result["token"] =
        make_zone_token(
            entry, runtime_generation,
            world_generation );
    result["name"] = entry.get_name();
    result["type"] =
        script_game_id(
            "zone", entry.get_type().str() );
    const ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    result["type_name"] =
        ( world != nullptr && world->zones() != nullptr )
        ? world->zones()->get_name_from_type(
            entry.get_type() )
        : entry.get_type().str();
    result["faction"] =
        script_game_id(
            "faction",
            entry.get_faction().str() );
    result["start"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            entry.get_start_point().raw() );
    result["end"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            entry.get_end_point().raw() );
    if( entry.get_is_personal() ) {
        result["relative_start"] =
            script_tripoint_coord::from_native(
                coords::origin::relative,
                coords::scale::map_square,
                entry.get_personal_start_point().raw() );
        result["relative_end"] =
            script_tripoint_coord::from_native(
                coords::origin::relative,
                coords::scale::map_square,
                entry.get_personal_end_point().raw() );
    } else {
        result["relative_start"] = sol::nil;
        result["relative_end"] = sol::nil;
    }
    result["center"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            entry.get_center_point().raw() );
    result["invert"] = entry.get_invert();
    result["enabled"] =
        entry.get_enabled();
    result["temporarily_disabled"] =
        entry.get_temporarily_disabled();
    result["displayed"] =
        entry.get_is_displayed();
    result["vehicle"] =
        entry.get_is_vehicle();
    result["personal"] =
        entry.get_is_personal();
    result["kind"] =
        zone_kind(
            entry.get_is_personal(),
            entry.get_is_vehicle() );
    result["has_options"] =
        entry.has_options();
    result["options"] =
        snapshot_option_descriptions(
            lua, entry );
    return result;
}

sol::table create_zone(
    sol::this_state lua,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    const zone_create_options options =
        read_zone_create_options( requested );
    if( options.kind == "vehicle" ) {
        return make_game_error_result(
        state, {
            "unsupported_vehicle_mutation",
            "Vehicle-bound zones cannot be created through services.zones.create"
        } );
    }
    script_zone_token identity;
    identity.runtime = runtime_generation;
    identity.world_generation =
        world_generation;
    identity.faction =
        options.faction.str();
    identity.type =
        options.type->str();
    identity.name =
        options.name;
    identity.personal =
        options.kind == "personal";
    identity.vehicle =
        options.kind == "vehicle";

    std::optional<std::pair<
    tripoint_abs_ms, tripoint_abs_ms>>
                                    absolute_bounds;
    std::optional<std::pair<
    tripoint_rel_ms, tripoint_rel_ms>>
                                    relative_bounds;
    if( options.kind == "personal" ) {
        relative_bounds =
            normalize_zone_bounds(
                require_relative_ms(
                    *options.start,
                    "services.zones.create" ),
                require_relative_ms(
                    *options.end,
                    "services.zones.create" ),
                "services.zones.create" );
        identity.personal_start =
            relative_bounds->first;
        identity.personal_end =
            relative_bounds->second;
    } else {
        absolute_bounds =
            normalize_zone_bounds(
                require_absolute_ms(
                    *options.start,
                    "services.zones.create" ),
                require_absolute_ms(
                    *options.end,
                    "services.zones.create" ),
                "services.zones.create" );
        identity.start =
            absolute_bounds->first;
        identity.end =
            absolute_bounds->second;
    }

    const ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr || world->zones() == nullptr ) {
        return make_game_error_result(
        state, {
            "unavailable", "No active game is available"
        } );
    }
    zone_manager &manager = *world->zones();
    for( zone_data &entry :
         manager.get_zones(
             options.faction ) ) {
        if( token_matches_zone(
                identity, entry ) ) {
            return make_game_error_result(
            sol::state_view( lua ), {
                "duplicate_zone",
                "An identical native zone already exists"
            } );
        }
    }

    zone_data *created = nullptr;
    if( relative_bounds ) {
        created = manager.add(
                      options.name, *options.type,
                      options.faction, options.invert,
                      options.enabled,
                      relative_bounds->first,
                      relative_bounds->second );
    } else {
        created = manager.add(
                      options.name, *options.type,
                      options.faction, options.invert,
                      options.enabled,
                      absolute_bounds->first,
                      absolute_bounds->second,
                      nullptr, true, nullptr, false );
    }

    if( created == nullptr ) {
        return make_game_error_result(
        state, {
            "creation_failed",
            "The native zone could not be created"
        } );
    }
    const script_zone_token created_token =
        make_zone_token(
            *created, runtime_generation,
            world_generation );
    if( !token_matches_zone(
            identity, *created ) ||
        created_token.lifetime_identity.expired() ||
        !token_owns_zone(
            created_token, *created ) ) {
        const bool vehicle =
            created->get_is_vehicle();
        const bool removed =
            manager.remove( *created );
        if( !removed ) {
            return make_game_error_result(
            state, {
                "rollback_failed",
                "The native zone could not be rolled back after creation failed"
            } );
        }
        if( !vehicle ) {
            manager.cache_data();
        }
        return make_game_error_result(
        state, {
            "creation_failed",
            "The native zone did not retain the requested identity after creation"
        } );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_zone(
                       state, *created,
                       runtime_generation,
                       world_generation ) ) );
}

bool duplicate_zone_exists(
    const ccb::sim::WorldRuntime *world,
    const script_zone_token &identity,
    const zone_data *excluded )
{
    if( world == nullptr || world->zones() == nullptr ) {
        return false;
    }
    for( zone_data &candidate :
         world->zones()->get_zones(
             faction_id(
                 identity.faction ) ) ) {
        if( &candidate != excluded &&
            token_matches_zone(
                identity, candidate ) ) {
            return true;
        }
    }
    return false;
}

void recache_zone_state(
    const ccb::sim::WorldRuntime *world,
    const bool vehicle )
{
    if( world == nullptr || world->zones() == nullptr ) {
        return;
    }
    zone_manager &manager = *world->zones();
    if( vehicle ) {
        manager.cache_vzones();
    } else {
        manager.cache_data();
    }
}

} // namespace cata::lua_platform::zones_detail

#endif // CATA_ENABLE_LUA_PLATFORM
