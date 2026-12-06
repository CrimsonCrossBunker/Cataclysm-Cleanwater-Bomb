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
std::string zone_kind( const bool personal, const bool vehicle )
{
    if( vehicle ) {
        return "vehicle";
    }
    if( personal ) {
        return "personal";
    }
    return "global";
}

bool valid_zone_kind( const std::string &kind )
{
    return kind == "global" || kind == "personal" || kind == "vehicle";
}

bool invalid_native_zone_state( const bool personal, const bool vehicle )
{
    return personal && vehicle;
}

std::string lowercase_ascii( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(),
    []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    return value;
}

tripoint_abs_ms require_absolute_ms(
    const script_tripoint_coord &position,
    const std::string &api_name )
{
    if( position.native_origin() !=
        coords::origin::abs ||
        position.native_scale() !=
        coords::scale::map_square ) {
        throw std::invalid_argument(
            api_name +
            " requires an absolute map-square Tripoint" );
    }
    return tripoint_abs_ms(
               position.to_native() );
}

tripoint_rel_ms require_relative_ms(
    const script_tripoint_coord &position,
    const std::string &api_name )
{
    if( position.native_origin() !=
        coords::origin::relative ||
        position.native_scale() !=
        coords::scale::map_square ) {
        throw std::invalid_argument(
            api_name +
            " requires a relative map-square Tripoint for personal zones" );
    }
    return tripoint_rel_ms(
               position.to_native() );
}

void validate_zone_name(
    const std::string &name,
    const std::string &api_name )
{
    if( name.empty() ) {
        throw std::invalid_argument(
            api_name +
            " name cannot be empty" );
    }
    if( name.size() >
        maximum_zone_name_bytes ) {
        throw std::invalid_argument(
            api_name +
            " name exceeds 55 bytes" );
    }
}

void require_id_kind(
    const script_game_id &id,
    const std::string &kind,
    const std::string &api_name )
{
    if( id.kind() != kind ) {
        throw std::invalid_argument(
            api_name + " requires GameId<" +
            kind + ">" );
    }
}

bool token_matches_zone(
    const script_zone_token &token,
    const zone_data &entry )
{
    if( invalid_native_zone_state(
            token.personal, token.vehicle ) ||
        invalid_native_zone_state(
            entry.get_is_personal(), entry.get_is_vehicle() ) ) {
        return false;
    }
    if( entry.get_faction().str() !=
        token.faction ||
        entry.get_type().str() !=
        token.type ||
        entry.get_name() != token.name ||
        entry.get_is_personal() !=
        token.personal ||
        entry.get_is_vehicle() !=
        token.vehicle ) {
        return false;
    }
    if( token.personal ) {
        return entry.get_personal_start_point() ==
               token.personal_start &&
               entry.get_personal_end_point() ==
               token.personal_end;
    }
    return entry.get_start_point() ==
           token.start &&
           entry.get_end_point() ==
           token.end;
}

bool token_owns_zone(
    const script_zone_token &token,
    const zone_data &entry )
{
    const std::weak_ptr<const void> identity =
        entry.get_lifetime_identity();
    return !token.lifetime_identity.owner_before(
               identity ) &&
           !identity.owner_before(
               token.lifetime_identity );
}

zone_data *resolve_zone(
    const script_zone_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error )
{
    if( !token.runtime.is_active_match(
            runtime_generation ) ) {
        error = game_handle_error{
            "stale_runtime",
            "The ZoneToken belongs to an inactive or different Lua runtime"
        };
        return nullptr;
    }
    if( token.world_generation !=
        world_generation ) {
        error = game_handle_error{
            "stale_world",
            "The ZoneToken belongs to a previous world"
        };
        return nullptr;
    }
    const ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr || world->zones() == nullptr ) {
        error = game_handle_error{
            "unavailable",
            "No active zone manager is available"
        };
        return nullptr;
    }
    std::vector<zone_manager::ref_zone_data> zones =
        world->zones()->get_zones(
            faction_id( token.faction ) );
    for( zone_data &entry : zones ) {
        if( !token_matches_zone(
                token, entry ) ) {
            continue;
        }
        if( token_owns_zone(
                token, entry ) ) {
            return &entry;
        }
    }
    error = game_handle_error{
        "not_found",
        "The native zone referenced by this ZoneToken no longer exists or changed identity"
    };
    return nullptr;
}

