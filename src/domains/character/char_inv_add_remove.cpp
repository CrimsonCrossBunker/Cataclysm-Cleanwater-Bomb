#include <algorithm>
#include <climits>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "bionics.h"
#include "body_part_set.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "catacharset.h"
#include "character_action_guard.h"
#include "item_source.h"
#include "item_move.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "color.h"
#include "coordinates.h"
#include "debug.h"
#include "effect.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "flag.h"
#include "game_constants.h"
#include "gun_mode.h"
#include "handle_liquid.h"
#include "inventory.h"
#include "item_disposition.h"
#include "item_uid.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_stack.h"
#include "item_tname.h"
#include "item_unload.h"
#include "json.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "line.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "morale.h"
#include "mtype.h"
#include "mutation.h"
#include "overmapbuffer.h"
#include "pickup.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "profession.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "string_formatter.h"
#include "subbodypart.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"


int Character::count_softwares( const itype_id &id )
{
    int count = 0;
    for( const item_location &it_loc : all_items_loc() ) {
        if( it_loc->is_estorage() ) {
            for( const item *soft : it_loc->softwares() ) {
                if( soft->typeId() == id ) {
                    count++;
                }
            }
        }
    }
    return count;
}

bool Character::has_software( const itype_id &software_id, int min_charges,
                              const itype_id &device_id ) const
{
    map &here = get_map();

    for( const item_location &it_loc : const_cast<Character *>( this )->all_items_loc() ) {
        if( !it_loc->is_estorage() ) {
            continue;
        }

        if( !device_id.is_null() && it_loc->typeId() != device_id ) {
            continue;
        }

        bool has_software = false;
        for( const item *software : it_loc->softwares() ) {
            if( software->typeId() == software_id ) {
                has_software = true;
                break;
            }
        }

        if( !has_software ) {
            continue;
        }

        if( min_charges <= 0 ) {
            return true;
        }

        if( it_loc->is_tool() ) {
            const int device_charges = it_loc->ammo_remaining_linked( here, this );
            if( device_charges >= min_charges ) {
                return true;
            }
        }
    }

    return false;
}

units::length Character::max_single_item_length() const
{
    return std::max( inventory_.weapon.max_containable_length(), inventory_.worn.max_single_item_length() );
}

units::volume Character::max_single_item_volume() const
{
    return std::max( inventory_.weapon.max_containable_volume(), inventory_.worn.max_single_item_volume() );
}

std::pair<item_location, item_pocket *> Character::best_pocket( const item &it, const item *avoid,
        bool ignore_settings )
{
    item_location weapon_loc( *this, &inventory_.weapon );
    std::pair<item_location, item_pocket *> ret = std::make_pair( item_location(), nullptr );
    if( &inventory_.weapon != &it && &inventory_.weapon != avoid &&
        !( inventory_.weapon.count_by_charges() && inventory_.weapon.charges > 1 &&
           inventory_.weapon.is_container() && !inventory_.weapon.container_type_pockets_empty() ) ) {
        ret = inventory_.weapon.best_pocket( it, weapon_loc, avoid, false, ignore_settings );
    }
    inventory_.worn.best_pocket( *this, it, avoid, ret, ignore_settings );
    return ret;
}

item_location Character::try_add( item it, const item *avoid, const item *original_inventory_item,
                                  const bool allow_wield, bool ignore_pkt_settings )
{
    return try_add_impl( std::move( it ), avoid, original_inventory_item, allow_wield,
                         ignore_pkt_settings, nullptr );
}

item_location Character::transfer_item_to_inventory( item_location &source, item prepared,
        bool allow_wield, Character *donor )
{
    Character &owner = donor ? *donor : *this;
    if( !source || source.held_by( *this ) || prepared.count() <= 0 ||
        ( donor && !source.held_by( *donor ) ) ||
        source->typeId() != prepared.typeId() ||
        source->count() != prepared.count() ||
        resolve_item_source( owner, get_map(), capture_item_source( owner, source ) ) != source ) {
        return item_location();
    }
    return try_add_impl( std::move( prepared ), nullptr, nullptr, allow_wield, false, &source );
}

