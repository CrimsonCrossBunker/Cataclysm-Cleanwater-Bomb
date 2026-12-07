#include "domains/items/inventory.h"
#include "domains/character/character.h"
#include <item.h>
#include "domains/items/visitable.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <string>
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/systems/messages.h" //for rust message
#include "domains/systems/options.h"
#include "domains/character/proficiency.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/game/init.h"
#include "sim/world/world_runtime.h"

const invlet_wrapper
inv_chars( "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ!\"#&()+.:;=@[\\]^_{|}" );

bool invlet_wrapper::valid( const int invlet ) const
{
    if( invlet > std::numeric_limits<char>::max() || invlet < std::numeric_limits<char>::min() ) {
        return false;
    }
    return find( static_cast<char>( invlet ) ) != std::string::npos;
}

invlet_favorites::invlet_favorites( const std::unordered_map<itype_id, std::string> &map )
{
    for( const auto &p : map ) {
        if( p.second.empty() ) {
            // The map gradually accumulates empty lists; remove those here
            continue;
        }
        invlets_by_id.insert( p );
        for( char invlet : p.second ) {
            uint8_t invlet_u = invlet;
            if( !ids_by_invlet[invlet_u].is_empty() ) {
                debugmsg( "Duplicate invlet: %s and %s both mapped to %c",
                          ids_by_invlet[invlet_u].str(), p.first.str(), invlet );
            }
            ids_by_invlet[invlet_u] = p.first;
        }
    }
}

void invlet_favorites::set( char invlet, const itype_id &id )
{
    if( contains( invlet, id ) ) {
        return;
    }
    erase( invlet );
    uint8_t invlet_u = invlet;
    ids_by_invlet[invlet_u] = id;
    invlets_by_id[id].push_back( invlet );
}

void invlet_favorites::erase( char invlet )
{
    uint8_t invlet_u = invlet;
    const itype_id &id = ids_by_invlet[invlet_u];
    if( id.is_empty() ) {
        return;
    }
    std::string &invlets = invlets_by_id[id];
    std::string::iterator it = std::find( invlets.begin(), invlets.end(), invlet );
    invlets.erase( it );
    ids_by_invlet[invlet_u] = itype_id();
}

bool invlet_favorites::contains( char invlet, const itype_id &id ) const
{
    uint8_t invlet_u = invlet;
    return ids_by_invlet[invlet_u] == id;
}

std::string invlet_favorites::invlets_for( const itype_id &id ) const
{
    auto map_iterator = invlets_by_id.find( id );
    if( map_iterator == invlets_by_id.end() ) {
        return {};
    }
    return map_iterator->second;
}

const std::unordered_map<itype_id, std::string> &
invlet_favorites::get_invlets_by_id() const
{
    return invlets_by_id;
}

inventory::inventory() = default;
inventory::~inventory() = default;
inventory::inventory( inventory && ) noexcept = default;
inventory::inventory( const inventory & ) = default;
inventory &inventory::operator=( inventory && ) = default;
inventory &inventory::operator=( const inventory & ) = default;

invslice inventory::slice()
{
    invslice stacks;
    stacks.reserve( items.size() );
    for( auto &elem : items ) {
        stacks.push_back( &elem );
    }
    return stacks;
}

const_invslice inventory::const_slice() const
{
    const_invslice stacks;
    stacks.reserve( items.size() );
    for( const auto &item : items ) {
        stacks.push_back( &item );
    }
    return stacks;
}

const std::list<item> &inventory::const_stack( int i ) const
{
    if( i < 0 || i >= static_cast<int>( items.size() ) ) {
        debugmsg( "Attempted to access stack %d in an inventory (size %d)", i, items.size() );
        static const std::list<item> nullstack{};
        return nullstack;
    }

    invstack::const_iterator iter = items.begin();
    for( int j = 0; j < i; ++j ) {
        ++iter;
    }
    return *iter;
}

