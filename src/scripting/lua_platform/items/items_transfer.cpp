#include "scripting/lua_platform/items/items_internal.h"
#include "domains/items/item_reload.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{

struct inserted_item {
    item *value = nullptr;
    std::function<bool()> rollback;
};

static bool same_item_holder(
    const resolved_item_holder &lhs, const resolved_item_holder &rhs )
{
    if( lhs.descriptor.kind != rhs.descriptor.kind ) {
        return false;
    }
    switch( lhs.descriptor.kind ) {
        case item_holder_kind::character:
            return lhs.character == rhs.character &&
                   lhs.descriptor.slot == rhs.descriptor.slot;
        case item_holder_kind::map_tile:
            return *lhs.descriptor.tile == *rhs.descriptor.tile;
        case item_holder_kind::container_pocket:
            return lhs.container == rhs.container &&
                   lhs.descriptor.pocket_index == rhs.descriptor.pocket_index;
        case item_holder_kind::vehicle_cargo:
            return lhs.vehicle == rhs.vehicle &&
                   lhs.part == rhs.part;
    }
    return false;
}

namespace
{

std::optional<game_handle_error> insert_item_into_character_holder(
    Character &character, const std::string &slot, const item &source_copy,
    const item *source_original, inserted_item &inserted )
{
    if( slot == "inventory" ) {
        bool stack_conflict = false;
        character.visit_items( [&source_copy, &stack_conflict, source_original](
        item * candidate, item * ) {
            if( candidate != nullptr && candidate != source_original &&
                candidate->stacks_with( source_copy ) ) {
                stack_conflict = true;
                return VisitResponse::ABORT;
            }
            return VisitResponse::NEXT;
        } );
        if( stack_conflict || !character.can_add(
                source_copy, source_original, false, false ) ) {
            return game_handle_error{
                "destination_rejected",
                "The Character inventory rejected the exact Item transfer"
            };
        }
        item_location location = character.try_add(
                                     source_copy, source_original,
                                     source_original, false, false );
        if( !location ) {
            return game_handle_error{
                "destination_rejected",
                "The Character inventory rejected the exact Item transfer"
            };
        }
        inserted.value = location.get_item();
        inserted.rollback = [location]() mutable {
            location.remove_item();
            return location.get_item() == nullptr;
        };
        return std::nullopt;
    }
    if( slot == "wielded" ) {
        if( character.has_weapon() ||
            !character.can_wield( source_copy ).success() ) {
            return game_handle_error{
                "destination_rejected",
                "The Character cannot accept the Item as its explicit weapon"
            };
        }
        item copy = source_copy;
        if( !character.wield( copy ) ) {
            return game_handle_error{
                "destination_rejected",
                "The Character rejected the explicit wield destination"
            };
        }
        item_location location = character.get_wielded_item();
        if( !location ) {
            return game_handle_error{
                "destination_rejected",
                "The explicit wield destination did not produce an Item"
            };
        }
        inserted.value = location.get_item();
        inserted.rollback = [location]() mutable {
            location.remove_item();
            return location.get_item() == nullptr;
        };
        return std::nullopt;
    }
    if( !character.can_wear( source_copy ).success() ) {
        return game_handle_error{
            "destination_rejected",
            "The Character rejected the explicit worn destination"
        };
    }
    const item &copy = source_copy;
    const std::optional<std::list<item>::iterator> worn =
        character.wear_item( copy, false, true, true, true );
    if( !worn ) {
        return game_handle_error{
            "destination_rejected",
            "The Character rejected the explicit worn destination"
        };
    }
    item_location location( character, & **worn );
    inserted.value = location.get_item();
    inserted.rollback = [location]() mutable {
        location.remove_item();
        return location.get_item() == nullptr;
    };
    return std::nullopt;
}

std::optional<game_handle_error> insert_item_into_map_tile_holder(
    const resolved_item_holder &destination, ccb::sim::WorldRuntime *world,
    const item &source_copy, inserted_item &inserted )
{
    if( world == nullptr || world->active_map_context() == nullptr ) {
        return game_handle_error{
            "unavailable", "No active game map is available"
        };
    }
    map &here = world->current_map();
    const tripoint_abs_ms absolute = destination.descriptor.tile->native_position();
    const tripoint_bub_ms local = here.get_bub( absolute );
    map_stack stack = here.i_at( local );
    const int needed = source_copy.count_by_charges() ? source_copy.charges : 1;
    if( !here.can_put_items( local ) ||
        stack.amount_can_fit( source_copy ) < needed ) {
        return game_handle_error{
            "destination_rejected",
            "The map tile cannot accept the complete Item transfer"
        };
    }
    item &placed = here.add_item( local, source_copy );
    if( placed.is_null() ) {
        return game_handle_error{
            "destination_rejected",
            "The map tile rejected the exact Item transfer"
        };
    }
    inserted.value = &placed;
    inserted.rollback = [&here, absolute, &placed]() mutable {
        item_location location( map_cursor( here, absolute ), &placed );
        location.remove_item();
        return location.get_item() == nullptr;
    };
    return std::nullopt;
}

std::optional<game_handle_error> insert_item_into_container_pocket_holder(
    const resolved_item_holder &destination, const item &source_copy,
    inserted_item &inserted )
{
    if( destination.pocket->has_item_stacks_with( source_copy ) ) {
        return game_handle_error{
            "destination_rejected",
            "The Item cannot be inserted into this container pocket"
        };
    }
    const ret_val<item *> result = destination.pocket->insert_item(
                                       source_copy, false, false, false );
    if( !result.success() || result.value() == nullptr ) {
        return game_handle_error{
            "destination_rejected",
            "The container pocket rejected the exact Item transfer"
        };
    }
    destination.container->on_contents_changed();
    inserted.value = result.value();
    inserted.rollback = [pocket = destination.pocket,
                                container = destination.container,
           value = result.value()]() mutable {
        const std::optional<item> removed = pocket->remove_item( *value );
        if( removed )
        {
            container->on_contents_changed();
        }
        return removed.has_value();
    };
    return std::nullopt;
}

std::optional<game_handle_error> insert_item_into_vehicle_cargo_holder(
    const resolved_item_holder &destination, ccb::sim::WorldRuntime *world,
    const item &source_copy, inserted_item &inserted )
{
    if( destination.part->is_broken() ) {
        return game_handle_error{
            "destination_rejected",
            "The vehicle cargo part is broken"
        };
    }
    vehicle_stack stack = destination.vehicle->get_items( *destination.part );
    const int needed = source_copy.count_by_charges() ? source_copy.charges : 1;
    if( stack.stacks_with( source_copy ) != nullptr ||
        stack.amount_can_fit( source_copy ) < needed ) {
        return game_handle_error{
            "destination_rejected",
            "The vehicle cargo part cannot accept the complete Item transfer"
        };
    }
    ccb::sim::WorldRuntime *const rt =
        destination.vehicle->world() != nullptr ? destination.vehicle->world() : world;
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return game_handle_error{
            "unavailable", "No active game map is available"
        };
    }
    map &here = rt->current_map();
    const std::optional<vehicle_stack::iterator> added =
        destination.vehicle->add_item( here, *destination.part, source_copy );
    if( !added ) {
        return game_handle_error{
            "destination_rejected",
            "The vehicle cargo part rejected the exact Item transfer"
        };
    }
    inserted.value = & **added;
    inserted.rollback = [vehicle = destination.vehicle,
                                 part = destination.part,
            value = inserted.value]() mutable {
        return vehicle->remove_item( *part, value );
    };
    return std::nullopt;
}