bool Character::transfer_furniture_item_to_inventory( item_location &source )
{
    if( !source || source.where() != item_location::type::map || source.has_parent() ) {
        return false;
    }
    map &here = get_map();
    const tripoint_abs_ms position = source.pos_abs();
    const tripoint_abs_ms origin = pos_abs();
    if( origin.z() != position.z() || !here.inbounds( position ) ||
        square_dist( origin, position ) > 1 ||
        resolve_furniture_item( here, position, source->uid().get_value() ) != source ) {
        return false;
    }
    try_add_impl( item( *source ), nullptr, nullptr, false, false, &source );
    return !source;
}

item_location Character::try_add_impl( item it, const item *avoid,
                                       const item *original_inventory_item, bool allow_wield,
                                       bool ignore_pkt_settings, item_location *source )
{
    const character_action_guard lifetime( *this );
    invalidate_inventory_validity_cache();
    invalidate_leak_level_cache();
    itype_id item_type_id = it.typeId();
    inventory_.last_item = item_type_id;

    // if there's a desired invlet for this item type, try to use it
    bool keep_invlet = false;
    const invlets_bitset cur_inv = allocated_invlets();
    for( const auto &iter : inventory_.inv->assigned_invlet ) {
        if( iter.second == item_type_id && !cur_inv[iter.first] ) {
            it.invlet = iter.first;
            keep_invlet = true;
            break;
        }
    }
    std::pair<item_location, item_pocket *> pocket = best_pocket( it, avoid, ignore_pkt_settings );
    item_location ret = item_location::nowhere;
    bool wielded = false;
    if( pocket.second == nullptr ) {
        if( !has_weapon() && allow_wield && wield_impl( it, std::nullopt, true, source, &ret ) ) {
            wielded = true;
        } else {
            return ret;
        }
    } else {
        // this will set ret to either it, or to stack where it was placed
        item *newit = nullptr;
        pocket.second->add( it, &newit );
        if( newit == nullptr ) {
            return ret;
        }
        if( !keep_invlet && ( !it.count_by_charges() || it.charges == newit->charges ) ) {
            inventory_.inv->update_invlet( *newit, true, original_inventory_item );
        }
        pocket.first.on_contents_changed();
        pocket.second->on_contents_changed();
        ret = item_location( pocket.first, newit );
        if( source ) {
            source->remove_item();
        }
    }

    if( !lifetime || !ret ) {
        return ret;
    }
    if( keep_invlet ) {
        ret->invlet = it.invlet;
    }
    if( !wielded ) {
        ret->on_pickup( *this );
    }
    if( !lifetime ) {
        return ret;
    }
    mind_.cached_info.erase( "reloadables" );
    return ret;
}

item_location Character::try_add( item it, int &copies_remaining, const item *avoid,
                                  const item *original_inventory_item,
                                  const bool allow_wield, bool ignore_pkt_settings )
{
    invalidate_inventory_validity_cache();
    invalidate_leak_level_cache();
    itype_id item_type_id = it.typeId();
    inventory_.last_item = item_type_id;

    // if there's a desired invlet for this item type, try to use it
    char invlet = 0;
    const invlets_bitset cur_inv = allocated_invlets();
    for( const auto &iter : inventory_.inv->assigned_invlet ) {
        if( iter.second == item_type_id && !cur_inv[iter.first] ) {
            invlet = iter.first;
            break;
        }
    }

    //item copy for test can contain
    item temp_it = item( it );
    temp_it.charges = 1;

    item_location first_item_added;

    std::pair<item_location, item_pocket *> pocket;
    while( copies_remaining > 0 ) {
        pocket = best_pocket( it, avoid, ignore_pkt_settings );
        if( pocket.second == nullptr ) {
            break;
        }

        int max_copies;
        if( !temp_it.is_null() ) {
            const int pocket_max_copies = pocket.second->remaining_capacity_for_item( temp_it );
            const int parent_max_copies = !pocket.first.has_parent() ? INT_MAX :
                                          !pocket.first.parents_can_contain_recursive( &temp_it ).success() ? 0 :
                                          pocket.first.max_charges_by_parent_recursive( temp_it ).value();
            max_copies = std::min( { copies_remaining, pocket_max_copies, parent_max_copies } );
        } else {
            max_copies = copies_remaining;
        }

        std::vector<item *>newits;
        pocket.second->add( it, max_copies, newits );

        if( newits.empty() ) {
            // Failed to insert into best pocket - break out to prevent infinite loop.
            break;
        }

        // Give invlet to the first item created.
        if( !first_item_added ) {
            first_item_added = item_location( pocket.first, newits.front() );
            if( invlet ) {
                first_item_added->invlet = invlet;
            }
        }
        if( !invlet ) {
            inventory_.inv->update_invlet( *newits.front(), true, original_inventory_item );
        }

        copies_remaining -= max_copies;

        for( item *it : newits ) {
            it->on_pickup( *this );
        }
        pocket.first.on_contents_changed();
        pocket.second->on_contents_changed();
    }

    if( copies_remaining > 0 && allow_wield && !has_weapon() && wield( it ) ) {
        copies_remaining--;
        if( !first_item_added ) {
            first_item_added = item_location( *this, &inventory_.weapon );
        }
    }
    if( first_item_added ) {
        mind_.cached_info.erase( "reloadables" );
    }
    return first_item_added;
}