size_t inventory::size() const
{
    return items.size();
}

inventory &inventory::operator+= ( const inventory &rhs )
{
    for( size_t i = 0; i < rhs.size(); i++ ) {
        push_back( rhs.const_stack( i ) );
    }
    return *this;
}

inventory &inventory::operator+= ( const std::list<item> &rhs )
{
    for( const item &rh : rhs ) {
        add_item( rh, false, false );
    }
    return *this;
}

inventory &inventory::operator+= ( const item_components &rhs )
{
    for( const item_components::type_vector_pair &tvp : rhs ) {
        for( const item &rh : tvp.second ) {
            add_item( rh, false, false );
        }
    }
    return *this;
}

inventory &inventory::operator+= ( const std::vector<item> &rhs )
{
    for( const item &rh : rhs ) {
        add_item( rh, true );
    }
    return *this;
}

inventory &inventory::operator+= ( const item &rhs )
{
    add_item( rhs );
    return *this;
}

inventory &inventory::operator+= ( const item_stack &rhs )
{
    for( const item &p : rhs ) {
        if( !p.made_of( phase_id::LIQUID ) ) {
            add_item( p, true );
        }
    }
    return *this;
}

inventory inventory::operator+ ( const inventory &rhs )
{
    return inventory( *this ) += rhs;
}

inventory inventory::operator+ ( const std::list<item> &rhs )
{
    return inventory( *this ) += rhs;
}

inventory inventory::operator+ ( const item_components &rhs )
{
    return inventory( *this ) += rhs;
}

inventory inventory::operator+ ( const item &rhs )
{
    return inventory( *this ) += rhs;
}

void inventory::unsort()
{
    binned = false;
}

static bool stack_compare( const std::list<item> &lhs, const std::list<item> &rhs )
{
    return lhs.front() < rhs.front();
}

void inventory::clear()
{
    items.clear();
    binned = false;
    qualities_cache.clear();
}

void inventory::push_back( const std::list<item> &newits )
{
    for( const item &newit : newits ) {
        add_item( newit, true );
    }
}

// This function keeps the invlet cache updated when a new item is added.
void inventory::update_cache_with_item( item &newit )
{
    // This function does two things:
    // 1. It adds newit's invlet to the list of favorite letters for newit's item type.
    // 2. It removes newit's invlet from the list of favorite letters for all other item types.

    // no invlet item, just return.
    // TODO: Should we instead remember that the invlet was cleared?
    if( newit.invlet == 0 ) {
        return;
    }

    invlet_cache.set( newit.invlet, newit.typeId() );
}

template<typename Cache, typename Assigned>
static char find_usable_cached_invlet_for( const Character &player_character,
        const Cache &invlet_cache, const Assigned &assigned_invlet, const itype_id &item_type )
{
    // Some of our preferred letters might already be used.
    for( char invlet : invlet_cache.invlets_for( item_type ) ) {
        // Don't overwrite user assignments.
        if( assigned_invlet.count( invlet ) ) {
            continue;
        }
        // Check if anything is using this invlet.
        if( ccb::domains::character::invlet_to_item( player_character,  invlet ) != nullptr ) {
            continue;
        }
        return invlet;
    }

    return 0;
}

