#include "scripting/lua_platform/items/items_internal.h"
#include "sim/prompts/scripting_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{

struct inventory_selection_candidate {
    game_handle handle;
    item *value = nullptr;
};

struct map_inventory_selection_options {
    std::string title;
    bool accessible = true;
};

static std::vector<inventory_selection_candidate> inventory_selection_candidates(
    const sol::table &requested,
    Character &character,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::string &api_name )
{
    if( requested.size() == 0 ||
        requested.size() > maximum_inventory_selection_items ) {
        throw std::invalid_argument(
            api_name + " requires 1..512 candidate item handles" );
    }
    std::vector<inventory_selection_candidate> result;
    result.reserve( requested.size() );
    std::set<item *> seen;
    for( std::size_t index = 1;
         index <= requested.size(); ++index ) {
        const sol::object requested_handle =
            requested.raw_get<sol::object>( index );
        if( !requested_handle.is<game_handle>() ) {
            throw std::invalid_argument(
                api_name + " candidates must be a dense array of GameHandle values" );
        }
        const game_handle &handle =
            requested_handle.as<game_handle>();
        const native_handle_result<item> resolved =
            handle.resolve_item(
                runtime_generation, world_generation );
        if( !resolved ) {
            throw std::invalid_argument(
                api_name + " received a stale or invalid item handle" );
        }
        if( !character.has_item( *resolved.value ) ) {
            throw std::invalid_argument(
                api_name + " candidates must belong to the selected character" );
        }
        if( !seen.emplace( resolved.value ).second ) {
            throw std::invalid_argument(
                api_name + " candidate item handles must be unique" );
        }
        result.push_back( { handle, resolved.value } );
    }
    return result;
}

static std::vector<inventory_selection_candidate> map_inventory_selection_candidates(
    const sol::table &requested,
    map &here,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::string &api_name,
    std::vector<tripoint_bub_ms> &positions )
{
    if( requested.size() == 0 ||
        requested.size() > maximum_inventory_selection_items ) {
        throw std::invalid_argument(
            api_name + " requires 1..512 candidate item handles" );
    }
    std::vector<inventory_selection_candidate> result;
    result.reserve( requested.size() );
    std::set<item *> seen;
    for( std::size_t index = 1;
         index <= requested.size(); ++index ) {
        const sol::object requested_handle =
            requested.raw_get<sol::object>( index );
        if( !requested_handle.is<game_handle>() ) {
            throw std::invalid_argument(
                api_name + " candidates must be a dense array of GameHandle values" );
        }
        const game_handle &handle =
            requested_handle.as<game_handle>();
        const game_handle_locator &locator = handle.locator();
        if( locator.scope != "map" || !locator.path.empty() ) {
            throw std::invalid_argument(
                api_name + " candidates must be top-level map item handles" );
        }
        const native_handle_result<item> resolved =
            handle.resolve_item(
                runtime_generation, world_generation );
        if( !resolved ) {
            throw std::invalid_argument(
                api_name + " received a stale or invalid item handle" );
        }
        const tripoint_abs_ms absolute(
            locator.x, locator.y, locator.z );
        if( !here.inbounds( absolute ) ) {
            throw std::invalid_argument(
                api_name + " candidate item is outside the active map" );
        }
        const tripoint_bub_ms local = here.get_bub( absolute );
        map_stack stack = here.i_at( local );
        const bool at_location = std::any_of(
                                     stack.begin(), stack.end(),
        [&resolved]( item & candidate ) {
            return &candidate == resolved.value;
        } );
        if( !at_location ) {
            throw std::invalid_argument(
                api_name + " candidate item moved from its map position" );
        }
        if( !seen.emplace( resolved.value ).second ) {
            throw std::invalid_argument(
                api_name + " candidate item handles must be unique" );
        }
        if( std::find( positions.begin(), positions.end(), local ) ==
            positions.end() ) {
            positions.push_back( local );
        }
        result.push_back( { handle, resolved.value } );
    }
    return result;
}

