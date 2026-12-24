#include "scripting/lua_platform/items/items_internal.h"
#include "domains/items/item_reload.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{

struct item_fault_options {
    bool force = false;
    bool message = true;
    std::optional<game_handle> holder;
};

static item_fault_options read_item_fault_options(
    const sol::optional<sol::table> &requested )
{
    item_fault_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &field : *requested ) {
        if( field.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.items fault option names must be strings" );
        }
        const std::string key = field.first.as<std::string>();
        if( key == "force" ) {
            result.force = boolean_option(
                               field.second, key,
                               "services.items.set_fault" );
        } else if( key == "message" ) {
            result.message = boolean_option(
                                 field.second, key,
                                 "services.items.set_fault" );
        } else if( key == "holder" ) {
            if( !field.second.is<game_handle>() ) {
                throw std::invalid_argument(
                    "services.items fault option 'holder' must be a GameHandle" );
            }
            result.holder = field.second.as<game_handle>();
        } else {
            throw std::invalid_argument(
                "services.items.set_fault received unknown option '" + key + "'" );
        }
    }
    return result;
}

static Character *resolve_fault_holder(
    const std::optional<game_handle> &holder, item &entry,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error )
{
    if( !holder ) {
        return nullptr;
    }
    Character *character = resolve_exact_character(
                               *holder, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return nullptr;
    }
    if( !character->has_item( entry ) ) {
        error = game_handle_error{
            "not_owned",
            "The fault holder does not own the referenced item"
        };
        return nullptr;
    }
    return character;
}

static std::vector<std::string> item_fault_names(
    const item &entry )
{
    std::vector<std::string> result;
    result.reserve( entry.faults.size() );
    for( const fault_id &fault : entry.faults ) {
        result.push_back( fault.str() );
    }
    return result;
}

struct item_activation_options {
    std::optional<tripoint_abs_ms> target;
};

static item_activation_options read_item_activation_options(
    const sol::optional<sol::table> &requested )
{
    item_activation_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &field : *requested ) {
        if( field.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.items.activate option names must be strings" );
        }
        const std::string key = field.first.as<std::string>();
        if( key != "target" ) {
            throw std::invalid_argument(
                "services.items.activate received unknown option '" + key + "'" );
        }
        if( !field.second.is<script_tripoint_coord>() ) {
            throw std::invalid_argument(
                "services.items.activate option 'target' must be a Tripoint" );
        }
        const script_tripoint_coord target =
            field.second.as<script_tripoint_coord>();
        if( target.native_origin() != coords::origin::abs ||
            target.native_scale() != coords::scale::map_square ) {
            throw std::invalid_argument(
                "services.items.activate option 'target' must be an absolute "
                "map-square Tripoint" );
        }
        result.target = tripoint_abs_ms( target.to_native() );
    }
    return result;
}