item &inventory::add_item( item newit, bool keep_invlet, bool assign_invlet, bool should_stack )
{
    binned = false;
    ccb::domains::items::bind_item_world( newit, world_.get() );

    Character *const player_character =
        world_.get() != nullptr ? world_.get()->primary_character() : nullptr;
    if( should_stack ) {
        // See if we can't stack this item.
        for( auto &elem : items ) {
            std::list<item>::iterator it_ref = elem.begin();
            if( it_ref->stacks_with( newit ) ) {
                if( ccb::domains::items::merge_charges( *(it_ref),  newit ) ) {
                    return *it_ref;
                }
                if( it_ref->invlet == '\0' ) {
                    if( !keep_invlet ) {
                        update_invlet( newit, assign_invlet );
                    }
                    update_cache_with_item( newit );
                    it_ref->invlet = newit.invlet;
                } else {
                    newit.invlet = it_ref->invlet;
                }
                elem.emplace_back( std::move( newit ) );
                return elem.back();
            } else if( keep_invlet && assign_invlet && it_ref->invlet == newit.invlet &&
                       player_character != nullptr ) {
                // If keep_invlet is true, we'll be forcing other items out of their current invlet.
                assign_empty_invlet( *it_ref, *player_character );
            }
        }
    }

    // Couldn't stack the item, proceed.
    if( !keep_invlet ) {
        update_invlet( newit, assign_invlet );
    }
    update_cache_with_item( newit );

    items.emplace_back();
    items.back().emplace_back( std::move( newit ) );
    return items.back().back();
}

void inventory::add_items_bulk( std::vector<item> items_in, bool keep_invlet,
                                bool assign_invlet, bool should_stack )
{
    // assign_invlet=true needs the per-item invlet collision resolution
    // that bulk grouping cannot reproduce cheaply; fall back to add_item.
    if( assign_invlet ) {
        for( item &it : items_in ) {
            add_item( std::move( it ), keep_invlet, assign_invlet, should_stack );
        }
        return;
    }

    binned = false;

    if( !should_stack ) {
        for( item &it : items_in ) {
            ccb::domains::items::bind_item_world( it, world_.get() );
            if( !keep_invlet ) {
                update_invlet( it, assign_invlet );
            }
            update_cache_with_item( it );
            items.emplace_back();
            items.back().emplace_back( std::move( it ) );
        }
        return;
    }

    // Index existing stacks by the front item's typeId so each new entry skips
    // the linear stacks_with sweep over unrelated stacks. Multiple stacks of
    // the same typeId can coexist with different variant/damage/etc., so the
    // bucket holds every match and the deep stacks_with check filters within.
    std::unordered_map<itype_id, std::vector<invstack::iterator>> by_type;
    for( auto it = items.begin(); it != items.end(); ++it ) {
        by_type[it->front().typeId()].push_back( it );
    }

    for( item &newit : items_in ) {
        ccb::domains::items::bind_item_world( newit, world_.get() );
        bool merged = false;
        auto bucket_it = by_type.find( newit.typeId() );
        if( bucket_it != by_type.end() ) {
            for( invstack::iterator stack_it : bucket_it->second ) {
                std::list<item>::iterator front_it = stack_it->begin();
                if( !front_it->stacks_with( newit ) ) {
                    continue;
                }
                if( ccb::domains::items::merge_charges( *(front_it),  newit ) ) {
                    merged = true;
                    break;
                }
                if( front_it->invlet == '\0' ) {
                    if( !keep_invlet ) {
                        update_invlet( newit, assign_invlet );
                    }
                    update_cache_with_item( newit );
                    front_it->invlet = newit.invlet;
                } else {
                    newit.invlet = front_it->invlet;
                }
                stack_it->emplace_back( std::move( newit ) );
                merged = true;
                break;
            }
        }
        if( merged ) {
            continue;
        }
        if( !keep_invlet ) {
            update_invlet( newit, assign_invlet );
        }
        update_cache_with_item( newit );
        items.emplace_back( std::list<item> { std::move( newit ) } );
        by_type[items.back().front().typeId()].push_back( std::prev( items.end() ) );
    }
}

void inventory::add_item_keep_invlet( const item &newit )
{
    add_item( newit, true );
}

void inventory::push_back( const item &newit )
{
    add_item( newit );
}

#if defined(__ANDROID__)
    extern void remove_stale_inventory_quick_shortcuts();
#endif

item *inventory::provide_pseudo_item( const item &tool )
{
    if( !provisioned_pseudo_tools.insert( tool.typeId() ).second ) {
        // already provided tool -> return existing
        for( auto &stack : items ) {
            if( stack.front().typeId() == tool.typeId() ) {
                return &stack.front();
            }
        }
        return nullptr;
    }
    item *res = &add_item( tool );
    res->set_flag( flag_PSEUDO );
    return res;
}

