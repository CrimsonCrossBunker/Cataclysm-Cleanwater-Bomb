#include "activities/p2_pet_transfer.h"

#include <algorithm>
#include <list>

#include "activities/player_activity.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/character.h"
#include "domains/crafting/requirements.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/itype.h"
#include "domains/items/pocket_type.h"
#include "domains/map/map.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/messages.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "item.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/monster_pet_ops.h"

static const activity_id ACT_PET_TRANSFER( "ACT_PET_TRANSFER" );

namespace pet_inventory_ui
{
namespace
{
bool is_transferable_cargo( const item &candidate )
{
    return !candidate.typeId().is_empty() && !candidate.typeId().is_null() &&
           !candidate.has_var( "DESTROY_ITEM_ON_MON_DEATH" );
}

ret_val<void> can_pet_carry( const monster &pet, const item &candidate,
                             const item *source = nullptr )
{
    if( ccb::domains::creatures::get_pet_storage( pet ) == nullptr ) {
        return ret_val<void>::make_failure( _( "Equip a storage item first." ) );
    }
    const bool carried_by_rider = pet.mounted_player != nullptr &&
                                  pet.mounted_player->has_item( source != nullptr ? *source : candidate );
    if( !carried_by_rider &&
        candidate.weight() > pet.weight_capacity() - ccb::domains::creatures::get_load_weight( pet ) ) {
        return ret_val<void>::make_failure( _( "The animal cannot carry that much additional weight." ) );
    }
    if( ccb::domains::creatures::find_pet_storage( pet,  candidate ) == nullptr ) {
        return ret_val<void>::make_failure(
                   _( "No equipped storage pocket can hold this item." ) );
    }
    return ret_val<void>::make_success();
}

ret_val<void> move_character_item_to_pet( Character &who, monster &pet, item_location source,
        int quantity )
{
    if( !source || quantity <= 0 || quantity > source->count() ) {
        return ret_val<void>::make_failure( _( "The selected item is no longer available." ) );
    }
    item payload( *source );
    if( payload.count_by_charges() ) {
        payload.charges = quantity;
    }
    const ret_val<void> carry_check = can_pet_carry( pet, payload, source.get_item() );
    if( !carry_check.success() ) {
        return carry_check;
    }
    item *storage = ccb::domains::creatures::find_pet_storage( pet,  payload );
    if( storage == nullptr ) {
        return ret_val<void>::make_failure( _( "Equip a storage item first." ) );
    }
    if( !storage->put_in( payload, pocket_type::CONTAINER, false, &who, true ).success() ) {
        return ret_val<void>::make_failure(
                   _( "The item could not be inserted into the animal's storage pocket." ) );
    }
    if( source->count_by_charges() && quantity < source->charges ) {
        source->charges -= quantity;
        source.on_contents_changed();
    } else {
        source.remove_item();
    }
    ccb::domains::character::flag_encumbrance( who );
    who.mod_moves( -100 );
    return ret_val<void>::make_success();
}

bool move_pet_item_to_character( Character &who, monster &pet, const pet_cargo_entry &entry,
                                 int quantity )
{
    if( entry.value == nullptr || entry.value->typeId().is_empty() ||
        entry.value->typeId().is_null() || quantity <= 0 || quantity > entry.value->count() ) {
        return false;
    }
    if( entry.value->count_by_charges() && quantity < entry.value->charges ) {
        item payload( *entry.value );
        payload.charges = quantity;
        entry.value->charges -= quantity;
        if( entry.pocket != nullptr ) {
            entry.pocket->on_contents_changed();
        }
        who.i_add( payload );
        ccb::domains::character::flag_encumbrance( who );
        who.mod_moves( -100 );
        return true;
    }
    std::optional<item> extracted;
    if( entry.legacy_inventory ) {
        const auto found = std::find_if( pet.inv.begin(), pet.inv.end(),
        [&entry]( const item & candidate ) {
            return &candidate == entry.value;
        } );
        if( found == pet.inv.end() ) {
            return false;
        }
        extracted = *found;
        pet.inv.erase( found );
    } else if( entry.pocket != nullptr ) {
        extracted = entry.pocket->remove_item( *entry.value );
    }
    if( !extracted || extracted->typeId().is_empty() || extracted->typeId().is_null() ) {
        return false;
    }
    who.i_add( std::move( *extracted ) );
    ccb::domains::character::flag_encumbrance( who );
    who.mod_moves( -100 );
    return true;
}

bool pet_reachable_for_transfer( const Character &who, const monster *pet )
{
    if( !pet || pet->is_dead() || pet->friendly != -1 || who.posz() != pet->posz() ||
        rl_dist( who.pos_abs(), pet->pos_abs() ) > 1 ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const rt = who.world();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return false;
    }
    map &here = rt->current_map();
    return here.inbounds( who.pos_abs() ) && here.inbounds( pet->pos_abs() ) &&
           here.passable( pet->pos_bub( here ) ) &&
           here.clear_path( who.pos_bub( here ), pet->pos_bub( here ), 1, 1, 100 );
}

} // namespace

void migrate_legacy_pet_cargo( monster &pet )
{
    auto iter = pet.inv.begin();
    while( iter != pet.inv.end() ) {
        if( iter->typeId().is_empty() || iter->typeId().is_null() ) {
            iter = pet.inv.erase( iter );
            continue;
        }
        if( iter->has_var( "DESTROY_ITEM_ON_MON_DEATH" ) ) {
            ++iter;
            continue;
        }
        item *storage = ccb::domains::creatures::find_pet_storage( pet,  *iter );
        if( storage != nullptr &&
            storage->put_in( *iter, pocket_type::CONTAINER, false, nullptr, true ).success() ) {
            iter = pet.inv.erase( iter );
        } else {
            ++iter;
        }
    }
}

std::vector<pet_cargo_entry> transferable_pet_items( monster &pet )
{
    std::vector<pet_cargo_entry> result;
    for( item *storage : ccb::domains::creatures::get_pet_storages( pet ) ) {
        const std::vector<item_pocket *> pockets = ccb::domains::items::get_container_pockets( *storage );
        for( std::size_t pocket_index = 0; pocket_index < pockets.size(); ++pocket_index ) {
            item_pocket *pocket = pockets[pocket_index];
            if( pocket == nullptr ) {
                continue;
            }
            for( item *stored : pocket->all_items_top() ) {
                if( stored != nullptr && is_transferable_cargo( *stored ) ) {
                    result.push_back( { stored, pocket, pocket_index, false } );
                }
            }
        }
    }
    for( item &legacy : pet.inv ) {
        if( is_transferable_cargo( legacy ) ) {
            result.push_back( { &legacy, nullptr, 0, true } );
        }
    }
    return result;
}

std::string load_summary( const monster &pet, const Character &who )
{
    const units::mass carried = ccb::domains::creatures::get_carried_weight( pet );
    if( !pet.has_flag( mon_flag_PET_MOUNTABLE ) ) {
        return string_format( _( "Equipment/cargo: %.1f / %.1f %s  Remaining: %.1f %s" ),
                              convert_weight( carried ), convert_weight( pet.weight_capacity() ), weight_units(),
                              convert_weight( pet.weight_capacity() - carried ), weight_units() );
    }
    const Character &rider = pet.mounted_player != nullptr ? *pet.mounted_player : who;
    const units::mass total = ccb::domains::creatures::get_load_weight( pet,  &rider );
    return string_format(
               _( "Equipment/cargo: %.1f %s  Rider: %.1f %s\n%s: %.1f / %.1f %s  Remaining: %.1f %s" ),
               convert_weight( carried ), weight_units(), convert_weight( rider.get_weight() ),
               weight_units(), pet.mounted_player != nullptr ? _( "Riding load" ) : _( "After mounting" ),
               convert_weight( total ), convert_weight( pet.weight_capacity() ),
               weight_units(), convert_weight( pet.weight_capacity() - total ), weight_units() );
}

std::optional<std::pair<quality_id, int>> missing_install_quality( const Character &who,
                                       const item &equipment )
{
    if( equipment.type->pet_equipment ) {
        for( const auto &[quality, level] : equipment.type->pet_equipment->install_qualities ) {
            if( !who.has_quality( quality, level ) ) {
                return std::make_pair( quality, level );
            }
        }
    }
    return std::nullopt;
}

ret_val<void> install_equipment( Character &who, monster &pet, const pet_slot_id &slot,
                                 item_location source )
{
    if( !source ) {
        return ret_val<void>::make_failure( _( "The equipment is no longer available." ) );
    }
    const units::mass added = pet.mounted_player == &who && who.has_item( *source ) ?
                              0_gram : source->weight();
    if( added > 0_gram &&
        ccb::domains::creatures::get_load_weight( pet ) + added > pet.weight_capacity() ) {
        return ret_val<void>::make_failure( _( "That equipment is too heavy for the animal." ) );
    }
    if( const auto missing = missing_install_quality( who, *source ) ) {
        return ret_val<void>::make_failure( _( "Installing this equipment requires %s quality level %d." ),
                                            missing->first.obj().name, missing->second );
    }
    if( !ccb::domains::creatures::equip_pet_equipment( pet,  slot, *source ) ) {
        return ret_val<void>::make_failure( _( "The equipment could not be installed in that slot." ) );
    }
    source.remove_item();
    ccb::domains::character::flag_encumbrance( who );
    who.mod_moves( -200 );
    return ret_val<void>::make_success();
}

void transfer_request::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "to_pet", to_pet );
    json.member( "source", source );
    json.member( "cargo_uid", cargo_uid );
    json.member( "quantity", quantity );
    json.end_object();
}

