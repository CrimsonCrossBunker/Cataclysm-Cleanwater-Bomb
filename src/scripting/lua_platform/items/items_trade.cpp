#include "scripting/lua_platform/items/items_internal.h"
#include "domains/items/item_reload.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform
{

using namespace items_service_detail;

namespace
{


struct trade_item_insertion {
    Character *character = nullptr;
    item *value = nullptr;
    item_location location;
};

struct prepared_trade_item {
    Character *source = nullptr;
    Character *destination = nullptr;
    item *source_item = nullptr;
    std::string source_slot;
    int quantity = 0;
    int available = 0;
    bool full_item = false;
    bool extracted = false;
    std::int64_t source_uid = 0;
    item escrow;
    item *destination_item = nullptr;
    std::vector<std::pair<std::int64_t, faction_id>> original_owners;
    platform_trade_item_holder source_descriptor;
    game_handle_runtime runtime;
    std::size_t world_generation = 0;
    item_pocket *source_pocket = nullptr;
    std::optional<item_pocket::item_position> source_position;
    game_handle source_item_handle;
};

std::optional<game_handle_error> resolve_trade_source_holder(
    const platform_trade_item_holder &holder, const game_handle_runtime &runtime,
    const std::size_t world_generation, item *target, resolved_item_holder &result )
{
    item_holder_descriptor owner_descriptor;
    owner_descriptor.kind = item_holder_kind::character;
    owner_descriptor.character = holder.character;
    owner_descriptor.slot = holder.slot == "contained" ? "inventory" : holder.slot;
    if( holder.slot != "contained" ) {
        return resolve_item_holder( owner_descriptor, runtime, world_generation, target, result );
    }
    if( !holder.container || holder.pocket_index < 0 ) {
        return game_handle_error{ "unsupported_holder", "Contained trade sources require an exact container and pocket" };
    }
    resolved_item_holder owner;
    if( const auto error = resolve_item_holder( owner_descriptor, runtime, world_generation,
                           nullptr, owner ) ) {
        return error;
    }
    item_holder_descriptor pocket_descriptor;
    pocket_descriptor.kind = item_holder_kind::container_pocket;
    pocket_descriptor.container = holder.container;
    pocket_descriptor.pocket_index = holder.pocket_index;
    if( const auto error = resolve_item_holder( pocket_descriptor, runtime, world_generation,
                           target, result ) ) {
        return error;
    }
    if( owner.character == nullptr || result.container == nullptr ||
        !owner.character->has_item( *result.container ) ) {
        return game_handle_error{ "wrong_holder", "The trade container is not held by the source Character" };
    }
    result.character = owner.character;
    return std::nullopt;
}

void capture_trade_owners( item &value,
                           std::vector<std::pair<std::int64_t, faction_id>> &owners )
{
    owners.emplace_back( value.uid().get_value(), value.get_owner() );
    for( item *child : value.get_contents().all_items_top() ) {
        capture_trade_owners( *child, owners );
    }
}

bool restore_trade_owners( item &value,
                           const std::vector<std::pair<std::int64_t, faction_id>> &owners )
{
    if( owners.empty() ) {
        return true;
    }
    const auto original = std::find_if( owners.begin(), owners.end(), [&value]( const auto & owner ) {
        return owner.first == value.uid().get_value();
    } );
    if( original == owners.end() ) {
        return false;
    }
    // set_owner is recursive. Restore parent first, then each child's own owner.
    value.set_owner( original->second );
    for( item *child : value.get_contents().all_items_top() ) {
        if( !restore_trade_owners( *child, owners ) ) {
            return false;
        }
    }
    return true;
}

std::optional<game_handle_error> insert_owned_trade_item(
    const resolved_item_holder &destination, item &value,
    trade_item_insertion &inserted,
    const bool notify_pickup = true )
{
    inserted = {};
    if( destination.descriptor.kind != item_holder_kind::character ||
        destination.descriptor.slot != "inventory" ||
        destination.character == nullptr ) {
        return game_handle_error{
            "unsupported_holder",
            "trade commit currently supports Character inventory holders only"
        };
    }

    Character &character = *destination.character;
    // add_item(..., should_stack=false) preserves the exact transferred UID even
    // when compatible stacks already exist. They are not capacity failures.
    const std::int64_t expected_uid = value.uid().get_value();
    item &result = character.inventory_state().inv->add_item(
                       std::move( value ), false, false, false );
    item_location location( character, &result );
    if( !location || result.is_null() ||
        result.uid().get_value() != expected_uid ) {
        if( location ) {
            location.remove_item();
        }
        return game_handle_error{
            "destination_rejected",
            "The Character inventory rejected the exact trade Item"
        };
    }
    if( notify_pickup ) {
        ccb::domains::items::on_pickup( result,  character );
    }
    inserted.character = &character;
    inserted.value = &result;
    inserted.location = location;
    return std::nullopt;
}

bool release_trade_reservations( std::vector<trade_item_insertion> &reservations )
{
    bool released = true;
    for( auto it = reservations.rbegin(); it != reservations.rend(); ++it ) {
        if( it->location ) {
            it->location.remove_item();
            released = released && it->location.get_item() == nullptr;
        }
    }
    return released;
}

bool restore_trade_source_item( prepared_trade_item &entry, item &value )
{
    if( entry.source == nullptr ) {
        return false;
    }
    if( !restore_trade_owners( value, entry.original_owners ) ) {
        return false;
    }
    if( entry.source_slot == "contained" ) {
        resolved_item_holder holder;
        if( !entry.source_position || resolve_trade_source_holder( entry.source_descriptor,
                entry.runtime, entry.world_generation, nullptr, holder ) ||
            holder.character != entry.source || holder.pocket != entry.source_pocket ) {
            return false;
        }
        std::list<item> escrow;
        escrow.push_back( std::move( value ) );
        if( !holder.pocket->restore_item_from( escrow, *entry.source_position ) ) {
            value = std::move( escrow.front() );
            return false;
        }
        return true;
    }
    if( entry.source_slot == "inventory" ) {
        resolved_item_holder source_holder;
        source_holder.descriptor.kind = item_holder_kind::character;
        source_holder.descriptor.slot = entry.source_slot;
        source_holder.character = entry.source;
        trade_item_insertion restored;
        return !insert_owned_trade_item( source_holder, value, restored,
                                         entry.original_owners.empty() );
    }
    if( entry.source_slot == "worn" ) {
        return entry.source->wear_item( value, false, true, true, true ).has_value();
    }
    if( entry.source_slot == "wielded" ) {
        if( entry.source->has_weapon() ) {
            return false;
        }
        entry.source->set_wielded_item( value );
        return entry.source->has_weapon();
    }
    return false;
}

bool restore_prepared_trade_item( prepared_trade_item &entry )
{
    if( !entry.extracted ) {
        return true;
    }

    if( !entry.full_item ) {
        const auto live = entry.source_item_handle.resolve_item( entry.runtime, entry.world_generation );
        resolved_item_holder holder;
        if( !live || live.value != entry.source_item ||
            resolve_trade_source_holder( entry.source_descriptor, entry.runtime,
                                         entry.world_generation, live.value, holder ) ||
            holder.character != entry.source || holder.pocket != entry.source_pocket ) {
            return false;
        }
    }

    if( entry.destination_item != nullptr ) {
        if( entry.destination == nullptr ) {
            return false;
        }
        item returned = entry.destination->i_rem( entry.destination_item );
        if( returned.is_null() ) {
            return false;
        }
        entry.destination_item = nullptr;
        if( !entry.full_item ) {
            if( entry.source_item == nullptr || entry.source_item->is_null() ||
                entry.source_item->uid().get_value() != entry.source_uid ) {
                return false;
            }
            entry.source_item->charges += entry.quantity;
            return true;
        }
        if( !restore_trade_source_item( entry, returned ) ) {
            return false;
        }
        return true;
    }

    if( !entry.full_item ) {
        if( entry.source_item == nullptr || entry.source_item->is_null() ||
            entry.source_item->uid().get_value() != entry.source_uid ) {
            return false;
        }
        entry.source_item->charges += entry.quantity;
        return true;
    }

    if( entry.source == nullptr || entry.escrow.is_null() ||
        !entry.escrow.uid().is_valid() ) {
        return false;
    }
    if( !restore_trade_source_item( entry, entry.escrow ) ) {
        return false;
    }
    return true;
}

bool restore_prepared_trade_items( std::vector<prepared_trade_item> &prepared )
{
    bool restored = true;
    for( auto it = prepared.rbegin(); it != prepared.rend(); ++it ) {
        restored = restore_prepared_trade_item( *it ) && restored;
    }
    return restored;
}

std::optional<game_handle_error> prepare_single_trade_entry(
    const platform_trade_item_request &request,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    std::set<item *> &target_pointers,
    std::set<std::int64_t> &target_uids,
    prepared_trade_item &entry )
{
    if( request.destination_holder.slot != "inventory" ||
        ( request.source_holder.slot != "inventory" &&
          request.source_holder.slot != "worn" &&
          request.source_holder.slot != "wielded" &&
          request.source_holder.slot != "contained" ) ) {
        return game_handle_error{
            "unsupported_holder",
            "trade commit currently supports Character inventory holders only"
        };
    }

    const std::string source_subtype = request.source_holder.character.subtype_name();
    const std::string destination_subtype = request.destination_holder.character.subtype_name();
    const bool source_is_avatar = source_subtype == "avatar";
    const bool source_is_npc = source_subtype == "npc";
    const bool destination_is_avatar = destination_subtype == "avatar";
    const bool destination_is_npc = destination_subtype == "npc";
    if( ( !source_is_avatar && !source_is_npc ) ||
        ( !destination_is_avatar && !destination_is_npc ) ||
        source_is_avatar == destination_is_avatar ) {
        return game_handle_error{
            "unsupported_participants",
            "trade commit requires an explicit avatar and NPC participant pair"
        };
    }

    item_holder_descriptor destination_descriptor;
    destination_descriptor.kind = item_holder_kind::character;
    destination_descriptor.character = request.destination_holder.character;
    destination_descriptor.slot = request.destination_holder.slot;

    const native_handle_result<item> resolved = request.item_handle.resolve_item(
                current_runtime, current_world_generation );
    if( !resolved ) {
        return resolved.error;
    }
    if( resolved.value == nullptr || resolved.value->is_null() ||
        !resolved.value->uid().is_valid() ||
        request.item_handle.identity_generation() == 0 ) {
        return game_handle_error{
            "invalid_identity", "trade commit requires a live generation-safe Item"
        };
    }

    resolved_item_holder source;
    if( const std::optional<game_handle_error> error = resolve_trade_source_holder(
                request.source_holder, current_runtime, current_world_generation,
                resolved.value, source ) ) {
        return error;
    }
    resolved_item_holder destination;
    if( const std::optional<game_handle_error> error = resolve_item_holder(
                destination_descriptor, current_runtime, current_world_generation,
                nullptr, destination ) ) {
        return error;
    }
    if( source.character == nullptr || destination.character == nullptr ||
        source.character == destination.character ) {
        return game_handle_error{
            "overlapping_holder", "trade source and destination Characters must differ"
        };
    }
    const auto matches_subtype = []( const Character & ch, bool want_avatar, bool want_npc ) {
        return ( !want_avatar || ch.script_actor_kind() == "avatar" ) &&
               ( !want_npc || ch.can_provide_npc_trade_services() );
    };
    if( !matches_subtype( *source.character, source_is_avatar, source_is_npc ) ||
        !matches_subtype( *destination.character, destination_is_avatar, destination_is_npc ) ) {
        return game_handle_error{
            "wrong_subtype", "trade holders must resolve to their exact avatar/NPC subtype"
        };
    }
    if( !target_pointers.insert( resolved.value ).second ||
        !target_uids.insert( resolved.value->uid().get_value() ).second ) {
        return game_handle_error{
            "duplicate_item", "trade commit cannot transfer the same Item twice"
        };
    }

    const int available = resolved.value->count_by_charges() ? resolved.value->charges : 1;
    if( request.quantity <= 0 || request.quantity > available ||
        request.quantity > std::numeric_limits<int>::max() ||
        ( !resolved.value->count_by_charges() && request.quantity != 1 ) ) {
        return game_handle_error{
            "invalid_quantity", "trade commit quantity is outside the exact Item bounds"
        };
    }
    if( request.quantity < available && resolved.value->is_container() &&
        !ccb::domains::items::container_type_pockets_empty( *( resolved.value ) ) ) {
        return game_handle_error{
            "unsupported_item",
            "partial trade charges for containers with contents are unsupported"
        };
    }

    entry.source = source.character;
    entry.destination = destination.character;
    entry.source_item = resolved.value;
    entry.source_slot = request.source_holder.slot;
    entry.source_descriptor = request.source_holder;
    entry.source_item_handle = request.item_handle;
    entry.runtime = current_runtime;
    entry.world_generation = current_world_generation;
    entry.source_pocket = source.pocket;
    entry.quantity = static_cast<int>( request.quantity );
    entry.available = available;
    entry.full_item = request.quantity == available;
    entry.source_uid = resolved.value->uid().get_value();
    if( request.transfer_ownership ) {
        if( !entry.full_item ) {
            return game_handle_error{
                "unsupported_item", "Ownership transfer requires a whole Item"
            };
        }
        capture_trade_owners( *resolved.value, entry.original_owners );
    }
    return std::nullopt;
}

std::optional<game_handle_error> prepare_trade_entries(
    const std::vector<platform_trade_item_request> &requests,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    std::vector<prepared_trade_item> &prepared )
{
    std::set<item *> target_pointers;
    std::set<std::int64_t> target_uids;
    for( const platform_trade_item_request &request : requests ) {
        prepared_trade_item entry;
        if( const std::optional<game_handle_error> error = prepare_single_trade_entry(
                    request, current_runtime, current_world_generation,
                    target_pointers, target_uids, entry ) ) {
            return error;
        }
        prepared.push_back( std::move( entry ) );
    }
    for( const prepared_trade_item &entry : prepared ) {
        for( item *parent : entry.source->parents( *entry.source_item ) ) {
            if( target_pointers.count( parent ) != 0 ) {
                return game_handle_error{
                    "overlapping_holder",
                    "A trade cannot transfer both a container and its contents"
                };
            }
        }
    }
    return std::nullopt;
}

std::optional<game_handle_error> preflight_trade_reservations(
    const std::vector<platform_trade_item_request> &requests,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    const std::uint64_t expected_holder_mutation_generation,
    std::vector<prepared_trade_item> &prepared )
{
    std::vector<trade_item_insertion> reservations;
    reservations.reserve( prepared.size() );
    for( prepared_trade_item &entry : prepared ) {
        resolved_item_holder destination;
        destination.descriptor.kind = item_holder_kind::character;
        destination.descriptor.slot = "inventory";
        destination.character = entry.destination;
        item probe = *entry.source_item;
        if( !entry.original_owners.empty() ) {
            probe.set_owner( *entry.destination );
        }
        if( probe.count_by_charges() ) {
            probe.charges = entry.quantity;
        }
        trade_item_insertion reservation;
        if( const std::optional<game_handle_error> error = insert_owned_trade_item(
                    destination, probe, reservation ) ) {
            const bool released = release_trade_reservations( reservations );
            if( !released ) {
                bump_item_query_mutation_epoch();
                return game_handle_error{
                    "rollback_failed",
                    "trade destination reservation failed and could not be released"
                };
            }
            return error;
        }
        reservations.push_back( std::move( reservation ) );
    }
    if( !release_trade_reservations( reservations ) ) {
        bump_item_query_mutation_epoch();
        return game_handle_error{
            "rollback_failed", "trade destination reservations could not be released"
        };
    }
    if( item_holder_mutation_generation() != expected_holder_mutation_generation ) {
        return game_handle_error{
            "stale_holder", "An Item holder mutation invalidated the trade transaction"
        };
    }

    for( const platform_trade_item_request &request : requests ) {
        const std::size_t index = &request - requests.data();
        prepared_trade_item &entry = prepared[index];
        const native_handle_result<item> resolved = request.item_handle.resolve_item(
                    current_runtime, current_world_generation );
        if( !resolved || resolved.value != entry.source_item ||
            resolved.value->uid().get_value() != entry.source_uid ||
            ( resolved.value->count_by_charges() ? resolved.value->charges : 1 ) !=
            entry.available ) {
            return game_handle_error{
                "stale_item", "The exact trade Item changed during destination preflight"
            };
        }
        resolved_item_holder source;
        if( const std::optional<game_handle_error> error = resolve_trade_source_holder(
                    request.source_holder, current_runtime, current_world_generation,
                    resolved.value, source ) ) {
            return error;
        }
        if( source.character != entry.source || source.pocket != entry.source_pocket ) {
            return game_handle_error{
                "stale_holder", "The exact trade source holder changed during preflight"
            };
        }
        item_holder_descriptor destination_descriptor;
        destination_descriptor.kind = item_holder_kind::character;
        destination_descriptor.character = request.destination_holder.character;
        destination_descriptor.slot = request.destination_holder.slot;
        resolved_item_holder destination;
        if( const std::optional<game_handle_error> error = resolve_item_holder(
                    destination_descriptor, current_runtime, current_world_generation,
                    nullptr, destination ) ) {
            return error;
        }
        if( destination.character != entry.destination ) {
            return game_handle_error{
                "stale_holder", "The exact trade destination holder changed during preflight"
            };
        }
    }
    return std::nullopt;
}

game_handle_error rollback_trade_failure(
    std::vector<platform_trade_item_result> &result,
    platform_item_transaction &transaction,
    const std::string_view code, const std::string_view message )
{
    const bool restored = transaction.rollback_now();
    result.clear();
    return game_handle_error{
        restored ? std::string( code ) : "rollback_failed",
        restored ? std::string( message )
        : "trade Item staging failed and source rollback failed"
    };
}

std::optional<game_handle_error> extract_staged_trade_items(
    const std::vector<platform_trade_item_request> &requests,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    const std::uint64_t expected_holder_mutation_generation,
    std::vector<prepared_trade_item> &staged,
    std::vector<platform_trade_item_result> &result,
    platform_item_transaction &transaction )
{
    for( prepared_trade_item &entry : staged ) {
        if( item_holder_mutation_generation() != expected_holder_mutation_generation ) {
            return rollback_trade_failure(
                       result, transaction, "stale_holder",
                       "An Item holder mutation invalidated trade extraction" );
        }
        const platform_trade_item_request &request = requests[&entry - staged.data()];
        const auto live = request.item_handle.resolve_item(
                              current_runtime, current_world_generation );
        if( !live || live.value != entry.source_item ||
            ( live.value->count_by_charges() ? live.value->charges : 1 ) != entry.available ) {
            return rollback_trade_failure(
                       result, transaction, "source_changed",
                       "The exact trade source changed before extraction" );
        }
        resolved_item_holder current_source;
        if( resolve_trade_source_holder( request.source_holder, current_runtime,
                                         current_world_generation, live.value, current_source ) ||
            current_source.character != entry.source ||
            current_source.pocket != entry.source_pocket ) {
            return rollback_trade_failure(
                       result, transaction, "source_changed",
                       "The exact trade source holder changed before extraction" );
        }
        if( entry.full_item ) {
            if( entry.source_pocket != nullptr ) {
                std::list<item> escrow;
                entry.source_position = entry.source_pocket->extract_item_to(
                                            *entry.source_item, escrow );
                if( !entry.source_position ) {
                    return rollback_trade_failure(
                               result, transaction, "source_changed",
                               "The exact trade pocket could not release its Item" );
                }
                entry.escrow = std::move( escrow.front() );
            } else {
                entry.escrow = entry.source->i_rem( entry.source_item );
            }
            if( entry.escrow.is_null() ) {
                return rollback_trade_failure(
                           result, transaction, "source_changed",
                           "The exact trade Item could not be extracted" );
            }
        } else {
            entry.escrow = entry.source_item->split( entry.quantity );
            if( entry.escrow.is_null() ) {
                return rollback_trade_failure(
                           result, transaction, "source_changed",
                           "The exact trade charge split failed" );
            }
        }
        entry.extracted = true;
        if( entry.escrow.uid().get_value() <= 0 ||
            ( entry.full_item && entry.escrow.uid().get_value() != entry.source_uid ) ) {
            return rollback_trade_failure(
                       result, transaction, "source_changed",
                       "The extracted trade Item lost its stable identity" );
        }
        if( !entry.full_item &&
            entry.source_item->charges != entry.available - entry.quantity ) {
            return rollback_trade_failure(
                       result, transaction, "source_changed",
                       "The exact trade charge split changed its source" );
        }
    }
    return std::nullopt;
}

std::optional<game_handle_error> insert_staged_trade_items(
    const std::uint64_t expected_holder_mutation_generation,
    std::vector<prepared_trade_item> &staged,
    std::vector<platform_trade_item_result> &result,
    platform_item_transaction &transaction )
{
    for( prepared_trade_item &entry : staged ) {
        if( item_holder_mutation_generation() != expected_holder_mutation_generation ) {
            return rollback_trade_failure(
                       result, transaction, "stale_holder",
                       "An Item holder mutation invalidated trade insertion" );
        }
        resolved_item_holder destination;
        destination.descriptor.kind = item_holder_kind::character;
        destination.descriptor.slot = "inventory";
        destination.character = entry.destination;
        if( !entry.original_owners.empty() ) {
            entry.escrow.set_owner( *entry.destination );
        }
        const std::int64_t destination_uid = entry.escrow.uid().get_value();
        trade_item_insertion inserted;
        if( const std::optional<game_handle_error> error = insert_owned_trade_item(
                    destination, entry.escrow, inserted ) ) {
            return rollback_trade_failure( result, transaction, error->code, error->message );
        }
        if( inserted.value == nullptr ||
            inserted.value->uid().get_value() != destination_uid ) {
            return rollback_trade_failure(
                       result, transaction, "destination_rejected",
                       "The trade destination changed Item identity" );
        }
        entry.destination_item = inserted.value;
    }

    for( const prepared_trade_item &entry : staged ) {
        if( entry.destination_item == nullptr ||
            entry.destination_item->uid().get_value() <= 0 ) {
            return rollback_trade_failure(
                       result, transaction, "destination_rejected",
                       "The trade destination lost the inserted Item" );
        }
        result.push_back( {
            entry.source_uid,
            entry.destination_item->uid().get_value(),
            entry.quantity
        } );
    }
    return std::nullopt;
}

} // namespace

std::optional<game_handle_error> stage_platform_trade_items(
    const std::vector<platform_trade_item_request> &requests,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    const std::uint64_t expected_holder_mutation_generation,
    std::vector<platform_trade_item_result> &result,
    platform_item_transaction &transaction )
{
    constexpr std::size_t maximum_trade_inputs = 256;
    transaction = {};
    result.clear();
    if( requests.empty() || requests.size() > maximum_trade_inputs ) {
        return game_handle_error{
            "invalid_transaction", "trade commit requires 1..256 exact Item lines"
        };
    }
    if( item_holder_mutation_generation() != expected_holder_mutation_generation ) {
        return game_handle_error{
            "stale_holder", "An Item holder mutation invalidated the trade transaction"
        };
    }

    std::vector<prepared_trade_item> prepared;
    prepared.reserve( requests.size() );
    result.reserve( requests.size() );
    if( const std::optional<game_handle_error> error = prepare_trade_entries(
                requests, current_runtime, current_world_generation, prepared ) ) {
        return error;
    }
    if( const std::optional<game_handle_error> error = preflight_trade_reservations(
                requests, current_runtime, current_world_generation,
                expected_holder_mutation_generation, prepared ) ) {
        return error;
    }

    // Install the rollback callback before the first source mutation.  The
    // vectors have already been sized and all callback storage is allocated
    // before extraction can make the transaction observable.
    const std::shared_ptr<std::vector<prepared_trade_item>> prepared_state =
                std::make_shared<std::vector<prepared_trade_item>>( std::move( prepared ) );
    transaction.rollback = [prepared_state]() mutable {
        const bool restored = restore_prepared_trade_items( *prepared_state );
        bump_item_query_mutation_epoch();
        return restored;
    };
    std::vector<prepared_trade_item> &staged = *prepared_state;
    if( const std::optional<game_handle_error> error = extract_staged_trade_items(
                requests, current_runtime, current_world_generation,
                expected_holder_mutation_generation, staged, result, transaction ) ) {
        return error;
    }
    if( const std::optional<game_handle_error> error = insert_staged_trade_items(
                expected_holder_mutation_generation, staged, result, transaction ) ) {
        return error;
    }
    bump_item_query_mutation_epoch();
    return std::nullopt;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