static std::string inventory_selection_title(
    const sol::optional<std::string> &requested,
    const std::string &fallback,
    const std::string &api_name )
{
    const std::string result = requested.value_or( fallback );
    if( result.empty() ||
        result.size() > maximum_inventory_selection_title_bytes ||
        result.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            api_name + " title must contain 1..512 bytes without NUL" );
    }
    return result;
}

static map_inventory_selection_options read_map_inventory_selection_options(
    const sol::optional<sol::table> &requested,
    const std::string &fallback,
    const std::string &api_name )
{
    map_inventory_selection_options result;
    result.title = fallback;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " option names must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key == "title" ) {
            if( !entry.second.is<std::string>() ) {
                throw std::invalid_argument(
                    api_name + " option 'title' must be a string" );
            }
            result.title = inventory_selection_title(
                               sol::optional<std::string>(
                                   entry.second.as<std::string>() ),
                               fallback, api_name );
        } else if( key == "accessible" ) {
            if( !entry.second.is<bool>() ) {
                throw std::invalid_argument(
                    api_name + " option 'accessible' must be boolean" );
            }
            result.accessible = entry.second.as<bool>();
        } else {
            std::string message = api_name;
            message += " received unknown option '";
            message += key;
            message += '\'';
            throw std::invalid_argument( message );
        }
    }
    return result;
}

static const inventory_selection_candidate *find_selection_candidate(
    const std::vector<inventory_selection_candidate> &candidates,
    const item *selected )
{
    const auto found = std::find_if(
                           candidates.begin(), candidates.end(),
    [selected]( const inventory_selection_candidate & candidate ) {
        return candidate.value == selected;
    } );
    return found == candidates.end() ? nullptr : &*found;
}