bool Character::can_add( const item &it, const item *avoid,
                         bool allow_wield,
                         bool ignore_pkt_settings )
{
    invalidate_inventory_validity_cache();
    invalidate_leak_level_cache();

    std::pair<item_location, item_pocket *> pocket = best_pocket( it, avoid, ignore_pkt_settings );
    if( pocket.second == nullptr ) {
        if( !has_weapon() && allow_wield && can_wield( it ).success() ) {
            return true;
        } else {
            return false;
        }
    } else {
        return true;
    }
}

item_location Character::i_add( item it, bool /* should_stack */, const item *avoid,
                                const item *original_inventory_item, const bool allow_drop,
                                const bool allow_wield, bool ignore_pkt_settings )
{
    invalidate_inventory_validity_cache();
    invalidate_leak_level_cache();
    item_location added = try_add( it, avoid, original_inventory_item, allow_wield,
                                   ignore_pkt_settings );
    if( added == item_location::nowhere ) {
        if( !allow_wield || !wield( it ) ) {
            if( allow_drop ) {
                return item_location( map_cursor( pos_abs() ), &get_map().add_item_or_charges( pos_bub(),
                        it ) );
            } else {
                return added;
            }
        } else {
            return item_location( *this, &inventory_.weapon );
        }
    } else {
        return added;
    }
}

item_location Character::i_add( item it, int &copies_remaining,
                                bool /* should_stack */, const item *avoid,
                                const item *original_inventory_item, const bool allow_drop,
                                const bool allow_wield, bool ignore_pkt_settings )
{
    if( it.count_by_charges() ) {
        it.charges = copies_remaining;
        copies_remaining = 0;
        return i_add( it, true, avoid, original_inventory_item,
                      allow_drop, allow_wield, ignore_pkt_settings );
    }
    invalidate_inventory_validity_cache();
    invalidate_leak_level_cache();
    item_location added = try_add( it, copies_remaining, avoid, original_inventory_item, allow_wield,
                                   ignore_pkt_settings );
    if( copies_remaining > 0 ) {
        if( allow_wield && wield( it ) ) {
            copies_remaining--;
            added = added ? added : item_location( *this, &inventory_.weapon );
        }
        if( allow_drop && copies_remaining > 0 ) {
            item map_added = get_map().add_item_or_charges( pos_bub(), it, copies_remaining );
            added = added ? added : item_location( map_cursor( pos_abs() ), &map_added );
        }
    }
    return added;
}

ret_val<item_location> Character::i_add_or_fill( item &it, bool should_stack, const item *avoid,
        const item *original_inventory_item, const bool allow_drop,
        const bool allow_wield, bool ignore_pkt_settings )
{
    item_location loc = item_location::nowhere;
    bool success = false;
    if( it.count_by_charges() && it.charges >= 2 && !ignore_pkt_settings ) {
        const int last_charges = it.charges;
        int new_charge = last_charges;
        this->inventory_state().worn.add_stash( *this, it, new_charge, false );

        if( new_charge < last_charges ) {
            it.charges = new_charge;
            success = true;
        } else {
            success = false;
        }
        if( new_charge >= 1 ) {
            if( !allow_wield || !wield( it ) ) {
                if( allow_drop ) {
                    loc = item_location( map_cursor( pos_abs() ), &get_map().add_item_or_charges( pos_bub(),
                        it ) );
                }
            } else {
                loc = item_location( *this, &inventory_.weapon );
            }
        }
        if( success ) {
            return ret_val<item_location>::make_success( loc );
        } else {
            return ret_val<item_location>::make_failure( loc );
        }
    } else {
        loc = i_add( it, should_stack, avoid, original_inventory_item, allow_drop, allow_wield,
                     ignore_pkt_settings );
        return ret_val<item_location>::make_success( loc );
    }
}