sol::table build_transfer_result_table(
    sol::state_view state, const std::int64_t quantity, const bool full_transfer,
    const game_handle &new_handle, const item_holder_descriptor &source_descriptor,
    const item_holder_descriptor &actual_destination, const item &inserted_entry,
    const ccb::sim::WorldRuntime *world )
{
    sol::table value = state.create_table();
    value["accepted"] = true;
    value["changed"] = true;
    value["quantity"] = quantity;
    value["source_handle_stale"] = full_transfer;
    value["old_handle_stale"] = full_transfer;
    value["handle"] = new_handle;
    value["source_holder"] = item_holder_to_lua( state, source_descriptor );
    value["holder"] = item_holder_to_lua( state, actual_destination );
    value["item"] = snapshot_item( state, inserted_entry, 16, world );
    return value;
}

} // namespace

static std::optional<game_handle_error> insert_item_into_holder(
    const resolved_item_holder &destination, ccb::sim::WorldRuntime *world,
    const item &source_copy, const item *source_original,
    inserted_item &inserted )
{
    inserted = {};
    if( destination.descriptor.kind == item_holder_kind::character ) {
        return insert_item_into_character_holder(
                   *destination.character, destination.descriptor.slot,
                   source_copy, source_original, inserted );
    }
    if( destination.descriptor.kind == item_holder_kind::map_tile ) {
        return insert_item_into_map_tile_holder( destination, world, source_copy, inserted );
    }
    if( destination.descriptor.kind == item_holder_kind::container_pocket ) {
        return insert_item_into_container_pocket_holder( destination, source_copy, inserted );
    }
    return insert_item_into_vehicle_cargo_holder( destination, world, source_copy, inserted );
}