item *inventory::provide_pseudo_item( const itype_id &tool_type, const time_point &now )
{
    if( !tool_type.is_valid() ) {
        return nullptr;
    }
    return provide_pseudo_item( item( tool_type, now ) );
}

book_proficiency_bonuses inventory::get_book_proficiency_bonuses() const
{
    book_proficiency_bonuses ret;
    for( const std::list<item> &it : this->items ) {
        ret += ccb::domains::items::get_book_proficiency_bonuses( it.front() );
    }
    return ret;
}

void inventory::restack( Character &p )
{
    // tasks that the old restack seemed to do:
    // 1. reassign inventory letters
    // 2. remove items from non-matching stacks
    // 3. combine matching stacks

    binned = false;
    std::list<item> to_restack;
    int idx = 0;
    for( invstack::iterator iter = items.begin(); iter != items.end(); ++iter, ++idx ) {
        std::list<item> &stack = *iter;
        item &topmost = stack.front();

        const item *invlet_item = ccb::domains::character::invlet_to_item( p,  topmost.invlet );
        if( !inv_chars.valid( topmost.invlet ) || ( invlet_item != nullptr &&
                position_by_item( invlet_item ) != idx ) ) {
            assign_empty_invlet( topmost, p );
            for( item &stack_iter : stack ) {
                stack_iter.invlet = topmost.invlet;
            }
        }

        // remove non-matching items, stripping off end of stack so the first item keeps the invlet.
        while( stack.size() > 1 && !topmost.stacks_with( stack.back() ) ) {
            to_restack.splice( to_restack.begin(), *iter, --stack.end() );
        }
    }

    // combine matching stacks
    // separate loop to ensure that ALL stacks are homogeneous
    for( invstack::iterator iter = items.begin(); iter != items.end(); ++iter ) {
        for( invstack::iterator other = iter; other != items.end(); ++other ) {
            if( iter != other && iter->front().stacks_with( other->front() ) ) {
                if( other->front().count_by_charges() ) {
                    if( !ccb::domains::items::merge_charges( iter->front(),  other->front() ) ) {
                        continue;
                    }
                } else {
                    iter->splice( iter->begin(), *other );
                }
                other = items.erase( other );
                --other;
            }
        }
    }

    //re-add non-matching items
    for( item &elem : to_restack ) {
        add_item( elem );
    }

    //Ensure that all items in the same stack have the same invlet.
    for( std::list< item > &outer : items ) {
        for( item &inner : outer ) {
            inner.invlet = outer.front().invlet;
        }
    }
    items.sort( stack_compare );

#if defined(__ANDROID__)
    remove_stale_inventory_quick_shortcuts();
#endif
}

std::list<item> inventory::use_amount( const itype_id &it, int quantity,
                                       const std::function<bool( const item & )> &filter )
{
    items.sort( stack_compare );
    std::list<item> ret;
    for( invstack::iterator iter = items.begin(); iter != items.end() && quantity > 0; /* noop */ ) {
        for( std::list<item>::iterator stack_iter = iter->begin();
             stack_iter != iter->end() && quantity > 0;
             /* noop */ ) {
            if( !craft_reservation::contains_reserved( world_.get(), *stack_iter ) &&
                stack_iter->use_amount( it, quantity, ret, filter ) ) {
                stack_iter = iter->erase( stack_iter );
            } else {
                ++stack_iter;
            }
        }
        if( iter->empty() ) {
            binned = false;
            iter = items.erase( iter );
        } else if( iter != items.end() ) {
            ++iter;
        }
    }
    return ret;
}