script_zone_token make_zone_token(
    zone_data &entry,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( invalid_native_zone_state(
            entry.get_is_personal(), entry.get_is_vehicle() ) ) {
        throw std::runtime_error(
            "Cannot create a ZoneToken for a zone that is both personal and vehicle" );
    }
    script_zone_token result;
    result.runtime = runtime_generation;
    result.world_generation =
        world_generation;
    result.faction =
        entry.get_faction().str();
    result.type =
        entry.get_type().str();
    result.name =
        entry.get_name();
    result.start =
        entry.get_start_point();
    result.end =
        entry.get_end_point();
    result.personal =
        entry.get_is_personal();
    result.vehicle =
        entry.get_is_vehicle();
    result.lifetime_identity =
        entry.get_lifetime_identity();
    if( result.personal ) {
        result.personal_start =
            entry.get_personal_start_point();
        result.personal_end =
            entry.get_personal_end_point();
    }
    return result;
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
        result.offset >
        maximum_definition_offset ) {
        throw std::invalid_argument(
            "services.zones.types offset must be within 0..1000000" );
    }
    if( result.limit < 0 ) {
        throw std::invalid_argument(
            "services.zones.types limit cannot be negative" );
    }
    result.limit = std::min(
                       result.limit,
                       maximum_definition_limit );
    if( result.query.size() >
        maximum_query_bytes ) {
        throw std::invalid_argument(
            "services.zones.types query exceeds 128 bytes" );
    }
    return result;
}