sol::table activate_item(
    sol::this_state lua, const game_handle &item_handle,
    const game_handle &character_handle, const std::string &method,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( method.empty() || method.size() > maximum_item_method_bytes ||
        method.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "services.items.activate method must contain 1..256 bytes" );
    }
    for( const unsigned char character : method ) {
        if( character < 0x20U || character == 0x7fU ) {
            throw std::invalid_argument(
                "services.items.activate method cannot contain control characters" );
        }
    }
    const item_activation_options options =
        read_item_activation_options( requested );
    sol::state_view state( lua );
    if( !options.target ) {
        return make_game_error_result( state, {
            "missing_target",
            "services.items.activate requires an explicit absolute map-square target"
        } );
    }
    std::optional<game_handle_error> error;
    Character *character = nullptr;
    item *entry = nullptr;
    if( !resolve_exact_item_for_character(
            character_handle, item_handle, runtime_generation,
            world_generation, character, entry, error ) ) {
        return make_game_error_result( state, *error );
    }
    if( ccb::domains::items::get_usable_item( *( entry ),  method ) == nullptr ) {
        sol::table value = state.create_table();
        value["accepted"] = false;
        value["destroyed"] = false;
        value["reason"] = "unknown_method";
        return make_game_value_result(
                   state, sol::make_object( state, std::move( value ) ) );
    }

    ccb::sim::WorldRuntime *const rt =
        character->world() != nullptr ? character->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    if( !here.inbounds( *options.target ) ) {
        return make_game_error_result( state, {
            "target_out_of_bounds",
            "The activation target is outside the loaded map"
        } );
    }
    const tripoint_bub_ms target = here.get_bub( *options.target );

    item *actually_used = ccb::domains::items::get_usable_item( *( entry ),  method );
    const int before_charges = actually_used->charges;
    const int before_damage = actually_used->damage();
    const bool before_active = actually_used->is_active();
    const game_handle actually_used_handle = make_character_item_handle(
                *character, *actually_used, "platform_item_use_item",
                runtime_generation, world_generation );
    const bool destroyed = character->invoke_item( entry, method, target );
    const native_handle_result<item> after = item_handle.resolve_item(
                runtime_generation, world_generation );
    const native_handle_result<item> actually_used_after_handle =
        actually_used_handle.resolve_item( runtime_generation, world_generation );
    item *actually_used_after = after ? ccb::domains::items::get_usable_item( *( after.value ),
                                method ) : nullptr;
    const bool changed = destroyed || !after || !actually_used_after_handle ||
                         ( actually_used_after != nullptr &&
                           ( before_charges != actually_used_after->charges ||
                             before_damage != actually_used_after->damage() ||
                             before_active != actually_used_after->is_active() ) );
    sol::table value = state.create_table();
    value["accepted"] = changed;
    value["destroyed"] = destroyed || !after;
    value["stale"] = !after;
    value["method"] = method;
    if( after ) {
        value["item"] = snapshot_item( state, *after.value, 16,
                                       runtime_generation.world_runtime() );
        game_handle_locator replacement_locator = item_handle.locator();
        value["handle"] = game_handle::from_item(
                              *after.value, std::move( replacement_locator ),
                              runtime_generation, world_generation );
    } else {
        value["item"] = sol::nil;
        value["handle"] = sol::nil;
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_item_fault(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &fault, const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind( fault, "fault", "services.items.set_fault" );
    if( !fault.is_valid() ) {
        throw std::invalid_argument(
            "services.items.set_fault requires a valid GameId<fault>" );
    }
    const item_fault_options options =
        read_item_fault_options( requested );
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item( runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    item &entry = *resolved.value;
    std::optional<game_handle_error> holder_error;
    Character *holder = resolve_fault_holder(
                            options.holder, entry,
                            runtime_generation, world_generation,
                            holder_error );
    if( holder_error ) {
        return make_game_error_result( state, *holder_error );
    }
    const fault_id native( fault.value() );
    const bool before = ccb::domains::items::has_fault( entry,  native );
    const bool accepted = ccb::domains::items::set_fault( entry,
                          native, options.force,
                          options.message ? holder : nullptr, true );
    const bool after = ccb::domains::items::has_fault( entry,  native );
    sol::table value = state.create_table();
    value["fault"] = fault;
    value["accepted"] = accepted;
    value["before"] = before;
    value["after"] = after;
    value["changed"] = before != after;
    value["force"] = options.force;
    value["message"] = options.message;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table set_random_item_fault(
    sol::this_state lua, const game_handle &handle,
    const std::string &fault_type, const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( fault_type.empty() ||
        fault_type.size() > maximum_item_method_bytes ||
        fault_type.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "services.items.set_random_fault requires a bounded fault type" );
    }
    const item_fault_options options =
        read_item_fault_options( requested );
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item( runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    item &entry = *resolved.value;
    std::optional<game_handle_error> holder_error;
    Character *holder = resolve_fault_holder(
                            options.holder, entry,
                            runtime_generation, world_generation,
                            holder_error );
    if( holder_error ) {
        return make_game_error_result( state, *holder_error );
    }
    const std::vector<std::string> before = item_fault_names( entry );
    ccb::domains::items::set_random_fault_of_type( entry,
            fault_type, options.force,
            options.message ? holder : nullptr, true );
    const std::vector<std::string> after = item_fault_names( entry );
    sol::table value = state.create_table();
    value["fault_type"] = fault_type;
    value["changed"] = before != after;
    value["before_count"] = before.size();
    value["after_count"] = after.size();
    value["force"] = options.force;
    value["message"] = options.message;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table item_has_technique(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &technique,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        technique, "martial_art_technique",
        "services.items.has_technique" );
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
                   state, ccb::domains::items::has_technique( *( resolved.value ),
                           matec_id( technique.value() ) ) ) );
}

sol::table set_item_technique(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &technique, const bool enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        technique, "martial_art_technique",
        "services.items.set_technique" );
    sol::state_view state( lua );
    const native_handle_result<item> resolved =
        handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result(
                   state, *resolved.error );
    }
    const matec_id native( technique.value() );
    sol::table value = state.create_table();
    value["before"] =
        ccb::domains::items::has_technique( *( resolved.value ),  native );
    if( enabled ) {
        ccb::domains::items::add_technique( *( resolved.value ),  native );
    } else {
        ccb::domains::items::remove_technique( *( resolved.value ),  native );
    }
    value["after"] =
        ccb::domains::items::has_technique( *( resolved.value ),  native );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table set_item_owner(
    sol::this_state lua, const game_handle &item_handle,
    const game_handle &owner_handle, const bool remember_previous,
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
    Character *owner = resolve_exact_character(
                           owner_handle, runtime_generation,
                           world_generation, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( owner->get_faction() == nullptr ) {
        return make_game_error_result( state, {
            "missing_faction",
            "The requested item owner does not have a faction"
        } );
    }
    item &entry = *resolved.value;
    const faction_id before = entry.get_owner();
    const faction_id old_before = entry.get_old_owner();
    if( remember_previous && !before.is_null() &&
        before != owner->get_faction()->id ) {
        ccb::domains::items::set_old_owner( entry,  before );
    }
    entry.set_owner( *owner );
    sol::table value = state.create_table();
    value["changed"] = before != entry.get_owner() ||
                       old_before != entry.get_old_owner();
    if( before.is_null() ) {
        value["before"] = sol::nil;
    } else {
        value["before"] = script_game_id(
                              "faction", before.str() );
    }
    value["after"] = script_game_id(
                         "faction", entry.get_owner().str() );
    if( entry.get_old_owner().is_null() ) {
        value["old_owner"] = sol::nil;
    } else {
        value["old_owner"] = script_game_id(
                                 "faction",
                                 entry.get_old_owner().str() );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table clear_item_owner(
    sol::this_state lua, const game_handle &item_handle,
    const bool remember_previous,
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
    item &entry = *resolved.value;
    const faction_id before = entry.get_owner();
    const faction_id old_before = entry.get_old_owner();
    if( remember_previous && !before.is_null() ) {
        ccb::domains::items::set_old_owner( entry,  before );
    }
    ccb::domains::items::remove_owner( entry );
    sol::table value = state.create_table();
    value["changed"] = !before.is_null() ||
                       old_before != entry.get_old_owner();
    if( before.is_null() ) {
        value["before"] = sol::nil;
    } else {
        value["before"] = script_game_id(
                              "faction", before.str() );
    }
    if( entry.get_old_owner().is_null() ) {
        value["old_owner"] = sol::nil;
    } else {
        value["old_owner"] = script_game_id(
                                 "faction",
                                 entry.get_old_owner().str() );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table clear_item_old_owner(
    sol::this_state lua, const game_handle &item_handle,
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
    const faction_id before =
        resolved.value->get_old_owner();
    ccb::domains::items::remove_old_owner( *( resolved.value ) );
    sol::table value = state.create_table();
    value["changed"] = !before.is_null();
    if( before.is_null() ) {
        value["before"] = sol::nil;
    } else {
        value["before"] = script_game_id(
                              "faction", before.str() );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
