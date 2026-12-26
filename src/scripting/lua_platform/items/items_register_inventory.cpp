#include "scripting/lua_platform/items/items_internal.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{
namespace
{

template<typename Predicate>
sol::table inventory_matching_items(
    sol::this_state lua, const game_handle &handle, const Predicate &matches_item, const bool shuffle,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character( handle, runtime_generation, world_generation,
                           error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    std::vector<item_location> matches = character->all_items_loc();
    matches.erase( std::remove_if( matches.begin(),
    matches.end(), [&]( const item_location & location ) {
        return !location || location->is_null() || !matches_item( *character, *location );
    } ), matches.end() );
    if( shuffle && !matches.empty() ) {
        std::shuffle( matches.begin(), matches.end(),
                      ccb::sim::random::engine( ( character != nullptr ? character->world() : nullptr ) ) );
    }

    const tripoint_abs_ms position = character->pos_abs();
    sol::table value = state.create_table();
    for( std::size_t i = 0; i < matches.size(); ++i ) {
        item &entry = *matches[i];
        game_handle_locator locator;
        locator.scope = "character_carried";
        locator.stable_id = entry.uid().get_value();
        locator.x = position.x();
        locator.y = position.y();
        locator.z = position.z();
        value[i + 1] = game_handle::from_item( entry, std::move( locator ), runtime_generation,
                                               world_generation );
    }
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

void register_inventory_selection_and_listing(
    sol::table &inventory,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_item_write )
{
    inventory.set_function(
        "choose",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & character,
            const sol::table & candidates,
    const sol::optional<std::string> &title ) {
        require_item_write();
        return choose_inventory_item(
                   lua_state, character, candidates, title,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "choose_many",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & character,
            const sol::table & candidates,
    const sol::optional<std::string> &title ) {
        require_item_write();
        return choose_inventory_items(
                   lua_state, character, candidates, title,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "choose_map",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & character,
            const sol::table & candidates,
    const sol::optional<sol::table> &options ) {
        require_item_write();
        return choose_map_inventory_items(
                   lua_state, character, candidates,
                   options, false,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "choose_many_map",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & character,
            const sol::table & candidates,
    const sol::optional<sol::table> &options ) {
        require_item_write();
        return choose_map_inventory_items(
                   lua_state, character, candidates,
                   options, true,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "resources",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & character,
            const script_game_id & type,
    const std::int64_t quantity ) {
        require_read();
        return inventory_resources(
                   lua_state, character, type, quantity,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "contains",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & owner,
    const game_handle & item_handle ) {
        require_read();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character( owner, current_runtime_generation(),
                               current_world_generation(), error );
        if( !character ) {
            return make_game_error_result( state, *error );
        }
        const native_handle_result<item> entry = item_handle.resolve_item(
                    current_runtime_generation(), current_world_generation() );
        if( !entry ) {
            return make_game_error_result( state, *entry.error );
        }
        return make_game_value_result( state,
                                       sol::make_object( state, character->has_item( *entry.value ) ) );
    } );
    inventory.set_function(
        "items_of_type",
        [current_runtime_generation, current_world_generation, require_read, require_item_write](
            sol::this_state lua_state, const game_handle & character, const script_game_id & type,
    const sol::optional<bool> &shuffle ) {
        const bool shuffled = shuffle.value_or( false );
        if( shuffled ) {
            require_item_write();
        } else {
            require_read();
        }
        require_id_kind( type, "item", "services.inventory.items_of_type" );
        const itype_id id( type.value() );
        return inventory_matching_items( lua_state, character, [&id]( const Character &,
        const item & entry ) {
            return entry.typeId() == id;
        }, shuffled, current_runtime_generation(), current_world_generation() );
    } );
    inventory.set_function(
        "carried_items",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & character ) {
        require_read();
        return inventory_matching_items( lua_state, character, []( const Character &, const item & ) {
            return true;
        }, false, current_runtime_generation(), current_world_generation() );
    } );
}

void register_inventory_inspection_queries(
    sol::table &inventory,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    inventory.set_function(
        "items_with_flag",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & character, const script_game_id & flag ) {
        require_read();
        require_id_kind( flag, "json_flag", "services.inventory.items_with_flag" );
        const flag_id id( flag.value() );
        return inventory_matching_items( lua_state, character, [&id]( const Character &,
        const item & entry ) {
            return entry.has_flag( id );
        }, false, current_runtime_generation(), current_world_generation() );
    } );
    inventory.set_function(
        "worn_items",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & character ) {
        require_read();
        return inventory_matching_items( lua_state, character, []( const Character & owner,
        const item & entry ) {
            return owner.is_worn( entry );
        }, false, current_runtime_generation(), current_world_generation() );
    } );
    inventory.set_function(
        "has_type",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle, const script_game_id & type ) {
        require_read();
        require_id_kind( type, "item", "services.inventory.has_type" );
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        const Character *character = resolve_exact_character(
                                         handle, current_runtime_generation(),
                                         current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const itype_id native( type.value() );
        const talker_character_const actor( character );
        const bool found = actor.charges_of( native ) > 0 || actor.has_amount( native, 1 );
        return make_game_value_result( state, sol::make_object( state, found ) );
    } );
    inventory.set_function(
        "has_items",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & character,
            const script_game_id & type, const std::int64_t count,
    const std::int64_t charges ) {
        require_read();
        return inventory_has_items(
                   lua_state, character, type, count, charges,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "has_items_sum",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & character,
    const sol::table & entries ) {
        require_read();
        return inventory_has_items_sum(
                   lua_state, character, entries,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "has_software",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & character,
            const script_game_id & software,
            const sol::optional<std::int64_t> &minimum_charges,
    const sol::optional<script_game_id> &device ) {
        require_read();
        return inventory_has_software(
                   lua_state, character, software,
                   minimum_charges, device,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "has_worn_flag",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & character,
            const script_game_id & flag,
    const sol::optional<script_game_id> &body_part ) {
        require_read();
        return inventory_has_worn_flag(
                   lua_state, character, flag, body_part,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "is_wearing",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & character,
    const script_game_id & item_id ) {
        require_read();
        return inventory_is_wearing(
                   lua_state, character, item_id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_inventory_state_queries(
    sol::table &inventory,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    inventory.set_function(
        "has_item_flag",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & character,
    const script_game_id & flag ) {
        require_read();
        return inventory_has_item_flag(
                   lua_state, character, flag,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "has_item_type_flag",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & character,
    const script_game_id & flag ) {
        require_read();
        return inventory_has_item_type_flag(
                   lua_state, character, flag,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "category_count",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & character,
    const script_game_id & category ) {
        require_read();
        return inventory_category_count(
                   lua_state, character, category,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "item_radiation",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & character,
            const script_game_id & flag,
    const sol::optional<std::string> &aggregate ) {
        require_read();
        return inventory_item_radiation(
                   lua_state, character, flag, aggregate,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "wielded_matches",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & character,
    const script_game_id & criterion ) {
        require_read();
        return inventory_wielded_matches(
                   lua_state, character, criterion,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "has_stolen_from",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & holder,
    const game_handle & owner ) {
        require_read();
        return inventory_has_stolen_from(
                   lua_state, holder, owner,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "weapon_state",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
    const game_handle & character ) {
        require_read();
        return inventory_weapon_state(
                   lua_state, character,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_inventory_grant_services(
    sol::table &inventory,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_item_write )
{
    inventory.set_function(
        "receive_item",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state, const game_handle & character,
            const script_game_id & type, const std::int64_t quantity,
    const sol::optional<sol::table> &options ) {
        require_item_write();
        return receive_inventory_items( lua_state, character, type, quantity, false, options,
                                        current_runtime_generation(), current_world_generation() );
    } );
    inventory.set_function(
        "receive_group",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state, const game_handle & character,
    const script_game_id & group, const sol::optional<sol::table> &options ) {
        require_item_write();
        return receive_inventory_items( lua_state, character, group, 1, true, options,
                                        current_runtime_generation(), current_world_generation() );
    } );
    inventory.set_function(
        "give",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & character,
            const script_game_id & type,
            const std::int64_t quantity,
    const sol::optional<sol::table> &options ) {
        require_item_write();
        return give_inventory_items(
                   lua_state, character, type, quantity, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "give_group",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & character,
            const script_game_id & group,
    const sol::optional<sol::table> &options ) {
        require_item_write();
        return give_inventory_item_group(
                   lua_state, character, group, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_inventory_consume_services(
    sol::table &inventory,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_item_write )
{
    inventory.set_function(
        "consume",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & character,
            const script_game_id & type,
            const sol::optional<std::int64_t> &count,
    const sol::optional<std::int64_t> &charges ) {
        require_item_write();
        return consume_inventory_items(
                   lua_state, character, type,
                   count.value_or( 0 ), charges.value_or( 0 ),
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "consume_by_type",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & character,
            const script_game_id & type,
            const std::int64_t count,
    const std::int64_t charges ) {
        require_item_write();
        return consume_inventory_by_type(
                   lua_state, character, type, count, charges,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "remove_type",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & character,
    const script_game_id & type ) {
        require_item_write();
        return remove_inventory_items_by_type(
                   lua_state, character, type,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "hand_in",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & character,
            const game_handle & recipient,
            const script_game_id & type,
            const sol::optional<std::int64_t> &count,
    const sol::optional<std::int64_t> &charges ) {
        require_item_write();
        return hand_in_inventory_items(
                   lua_state, character, recipient, type,
                   count.value_or( 0 ), charges.value_or( 0 ),
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "transfer_by_type",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & character,
            const game_handle & recipient,
            const script_game_id & type,
    const std::int64_t count ) {
        require_item_write();
        return transfer_inventory_items_by_type(
                   lua_state, character, recipient, type, count,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "consume_sum",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const game_handle & character,
    const sol::table & entries ) {
        require_item_write();
        return consume_inventory_sum(
                   lua_state, character, entries,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    inventory.set_function(
        "consume_dialogue_sum",
        [current_runtime_generation, current_world_generation, require_item_write](
            sol::this_state lua_state,
            const sol::optional<game_handle> &alpha,
            const sol::optional<game_handle> &beta,
            const std::string & participant,
    const sol::table & entries ) {
        require_item_write();
        return consume_dialogue_inventory_sum(
                   lua_state, alpha, beta, participant, entries,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

} // namespace

void register_inventory_services(
    sol::table &services,
    sol::state_view lua,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_item_write )
{
    sol::table inventory = lua.create_table();
    register_inventory_selection_and_listing(
        inventory, current_runtime_generation, current_world_generation,
        require_read, require_item_write );
    register_inventory_inspection_queries(
        inventory, current_runtime_generation, current_world_generation,
        require_read );
    register_inventory_state_queries(
        inventory, current_runtime_generation, current_world_generation,
        require_read );
    register_inventory_grant_services(
        inventory, current_runtime_generation, current_world_generation,
        require_item_write );
    register_inventory_consume_services(
        inventory, current_runtime_generation, current_world_generation,
        require_item_write );
    services["inventory"] = std::move( inventory );
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