sol::table snapshot_zone_type(
    sol::state_view lua,
    const zone_type &definition )
{
    sol::table result = lua.create_table();
    result["id"] =
        script_game_id(
            "zone", definition.id.str() );
    result["name"] = definition.name();
    result["description"] =
        definition.desc();
    result["can_be_personal"] =
        definition.can_be_personal;
    result["hidden"] =
        definition.hidden;
    result["loaded"] =
        definition.was_loaded;
    const field_type_str_id field =
        definition.get_field();
    if( field.is_null() ) {
        result["field"] = sol::nil;
    } else {
        result["field"] =
            script_game_id(
                "field", field.str() );
    }
    const std::size_t returned =
        std::min<std::size_t>(
            definition.src.size(),
            maximum_nested_values );
    sol::table sources = lua.create_table(
                             static_cast<int>(
                                 returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        sol::table source = lua.create_table();
        source["zone"] =
            script_game_id(
                "zone",
                definition.src[index].first.str() );
        source["mod"] =
            definition.src[index].second.str();
        sources[index + 1] =
            std::move( source );
    }
    sol::table source_page =
        lua.create_table();
    source_page["items"] =
        std::move( sources );
    source_page["total"] =
        definition.src.size();
    source_page["returned"] = returned;
    source_page["truncated"] =
        returned < definition.src.size();
    result["sources"] =
        std::move( source_page );
    return result;
}

std::vector<const zone_type *>
matching_zone_types(
    const std::string &requested_query )
{
    const std::string query =
        lowercase_ascii( requested_query );
    std::vector<const zone_type *> result;
    for( const zone_type &definition :
         zone_type::get_all() ) {
        if( query.empty() ||
            lowercase_ascii(
                definition.id.str() ).find(
                query ) != std::string::npos ||
            lowercase_ascii(
                definition.name() ).find(
                query ) != std::string::npos ) {
            result.push_back( &definition );
        }
    }
    std::sort(
        result.begin(), result.end(),
        []( const zone_type * lhs,
    const zone_type * rhs ) {
        return lhs->id.str() <
               rhs->id.str();
    } );
    return result;
}

sol::table list_zone_types(
    sol::this_state lua,
    const sol::optional<sol::table> &requested )
{
    const definition_options options =
        read_definition_options( requested );
    const std::vector<const zone_type *> definitions =
        matching_zone_types( options.query );
    const std::size_t first =
        std::min<std::size_t>(
            options.offset, definitions.size() );
    const std::size_t last =
        std::min<std::size_t>(
            first + options.limit,
            definitions.size() );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>(
                               last - first ), 0 );
    for( std::size_t index = first;
         index < last; ++index ) {
        items[index - first + 1] =
            snapshot_zone_type(
                state, *definitions[index] );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["offset"] = options.offset;
    result["limit"] = options.limit;
    result["total"] = definitions.size();
    result["returned"] = last - first;
    result["has_more"] =
        last < definitions.size();
    return result;
}

sol::table get_zone_type(
    sol::this_state lua,
    const script_game_id &id )
{
    require_id_kind(
        id, "zone", "services.zones.type" );
    const zone_type_id native_id(
        id.value() );
    if( !native_id.is_valid() ) {
        throw std::invalid_argument(
            "services.zones.type requires a valid GameId<zone>" );
    }
    return snapshot_zone_type(
               sol::state_view( lua ),
               native_id.obj() );
}

script_game_id read_table_id(
    const sol::table &table,
    const std::string &key,
    const std::string &kind,
    const std::string &api_name )
{
    const sol::object value = table[key];
    if( !value.is<script_game_id>() ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' requires GameId<" + kind + ">" );
    }
    const script_game_id result =
        value.as<script_game_id>();
    require_id_kind(
        result, kind, api_name +
        " option '" + key + "'" );
    return result;
}

zone_list_options read_zone_list_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name )
{
    zone_list_options result;
    if( requested ) {
        result.offset = requested->get_or(
                            "offset", result.offset );
        result.limit = requested->get_or(
                           "limit", result.limit );
        result.query = requested->get_or(
                           "query", result.query );
        const sol::object faction_value =
            ( *requested )["faction"];
        if( faction_value.valid() &&
            faction_value.get_type() !=
            sol::type::nil ) {
            const script_game_id faction =
                read_table_id(
                    *requested, "faction",
                    "faction", api_name );
            if( !faction.is_valid() ) {
                throw std::invalid_argument(
                    api_name +
                    " option 'faction' requires a valid GameId<faction>" );
            }
            result.faction =
                faction_id( faction.value() );
        }
        const sol::object type_value =
            ( *requested )["type"];
        if( type_value.valid() &&
            type_value.get_type() !=
            sol::type::nil ) {
            const script_game_id type =
                read_table_id(
                    *requested, "type",
                    "zone", api_name );
            const zone_type_id native_type(
                type.value() );
            if( !native_type.is_valid() ) {
                throw std::invalid_argument(
                    api_name +
                    " option 'type' requires a valid GameId<zone>" );
            }
            result.type = native_type;
        }
        const sol::object kind_value =
            ( *requested )["kind"];
        if( kind_value.valid() &&
            kind_value.get_type() !=
            sol::type::nil ) {
            if( !kind_value.is<std::string>() ) {
                throw std::invalid_argument(
                    api_name + " option 'kind' must be a string" );
            }
            result.kind = kind_value.as<std::string>();
            if( !valid_zone_kind( *result.kind ) ) {
                throw std::invalid_argument(
                    api_name +
                    " option 'kind' must be one of 'global', 'personal', or 'vehicle'" );
            }
        }
    }
    if( result.offset < 0 ||
        result.offset > maximum_zone_offset ) {
        throw std::invalid_argument(
            api_name +
            " offset must be within 0..1000000" );
    }
    if( result.limit < 0 ) {
        throw std::invalid_argument(
            api_name +
            " limit cannot be negative" );
    }
    result.limit = std::min(
                       result.limit,
                       maximum_zone_limit );
    if( result.query.size() >
        maximum_query_bytes ) {
        throw std::invalid_argument(
            api_name +
            " query exceeds 128 bytes" );
    }
    return result;
}

} // namespace cata::lua_platform::zones_detail

#endif // CATA_ENABLE_LUA_PLATFORM
