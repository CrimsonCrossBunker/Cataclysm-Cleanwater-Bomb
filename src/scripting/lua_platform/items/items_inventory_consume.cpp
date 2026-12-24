#include "scripting/lua_platform/items/items_internal.h"
#include "sim/prompts/scripting_prompt_port.h"
#include "domains/systems/string_formatter.h"
#include "domains/items/item_reload.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{

sol::table consume_inventory_items(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type, const std::int64_t requested_count,
    const std::int64_t requested_charges,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        type, "item", "services.inventory.consume" );
    if( requested_count < 0 ||
        requested_count > maximum_inventory_resource_quantity ||
        requested_charges < 0 ||
        requested_charges > maximum_inventory_resource_quantity ||
        ( requested_count == 0 && requested_charges == 0 ) ) {
        throw std::invalid_argument(
            "services.inventory.consume count and charges must be bounded nonnegative values with a positive total" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const itype_id native_type( type.value() );
    std::int64_t count = requested_count;
    std::int64_t charges = requested_charges;
    if( charges == 0 && item::count_by_charges( native_type ) ) {
        charges = count;
        count = 0;
    }
    if( count > std::numeric_limits<int>::max() ||
        charges > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            "services.inventory.consume request exceeds native integer bounds" );
    }
    if( charges > 0 &&
        !character->has_charges(
            native_type, static_cast<int>( charges ) ) ) {
        return make_game_error_result( state, {
            "insufficient_charges",
            "The character does not have enough matching charges"
        } );
    }
    if( count > 0 &&
        !character->has_amount(
            native_type, static_cast<int>( count ) ) ) {
        return make_game_error_result( state, {
            "insufficient_items",
            "The character does not have enough matching item instances"
        } );
    }

    std::list<item> consumed_charges;
    std::list<item> consumed_items;
    if( charges > 0 ) {
        consumed_charges = character->use_charges(
                               native_type,
                               static_cast<int>( charges ) );
    }
    if( count > 0 ) {
        consumed_items = character->use_amount(
                             native_type,
                             static_cast<int>( count ) );
    }
    character->invalidate_crafting_inventory();
    sol::table value = state.create_table();
    value["id"] = type;
    value["count"] = count;
    value["charges"] = charges;
    value["item_fragments"] = consumed_items.size();
    value["charge_fragments"] = consumed_charges.size();
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table consume_inventory_by_type(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type, const std::int64_t requested_count,
    const std::int64_t requested_charges,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        type, "item", "services.inventory.consume_by_type" );
    if( requested_count < std::numeric_limits<int>::min() ||
        requested_count > std::numeric_limits<int>::max() ||
        requested_charges < std::numeric_limits<int>::min() ||
        requested_charges > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            "services.inventory.consume_by_type count and charges must fit native int" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    // Match the legacy ID path: an unknown but well-formed itype_id resolves
    // through the native undefined-item template, then follows the ordinary
    // amount check and missing-item popup path.
    const itype_id native_type( type.value() );

    int count = static_cast<int>( requested_count );
    int charges = static_cast<int>( requested_charges );
    if( charges == 0 && item::count_by_charges( native_type ) ) {
        charges = count;
        count = 0;
    }

    // The mutable Character mixin alone has no const inventory queries.
    // Native dialogue constructs the complete avatar/NPC talker.
    std::unique_ptr<talker> target = talker::create( *character );
    bool matched = false;
    bool changed = false;
    if( count == 0 && charges > 0 &&
        target->has_charges( native_type, charges, true ) ) {
        target->use_charges( native_type, charges, true );
        matched = true;
        changed = true;
    } else if( target->has_amount( native_type, count ) ) {
        if( charges > 0 && target->has_charges( native_type, charges, true ) ) {
            target->use_charges( native_type, charges, true );
            changed = true;
        }
        const std::list<item> consumed = target->use_amount( native_type, count );
        matched = true;
        changed = changed || !consumed.empty();
    }

    sol::table value = state.create_table();
    value["id"] = type;
    value["count"] = count;
    value["charges"] = charges;
    value["matched"] = matched;
    if( !matched ) {
        const item missing_item( native_type );
        ccb::sim::prompts::notify_scripting_popup(
            "lua_platform::consume_item_missing",
            string_format( _( "%1$s doesn't have a %2$s!" ), target->disp_name(),
                           missing_item.tname() ) );
    } else if( changed ) {
        character->invalidate_crafting_inventory();
        bump_item_query_mutation_epoch();
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table remove_inventory_items_by_type(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( type.kind() != "item" ) {
        throw std::invalid_argument(
            "services.inventory.remove_type requires GameId<item>" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    // Match the native remove_items_with contract: an unknown item id simply
    // matches nothing, and matching recursively covers inventory/equipment.
    // Do not validate the native id here: the legacy predicate also receives
    // the empty weapon slot, so the valid null item id must follow that path.
    // Retire while each native item still has its original address: in
    // particular, remove_weapon() moves from the Character's weapon slot.
    const itype_id native_type( type.value() );
    std::list<item> removed = character->remove_items_with(
    [&native_type]( const item & entry ) {
        if( entry.typeId() != native_type ) {
            return false;
        }
        retire_item_handle_identity( const_cast<item &>( entry ) );
        return true;
    } );
    if( !removed.empty() ) {
        character->invalidate_crafting_inventory();
        bump_item_query_mutation_epoch();
    }

    sol::table value = state.create_table();
    value["id"] = type;
    value["removed"] = removed.size();
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table hand_in_inventory_items(
    sol::this_state lua, const game_handle &character_handle,
    const game_handle &recipient_handle,
    const script_game_id &type, const std::int64_t requested_count,
    const std::int64_t requested_charges,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *recipient = resolve_exact_character(
                               recipient_handle, runtime_generation,
                               world_generation, error );
    if( recipient == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table result = consume_inventory_items(
                            lua, character_handle, type,
                            requested_count, requested_charges,
                            runtime_generation, world_generation );
    if( !result.get_or( "ok", false ) ) {
        return result;
    }
    const sol::object raw_value = result["value"];
    if( !raw_value.is<sol::table>() ) {
        throw std::runtime_error(
            "services.inventory.hand_in received an invalid consumption result" );
    }
    sol::table value = raw_value.as<sol::table>();
    const itype_id native_type( type.value() );
    const int display_count = static_cast<int>( std::max<std::int64_t>(
                                  1, requested_count ) );
    if( display_count == 1 ) {
        value["notice"] = string_format(
                              to_translation( "You give %1$s a %2$s." ).translated(),
                              recipient->get_name(),
                              item::nname( native_type ) );
    } else {
        value["notice"] = string_format(
                              to_translation( "You give %1$s %2$d %3$s." ).translated(),
                              recipient->get_name(), display_count,
                              item::nname( native_type, display_count ) );
    }
    return result;
}

sol::table transfer_inventory_items_by_type(
    sol::this_state lua, const game_handle &character_handle,
    const game_handle &recipient_handle, const script_game_id &type,
    const std::int64_t requested_count,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.inventory.transfer_by_type";
    require_id_kind( type, "item", std::string( api_name ) );
    if( requested_count <= 0 ||
        requested_count > maximum_inventory_resource_quantity ||
        requested_count > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            "services.inventory.transfer_by_type count must be within 1..1000000000" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *recipient = resolve_exact_character(
                               recipient_handle, runtime_generation,
                               world_generation, error );
    if( recipient == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const itype_id native_type( type.value() );
    const int count = static_cast<int>( requested_count );
    const bool use_charge_path = item::count_by_charges( native_type ) &&
                                 character->has_charges( native_type, count );
    const bool use_item_path = !use_charge_path &&
                               character->has_amount( native_type, count );
    const std::string_view transfer_kind = use_charge_path ? "charges" :
                                           use_item_path ? "items" : "none";

    sol::table value = state.create_table();
    value["id"] = type;
    value["count"] = count;
    value["matched"] = transfer_kind != "none";
    value["kind"] = std::string( transfer_kind );
    if( transfer_kind == "none" ) {
        value["fragments"] = 0;
        value["notice"] = string_format(
                              to_translation( "You don't have a %1$s!" ).translated(),
                              item::nname( native_type ) );
        return make_game_value_result(
                   state, sol::make_object( state, std::move( value ) ) );
    }

    // Resolve ownership only once native inventory selection has succeeded;
    // the missing-item branch above does not require a recipient faction.
    faction *recipient_faction = recipient->get_faction();
    if( recipient_faction == nullptr ) {
        return make_game_error_result( state, {
            "missing_faction",
            "The recipient Character has no faction to own transferred items"
        } );
    }
    std::list<item> transferred = use_charge_path ?
                                  character->use_charges( native_type, count ) :
                                  character->use_amount( native_type, count );
    const std::size_t fragment_count = transferred.size();
    for( item &entry : transferred ) {
        entry.set_owner( recipient_faction->id );
        // Match the native f_u_sell_item call, which passes each lvalue
        // fragment to Character::i_add and lets that API take its copy.
        recipient->i_add( entry );
    }
    character->invalidate_crafting_inventory();
    recipient->invalidate_crafting_inventory();
    bump_item_query_mutation_epoch();

    value["fragments"] = fragment_count;
    if( count == 1 ) {
        value["notice"] = string_format(
                              to_translation( "You give %1$s a %2$s." ).translated(),
                              recipient->disp_name(), item::nname( native_type ) );
    } else {
        value["notice"] = string_format(
                              to_translation( "You give %1$s %2$d %3$s." ).translated(),
                              recipient->disp_name(), count,
                              item::nname( native_type, count ) );
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table consume_inventory_sum(
    sol::this_state lua, const game_handle &character_handle,
    const sol::table &requested_entries,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::size_t entry_count = requested_entries.size();
    if( entry_count == 0 ||
        entry_count > maximum_inventory_sum_entries ) {
        throw std::invalid_argument(
            "services.inventory.consume_sum requires 1..128 weighted item entries" );
    }
    struct weighted_entry {
        script_game_id id;
        double desired = 0.0;
        int available = 0;
        int consume = 0;
    };
    std::vector<weighted_entry> entries;
    entries.reserve( entry_count );
    for( std::size_t index = 1; index <= entry_count; ++index ) {
        const sol::object row_object = requested_entries[index];
        if( !row_object.is<sol::table>() ) {
            throw std::invalid_argument(
                "services.inventory.consume_sum entries must be a dense table array" );
        }
        const sol::table row = row_object.as<sol::table>();
        const sol::object id_object = row["item"];
        const sol::object amount_object = row["amount"];
        if( !id_object.is<script_game_id>() ||
            amount_object.get_type() != sol::type::number ) {
            throw std::invalid_argument(
                "services.inventory.consume_sum entries require item and numeric amount fields" );
        }
        const script_game_id &id =
            id_object.as<script_game_id>();
        require_id_kind(
            id, "item", "services.inventory.consume_sum" );
        const double desired = amount_object.as<double>();
        if( !std::isfinite( desired ) || desired <= 0.0 ||
            desired > maximum_inventory_resource_quantity ) {
            throw std::invalid_argument(
                "services.inventory.consume_sum amount must be finite and within 0..1000000000" );
        }
        entries.push_back( { id, desired, 0, 0 } );
    }

    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const temp_crafting_inventory &available_inventory =
        character->crafting_inventory();
    double coverage = 0.0;
    for( weighted_entry &entry : entries ) {
        entry.available = available_inventory.count_item(
                              itype_id( entry.id.value() ) );
        if( entry.available <= 0 || coverage >= 1.0 ) {
            continue;
        }
        const double remaining = 1.0 - coverage;
        const int needed = static_cast<int>( std::ceil(
                remaining * entry.desired -
                std::numeric_limits<double>::epsilon() ) );
        entry.consume = std::min(
                            entry.available, std::max( 0, needed ) );
        coverage += entry.consume / entry.desired;
    }

    sol::table consumed = state.create_table(
                              static_cast<int>( entries.size() ), 0 );
    std::size_t output_index = 0;
    for( const weighted_entry &entry : entries ) {
        if( entry.consume <= 0 ) {
            continue;
        }
        const std::vector<item_comp> components = {
            item_comp(
                itype_id( entry.id.value() ), entry.consume )
        };
        const std::list<item> removed =
            character->consume_items( components );
        sol::table row = state.create_table();
        row["item"] = entry.id;
        row["available"] = entry.available;
        row["consumed"] = entry.consume;
        row["fragments"] = removed.size();
        consumed[++output_index] = std::move( row );
    }
    character->invalidate_crafting_inventory();
    sol::table value = state.create_table();
    value["fulfilled"] = coverage >= 1.0;
    value["coverage"] = std::min( coverage, 1.0 );
    value["consumed"] = std::move( consumed );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table consume_dialogue_inventory_sum(
    sol::this_state lua, const sol::optional<game_handle> &alpha_handle,
    const sol::optional<game_handle> &beta_handle,
    const std::string &participant, const sol::table &requested_entries,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( participant != "alpha" && participant != "beta" ) {
        throw std::invalid_argument(
            "services.inventory.consume_dialogue_sum participant must be alpha or beta" );
    }
    const std::size_t entry_count = requested_entries.size();
    if( entry_count > maximum_inventory_sum_entries ) {
        throw std::invalid_argument(
            "services.inventory.consume_dialogue_sum accepts at most 128 weighted item entries" );
    }
    struct weighted_entry {
        script_game_id id;
        double desired = 0.0;
    };
    std::vector<weighted_entry> entries;
    entries.reserve( entry_count );
    for( std::size_t index = 1; index <= entry_count; ++index ) {
        const sol::object row_object = requested_entries[index];
        if( !row_object.is<sol::table>() ) {
            throw std::invalid_argument(
                "services.inventory.consume_dialogue_sum entries must be a dense table array" );
        }
        const sol::table row = row_object.as<sol::table>();
        const sol::object id_object = row["item"];
        const sol::object amount_object = row["amount"];
        if( !id_object.is<script_game_id>() ||
            amount_object.get_type() != sol::type::number ) {
            throw std::invalid_argument(
                "services.inventory.consume_dialogue_sum entries require item and numeric amount fields" );
        }
        const script_game_id &id = id_object.as<script_game_id>();
        // Native itype_id accepts an unknown static item string and simply
        // matches no candidates.  Keep this API's check to the ID namespace;
        // require_id_kind would reject unknown IDs and change that no-op.
        if( id.kind() != "item" ) {
            throw std::invalid_argument(
                "services.inventory.consume_dialogue_sum requires GameId<item> entries" );
        }
        const double desired = amount_object.as<double>();
        if( !std::isfinite( desired ) || desired <= 0.0 ||
            desired > maximum_inventory_resource_quantity ) {
            throw std::invalid_argument(
                "services.inventory.consume_dialogue_sum amount must be finite, positive, and within native integer bounds" );
        }
        entries.push_back( { id, desired } );
    }

    const game_handle *selected_handle = nullptr;
    if( participant == "alpha" ) {
        selected_handle = alpha_handle ? &*alpha_handle :
                          beta_handle ? &*beta_handle : nullptr;
    } else {
        selected_handle = beta_handle ? &*beta_handle :
                          alpha_handle ? &*alpha_handle : nullptr;
    }

    sol::state_view state( lua );
    if( selected_handle == nullptr ) {
        return make_game_error_result( state, {
            "missing_actor",
            "services.inventory.consume_dialogue_sum requires at least one dialogue Character"
        } );
    }
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               *selected_handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const auto legal_to_consume = [character]( const item & entry ) {
        return entry.is_owned_by( *character );
    };
    ccb::sim::WorldRuntime *const rt =
        character->world() != nullptr ? character->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    std::unordered_set<item_location> all_items = here.all_items(
                legal_to_consume, *character,
                Access_Inventory | Access_Map_Around | Access_Vehicle );
    double coverage = 0.0;
    int removed_items = 0;
    int modified_charge_stacks = 0;
    bool changed = false;
    for( const weighted_entry &entry : entries ) {
        const itype_id item_to_remove( entry.id.value() );
        auto iter = all_items.begin();
        while( iter != all_items.end() && coverage < 1.0 ) {
            item_location location = *iter;
            if( location && location->typeId() == item_to_remove ) {
                const int available = location->count_by_charges() ?
                                      location->charges : 1;
                const int amount_to_remove = std::min(
                                                 available,
                                                 static_cast<int>( std::ceil(
                                                         ( 1.0 - coverage ) * entry.desired ) ) );
                coverage += amount_to_remove / entry.desired;

                if( amount_to_remove >= available ) {
                    ccb::domains::items::spill_contents( *( location ), &here, location.pos_bub( here ) );
                    retire_item_handle_identity( *location );
                    location.remove_item();
                    iter = all_items.erase( iter );
                    ++removed_items;
                    changed = true;
                } else {
                    ccb::domains::items::mod_charges( *( location ),  -amount_to_remove );
                    ++iter;
                    if( amount_to_remove != 0 ) {
                        ++modified_charge_stacks;
                        changed = true;
                    }
                }
            } else {
                ++iter;
            }
        }
    }

    if( changed ) {
        character->invalidate_crafting_inventory();
        bump_item_query_mutation_epoch();
    }
    sol::table value = state.create_table();
    value["coverage"] = coverage;
    value["fulfilled"] = coverage >= 1.0;
    value["changed"] = changed;
    value["removed_items"] = removed_items;
    value["modified_charge_stacks"] = modified_charge_stacks;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