void inventory::assign_empty_invlet( item &it, const Character &p, const bool force )
{
    const options_manager *const opts =
        p.world() != nullptr ? p.world()->options() : DynamicDataLoader::get_instance().options();
    const std::string auto_setting = options_manager::get_option<std::string>( opts,
                                     "AUTO_INV_ASSIGN" );
    if( auto_setting == "disabled" || ( ( auto_setting == "favorites" ) && !it.is_favorite ) ) {
        return;
    }

    invlets_bitset cur_inv = ccb::domains::character::allocated_invlets( p );
    itype_id target_type = it.typeId();
    for( const auto &iter : assigned_invlet ) {
        if( iter.second == target_type && !cur_inv[iter.first] ) {
            it.invlet = iter.first;
            return;
        }
    }
    if( cur_inv.count() < inv_chars.size() ) {
        for( const char &inv_char : inv_chars ) {
            if( assigned_invlet.count( inv_char ) ) {
                // don't overwrite assigned keys
                continue;
            }
            static const std::string default_inventory_bound_keys = "hjkqQrRteoiwW/;*>?";
            if( default_inventory_bound_keys.find( inv_char ) != std::string::npos ) {
                // don't auto-assign bound keys
                continue;
            }
            if( !cur_inv[inv_char] ) {
                it.invlet = inv_char;
                return;
            }
        }
    }
    if( !force ) {
        it.invlet = 0;
        return;
    }
    // No free hotkey exist, re-use some of the existing ones
    for( auto &elem : items ) {
        item &o = elem.front();
        if( o.invlet != 0 ) {
            it.invlet = o.invlet;
            o.invlet = 0;
            return;
        }
    }
    debugmsg( "could not find a hotkey for %s", it.tname() );
}

void inventory::reassign_item( item &it, char invlet, bool remove_old )
{
    if( it.invlet == invlet ) { // no change needed
        return;
    }
    if( remove_old && it.invlet ) {
        invlet_cache.erase( it.invlet );
    }
    it.invlet = invlet;
    update_cache_with_item( it );
}

void inventory::update_invlet( item &newit, bool assign_invlet,
                               const item *ignore_invlet_collision_with )
{
    if( newit.invlet ) {
        // Avoid letters that have been manually assigned to other things.
        if( assigned_invlet.find( newit.invlet ) != assigned_invlet.end() ) {
            if( assigned_invlet[newit.invlet] != newit.typeId() ) {
                newit.invlet = '\0';
            }

            // Remove letters that are not in the favorites cache
        } else if( !invlet_cache.contains( newit.invlet, newit.typeId() ) ) {
            newit.invlet = '\0';
        }
    }

    const ccb::sim::WorldRuntime *const inv_wr =
        world_.get() != nullptr ? world_.get() : newit.runtime_state().world;
    Character *const player_character =
        ( inv_wr != nullptr && inv_wr->primary_character() != nullptr )
        ? &inv_wr->player()
        : nullptr;
    // Remove letters that have been assigned to other items in the inventory
    if( newit.invlet && player_character != nullptr ) {
        char tmp_invlet = newit.invlet;
        newit.invlet = '\0';
        item *collidingItem = ccb::domains::character::invlet_to_item( *player_character,  tmp_invlet );

        if( collidingItem == nullptr || collidingItem == ignore_invlet_collision_with ) {
            newit.invlet = tmp_invlet;
        }
    }

    if( assign_invlet && player_character != nullptr ) {
        // Assign a cached letter to the item
        if( !newit.invlet ) {
            newit.invlet = find_usable_cached_invlet_for( *player_character, invlet_cache,
                           assigned_invlet, newit.typeId() );
        }

        // Give the item an invlet if it has none
        if( !newit.invlet ) {
            assign_empty_invlet( newit, *player_character );
        }
    }
}

invlets_bitset inventory::allocated_invlets() const
{
    invlets_bitset invlets;

    for( const auto &stack : items ) {
        const char invlet = stack.front().invlet;
        invlets.set( invlet );
    }
    invlets[0] = false;
    return invlets;
}
