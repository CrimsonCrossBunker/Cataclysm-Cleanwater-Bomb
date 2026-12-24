#include "scripting/lua_platform/items/items_internal.h"
#include "domains/items/item_reload.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{
namespace
{

std::optional<game_handle_error> resolve_equipment_holders(
    const game_handle &actor_handle, Character &actor, item *resolved_item,
    const sol::table *source_holder_table,
    const sol::table &destination_holder_table,
    const std::string &api_name,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    item_holder_descriptor &source_descriptor, resolved_item_holder &source,
    item_holder_descriptor &destination_descriptor,
    resolved_item_holder &destination )
{
    if( source_holder_table != nullptr ) {
        if( const std::optional<game_handle_error> holder_error =
                require_equipment_character_holder(
                    *source_holder_table, api_name + ".source_holder", true,
                    source_descriptor ) ) {
            return holder_error;
        }
        if( const std::optional<game_handle_error> holder_error =
                resolve_item_holder(
                    source_descriptor, runtime_generation, world_generation,
                    resolved_item, source ) ) {
            return holder_error;
        }
        if( source.character == nullptr ) {
            return game_handle_error{
                "wrong_holder", "The equipment source has no Character owner"
            };
        }
        if( const std::optional<game_handle_error> identity_error =
                require_equipment_character_identity(
                    *source_descriptor.character, *source.character,
                    "source_holder.character" ) ) {
            return identity_error;
        }
    } else {
        source.character = &actor;
        source_descriptor.kind = item_holder_kind::character;
        source_descriptor.character = actor_handle;
        source_descriptor.slot = actor.is_wielding( *resolved_item ) ?
                                 "wielded" : "worn";
        if( !actor.is_wielding( *resolved_item ) &&
            !actor.is_worn( *resolved_item ) ) {
            return game_handle_error{
                "not_equipped",
                "unequip requires the exact Item to be currently wielded or worn"
            };
        }
    }

    if( const std::optional<game_handle_error> holder_error =
            require_equipment_character_holder(
                destination_holder_table, api_name + ".destination_holder",
                false, destination_descriptor ) ) {
        return holder_error;
    }
    if( const std::optional<game_handle_error> holder_error =
            resolve_item_holder(
                destination_descriptor, runtime_generation, world_generation,
                nullptr, destination ) ) {
        return holder_error;
    }
    if( destination.character == nullptr ) {
        return game_handle_error{
            "wrong_holder", "The equipment destination has no Character owner"
        };
    }
    if( const std::optional<game_handle_error> identity_error =
            require_equipment_character_identity(
                *destination_descriptor.character, *destination.character,
                "destination_holder.character" ) ) {
        return identity_error;
    }
    return std::nullopt;
}

std::optional<game_handle_error> stage_displaced_equipment_item(
    Character *owner, item *candidate, const item *requested_item,
    const std::string_view slot, std::set<const item *> &displaced_items,
    equipment_transaction_state &state )
{
    if( owner == nullptr || candidate == nullptr || candidate->is_null() ||
        candidate == requested_item ) {
        return game_handle_error{
            "invalid_equipment",
            "The equipment transaction selected an invalid displaced Item"
        };
    }
    if( !displaced_items.insert( candidate ).second ) {
        return std::nullopt;
    }
    if( slot == "wielded" ) {
        if( const ret_val<void> permitted = ccb::domains::character::can_unwield( *owner,  *candidate );
            !permitted.success() ) {
            return game_handle_error{ "cannot_unwield", permitted.str() };
        }
    } else if( slot == "worn" ) {
        if( const ret_val<void> permitted = owner->can_takeoff( *candidate );
            !permitted.success() ) {
            return game_handle_error{ "cannot_takeoff", permitted.str() };
        }
    } else {
        return game_handle_error{
            "unsupported_holder", "Only wielded or worn equipment can be displaced"
        };
    }

    equipment_escrow_item staged;
    staged.source_character = owner;
    staged.source_item = candidate;
    staged.source_uid = candidate->uid().get_value();
    staged.source_slot = std::string( slot );
    staged.value = *candidate;
    state.displaced.push_back( std::move( staged ) );
    return std::nullopt;
}

std::optional<game_handle_error> prepare_equipment_wear_displacement(
    Character &actor, const item &requested_item,
    const resolved_item_holder &source,
    const item_holder_descriptor &source_descriptor,
    std::set<const item *> &displaced_items,
    equipment_transaction_state &state )
{
    if( actor.is_worn( requested_item ) ) {
        return game_handle_error{
            "already_equipped", "The exact Item is already worn by the actor"
        };
    }
    const ret_val<void> equip_change_permitted = actor.can_wear( requested_item, true );
    if( !equip_change_permitted.success() ) {
        return game_handle_error{ "cannot_wear", equip_change_permitted.str() };
    }

    const bool source_is_actor_weapon =
        source.character == &actor && source_descriptor.slot == "wielded" &&
        actor.is_wielding( requested_item );
    const ret_val<void> direct_permitted = actor.can_wear( requested_item );
    if( !direct_permitted.success() ) {
        actor.inventory_state().worn.visit_items(
        [&]( item * candidate, item * ) {
            if( candidate != nullptr &&
                equipment_worn_item_conflicts( actor, requested_item, *candidate ) ) {
                if( const std::optional<game_handle_error> displaced_error =
                        stage_displaced_equipment_item(
                            &actor, candidate, &requested_item, "worn",
                            displaced_items, state ) ) {
                    // The callback cannot return an error, so retain a
                    // sentinel in the preallocated conflict collection;
                    // the complete validation below reports the exact
                    // failure without mutating the actor.
                    displaced_items.clear();
                    state.displaced.clear();
                    return VisitResponse::ABORT;
                }
            }
            return VisitResponse::NEXT;
        } );

        const bool weapon_is_solved_by_source =
            source_is_actor_weapon && requested_item.has_flag( flag_RESTRICT_HANDS );
        if( actor.has_weapon() && !source_is_actor_weapon &&
            requested_item.has_flag( flag_RESTRICT_HANDS ) ) {
            item_location old_weapon = actor.get_wielded_item();
            item *old_weapon_value = old_weapon.get_item();
            if( old_weapon_value != nullptr &&
                ccb::domains::items::is_two_handed( *( old_weapon_value ), actor ) ) {
                if( const std::optional<game_handle_error> displaced_error =
                        stage_displaced_equipment_item(
                            &actor, old_weapon_value, &requested_item, "wielded",
                            displaced_items, state ) ) {
                    return displaced_error;
                }
            }
        }
        if( state.displaced.empty() && !weapon_is_solved_by_source ) {
            return game_handle_error{ "cannot_wear", direct_permitted.str() };
        }
    }
    if( const ret_val<void> permitted = actor.can_wear( requested_item, true );
        !permitted.success() ) {
        return game_handle_error{ "cannot_wear", permitted.str() };
    }
    return std::nullopt;
}

std::optional<game_handle_error> validate_equipment_operation(
    Character &actor, const item &requested_item,
    const resolved_item_holder &source,
    const item_holder_descriptor &source_descriptor,
    const equipment_operation operation,
    std::set<const item *> &displaced_items,
    equipment_transaction_state &state )
{
    if( operation == equipment_operation::wield ) {
        if( actor.is_wielding( requested_item ) ) {
            return game_handle_error{
                "already_equipped", "The exact Item is already wielded by the actor"
            };
        }
        if( actor.has_weapon() ) {
            item_location old_weapon = actor.get_wielded_item();
            item *old_weapon_value = old_weapon.get_item();
            if( old_weapon_value == nullptr ) {
                return game_handle_error{
                    "source_changed", "The actor reported a weapon without a live Item"
                };
            }
            if( const std::optional<game_handle_error> displaced_error =
                    stage_displaced_equipment_item(
                        &actor, old_weapon_value, &requested_item, "wielded",
                        displaced_items, state ) ) {
                return displaced_error;
            }
        }
        const ret_val<void> permitted = actor.can_wield( requested_item );
        if( !permitted.success() ) {
            return game_handle_error{ "cannot_wield", permitted.str() };
        }
        return std::nullopt;
    }
    if( operation == equipment_operation::wear ) {
        return prepare_equipment_wear_displacement(
                   actor, requested_item, source, source_descriptor,
                   displaced_items, state );
    }
    if( source_descriptor.slot == "wielded" ) {
        if( const ret_val<void> permitted = ccb::domains::character::can_unwield( actor,  requested_item );
            !permitted.success() ) {
            return game_handle_error{ "cannot_unwield", permitted.str() };
        }
    } else {
        if( const ret_val<void> permitted = actor.can_takeoff( requested_item );
            !permitted.success() ) {
            return game_handle_error{ "cannot_takeoff", permitted.str() };
        }
    }
    return std::nullopt;
}

std::optional<game_handle_error> apply_equipment_operation(
    equipment_transaction_state &state )
{
    if( state.operation == equipment_operation::wield ) {
        if( !state.actor->wield( state.requested.value, std::nullopt, false ) ) {
            return game_handle_error{
                "operation_failed", "The actor rejected the explicit wield operation"
            };
        }
        item_location equipped = state.actor->get_wielded_item();
        if( !equipped || equipped.get_item() == nullptr ) {
            return game_handle_error{
                "operation_failed", "The wield operation produced no live Item"
            };
        }
        state.equipped_item = equipped.get_item();
        return std::nullopt;
    }
    if( state.operation == equipment_operation::wear ) {
        state.actor->inventory_state().worn.check_rigid_sidedness( state.requested.value );
        state.actor->inventory_state().worn.one_per_layer_sidedness( state.requested.value );
        const std::optional<std::list<item>::iterator> worn =
            state.actor->wear_item(
                state.requested.value, false, true, true, true );
        if( !worn ) {
            return game_handle_error{
                "operation_failed", "The actor rejected the explicit wear operation"
            };
        }
        state.equipped_item = & **worn;
        return std::nullopt;
    }
    state.requested.destination_character = state.destination.character;
    if( const std::optional<game_handle_error> error =
            insert_equipment_item_into_inventory(
                *state.destination.character, state.requested.value,
                state.requested.destination_item ) ) {
        return error;
    }
    state.requested.inserted = state.requested.destination_item != nullptr;
    if( !state.requested.inserted ) {
        return game_handle_error{
            "destination_rejected", "The unequipped Item was not inserted"
        };
    }
    return std::nullopt;
}

} // namespace