static bool remove_item_from_holder( resolved_item_holder &source )
{
    if( source.descriptor.kind == item_holder_kind::character ) {
        const item removed = source.character->i_rem( source.target );
        return !removed.is_null();
    }
    if( source.descriptor.kind == item_holder_kind::map_tile ) {
        if( !source.location ) {
            return false;
        }
        source.location->remove_item();
        return source.location->get_item() == nullptr;
    }
    if( source.descriptor.kind == item_holder_kind::container_pocket ) {
        const std::optional<item> removed =
            source.pocket->remove_item( *source.target );
        if( removed ) {
            source.container->on_contents_changed();
        }
        return removed.has_value();
    }
    return source.vehicle->remove_item( *source.part, source.target );
}

static game_handle make_transferred_item_handle(
    const resolved_item_holder &destination, item &entry,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    game_handle_locator locator;
    switch( destination.descriptor.kind ) {
        case item_holder_kind::character: {
            const item_holder_descriptor actual =
                character_item_holder_descriptor(
                    *destination.character, entry, nullptr, -1,
                    runtime_generation, world_generation );
            if( actual.kind == item_holder_kind::container_pocket ) {
                locator.scope = "character_contained";
                locator.path.push_back( actual.pocket_index );
            } else {
                locator.scope = "character_" + actual.slot;
            }
            const tripoint_abs_ms position = destination.character->pos_abs();
            locator.x = position.x();
            locator.y = position.y();
            locator.z = position.z();
            break;
        }
        case item_holder_kind::map_tile: {
            locator = map_item_locator( *destination.descriptor.tile );
            break;
        }
        case item_holder_kind::container_pocket:
            locator.scope = "container_pocket";
            locator.path.push_back( destination.descriptor.pocket_index );
            locator.x = destination.descriptor.container->locator().x;
            locator.y = destination.descriptor.container->locator().y;
            locator.z = destination.descriptor.container->locator().z;
            break;
        case item_holder_kind::vehicle_cargo: {
            locator.scope = "vehicle_cargo";
            locator.path.push_back( destination.descriptor.part_index );
            const tripoint_abs_ms position = destination.vehicle->pos_abs();
            locator.x = position.x();
            locator.y = position.y();
            locator.z = position.z();
            break;
        }
    }
    locator.stable_id = entry.uid().get_value();
    return game_handle::from_item(
               entry, std::move( locator ),
               runtime_generation, world_generation );
}

