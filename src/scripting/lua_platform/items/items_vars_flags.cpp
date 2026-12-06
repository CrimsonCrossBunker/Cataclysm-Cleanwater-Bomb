#include "scripting/lua_platform/items/items_internal.h"
#include "domains/items/item_reload.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{

static void validate_item_var_key(
    std::string_view key, const std::string &api_name )
{
    if( key.empty() ||
        key.size() > maximum_item_var_key_bytes ) {
        throw std::invalid_argument(
            api_name + " key must contain 1 to 128 bytes" );
    }
    if( std::any_of(
            key.begin(), key.end(),
    []( const unsigned char ch ) {
    return ch < 0x20U || ch == 0x7fU;
} ) ) {
        throw std::invalid_argument(
            api_name + " key cannot contain control characters" );
    }
}

static sol::table item_var_to_lua(
    sol::state_view lua, const diag_value &value )
{
    sol::table result = lua.create_table();
    if( value.is_dbl() ) {
        result["kind"] = "number";
        result["value"] = value.dbl();
    } else if( value.is_str() ) {
        result["kind"] = "string";
        result["value"] =
            bounded_item_text( value.str() );
    } else if( value.is_tripoint() ) {
        result["kind"] = "coordinate";
        result["value"] =
            script_tripoint_coord::from_native(
                coords::origin::abs,
                coords::scale::map_square,
                value.tripoint().raw() );
    } else if( value.is_empty() ) {
        result["kind"] = "empty";
    } else {
        result["kind"] = "unsupported";
        result["display"] =
            bounded_item_text( value.to_string() );
    }
    return result;
}

sol::table get_item_var(
    sol::this_state lua, const game_handle &handle,
    std::string_view key,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    validate_item_var_key( key, "services.items.get_var" );
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }
    const diag_value *value =
        resolved.value->maybe_get_value( key );
    if( value == nullptr ) {
        return make_game_error_result(
        state, {
            "not_found",
            "The item does not define that variable"
        } );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, item_var_to_lua(
                       state, *value ) ) );
}

static void set_item_var_value(
    item &entry, const std::string &key,
    const sol::object &requested )
{
    if( requested.is<std::string>() ) {
        const std::string value =
            requested.as<std::string>();
        if( value.size() >
            maximum_item_var_string_bytes ) {
            throw std::invalid_argument(
                "services.items.set_var string exceeds 4096 bytes" );
        }
        if( value.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.items.set_var string cannot contain NUL bytes" );
        }
        entry.set_var( key, value );
        return;
    }
    if( requested.is<script_tripoint_coord>() ) {
        const script_tripoint_coord value =
            requested.as<script_tripoint_coord>();
        if( value.native_origin() != coords::origin::abs ||
            value.native_scale() !=
            coords::scale::map_square ) {
            throw std::invalid_argument(
                "services.items.set_var coordinate must use absolute map squares" );
        }
        entry.set_var(
            key, tripoint_abs_ms( value.to_native() ) );
        return;
    }
    if( requested.is<double>() ) {
        const double value = requested.as<double>();
        if( !std::isfinite( value ) ||
            std::fabs( value ) >
            maximum_item_var_number ) {
            throw std::invalid_argument(
                "services.items.set_var number is outside its limit" );
        }
        entry.set_var( key, value );
        return;
    }
    throw std::invalid_argument(
        "services.items.set_var value must be a string, number, or absolute map-square coordinate" );
}

sol::table set_item_var(
    sol::this_state lua, const game_handle &handle,
    const std::string &key, const sol::object &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    validate_item_var_key( key, "services.items.set_var" );
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }
    sol::table value = state.create_table();
    const diag_value *before =
        resolved.value->maybe_get_value( key );
    value["existed"] = before != nullptr;
    if( before != nullptr ) {
        value["before"] =
            item_var_to_lua( state, *before );
    }
    set_item_var_value(
        *resolved.value, key, requested );
    value["after"] = item_var_to_lua(
                         state,
                         resolved.value->get_value( key ) );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table erase_item_var(
    sol::this_state lua, const game_handle &handle,
    const std::string &key,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    validate_item_var_key( key, "services.items.erase_var" );
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }
    const bool existed =
        resolved.value->has_var( key );
    if( existed ) {
        resolved.value->erase_var( key );
    }
    return make_game_value_result(
               state, sol::make_object( state, existed ) );
}

sol::table item_has_flag(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &flag,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        flag, "json_flag", "services.items.has_flag" );
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, resolved.value->has_flag(
                       flag_id( flag.value() ) ) ) );
}

sol::table item_ammo_sufficient(
    sol::this_state lua, const game_handle &item_handle,
    const game_handle &character_handle,
    const sol::optional<std::string> &method,
    const int quantity,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( quantity <= 0 || quantity > maximum_inventory_resource_quantity ) {
        throw std::invalid_argument(
            "services.items.ammo_sufficient quantity must be within 1..1000000000" );
    }
    if( method && method->size() > maximum_item_method_bytes ) {
        throw std::invalid_argument(
            "services.items.ammo_sufficient method exceeds 256 bytes" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *carrier = nullptr;
    item *resolved_item = nullptr;
    if( !resolve_exact_item_for_character(
            character_handle, item_handle, runtime_generation,
            world_generation, carrier, resolved_item, error ) ) {
        return make_game_error_result( state, *error );
    }
    const bool sufficient = method ?
                            ccb::domains::items::ammo_sufficient( *(resolved_item), 
                                carrier, *method, quantity ) :
                            ccb::domains::items::ammo_sufficient( *(resolved_item), 
                                carrier, quantity );
    return make_game_value_result(
               state, sol::make_object( state, sufficient ) );
}

sol::table item_has_ammo(
    sol::this_state lua, const game_handle &item_handle,
    const game_handle &character_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        item_handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, ccb::domains::items::ammo_sufficient( *(resolved.value),  character ) ) );
}

sol::table set_item_flag(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &flag, const bool enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        flag, "json_flag", "services.items.set_flag" );
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }
    const flag_id native( flag.value() );
    sol::table value = state.create_table();
    value["effective_before"] =
        resolved.value->has_flag( native );
    const bool own_before = resolved.value->has_own_flag( native );
    value["own_before"] = own_before;
    if( enabled ) {
        resolved.value->set_flag( native );
    } else {
        resolved.value->unset_flag( native );
    }
    value["effective_after"] =
        resolved.value->has_flag( native );
    const bool own_after = resolved.value->has_own_flag( native );
    value["own_after"] = own_after;
    value["changed"] = own_before != own_after;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