static std::optional<game_handle_error> prepare_equipment_transaction(
    const game_handle &actor_handle, const game_handle &item_handle,
    const sol::table *source_holder_table,
    const sol::table &destination_holder_table,
    const equipment_operation operation,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    equipment_transaction_state &state )
{
    state = {};
    state.operation = operation;
    const std::string api_name = "services.equipment." +
                                 std::string( equipment_operation_name( operation ) );

    std::optional<game_handle_error> error;
    Character *actor = resolve_exact_character(
                           actor_handle, runtime_generation,
                           world_generation, error );
    if( actor == nullptr ) {
        return error;
    }
    if( const std::optional<game_handle_error> identity_error =
            require_equipment_character_identity( actor_handle, *actor, "actor" ) ) {
        return identity_error;
    }

    const native_handle_result<item> resolved_item = item_handle.resolve_item(
                runtime_generation, world_generation );
    if( !resolved_item ) {
        return resolved_item.error;
    }
    if( const std::optional<game_handle_error> charges_error =
            equipment_item_charges_error( *resolved_item.value, "item" ) ) {
        return charges_error;
    }

    item_holder_descriptor source_descriptor;
    resolved_item_holder source;
    item_holder_descriptor destination_descriptor;
    resolved_item_holder destination;
    if( const std::optional<game_handle_error> holder_error =
            resolve_equipment_holders(
                actor_handle, *actor, resolved_item.value, source_holder_table,
                destination_holder_table, api_name, runtime_generation,
                world_generation, source_descriptor, source,
                destination_descriptor, destination ) ) {
        return holder_error;
    }

    state.actor = actor;
    state.source_holder = source_descriptor;
    state.destination_holder = destination_descriptor;
    state.destination = destination;
    state.requested.source_character = source.character;
    state.requested.source_item = resolved_item.value;
    state.requested.source_uid = resolved_item.value->uid().get_value();
    state.requested.source_slot = source_descriptor.slot;
    state.requested.value = *resolved_item.value;
    state.displaced.reserve( actor->inventory_state().worn.size() + 1 );

    std::set<const item *> displaced_items;
    if( const std::optional<game_handle_error> op_error =
            validate_equipment_operation(
                *actor, *resolved_item.value, source, source_descriptor,
                operation, displaced_items, state ) ) {
        return op_error;
    }
    if( operation == equipment_operation::wield && state.displaced.empty() &&
        actor->has_weapon() ) {
        return game_handle_error{
            "invalid_equipment", "The wield transaction did not stage the existing weapon"
        };
    }

    std::set<const item *> ignored_destination_items;
    if( source.character == destination.character ) {
        ignored_destination_items.insert( resolved_item.value );
    }
    for( const equipment_escrow_item &entry : state.displaced ) {
        if( entry.source_character == destination.character &&
            entry.source_item != nullptr ) {
            ignored_destination_items.insert( entry.source_item );
        }
    }

    for( const equipment_escrow_item &entry : state.displaced ) {
        if( const std::optional<game_handle_error> destination_error =
                equipment_destination_preflight(
                    state.destination, entry.value, ignored_destination_items ) ) {
            return destination_error;
        }
    }
    if( operation == equipment_operation::unequip ) {
        if( const std::optional<game_handle_error> destination_error =
                equipment_destination_preflight(
                    state.destination, state.requested.value,
                    ignored_destination_items ) ) {
            return destination_error;
        }
    }
    return std::nullopt;
}