void transfer_request::deserialize( const JsonObject &json )
{
    json.read( "to_pet", to_pet );
    json.read( "source", source );
    json.read( "cargo_uid", cargo_uid );
    json.read( "quantity", quantity );
}

ret_val<void> transfer_item( Character &who, monster &pet, const transfer_request &request )
{
    if( request.to_pet ) {
        if( !request.source || !who.has_item( *request.source ) ||
            !who.can_drop( *request.source ).success() ) {
            return ret_val<void>::make_failure( _( "The selected item is no longer available." ) );
        }
        return move_character_item_to_pet( who, pet, request.source, request.quantity );
    }
    for( const pet_cargo_entry &entry : transferable_pet_items( pet ) ) {
        if( entry.value->uid().get_value() == request.cargo_uid ) {
            return move_pet_item_to_character( who, pet, entry, request.quantity ) ?
                   ret_val<void>::make_success() :
                   ret_val<void>::make_failure( _( "The selected quantity is no longer available." ) );
        }
    }
    return ret_val<void>::make_failure( _( "The animal is no longer carrying that item." ) );
}

const activity_id &transfer_activity_actor::get_type() const
{
    return ACT_PET_TRANSFER;
}

void transfer_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = 1;
    act.moves_left = 1;
}

void transfer_activity_actor::do_turn( player_activity &act, Character &who )
{
    const ccb::sim::WorldRuntime *const rt = who.world();
    const shared_ptr_fast<monster> pet = ( rt != nullptr && rt->creatures() != nullptr ) ?
                                         rt->creatures()->find_by_uid( pet_uid ) : nullptr;
    if( who.getID() != operator_id || !pet_reachable_for_transfer( who, pet.get() ) ||
        next_request < 0 || next_request > static_cast<int>( requests.size() ) ) {
        who.add_msg_if_player( m_info, _( "The animal is no longer available for transferring items." ) );
        act.set_to_null();
        return;
    }
    while( who.get_moves() > 0 && next_request < static_cast<int>( requests.size() ) ) {
        if( !pet_reachable_for_transfer( who, pet.get() ) ) {
            who.add_msg_if_player( m_info,
                                   _( "The animal is no longer available for transferring items." ) );
            act.set_to_null();
            return;
        }
        const ret_val<void> result = transfer_item( who, *pet, requests[next_request] );
        if( act.actor.get() != this ) {
            return;
        }
        if( !result.success() ) {
            who.add_msg_if_player( m_info, "%s", result.str() );
        }
        ++next_request;
    }
    if( next_request == static_cast<int>( requests.size() ) ) {
        act.set_to_null();
    }
}

void transfer_activity_actor::finish( player_activity &act, Character & )
{
    act.set_to_null();
}

void transfer_activity_actor::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "pet_uid", pet_uid );
    json.member( "operator_id", operator_id );
    json.member( "requests", std::vector<transfer_request>( requests.begin() + next_request,
                 requests.end() ) );
    json.end_object();
}

std::unique_ptr<activity_actor> transfer_activity_actor::deserialize( JsonValue &json )
{
    auto actor = std::make_unique<transfer_activity_actor>();
    const JsonObject data = json.get_object();
    data.read( "pet_uid", actor->pet_uid );
    data.read( "operator_id", actor->operator_id );
    data.read( "requests", actor->requests );
    data.read( "next_request", actor->next_request );
    return actor;
}

} // namespace pet_inventory_ui
