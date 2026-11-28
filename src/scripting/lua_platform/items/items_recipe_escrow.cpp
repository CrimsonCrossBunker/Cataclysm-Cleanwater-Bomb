#include "scripting/lua_platform/items/items_internal.h"
#include "item_reload.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform
{

using namespace items_service_detail;

namespace
{

std::optional<game_handle_error> recipe_character_holder(
    const sol::table &requested, const std::string_view api_name,
    item_holder_descriptor &descriptor )
{
    descriptor = read_item_holder_descriptor( requested, api_name );
    if( descriptor.kind != item_holder_kind::character ) {
        return game_handle_error{
            "unsupported_holder",
            "recipe_work currently requires an explicit Character holder"
        };
    }
    if( descriptor.slot != "inventory" && descriptor.slot != "worn" &&
        descriptor.slot != "wielded" ) {
        return game_handle_error{
            "unsupported_holder", "recipe_work received an unsupported Character slot"
        };
    }
    return std::nullopt;
}

bool serialize_recipe_item( const item &value, std::string &serialized,
                            std::string &error )
{
    if( value.is_null() || !value.uid().is_valid() ) {
        error = "recipe_work escrow requires a live item with a stable uid";
        return false;
    }
    std::ostringstream buffer;
    JsonOut json( buffer );
    value.serialize( json );
    serialized = buffer.str();
    if( serialized.empty() ) {
        error = "recipe_work escrow item serialization was empty";
        return false;
    }
    return true;
}

bool deserialize_recipe_item( const std::string &serialized, item &result,
                              std::string &error )
{
    try {
        const JsonValue parsed = json_loader::from_string( serialized );
        if( !parsed.test_object() ) {
            error = "recipe_work escrow item is not a native object value";
            return false;
        }
        result.deserialize( parsed.get_object() );
    } catch( const std::exception &exception ) {
        error = std::string( "recipe_work escrow item could not be restored: " ) +
                exception.what();
        return false;
    }
    if( result.is_null() || !result.uid().is_valid() ) {
        error = "recipe_work escrow item restored without a stable uid";
        return false;
    }
    return true;
}

std::optional<game_handle_error> require_recipe_inventory_destination(
    const sol::table &requested, item_holder_descriptor &descriptor )
{
    if( const std::optional<game_handle_error> error = recipe_character_holder(
            requested, "services.camps.tasks.recipe_work", descriptor ) ) {
        return error;
    }
    if( descriptor.slot != "inventory" ) {
        return game_handle_error{
            "unsupported_holder",
            "recipe_work output and refund destinations must be Character inventory"
        };
    }
    return std::nullopt;
}

} // namespace

std::optional<game_handle_error> stage_platform_recipe_item(
    const game_handle &item_handle, const sol::table &source_holder,
    const std::int64_t quantity, const bool tool,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    basecamp_platform_recipe_escrow_item &result )
{
    const platform_recipe_item_request request = {
        item_handle, source_holder, quantity, tool
    };
    std::vector<basecamp_platform_recipe_escrow_item> staged;
    platform_recipe_item_transaction transaction;
    if( const std::optional<game_handle_error> error = stage_platform_recipe_items(
{ request }, current_runtime, current_world_generation, staged,
transaction ) ) {
        return error;
    }
    result = std::move( staged.front() );
    transaction.commit();
    return std::nullopt;
}

std::optional<game_handle_error> stage_platform_recipe_items(
    const std::vector<platform_recipe_item_request> &requests,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    std::vector<basecamp_platform_recipe_escrow_item> &result,
    platform_recipe_item_transaction &transaction )
{
    constexpr std::size_t maximum_recipe_inputs = 256;
    transaction = {};
    if( requests.empty() || requests.size() > maximum_recipe_inputs ) {
        return game_handle_error{
            "invalid_escrow", "recipe_work requires 1..256 exact Item inputs"
        };
    }

    // Reserve both vectors before resolving or mutating a source.  The
    // preparation vector owns every allocation needed by the commit pass.
    result.clear();
    result.reserve( requests.size() );

    struct prepared_item {
        Character *character = nullptr;
        item *target = nullptr;
        int quantity = 0;
        int available = 0;
        bool full_item = false;
        std::string slot;
        basecamp_platform_recipe_escrow_item escrow;
        item partial_value;
    };

    std::vector<prepared_item> prepared;
    prepared.reserve( requests.size() );
    std::set<item *> target_pointers;
    std::set<std::int64_t> target_uids;

    // Preflight is deliberately complete: exact runtime/world handle
    // resolution, exact holder membership, quantities, tool whole-item
    // policy, stable identity, escrow metadata, and serialization all happen
    // before the first source item is changed.
    for( const platform_recipe_item_request &request : requests ) {
        item_holder_descriptor descriptor;
        if( const std::optional<game_handle_error> error = recipe_character_holder(
                request.source_holder, "services.camps.tasks.start", descriptor ) ) {
            return error;
        }
        const native_handle_result<item> resolved = request.item_handle.resolve_item(
                current_runtime, current_world_generation );
        if( !resolved ) {
            return resolved.error;
        }
        resolved_item_holder holder;
        if( const std::optional<game_handle_error> error = resolve_item_holder(
                descriptor, current_runtime, current_world_generation,
                resolved.value, holder ) ) {
            return error;
        }
        if( holder.character == nullptr || resolved.value == nullptr ||
            !target_pointers.insert( resolved.value ).second ||
            !target_uids.insert( resolved.value->uid().get_value() ).second ) {
            return game_handle_error{
                "duplicate_item", "recipe_work cannot escrow the same Item twice"
            };
        }
        if( request.item_handle.identity_generation() == 0 ) {
            return game_handle_error{
                "invalid_identity", "recipe_work Item handle lacks an identity generation"
            };
        }
        const int available = resolved.value->count_by_charges() ?
                              resolved.value->charges : 1;
        if( request.quantity <= 0 || request.quantity > available ||
            ( !resolved.value->count_by_charges() && request.quantity != 1 ) ) {
            return game_handle_error{
                "invalid_quantity",
                "recipe_work escrow quantity is outside the exact Item bounds"
            };
        }
        if( request.tool && request.quantity != available ) {
            return game_handle_error{
                "invalid_tool_lease",
                "recipe_work tools must be escrowed as complete owning Items"
            };
        }
        if( request.quantity < available && resolved.value->is_container() &&
            !ccb::domains::items::container_type_pockets_empty( *(resolved.value) ) ) {
            return game_handle_error{
                "unsupported_item",
                "recipe_work cannot escrow a partial container stack with contents"
            };
        }
        if( !resolved.value->uid().is_valid() || !holder.character->getID().is_valid() ) {
            return game_handle_error{
                "invalid_identity", "recipe_work source Item or Character lacks stable identity"
            };
        }

        prepared_item entry;
        entry.character = holder.character;
        entry.target = resolved.value;
        entry.quantity = static_cast<int>( request.quantity );
        entry.available = available;
        entry.full_item = request.quantity == available;
        entry.slot = descriptor.slot;
        entry.escrow.stable_uid = resolved.value->uid().get_value();
        entry.escrow.identity_generation = request.item_handle.identity_generation();
        entry.escrow.charges = request.quantity;
        entry.escrow.tool = request.tool;
        entry.escrow.source_holder.kind = basecamp_platform_recipe_holder_kind::character;
        entry.escrow.source_holder.character = holder.character->getID();
        entry.escrow.source_holder.identity_generation = descriptor.character->identity_generation();
        entry.escrow.source_holder.slot = descriptor.slot;

        std::string serialization_error;
        if( entry.full_item ) {
            // Full extraction preserves the source UID.  Serialize the exact
            // source value before i_rem so the persisted UID is identical to
            // the owning value returned by the native extraction primitive.
            if( !serialize_recipe_item( *resolved.value, entry.escrow.serialized_item,
                                        serialization_error ) ) {
                return game_handle_error{ "escrow_failed", serialization_error };
            }
        } else {
            // item copy construction allocates the new UID that the partial
            // charge extraction will own.  It is serialized before the source
            // charge count is changed, so no fallible work follows mutation.
            entry.partial_value = *resolved.value;
            entry.partial_value.charges = entry.quantity;
            entry.escrow.stable_uid = entry.partial_value.uid().get_value();
            entry.escrow.identity_generation = 1;
            if( !serialize_recipe_item( entry.partial_value,
                                        entry.escrow.serialized_item,
                                        serialization_error ) ) {
                return game_handle_error{ "escrow_failed", serialization_error };
            }
        }
        prepared.push_back( std::move( entry ) );
    }

    struct applied_item {
        Character *character = nullptr;
        item *target = nullptr;
        int quantity = 0;
        bool full_item = false;
        std::string slot;
        item extracted;
    };
    std::vector<applied_item> applied;
    applied.reserve( prepared.size() );

    const auto rollback = [&applied]() {
        bool restored = true;
        for( auto it = applied.rbegin(); it != applied.rend(); ++it ) {
            if( !it->full_item ) {
                if( it->target == nullptr || it->target->is_null() ) {
                    restored = false;
                } else {
                    it->target->charges += it->quantity;
                }
                continue;
            }
            if( it->extracted.is_null() || it->character == nullptr ) {
                restored = false;
                continue;
            }
            if( it->slot == "wielded" && !it->character->has_weapon() ) {
                it->character->set_wielded_item( it->extracted );
                continue;
            }
            if( it->slot == "worn" ) {
                if( !it->character->wear_item( it->extracted, false, false, true, true ) ) {
                    restored = false;
                }
                continue;
            }
            item &restored_item = it->character->inventory_state().inv->add_item(
                                      std::move( it->extracted ), false, false, false );
            restored = restored && !restored_item.is_null();
        }
        return restored;
    };

    for( prepared_item &entry : prepared ) {
        applied_item applied_entry;
        applied_entry.character = entry.character;
        applied_entry.target = entry.target;
        applied_entry.quantity = entry.quantity;
        applied_entry.full_item = entry.full_item;
        applied_entry.slot = entry.slot;
        if( entry.full_item ) {
            // This is the final owning extraction step.  With the exact
            // holder and pointer membership already proven, i_rem either
            // returns the owning value or leaves the source unchanged.
            applied_entry.extracted = entry.character->i_rem( entry.target );
            if( applied_entry.extracted.is_null() ) {
                const bool restored = rollback();
                result.clear();
                return game_handle_error{
                    restored ? "source_changed" : "rollback_failed",
                    restored ? "recipe_work exact Item extraction failed"
                    : "recipe_work extraction failed and earlier escrow could not be restored"
                };
            }
        } else {
            // The partial value and its serialized identity were prepared
            // above.  This arithmetic is the non-failing charge extraction
            // primitive after exact membership/quantity preflight.
            entry.target->charges -= entry.quantity;
        }
        applied.push_back( std::move( applied_entry ) );
        result.push_back( std::move( entry.escrow ) );
    }
    transaction.rollback = [applied = std::move( applied )]() mutable {
        bool restored = true;
        for( auto it = applied.rbegin(); it != applied.rend(); ++it )
        {
            if( !it->full_item ) {
                if( it->target == nullptr || it->target->is_null() ) {
                    restored = false;
                } else {
                    it->target->charges += it->quantity;
                }
                continue;
            }
            if( it->extracted.is_null() || it->character == nullptr ) {
                restored = false;
                continue;
            }
            if( it->slot == "wielded" && !it->character->has_weapon() ) {
                it->character->set_wielded_item( it->extracted );
                continue;
            }
            if( it->slot == "worn" ) {
                if( !it->character->wear_item( it->extracted, false, false, true, true ) ) {
                    restored = false;
                }
                continue;
            }
            item &restored_item = it->character->inventory_state().inv->add_item(
                                      std::move( it->extracted ), false, false, false );
            restored = restored && !restored_item.is_null();
        }
        bump_item_query_mutation_epoch();
        return restored;
    };
    bump_item_query_mutation_epoch();
    return std::nullopt;
}

std::optional<game_handle_error> restore_platform_recipe_item(
    const basecamp_platform_recipe_escrow_item &escrow,
    const sol::table &destination_holder,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    platform_recipe_item_transaction &transaction )
{
    transaction = {};
    item_holder_descriptor descriptor;
    if( const std::optional<game_handle_error> error =
            require_recipe_inventory_destination( destination_holder, descriptor ) ) {
        return error;
    }
    std::optional<game_handle_error> resolve_error;
    Character *character = resolve_exact_character(
                               *descriptor.character, current_runtime,
                               current_world_generation, resolve_error );
    if( character == nullptr ) {
        return resolve_error;
    }
    item restored;
    std::string restore_error;
    if( !deserialize_recipe_item( escrow.serialized_item, restored, restore_error ) ) {
        return game_handle_error{ "escrow_invalid", restore_error };
    }
    if( restored.uid().get_value() != escrow.stable_uid ||
        ( restored.count_by_charges() ? restored.charges : 1 ) != escrow.charges ) {
        return game_handle_error{
            "escrow_invalid", "recipe_work escrow uid or charge count is inconsistent"
        };
    }
    const std::int64_t expected_uid = restored.uid().get_value();
    item &inserted = character->inventory_state().inv->add_item(
                         std::move( restored ), false, false, false );
    item_location location( *character, &inserted );
    if( !location || location.get_item() == nullptr ||
        location.get_item()->uid().get_value() != expected_uid ) {
        if( location ) {
            location.remove_item();
        }
        return game_handle_error{
            "destination_rejected", "recipe_work refund insertion failed"
        };
    }
    transaction.rollback = [location]() mutable {
        location.remove_item();
        bump_item_query_mutation_epoch();
        return location.get_item() == nullptr;
    };
    bump_item_query_mutation_epoch();
    return std::nullopt;
}

std::optional<game_handle_error> restore_platform_recipe_items(
    const std::vector<basecamp_platform_recipe_escrow_item> &items,
    const sol::table &destination_holder,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    platform_recipe_item_transaction &transaction )
{
    transaction = {};
    if( items.empty() ) {
        return game_handle_error{
            "escrow_invalid", "recipe_work has no persisted Items to restore"
        };
    }
    std::vector<platform_recipe_item_transaction> inserted;
    inserted.reserve( items.size() );
    for( const basecamp_platform_recipe_escrow_item &entry : items ) {
        platform_recipe_item_transaction current;
        if( const std::optional<game_handle_error> error = restore_platform_recipe_item(
                entry, destination_holder, current_runtime,
                current_world_generation, current ) ) {
            bool rolled_back = true;
            for( auto it = inserted.rbegin(); it != inserted.rend(); ++it ) {
                if( it->rollback ) {
                    rolled_back = it->rollback() && rolled_back;
                }
            }
            if( !rolled_back ) {
                return game_handle_error{
                    "rollback_failed",
                    "recipe_work refund failed and an earlier Item insertion could not be rolled back"
                };
            }
            return error;
        }
        inserted.push_back( std::move( current ) );
    }
    transaction.rollback = [inserted = std::move( inserted )]() mutable {
        bool rolled_back = true;
        for( auto it = inserted.rbegin(); it != inserted.rend(); ++it )
        {
            if( it->rollback ) {
                rolled_back = it->rollback() && rolled_back;
            }
        }
        return rolled_back;
    };
    return std::nullopt;
}

std::optional<game_handle_error> insert_platform_recipe_outputs(
    const std::vector<std::string> &serialized_items,
    const sol::table &destination_holder,
    const game_handle_runtime &current_runtime,
    const std::size_t current_world_generation,
    platform_recipe_item_transaction &transaction )
{
    transaction = {};
    item_holder_descriptor descriptor;
    if( const std::optional<game_handle_error> error =
            require_recipe_inventory_destination( destination_holder, descriptor ) ) {
        return error;
    }
    std::optional<game_handle_error> resolve_error;
    Character *character = resolve_exact_character(
                               *descriptor.character, current_runtime,
                               current_world_generation, resolve_error );
    if( character == nullptr ) {
        return resolve_error;
    }
    if( serialized_items.empty() ) {
        return game_handle_error{
            "unsupported_recipe", "recipe_work requires at least one output item"
        };
    }

    std::vector<item> outputs;
    outputs.reserve( serialized_items.size() );
    for( const std::string &serialized : serialized_items ) {
        item output;
        std::string output_error;
        if( !deserialize_recipe_item( serialized, output, output_error ) ) {
            return game_handle_error{ "output_invalid", output_error };
        }
        outputs.push_back( std::move( output ) );
    }

    std::vector<item_location> locations;
    locations.reserve( outputs.size() );
    for( item &output : outputs ) {
        const std::int64_t expected_uid = output.uid().get_value();
        item &inserted = character->inventory_state().inv->add_item(
                             std::move( output ), false, false, false );
        item_location location( *character, &inserted );
        if( !location || location.get_item() == nullptr ||
            location.get_item()->uid().get_value() != expected_uid ) {
            if( location ) {
                location.remove_item();
            }
            for( auto it = locations.rbegin(); it != locations.rend(); ++it ) {
                if( *it ) {
                    it->remove_item();
                }
            }
            bump_item_query_mutation_epoch();
            return game_handle_error{
                "destination_rejected",
                "recipe_work output insertion failed and was rolled back"
            };
        }
        locations.push_back( location );
    }
    transaction.rollback = [locations = std::move( locations )]() mutable {
        bool rolled_back = true;
        for( auto it = locations.rbegin(); it != locations.rend(); ++it )
        {
            if( *it ) {
                it->remove_item();
                rolled_back = rolled_back && it->get_item() == nullptr;
            }
        }
        bump_item_query_mutation_epoch();
        return rolled_back;
    };
    bump_item_query_mutation_epoch();
    return std::nullopt;
}

sol::table recipe_escrow_item_snapshot(
    sol::state_view lua,
    const basecamp_platform_recipe_escrow_item &escrow )
{
    sol::table result = lua.create_table();
    result["uid"] = escrow.stable_uid;
    result["identity_generation"] = static_cast<lua_Integer>(
                                        escrow.identity_generation );
    result["charges"] = static_cast<lua_Integer>( escrow.charges );
    result["tool"] = escrow.tool;
    item value;
    std::string error;
    if( !deserialize_recipe_item( escrow.serialized_item, value, error ) ) {
        result["valid"] = false;
        result["error"] = error;
        result["item"] = sol::nil;
        return result;
    }
    result["valid"] = true;
    result["item"] = snapshot_item( lua, value, 16 );
    return result;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