sol::table choose_inventory_item(
    sol::this_state lua,
    const game_handle &character_handle,
    const sol::table &requested_candidates,
    const sol::optional<std::string> &requested_title,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.inventory.choose";
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle,
                               runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::vector<inventory_selection_candidate> candidates =
        inventory_selection_candidates(
            requested_candidates, *character,
            runtime_generation, world_generation,
            std::string( api_name ) );
    std::set<const item *> allowed;
    for( const inventory_selection_candidate &candidate : candidates ) {
        allowed.emplace( candidate.value );
    }
    const item_location_filter filter =
    [&allowed]( const item_location & location ) {
        return location.get_item() != nullptr &&
               allowed.count( location.get_item() ) > 0;
    };
    item_location selected;
    ccb::sim::prompts::choose_scripting_inventory_item_into(
        *character,
        inventory_selection_title(
            requested_title, "Select an item.",
            std::string( api_name ) ),
        filter,
        selected );
    const inventory_selection_candidate *match =
        selected ? find_selection_candidate(
            candidates, selected.get_item() ) : nullptr;
    sol::table value = state.create_table();
    value["accepted"] = match != nullptr;
    value["cancelled"] = match == nullptr;
    if( match == nullptr ) {
        value["item"] = sol::nil;
        value["quantity"] = 0;
    } else {
        value["item"] = match->handle;
        value["quantity"] = match->value->count_by_charges() ?
                            std::max( match->value->charges, 0 ) : 1;
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table choose_inventory_items(
    sol::this_state lua,
    const game_handle &character_handle,
    const sol::table &requested_candidates,
    const sol::optional<std::string> &requested_title,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.inventory.choose_many";
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle,
                               runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::vector<inventory_selection_candidate> candidates =
        inventory_selection_candidates(
            requested_candidates, *character,
            runtime_generation, world_generation,
            std::string( api_name ) );
    std::set<const item *> allowed;
    for( const inventory_selection_candidate &candidate : candidates ) {
        allowed.emplace( candidate.value );
    }
    const item_location_filter filter =
    [&allowed]( const item_location & location ) {
        return location.get_item() != nullptr &&
               allowed.count( location.get_item() ) > 0;
    };
    drop_locations selected;
    ccb::sim::prompts::choose_scripting_inventory_items_into(
        *character,
        inventory_selection_title(
            requested_title, "Select items.",
            std::string( api_name ) ),
        filter,
    [&selected]( const item_location & loc, const int qty ) {
        selected.emplace_back( loc, qty );
    } );
    sol::table items = state.create_table(
                           static_cast<int>( selected.size() ), 0 );
    std::size_t output_index = 0;
    for( const drop_location &selection : selected ) {
        const inventory_selection_candidate *match =
            find_selection_candidate(
                candidates, selection.first.get_item() );
        if( match == nullptr ) {
            continue;
        }
        sol::table row = state.create_table();
        row["item"] = match->handle;
        row["quantity"] = selection.second;
        items[++output_index] = std::move( row );
    }
    sol::table value = state.create_table();
    value["accepted"] = output_index > 0;
    value["cancelled"] = output_index == 0;
    value["items"] = std::move( items );
    value["count"] = output_index;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table choose_map_inventory_items(
    sol::this_state lua,
    const game_handle &character_handle,
    const sol::table &requested_candidates,
    const sol::optional<sol::table> &requested_options,
    const bool multiple,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::string api_name = multiple ?
                                 "services.inventory.choose_many_map" :
                                 "services.inventory.choose_map";
    const map_inventory_selection_options options =
        read_map_inventory_selection_options(
            requested_options,
            multiple ? "Select items." : "Select an item.",
            api_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle,
                               runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    ccb::sim::WorldRuntime *const rt =
        character->world() != nullptr ? character->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    std::vector<tripoint_bub_ms> positions;
    const std::vector<inventory_selection_candidate> candidates =
        map_inventory_selection_candidates(
            requested_candidates, here,
            runtime_generation, world_generation,
            api_name, positions );
    std::set<const item *> allowed;
    for( const inventory_selection_candidate &candidate : candidates ) {
        allowed.emplace( candidate.value );
    }
    const item_location_filter filter =
    [&allowed]( const item_location & location ) {
        return location.get_item() != nullptr &&
               allowed.count( location.get_item() ) > 0;
    };
    std::vector<ccb::protocol::world_coord> pos_coords;
    pos_coords.reserve( positions.size() );
    for( const tripoint_bub_ms &pos : positions ) {
        pos_coords.push_back( { pos.x(), pos.y(), pos.z() } );
    }
    drop_locations selected;
    ccb::sim::prompts::choose_scripting_map_inventory_items_into(
        *character, options.title, pos_coords, options.accessible, multiple, filter,
    [&selected]( const item_location & loc, const int qty ) {
        selected.emplace_back( loc, qty );
    } );
    if( !multiple ) {
        const item_location chosen = selected.empty() ? item_location() : selected.front().first;
        const inventory_selection_candidate *match =
            chosen ? find_selection_candidate(
                candidates, chosen.get_item() ) : nullptr;
        sol::table value = state.create_table();
        value["accepted"] = match != nullptr;
        value["cancelled"] = match == nullptr;
        value["accessible"] = options.accessible;
        if( match == nullptr ) {
            value["item"] = sol::nil;
            value["quantity"] = 0;
        } else {
            value["item"] = match->handle;
            value["quantity"] = match->value->count_by_charges() ?
                                std::max( match->value->charges, 0 ) : 1;
        }
        return make_game_value_result(
                   state, sol::make_object(
                       state, std::move( value ) ) );
    }

    sol::table items = state.create_table(
                           static_cast<int>( selected.size() ), 0 );
    std::size_t output_index = 0;
    for( const drop_location &selection : selected ) {
        const inventory_selection_candidate *match =
            find_selection_candidate(
                candidates, selection.first.get_item() );
        if( match == nullptr ) {
            continue;
        }
        sol::table row = state.create_table();
        row["item"] = match->handle;
        row["quantity"] = selection.second;
        items[++output_index] = std::move( row );
    }
    sol::table value = state.create_table();
    value["accepted"] = output_index > 0;
    value["cancelled"] = output_index == 0;
    value["accessible"] = options.accessible;
    value["items"] = std::move( items );
    value["count"] = output_index;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