static sol::table equipment_success_result(
    sol::state_view lua, const equipment_transaction_state &state,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::table value = lua.create_table();
    value["accepted"] = true;
    value["changed"] = true;
    value["operation"] = std::string( equipment_operation_name( state.operation ) );
    value["source_handle_stale"] = true;
    value["old_handle_stale"] = true;
    value["source_uid"] = state.requested.source_uid;
    value["source_holder"] = item_holder_to_lua(
                                 lua, state.source_holder );
    value["destination_holder"] = item_holder_to_lua(
                                      lua, state.destination_holder );

    Character *result_character = state.actor;
    item *result_item = state.equipped_item;
    if( state.operation == equipment_operation::unequip ) {
        result_character = state.requested.destination_character;
        result_item = state.requested.destination_item;
    }
    if( result_character != nullptr && result_item != nullptr ) {
        sol::table moved = character_item_to_lua(
                               lua, *result_character, *result_item,
                               runtime_generation, world_generation );
        value["handle"] = moved["handle"];
        value["item"] = std::move( moved );
    }

    sol::table displaced = lua.create_table();
    std::size_t index = 1;
    for( const equipment_escrow_item &entry : state.displaced ) {
        if( entry.destination_character == nullptr ||
            entry.destination_item == nullptr ) {
            continue;
        }
        sol::table row = lua.create_table();
        row["source_uid"] = entry.source_uid;
        row["source_handle_stale"] = true;
        sol::table moved = character_item_to_lua(
                               lua, *entry.destination_character,
                               *entry.destination_item,
                               runtime_generation, world_generation );
        row["handle"] = moved["handle"];
        row["item"] = std::move( moved );
        displaced[index++] = std::move( row );
    }
    value["displaced"] = std::move( displaced );
    value["displaced_count"] = index - 1;
    return value;
}