// Negative positions indicate weapon/clothing, 0 & positive indicate inventory
const item &Character::i_at( int position ) const
{
    if( position == -1 ) {
        return inventory_.weapon;
    }
    if( position < -1 ) {
        return inventory_.worn.i_at( worn_position_to_index( position ) );
    }

    return inventory_.inv->find_item( position );
}

item &Character::i_at( int position )
{
    return const_cast<item &>( const_cast<const Character *>( this )->i_at( position ) );
}

item Character::i_rem( const item *it )
{
    auto tmp = remove_items_with( [&it]( const item & i ) {
        return &i == it;
    }, 1 );
    if( tmp.empty() ) {
        debugmsg( "did not found item %s to remove it!", it->tname() );
        return item();
    }
    invalidate_leak_level_cache();
    return std::move( tmp.front() );
}

void Character::i_rem_keep_contents( const item *const it )
{
    i_rem( it ).spill_contents( pos_bub() );
}

bool Character::i_add_or_drop( item &it, int qty, const item *avoid,
                               const item *original_inventory_item )
{
    bool retval = true;
    bool drop = it.made_of( phase_id::LIQUID );
    bool add = it.is_gun() || !it.is_irremovable();
    inventory_.inv->assign_empty_invlet( it, *this );
    map &here = get_map();
    for( int i = 0; i < qty; ++i ) {
        drop |= !can_pickWeight( it, false ) || !can_pickVolume( it );
        if( drop ) {
            retval &= !here.add_item_or_charges( pos_bub(), it ).is_null();
            if( !retval ) {
                // No need to loop now, we already knew that there isn't enough room for the item.
                break;
            }
        } else if( add ) {
            i_add( it, true, avoid,
                   original_inventory_item, /*allow_drop=*/true, /*allow_wield=*/!has_wield_conflicts( it ) );
        } else {
            retval = false;
            break;
        }
    }

    return retval;
}

bool Character::i_drop_at( item &it, int qty )
{
    bool retval = true;
    map &here = get_map();
    for( int i = 0; i < qty; ++i ) {
        retval &= !here.add_item_or_charges( pos_bub(), it ).is_null();
    }

    return retval;
}



void Character::store_carried_items( JsonOut &json ) const
{
    json.start_object();
    json.member( "outfit", inventory_.worn );
    json.member( "inventory" );
    inventory_.inv->json_save_items( json );
    json.member( "has_weapon", !inventory_.weapon.is_null() );
    if( !inventory_.weapon.is_null() ) {
        json.member( "weapon", inventory_.weapon );
    }
    json.end_object();
}

void Character::load_carried_items( const JsonObject &data )
{
    // Default item construction rolls a display seed. Loading a carried snapshot
    // must not advance gameplay RNG while reconstructing those items.
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    outfit restored_outfit;
    inventory restored_inventory;
    item restored_weapon;
    const JsonObject outfit_data = data.get_object( "outfit" );
    if( !outfit_data.has_array( "worn" ) ) {
        outfit_data.throw_error_at( "worn", "Carried item snapshot requires a worn array" );
    }
    for( JsonObject entry : outfit_data.get_array( "worn" ) ) {
        restored_outfit.worn.emplace_back( item::from_current_state( entry ) );
    }
    restored_inventory.load_current_items( data.get_array( "inventory" ) );
    if( data.get_bool( "has_weapon" ) ) {
        restored_weapon = item::from_current_state( data.get_object( "weapon" ) );
    }

    item::reuse_current_nodes( inventory_.worn.worn, restored_outfit.worn );
    inventory_.worn = std::move( restored_outfit );
    inventory_.inv->apply_current_state( std::move( restored_inventory ) );
    if( !inventory_.weapon.is_null() && inventory_.weapon.uid() == restored_weapon.uid() ) {
        inventory_.weapon.apply_current_state( std::move( restored_weapon ) );
    } else {
        inventory_.weapon = std::move( restored_weapon );
    }
    refresh_carried_item_caches();
}

void Character::refresh_carried_item_caches()
{
    clear_inventory_search_cache();
    invalidate_leak_level_cache();
    invalidate_weight_carried_cache();
    invalidate_inventory_validity_cache();
    invalidate_crafting_inventory();
    flag_encumbrance();
    recalculate_enchantment_cache( false );
    recalc_sight_limits();
}