sol::table transfer_item(
    sol::this_state lua, const game_handle &item_handle,
    const sol::table &source_holder_table,
    const sol::table &destination_holder_table,
    const sol::optional<std::int64_t> &requested_quantity,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.items.transfer";
    const item_holder_descriptor source_descriptor =
        read_item_holder_descriptor( source_holder_table, api_name );
    const item_holder_descriptor destination_descriptor =
        read_item_holder_descriptor( destination_holder_table, api_name );
    sol::state_view state( lua );
    const native_handle_result<item> resolved = item_handle.resolve_item(
                runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }

    resolved_item_holder source;
    if( const std::optional<game_handle_error> error = resolve_item_holder(
                source_descriptor, runtime_generation, world_generation,
                resolved.value, source ) ) {
        return make_game_error_result( state, *error );
    }
    resolved_item_holder destination;
    if( const std::optional<game_handle_error> error = resolve_item_holder(
                destination_descriptor, runtime_generation, world_generation,
                nullptr, destination ) ) {
        return make_game_error_result( state, *error );
    }
    if( same_item_holder( source, destination ) ) {
        return make_game_error_result( state, {
            "same_holder", "The Item transfer source and destination are identical"
        } );
    }
    if( destination.container == resolved.value ||
        ( destination.container != nullptr &&
          resolved.value->has_item( *destination.container ) ) ) {
        return make_game_error_result( state, {
            "destination_rejected",
            "The Item cannot be inserted into itself or its descendant"
        } );
    }

    const int available = resolved.value->count_by_charges() ?
                          resolved.value->charges : 1;
    const std::int64_t quantity = requested_quantity.value_or( available );
    if( quantity <= 0 || quantity > available ||
        ( !resolved.value->count_by_charges() && quantity != 1 ) ) {
        return make_game_error_result( state, {
            "invalid_quantity",
            "The Item transfer quantity is outside the exact source bounds"
        } );
    }
    if( quantity < available && resolved.value->is_container() &&
        !ccb::domains::items::container_type_pockets_empty( *( resolved.value ) ) ) {
        return make_game_error_result( state, {
            "unsupported_transfer",
            "Partial transfer of a container stack with contents is unsupported"
        } );
    }

    item source_copy = *resolved.value;
    if( resolved.value->count_by_charges() ) {
        source_copy.charges = static_cast<int>( quantity );
    }
    inserted_item inserted;
    if( const std::optional<game_handle_error> error = insert_item_into_holder(
                destination, runtime_generation.world_runtime(), source_copy,
                resolved.value, inserted ) ) {
        return make_game_error_result( state, *error );
    }
    const native_handle_result<item> still_source = item_handle.resolve_item(
                runtime_generation, world_generation );
    if( !still_source || still_source.value != resolved.value ) {
        const bool rolled_back = inserted.rollback && inserted.rollback();
        if( !rolled_back ) {
            return make_game_error_result( state, {
                "rollback_failed",
                "The Item source changed while committing the destination"
            } );
        }
        return make_game_error_result( state, {
            "stale_item", "The exact Item source became stale before transfer"
        } );
    }

    const bool full_transfer = quantity == available;
    if( full_transfer ) {
        if( !remove_item_from_holder( source ) ) {
            const bool rolled_back = inserted.rollback && inserted.rollback();
            if( !rolled_back ) {
                return make_game_error_result( state, {
                    "rollback_failed",
                    "The Item source removal failed and destination rollback failed"
                } );
            }
            return make_game_error_result( state, {
                "source_changed", "The exact Item source could not be removed"
            } );
        }
    } else {
        resolved.value->charges -= static_cast<int>( quantity );
    }

    item_holder_descriptor actual_destination = destination.descriptor;
    if( destination.descriptor.kind == item_holder_kind::character ) {
        actual_destination = character_item_holder_descriptor(
                                 *destination.character, *inserted.value,
                                 nullptr, -1, runtime_generation,
                                 world_generation );
    }
    const game_handle new_handle = make_transferred_item_handle(
                                       destination, *inserted.value,
                                       runtime_generation, world_generation );
    const bool map_mutation =
        source.descriptor.kind == item_holder_kind::map_tile ||
        destination.descriptor.kind == item_holder_kind::map_tile;
    bump_item_query_mutation_epoch();
    if( map_mutation ) {
        bump_map_mutation_epoch();
    }
    sol::table value = build_transfer_result_table(
                           state, quantity, full_transfer, new_handle,
                           source.descriptor, actual_destination, *inserted.value,
                           runtime_generation.world_runtime() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