sol::table perform_equipment_transaction(
    sol::this_state lua, const game_handle &actor_handle,
    const game_handle &item_handle, const sol::table *source_holder,
    const sol::table &destination_holder, const equipment_operation operation,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state_view( lua );
    equipment_transaction_state state;
    if( const std::optional<game_handle_error> error =
            prepare_equipment_transaction(
                actor_handle, item_handle, source_holder,
                destination_holder, operation, runtime_generation,
                world_generation, state ) ) {
        return make_game_error_result( state_view, *error );
    }

    platform_item_transaction transaction;
    transaction.rollback = [&state]() {
        return rollback_equipment_transaction( state );
    };

    const auto fail_after_mutation =
    [&transaction, &state_view]( const game_handle_error & failure ) {
        const bool restored = transaction.rollback_now();
        bump_item_query_mutation_epoch();
        if( !restored ) {
            return make_game_error_result( state_view, {
                "rollback_failed",
                "The equipment operation failed and could not restore every Item"
            } );
        }
        return make_game_error_result( state_view, failure );
    };
    const auto extract = []( equipment_escrow_item & entry ) {
        if( entry.source_character == nullptr || entry.source_item == nullptr ) {
            return false;
        }
        retire_item_handle_identity( *entry.source_item );
        item extracted = entry.source_character->i_rem( entry.source_item );
        if( extracted.is_null() ) {
            return false;
        }
        entry.value = std::move( extracted );
        entry.extracted = true;
        return true;
    };

    if( !extract( state.requested ) ) {
        return fail_after_mutation( {
            "source_changed", "The exact equipment Item could not be staged"
        } );
    }
    for( equipment_escrow_item &entry : state.displaced ) {
        if( !extract( entry ) ) {
            return fail_after_mutation( {
                "source_changed", "A displaced equipment Item could not be staged"
            } );
        }
    }

    for( equipment_escrow_item &entry : state.displaced ) {
        entry.destination_character = state.destination.character;
        if( const std::optional<game_handle_error> error =
                insert_equipment_item_into_inventory(
                    *state.destination.character, entry.value,
                    entry.destination_item ) ) {
            return fail_after_mutation( *error );
        }
        entry.inserted = entry.destination_item != nullptr;
        if( !entry.inserted ) {
            return fail_after_mutation( {
                "destination_rejected",
                "The displaced equipment Item was not inserted"
            } );
        }
    }

    if( const std::optional<game_handle_error> apply_error =
            apply_equipment_operation( state ) ) {
        return fail_after_mutation( *apply_error );
    }

    sol::table result;
    try {
        result = make_game_value_result(
                     state_view,
                     sol::make_object(
                         state_view, equipment_success_result(
                             state_view, state, runtime_generation,
                             world_generation ) ) );
    } catch( ... ) {
        const bool restored = transaction.rollback_now();
        bump_item_query_mutation_epoch();
        if( !restored ) {
            throw std::runtime_error(
                "equipment result construction failed and rollback failed" );
        }
        throw;
    }
    bump_item_query_mutation_epoch();
    transaction.commit();
    return result;
}

