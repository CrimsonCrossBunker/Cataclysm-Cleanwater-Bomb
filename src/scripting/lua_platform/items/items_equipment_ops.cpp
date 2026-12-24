#include "scripting/lua_platform/items/items_internal.h"
#include "domains/items/item_reload.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform::items_service_detail
{

namespace
{
static const flag_id json_flag_ONE_PER_LAYER( "ONE_PER_LAYER" );
} // namespace

std::string_view equipment_operation_name( const equipment_operation operation )
{
    switch( operation ) {
        case equipment_operation::wield:
            return "wield";
        case equipment_operation::wear:
            return "wear";
        case equipment_operation::unequip:
            return "unequip";
    }
    return "unknown";
}

std::optional<game_handle_error> require_equipment_character_holder(
    const sol::table &requested, const std::string_view api_name,
    const bool allow_equipment_slots, item_holder_descriptor &descriptor )
{
    descriptor = read_item_holder_descriptor( requested, api_name );
    if( descriptor.kind != item_holder_kind::character ) {
        return game_handle_error{
            "unsupported_holder",
            std::string( api_name ) +
            " currently requires an explicit Character holder"
        };
    }
    if( !allow_equipment_slots && descriptor.slot != "inventory" ) {
        return game_handle_error{
            "unsupported_holder",
            std::string( api_name ) +
            " destination must be an explicit Character inventory holder"
        };
    }
    return std::nullopt;
}

std::optional<game_handle_error> require_equipment_character_identity(
    const game_handle &handle, const Character &character,
    const std::string_view description )
{
    const std::string subtype = handle.subtype_name();
    if( subtype != "avatar" && subtype != "npc" && subtype != "character" ) {
        return game_handle_error{
            "wrong_subtype",
            std::string( description ) +
            " must be an exact avatar, NPC, or Character handle"
        };
    }
    if( !character.getID().is_valid() ) {
        return game_handle_error{
            "invalid_identity",
            std::string( description ) + " lacks a stable Character identity"
        };
    }
    return std::nullopt;
}

std::optional<game_handle_error> equipment_item_charges_error(
    const item &value, const std::string_view description )
{
    if( value.is_null() || !value.uid().is_valid() ) {
        return game_handle_error{
            "invalid_item",
            std::string( description ) + " must reference a live Item"
        };
    }
    if( value.count_by_charges() && value.charges <= 0 ) {
        return game_handle_error{
            "invalid_charges",
            std::string( description ) +
            " has no complete positive charge stack to equip"
        };
    }
    return std::nullopt;
}

std::optional<game_handle_error> equipment_destination_preflight(
    const resolved_item_holder &destination, const item &value,
    const std::set<const item *> &ignored_items )
{
    if( destination.descriptor.kind != item_holder_kind::character ||
        destination.descriptor.slot != "inventory" ||
        destination.character == nullptr ) {
        return game_handle_error{
            "unsupported_holder",
            "Equipment displacement destinations must be explicit Character inventory holders"
        };
    }

    bool stack_conflict = false;
    destination.character->visit_items(
    [&value, &ignored_items, &stack_conflict]( item * candidate, item * ) {
        if( candidate != nullptr &&
            ignored_items.find( candidate ) == ignored_items.end() &&
            candidate->stacks_with( value ) ) {
            stack_conflict = true;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    if( stack_conflict ) {
        return game_handle_error{
            "destination_rejected",
            "The equipment destination already contains a compatible Item stack"
        };
    }

    return std::nullopt;
}

std::optional<game_handle_error> insert_equipment_item_into_inventory(
    Character &destination, item &value, item *&inserted )
{
    inserted = nullptr;
    if( value.is_null() || !value.uid().is_valid() ) {
        return game_handle_error{
            "destination_rejected",
            "The equipment destination cannot accept the complete Item"
        };
    }
    item &result = destination.inventory_state().inv->add_item(
                       std::move( value ), false, false, false );
    ccb::domains::items::on_pickup( result,  destination );
    inserted = &result;
    return std::nullopt;
}

bool remove_equipment_destination_item( equipment_escrow_item &entry )
{
    if( !entry.inserted ) {
        return true;
    }
    if( entry.destination_character == nullptr ||
        entry.destination_item == nullptr ) {
        return false;
    }
    item removed = entry.destination_character->i_rem(
                       entry.destination_item );
    if( removed.is_null() ) {
        return false;
    }
    entry.value = std::move( removed );
    entry.destination_item = nullptr;
    entry.inserted = false;
    return true;
}

bool restore_equipment_source( equipment_escrow_item &entry )
{
    if( !entry.extracted ) {
        return true;
    }
    if( entry.source_character == nullptr || entry.value.is_null() ) {
        return false;
    }
    if( entry.source_slot == "inventory" ) {
        item *restored = nullptr;
        if( insert_equipment_item_into_inventory(
                *entry.source_character, entry.value, restored ) ) {
            return false;
        }
        entry.value = item();
        entry.extracted = false;
        return restored != nullptr;
    }
    if( entry.source_slot == "wielded" ) {
        if( entry.source_character->has_weapon() ) {
            return false;
        }
        entry.source_character->set_wielded_item( entry.value );
        entry.value = item();
        entry.extracted = false;
        return entry.source_character->has_weapon();
    }
    if( entry.source_slot == "worn" ) {
        const std::optional<std::list<item>::iterator> restored =
            entry.source_character->wear_item(
                entry.value, false, false, true, true );
        if( !restored ) {
            return false;
        }
        entry.value = item();
        entry.extracted = false;
        return true;
    }
    return false;
}

bool rollback_equipment_transaction( equipment_transaction_state &state )
{
    bool restored = true;
    if( state.equipped_item != nullptr ) {
        if( state.actor == nullptr ) {
            restored = false;
        } else {
            item removed = state.actor->i_rem( state.equipped_item );
            if( removed.is_null() ) {
                restored = false;
            } else {
                state.requested.value = std::move( removed );
                state.equipped_item = nullptr;
            }
        }
    }

    restored = remove_equipment_destination_item( state.requested ) && restored;
    for( auto it = state.displaced.rbegin();
         it != state.displaced.rend(); ++it ) {
        restored = remove_equipment_destination_item( *it ) && restored;
    }

    restored = restore_equipment_source( state.requested ) && restored;
    for( equipment_escrow_item &entry : state.displaced ) {
        restored = restore_equipment_source( entry ) && restored;
    }
    return restored;
}

bool equipment_worn_item_conflicts(
    const Character &actor, const item &incoming, const item &existing )
{
    if( incoming.has_flag( flag_RESTRICT_HANDS ) &&
        existing.has_flag( flag_RESTRICT_HANDS ) ) {
        return true;
    }

    const bool overlaps = ccb::domains::items::covers_overlaps( incoming,  existing ).has_value();
    if( !overlaps ) {
        return false;
    }
    if( incoming.has_flag( json_flag_ONE_PER_LAYER ) ||
        existing.has_flag( json_flag_ONE_PER_LAYER ) ) {
        return true;
    }
    if( ccb::domains::items::is_rigid( incoming ) && ccb::domains::items::is_rigid( existing ) ) {
        return true;
    }
    if( ccb::domains::items::is_power_armor( incoming ) &&
        !existing.has_flag( flag_POWERARMOR_COMPATIBLE ) &&
        !existing.has_flag( flag_INTEGRATED ) &&
        !existing.has_flag( flag_AURA ) ) {
        return true;
    }
    if( !ccb::domains::items::is_power_armor( incoming ) &&
        ccb::domains::items::is_power_armor( existing ) &&
        !incoming.has_flag( flag_POWERARMOR_COMPATIBLE ) &&
        !incoming.has_flag( flag_AURA ) ) {
        return true;
    }
    if( incoming.typeId() == existing.typeId() &&
        ( actor.amount_worn( incoming.typeId() ) >= ccb::domains::items::max_worn( incoming ) ||
          ccb::domains::items::max_worn( existing ) == 1 ) ) {
        return true;
    }
    return false;
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
