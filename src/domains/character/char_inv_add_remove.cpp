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
#include "game.h"
#include "game_constants.h"
#include "gun_mode.h"
#include "handle_liquid.h"
#include "sim/world/world_runtime.h"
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
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"


int ccb::domains::character::count_softwares( Character &char_self,  const itype_id &id )
{
    int count = 0;
    for( const item_location &it_loc : char_self.all_items_loc() ) {
        if( ccb::domains::items::is_estorage( *(it_loc) ) ) {
            for( const item *soft : ccb::domains::items::softwares( *(it_loc) ) ) {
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
    map &here = ( world() != nullptr &&
                  world()->active_map_context() != nullptr ) ? world()->current_map() :
                g->runtime().current_map();

    for( const item_location &it_loc : const_cast<Character *>( this )->all_items_loc() ) {
        if( !ccb::domains::items::is_estorage( *(it_loc) ) ) {
            continue;
        }

        if( !device_id.is_null() && it_loc->typeId() != device_id ) {
            continue;
        }

        bool has_software = false;
        for( const item *software : ccb::domains::items::softwares( *(it_loc) ) ) {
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
            const int device_charges = ccb::domains::items::ammo_remaining_linked( *(it_loc),  here, this );
            if( device_charges >= min_charges ) {
                return true;
            }
        }
    }

    return false;
}

units::length ccb::domains::character::max_single_item_length( const Character &char_self )
{
    return std::max( ccb::domains::items::max_containable_length( char_self.inventory_state().weapon ), char_self.inventory_state().worn.max_single_item_length() );
}

units::volume ccb::domains::character::max_single_item_volume( const Character &char_self )
{
    return std::max( ccb::domains::items::max_containable_volume( char_self.inventory_state().weapon ), char_self.inventory_state().worn.max_single_item_volume() );
}

std::pair<item_location, item_pocket *> ccb::domains::character::best_pocket( Character &char_self,  const item &it, const item *avoid,
        bool ignore_settings )
{
    item_location weapon_loc( char_self, &char_self.inventory_state().weapon );
    std::pair<item_location, item_pocket *> ret = std::make_pair( item_location(), nullptr );
    if( &char_self.inventory_state().weapon != &it && &char_self.inventory_state().weapon != avoid &&
        !( char_self.inventory_state().weapon.count_by_charges() && char_self.inventory_state().weapon.charges > 1 &&
           char_self.inventory_state().weapon.is_container() && !ccb::domains::items::container_type_pockets_empty( char_self.inventory_state().weapon ) ) ) {
        ret = ccb::domains::items::best_pocket( char_self.inventory_state().weapon,  it, weapon_loc, avoid, false, ignore_settings );
    }
    char_self.inventory_state().worn.best_pocket( char_self, it, avoid, ret, ignore_settings );
    return ret;
}

item_location Character::try_add( item it, const item *avoid, const item *original_inventory_item,
                                  const bool allow_wield, bool ignore_pkt_settings )
{
    return ccb::domains::character::try_add_impl( *this,  std::move( it ), avoid, original_inventory_item, allow_wield,
                         ignore_pkt_settings, nullptr );
}

item_location ccb::domains::character::transfer_item_to_inventory( Character &char_self,  item_location &source, item prepared,
        bool allow_wield, Character *donor )
{
    Character &owner = donor ? *donor : char_self;
    if( !source || source.held_by( char_self ) || prepared.count() <= 0 ||
        ( donor && !source.held_by( *donor ) ) ||
        source->typeId() != prepared.typeId() ||
        source->count() != prepared.count() ) {
        return item_location();
    }
    map &here = ( owner.world() != nullptr &&
                  owner.world()->active_map_context() != nullptr ) ? owner.world()->current_map() :
                g->runtime().current_map();
    if( resolve_item_source( owner, here, capture_item_source( owner, source ) ) != source ) {
        return item_location();
    }
    return ccb::domains::character::try_add_impl( char_self,  std::move( prepared ), nullptr, nullptr, allow_wield, false, &source );
}

bool ccb::domains::character::transfer_furniture_item_to_inventory( Character &char_self,  item_location &source )
{
    if( !source || source.where() != item_location::type::map || source.has_parent() ) {
        return false;
    }
    map &here = ( char_self.world() != nullptr &&
                  char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                g->runtime().current_map();
    const tripoint_abs_ms position = source.pos_abs();
    const tripoint_abs_ms origin = char_self.pos_abs();
    if( origin.z() != position.z() || !here.inbounds( position ) ||
        square_dist( origin, position ) > 1 ||
        resolve_furniture_item( here, position, source->uid().get_value() ) != source ) {
        return false;
    }
    ccb::domains::character::try_add_impl( char_self,  item( *source ), nullptr, nullptr, false, false, &source );
    return !source;
}

item_location ccb::domains::character::try_add_impl( Character &char_self,  item it, const item *avoid,
                                       const item *original_inventory_item, bool allow_wield,
                                       bool ignore_pkt_settings, item_location *source )
{
    const character_action_guard lifetime( char_self );
    char_self.invalidate_inventory_validity_cache();
    ccb::domains::character::invalidate_leak_level_cache( char_self );
    itype_id item_type_id = it.typeId();
    char_self.inventory_state().last_item = item_type_id;

    // if there's a desired invlet for this item type, try to use it
    bool keep_invlet = false;
    const invlets_bitset cur_inv = ccb::domains::character::allocated_invlets( char_self );
    for( const auto &iter : char_self.inventory_state().inv->assigned_invlet ) {
        if( iter.second == item_type_id && !cur_inv[iter.first] ) {
            it.invlet = iter.first;
            keep_invlet = true;
            break;
        }
    }
    std::pair<item_location, item_pocket *> pocket = ccb::domains::character::best_pocket( char_self,  it, avoid, ignore_pkt_settings );
    item_location ret = item_location::nowhere;
    bool wielded = false;
    if( pocket.second == nullptr ) {
        if( !char_self.has_weapon() && allow_wield && ccb::domains::character::wield_impl( char_self,  it, std::nullopt, true, source, &ret ) ) {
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
            char_self.inventory_state().inv->update_invlet( *newit, true, original_inventory_item );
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
        ccb::domains::items::on_pickup( *(ret),  char_self );
    }
    if( !lifetime ) {
        return ret;
    }
    char_self.mind().cached_info.erase( "reloadables" );
    return ret;
}

item_location Character::try_add( item it, int &copies_remaining, const item *avoid,
                                  const item *original_inventory_item,
                                  const bool allow_wield, bool ignore_pkt_settings )
{
    invalidate_inventory_validity_cache();
    ccb::domains::character::invalidate_leak_level_cache( *this );
    itype_id item_type_id = it.typeId();
    inventory_.last_item = item_type_id;

    // if there's a desired invlet for this item type, try to use it
    char invlet = 0;
    const invlets_bitset cur_inv = ccb::domains::character::allocated_invlets( *this );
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
        pocket = ccb::domains::character::best_pocket( *this,  it, avoid, ignore_pkt_settings );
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
            ccb::domains::items::on_pickup( *(it),  *this );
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
    ccb::domains::character::invalidate_leak_level_cache( *this );

    std::pair<item_location, item_pocket *> pocket = ccb::domains::character::best_pocket( *this,  it, avoid, ignore_pkt_settings );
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
    ccb::domains::character::invalidate_leak_level_cache( *this );
    item_location added = try_add( it, avoid, original_inventory_item, allow_wield,
                                   ignore_pkt_settings );
    if( added == item_location::nowhere ) {
        if( !allow_wield || !wield( it ) ) {
            if( allow_drop ) {
                map &here = ( world() != nullptr &&
                              world()->active_map_context() != nullptr ) ? world()->current_map() :
                            g->runtime().current_map();
                return item_location( map_cursor( pos_abs() ), &here.add_item_or_charges( pos_bub(),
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
    ccb::domains::character::invalidate_leak_level_cache( *this );
    item_location added = try_add( it, copies_remaining, avoid, original_inventory_item, allow_wield,
                                   ignore_pkt_settings );
    if( copies_remaining > 0 ) {
        if( allow_wield && wield( it ) ) {
            copies_remaining--;
            added = added ? added : item_location( *this, &inventory_.weapon );
        }
        if( allow_drop && copies_remaining > 0 ) {
            map &here = ( world() != nullptr &&
                          world()->active_map_context() != nullptr ) ? world()->current_map() :
                        g->runtime().current_map();
            item map_added = here.add_item_or_charges( pos_bub(), it, copies_remaining );
            added = added ? added : item_location( map_cursor( pos_abs() ), &map_added );
        }
    }
    return added;
}

ret_val<item_location> ccb::domains::character::i_add_or_fill( Character &char_self,  item &it, bool should_stack, const item *avoid,
        const item *original_inventory_item, const bool allow_drop,
        const bool allow_wield, bool ignore_pkt_settings )
{
    item_location loc = item_location::nowhere;
    bool success = false;
    if( it.count_by_charges() && it.charges >= 2 && !ignore_pkt_settings ) {
        const int last_charges = it.charges;
        int new_charge = last_charges;
        char_self.inventory_state().worn.add_stash( char_self, it, new_charge, false );

        if( new_charge < last_charges ) {
            it.charges = new_charge;
            success = true;
        } else {
            success = false;
        }
        if( new_charge >= 1 ) {
            if( !allow_wield || !char_self.wield( it ) ) {
                if( allow_drop ) {
                    map &here = ( char_self.world() != nullptr &&
                                  char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                                g->runtime().current_map();
                    loc = item_location( map_cursor( char_self.pos_abs() ),
                                         &here.add_item_or_charges( char_self.pos_bub(), it ) );
                }
            } else {
                loc = item_location( char_self, &char_self.inventory_state().weapon );
            }
        }
        if( success ) {
            return ret_val<item_location>::make_success( loc );
        } else {
            return ret_val<item_location>::make_failure( loc );
        }
    } else {
        loc = char_self.i_add( it, should_stack, avoid, original_inventory_item, allow_drop, allow_wield,
                     ignore_pkt_settings );
        return ret_val<item_location>::make_success( loc );
    }
}

// Negative positions indicate weapon/clothing, 0 & positive indicate inventory
const item &ccb::domains::character::i_at( const Character &char_self,  int position )
{
    if( position == -1 ) {
        return char_self.inventory_state().weapon;
    }
    if( position < -1 ) {
        return char_self.inventory_state().worn.i_at( Character::worn_position_to_index( position ) );
    }

    return char_self.inventory_state().inv->find_item( position );
}

item &ccb::domains::character::i_at( Character &char_self,  int position )
{
    return const_cast<item &>( ccb::domains::character::i_at( *(const_cast<const Character *>( (&char_self) )),  position ) );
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
    ccb::domains::character::invalidate_leak_level_cache( *this );
    return std::move( tmp.front() );
}

void ccb::domains::character::i_rem_keep_contents( Character &char_self,  const item *const it )
{
    item removed = char_self.i_rem( it );
    ccb::domains::items::spill_contents( removed, char_self.pos_bub() );
}

bool Character::i_add_or_drop( item &it, int qty, const item *avoid,
                               const item *original_inventory_item )
{
    bool retval = true;
    bool drop = it.made_of( phase_id::LIQUID );
    bool add = it.is_gun() || !ccb::domains::items::is_irremovable( it );
    inventory_.inv->assign_empty_invlet( it, *this );
    map &here = ( world() != nullptr &&
                  world()->active_map_context() != nullptr ) ? world()->current_map() :
                g->runtime().current_map();
    for( int i = 0; i < qty; ++i ) {
        drop |= !ccb::domains::character::can_pickWeight( *this,  it, false ) || !can_pickVolume( it );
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

bool ccb::domains::character::i_drop_at( Character &char_self,  item &it, int qty )
{
    bool retval = true;
    map &here = ( char_self.world() != nullptr &&
                  char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                g->runtime().current_map();
    for( int i = 0; i < qty; ++i ) {
        retval &= !here.add_item_or_charges( char_self.pos_bub(), it ).is_null();
    }

    return retval;
}



void ccb::domains::character::store_carried_items( const Character &char_self,  JsonOut &json )
{
    json.start_object();
    json.member( "outfit", char_self.inventory_state().worn );
    json.member( "inventory" );
    char_self.inventory_state().inv->json_save_items( json );
    json.member( "has_weapon", !char_self.inventory_state().weapon.is_null() );
    if( !char_self.inventory_state().weapon.is_null() ) {
        json.member( "weapon", char_self.inventory_state().weapon );
    }
    json.end_object();
}

void ccb::domains::character::load_carried_items( Character &char_self,  const JsonObject &data )
{
    // Default item construction rolls a display seed. Loading a carried snapshot
    // must not advance gameplay RNG while reconstructing those items.
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( char_self.world() ) );
    outfit restored_outfit;
    inventory restored_inventory;
    item restored_weapon;
    const JsonObject outfit_data = data.get_object( "outfit" );
    if( !outfit_data.has_array( "worn" ) ) {
        outfit_data.throw_error_at( "worn", "Carried item snapshot requires a worn array" );
    }
    for( JsonObject entry : outfit_data.get_array( "worn" ) ) {
        restored_outfit.worn_items().emplace_back( item::from_current_state( entry ) );
    }
    restored_inventory.load_current_items( data.get_array( "inventory" ) );
    if( data.get_bool( "has_weapon" ) ) {
        restored_weapon = item::from_current_state( data.get_object( "weapon" ) );
    }

    item::reuse_current_nodes( char_self.inventory_state().worn.worn_items(), restored_outfit.worn_items() );
    char_self.inventory_state().worn = std::move( restored_outfit );
    char_self.inventory_state().inv->apply_current_state( std::move( restored_inventory ) );
    if( !char_self.inventory_state().weapon.is_null() && char_self.inventory_state().weapon.uid() == restored_weapon.uid() ) {
        char_self.inventory_state().weapon.apply_current_state( std::move( restored_weapon ) );
    } else {
        char_self.inventory_state().weapon = std::move( restored_weapon );
    }
    ccb::domains::character::refresh_carried_item_caches( char_self );
}

void ccb::domains::character::refresh_carried_item_caches( Character &char_self )
{
    ccb::domains::character::clear_inventory_search_cache( char_self );
    ccb::domains::character::invalidate_leak_level_cache( char_self );
    char_self.invalidate_weight_carried_cache();
    char_self.invalidate_inventory_validity_cache();
    char_self.invalidate_crafting_inventory();
    ccb::domains::character::flag_encumbrance( char_self );
    char_self.recalculate_enchantment_cache( false );
    ccb::domains::character::recalc_sight_limits( char_self );
}