sol::table equipment_stow_current_weapon(
    sol::this_state lua, const game_handle &actor_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state_view( lua );
    std::optional<game_handle_error> error;
    Character *actor = resolve_exact_character(
                           actor_handle, runtime_generation,
                           world_generation, error );
    if( actor == nullptr ) {
        return make_game_error_result( state_view, *error );
    }
    if( const std::optional<game_handle_error> identity_error =
            require_equipment_character_identity(
                actor_handle, *actor, "actor" ) ) {
        return make_game_error_result( state_view, *identity_error );
    }

    sol::table value = state_view.create_table();
    value["invoked"] = true;
    // Match player_weapon_away's action directly; can_stash_weapon is only a
    // response condition and is not a precondition on the native effect.
    const std::optional<bionic *> weapon_bionic =
        actor->find_bionic_by_uid( ccb::domains::character::get_weapon_bionic_uid( *actor ) );
    if( weapon_bionic ) {
        value["path"] = "weapon_bionic";
        value["bionic_deactivated"] =
            actor->deactivate_bionic( **weapon_bionic );
    } else {
        value["path"] = "remove_weapon_i_add";
        actor->i_add( actor->remove_weapon() );
    }
    bump_item_query_mutation_epoch();
    return make_game_value_result(
               state_view, sol::make_object( state_view, std::move( value ) ) );
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
