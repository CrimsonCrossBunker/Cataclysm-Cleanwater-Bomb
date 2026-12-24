/**
* This file is for container-related functions strictly in the `item` class.
*
* This file is NOT for `item_pocket` or `item_contents` function definitions;
* many of this file's functions forward to identically-named `item_pocket` or `item_contents`
* functions, which is intended.
*/

#include "domains/systems/translations.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <list>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/items/gun_mode.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/messages.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

#include "domains/items/item_container_internal.h"
#include "domains/character/character.h"

class map;

static const item_category_id item_category_container( "container" );

ret_val<void> ccb::domains::items::can_contain( const item &item_self,  const itype &tp )
{
    return ccb::domains::items::can_contain( item_self,  item( &tp ) );
}

ret_val<void> ccb::domains::items::can_contain_partial( const item &item_self,  const item &it )
{
    item i_copy = it;
    if( i_copy.count_by_charges() ) {
        i_copy.charges = 1;
    }
    return ccb::domains::items::can_contain( item_self,  i_copy );
}

ret_val<void> ccb::domains::items::can_contain_partial( const item &item_self,  const item &it,
        int &copies_remaining,
        bool nested )
{
    item i_copy = it;
    if( i_copy.count_by_charges() ) {
        i_copy.charges = 1;
    }
    return ccb::domains::items::can_contain( item_self,  i_copy, copies_remaining, nested );
}

ret_val<void> ccb::domains::items::can_contain_partial_directly( const item &item_self,
        const item &it )
{
    item i_copy = it;
    if( i_copy.count_by_charges() ) {
        i_copy.charges = 1;
    }
    return ccb::domains::items::can_contain( item_self,  i_copy, false, false, true, false,
            item_location(), 10000000_ml, false );
}

std::pair<item_location, item_pocket *> ccb::domains::items::best_pocket( item &item_self,
        const item &it, item_location &this_loc,
        const item *avoid, const bool allow_sealed, const bool ignore_settings,
        const bool nested, bool ignore_rigidity, bool allow_nested )
{
    return item_self.get_contents().best_pocket( it, this_loc, avoid, allow_sealed, ignore_settings,
            nested, ignore_rigidity, allow_nested );
}

bool ccb::domains::items::spill_contents( item &item_self,  Character &c )
{
    if( ( !item_self.is_container() && !item_self.is_magazine() &&
          !ccb::domains::items::uses_magazine( item_self ) ) ||
        ccb::domains::items::is_container_empty( item_self ) ) {
        return true;
    }

    ccb::sim::WorldRuntime *const wr = c.world();
    if( wr == nullptr || wr->primary_avatar() == nullptr || &c != &wr->u() ) {
        if( wr != nullptr && wr->active_map_context() != nullptr ) {
            map &here = wr->current_map();
            return ccb::domains::items::spill_contents( item_self, &here, c.pos_bub( here ) );
        }
        return false;
    }

    item_self.get_contents().handle_liquid_or_spill( c, /*avoid=*/( &item_self ) );
    item_self.on_contents_changed();

    return ccb::domains::items::is_container_empty( item_self );
}

bool ccb::domains::items::spill_contents( item &item_self,  const tripoint_bub_ms &pos )
{
    if( ( !item_self.is_container() && !item_self.is_magazine() &&
          !ccb::domains::items::uses_magazine( item_self ) ) ||
        ccb::domains::items::is_container_empty( item_self ) ) {
        return true;
    }
    map *here = nullptr;
    if( item_self.runtime_state().world != nullptr &&
        item_self.runtime_state().world->active_map_context() != nullptr ) {
        here = &item_self.runtime_state().world->current_map();
    } else {
        for( const item *contained : item_self.all_items_top() ) {
            if( contained != nullptr && contained->runtime_state().world != nullptr &&
                contained->runtime_state().world->active_map_context() != nullptr ) {
                here = &contained->runtime_state().world->current_map();
                break;
            }
        }
    }
    return item_self.get_contents().spill_contents( here, pos );
}

bool ccb::domains::items::spill_contents( item &item_self,  map *here, const tripoint_bub_ms &pos )
{
    if( ( !item_self.is_container() && !item_self.is_magazine() &&
          !ccb::domains::items::uses_magazine( item_self ) ) ||
        ccb::domains::items::is_container_empty( item_self ) ) {
        return true;
    }
    return item_self.get_contents().spill_contents( here, pos );
}

bool ccb::domains::items::spill_open_pockets( item &item_self,  Character &guy, const item *avoid )
{
    return item_self.get_contents().spill_open_pockets( guy, avoid );
}

void ccb::domains::items::overflow( item &item_self,  map &here, const tripoint_bub_ms &pos,
                                    const item_location &loc )
{
    item_self.get_contents().overflow( here, pos, loc );
}

void ccb::domains::items::handle_liquid_or_spill( item &item_self,  Character &guy,
        const item *avoid )
{
    item_self.get_contents().handle_liquid_or_spill( guy, avoid );
}

units::volume ccb::domains::items::get_volume_capacity( const item &item_self,
        const std::function<bool( const item_pocket & )>
        &include_pocket )

{
    return item_self.get_contents().volume_capacity( include_pocket );
}

units::volume ccb::domains::items::get_volume_capacity_recursive( const item &item_self,
        const std::function<bool( const item_pocket & )>
        &
        include_pocket,
        const std::function<bool( const item_pocket & )> &check_pocket_tree,
        units::volume &out_volume_expansion )
{
    return item_self.get_contents().volume_capacity_recursive( include_pocket, check_pocket_tree,
            out_volume_expansion );
}


units::mass ccb::domains::items::get_total_weight_capacity( const item &item_self,
        const bool unrestricted_pockets_only )
{
    return item_self.get_contents().total_container_weight_capacity( unrestricted_pockets_only );
}

units::volume ccb::domains::items::get_remaining_volume( const item &item_self,
        const std::function<bool( const item_pocket & )> &
        include_pocket )
{
    return item_self.get_contents().remaining_volume( include_pocket );
}

units::volume ccb::domains::items::get_remaining_volume_recursive( const item &item_self,
        const std::function<bool( const item_pocket & )>
        &include_pocket,
        const std::function<bool( const item_pocket & )> &check_pocket_tree,
        units::volume &out_volume_expansion )
{
    return item_self.get_contents().remaining_volume_recursive( include_pocket, check_pocket_tree,
            out_volume_expansion );
}

units::mass ccb::domains::items::get_remaining_weight_capacity( const item &item_self,
        const bool unrestricted_pockets_only )
{
    return item_self.get_contents().remaining_container_capacity_weight( unrestricted_pockets_only );
}

units::volume ccb::domains::items::get_contents_volume( const item &item_self,
        const std::function<bool( const item_pocket & )>
        &include_pocket )

{
    return item_self.get_contents().contents_volume( include_pocket );
}

units::mass ccb::domains::items::get_total_contained_weight( const item &item_self,
        const bool unrestricted_pockets_only )
{
    return item_self.get_contents().total_contained_weight( unrestricted_pockets_only );
}

units::volume ccb::domains::items::get_biggest_pocket_capacity( const item &item_self )
{
    return item_self.get_contents().biggest_pocket_capacity();
}

int ccb::domains::items::get_remaining_capacity_for_liquid( const item &item_self,
        const item &liquid, bool allow_bucket,
        rem_cap_return *err )
{
    const auto error = [ &err ]( const rem_cap_return & type ) {
        if( err != nullptr ) {
            *err = type;
        }
        return 0;
    };

    if( item_self.has_flag( flag_NO_RELOAD ) && !item_self.has_flag( flag_VEHICLE ) ) {
        return error( rem_cap_return::CANNOT_REFILL );
    }

    int remaining_capacity = 0;

    if( ccb::domains::items::can_contain_partial( item_self,  liquid ).success() ) {
        if( !item_self.get_contents().can_contain_liquid( allow_bucket ) ) {
            return error( rem_cap_return::BUCKET_FAIL );
        }
        remaining_capacity = item_self.get_contents().remaining_capacity_for_liquid( liquid );
    } else {
        return error( rem_cap_return::ANOTHER_LIQUID_INSIDE );
    }

    if( remaining_capacity <= 0 ) {
        return error( rem_cap_return::NO_SPACE );
    }

    return remaining_capacity;
}

int ccb::domains::items::get_remaining_capacity_for_liquid( const item &item_self,
        const item &liquid, const Character &p,
        rem_cap_return *err )
{
    const bool allow_bucket = ( p.get_wielded_item() && ( &item_self ) == &*p.get_wielded_item() ) ||
                              !p.has_item( item_self );
    int res = ccb::domains::items::get_remaining_capacity_for_liquid( item_self,  liquid, allow_bucket,
              err );

    if( res > 0 ) {
        res = std::min( item_self.get_contents().remaining_capacity_for_liquid( liquid ), res );

        if( res == 0 && err != nullptr ) {
            *err = rem_cap_return::NO_SPACE_IN_PARENT;
        }
    }

    return res;
}

int ccb::domains::items::fill_with( item &item_self,  const item &contained, const int amount,
                                    const bool unseal_pockets,
                                    const bool allow_sealed,
                                    const bool ignore_settings,
                                    const bool into_bottom,
                                    const bool allow_nested,
                                    Character *carrier )
{
    if( amount <= 0 ) {
        return 0;
    }
    if( ccb::internal::item_container_split::is_stackable_container_stack( item_self ) ) {
        return 0;
    }

    item contained_item( contained );
    const bool count_by_charges = contained.count_by_charges();
    if( count_by_charges ) {
        contained_item.charges = 1;
    }
    item_location loc;
    item_pocket *pocket = nullptr;

    const bool bulk_fill = !count_by_charges && amount > 1;
    if( bulk_fill ) {
        item_self.get_contents().begin_bulk_fill();
    }
    int num_contained = 0;
    while( amount > num_contained ) {
        if( count_by_charges || pocket == nullptr ||
            !pocket->can_contain( contained_item ).success() ) {
            if( count_by_charges ) {
                contained_item.charges = 1;
            }
            pocket = ccb::domains::items::best_pocket( item_self,  contained_item, loc, /*avoid=*/nullptr,
                     allow_sealed,
                     ignore_settings, false, false, allow_nested ).second;
        }
        if( pocket == nullptr ) {
            break;
        }
        if( count_by_charges ) {
            ammotype ammo = contained.ammo_type();
            if( pocket->ammo_capacity( ammo ) ) {
                contained_item.charges = std::min( amount - num_contained,
                                                   pocket->remaining_ammo_capacity( ammo ) );
            } else {
                contained_item.charges = std::min( { amount - num_contained,
                                                     pocket->charges_per_remaining_volume( contained_item ),
                                                     pocket->charges_per_remaining_weight( contained_item )
                                                   } );
            }

            if( contained_item.charges == 0 ) {
                break;
            }
        }

        ret_val<item *> result = pocket->insert_item( contained_item, into_bottom );
        if( !result.success() ) {
            if( count_by_charges ) {
                debugmsg( "charges per remaining pocket volume does not fit in that very volume: %s",
                          result.str() );
            } else {
                debugmsg( "best pocket for item cannot actually contain the item: %s", result.str() );
            }
            break;
        }
        if( count_by_charges ) {
            num_contained += contained_item.charges;
        } else {
            num_contained++;
        }
        if( unseal_pockets ) {
            pocket->unseal();
        }
        if( carrier ) {
            ccb::domains::items::on_pickup( *( result.value() ),  *carrier );
        }
    }
    if( bulk_fill ) {
        item_self.get_contents().end_bulk_fill();
    }
    if( num_contained == 0 ) {
        // Capacity can change between scheduling and executing an insert activity.
        add_msg_debug( debugmode::DF_ACTIVITY,
                       "could not put item %s (amount %d) in container %s",
                       contained_item.typeId().str(), contained_item.charges, item_self.typeId().str() );
    }
    item_self.on_contents_changed();
    return num_contained;
}

bool ccb::domains::items::can_holster( const item &item_self,  const item &obj )
{
    if( !item_self.type->can_use( "holster" ) ) {
        return false; // item is not a holster
    }

    const iuse_actor *ptr = item_self.type->get_use( "holster" )->get_actor_ptr();
    return ptr && ptr->can_holster( item_self, obj );
}

bool ccb::domains::items::will_spill( const item &item_self )
{
    return item_self.get_contents().will_spill();
}

bool ccb::domains::items::will_spill_if_unsealed( const item &item_self )
{
    return item_self.get_contents().will_spill_if_unsealed();
}

bool ccb::domains::items::leak( item &item_self,  map &here, Character *carrier,
                                const tripoint_bub_ms &pos, item_pocket *pocke )
{
    if( item_self.is_container() ) {
        item_self.get_contents().leak( here, carrier, pos, pocke );
        return false;
    } else if( item_self.made_of( phase_id::LIQUID ) &&
               !ccb::domains::items::is_frozen_liquid( item_self ) ) {
        if( pocke ) {
            if( pocke->watertight() ) {
                item_self.unset_flag( flag_FROM_FROZEN_LIQUID );
                return false;
            }
            return true;
        }
        return true;
    }
    return false;
}

int ccb::domains::items::get_pocket_size( const item &item_self )
{
    // set the amount of space that will be used on the vest based on the size of the item
    if( item_self.has_flag( flag_PALS_SMALL ) ) {
        return 1;
    } else if( item_self.has_flag( flag_PALS_MEDIUM ) ) {
        return 2;
    } else {
        return 3;
    }
}

bool ccb::domains::items::can_attach_as_pocket( const item &item_self )
{
    return item_self.has_flag( flag_PALS_SMALL ) || item_self.has_flag( flag_PALS_MEDIUM ) ||
           item_self.has_flag( flag_PALS_LARGE );
}

bool ccb::domains::items::has_unrestricted_pockets( const item &item_self )
{
    return item_self.get_contents().has_unrestricted_pockets();
}

void ccb::domains::items::remove_internal( item &item_self,
        const std::function<bool( item & )> &filter,
        int &count, std::list<item> &res )
{
    const std::size_t mod_count = item_self.get_contents().all_items_top( pocket_type::MOD ).size();
    item_self.get_contents().remove_internal( filter, count, res );
    if( item_self.get_contents().all_items_top( pocket_type::MOD ).size() != mod_count ) {
        ccb::domains::items::update_modified_pockets( item_self );
        item_self.on_contents_changed();
    }
}

std::list<const item *> item::all_items_top() const
{
    return contents.all_items_top();
}

std::list<item *> item::all_items_top()
{
    return contents.all_items_top();
}

std::list<const item *> ccb::domains::items::all_items_container_top( const item &item_self )
{
    return item_self.get_contents().all_items_container_top();
}

std::list<item *> ccb::domains::items::all_items_container_top( item &item_self )
{
    return item_self.get_contents().all_items_container_top();
}

std::list<const item *> item::all_items_top( pocket_type pk_type ) const
{
    return contents.all_items_top( pk_type );
}

std::list<item *> item::all_items_top( pocket_type pk_type, bool unloading )
{
    return contents.all_items_top( pk_type, unloading );
}

item const *ccb::domains::items::this_or_single_content( const item &item_self )
{
    return item_self.type->category_force == item_category_container &&
           ccb::domains::items::contents_only_one_type( item_self )
           ? &item_self.get_contents().first_item()
           : ( &item_self );
}

bool ccb::domains::items::contents_only_one_type( const item &item_self )
{
    std::list<const item *> const items = item_self.get_contents().all_items_top( [](
    item_pocket const & pkt ) {
        return pkt.is_type( pocket_type::CONTAINER );
    } );
    return items.size() == 1 ||
           ( items.size() > 1 &&
    std::all_of( ++items.begin(), items.end(), [&items]( item const * e ) {
        return e->stacks_with( *items.front() );
    } ) );
}

namespace
{
template <class C>
void _aggregate( C &container, typename C::key_type const &key, item const *it,
                 item::aggregate_t *&running_max, item::aggregate_t *&max_type, int depth,
                 int maxdepth )
{
    auto const [iter, emplaced] = container.emplace( key, it );
    if( emplaced && running_max == nullptr ) {
        running_max = &iter->second;
        max_type = running_max;
    } else if( !emplaced ) {
        iter->second.info.bits &=
            iter->second.header->stacks_with( *it, false, false, true, depth, maxdepth ).bits;
        ++iter->second.count;

        if constexpr( std::is_same_v<itype_id, typename C::key_type> ) {
            max_type = max_type->count < iter->second.count ? &iter->second : max_type;
        } else {
            iter->second.info.bits.reset( tname::segments::TYPE );
        }

        running_max = running_max->count < iter->second.count ? &iter->second : running_max;
    }
}
} // namespace

item::aggregate_t ccb::domains::items::aggregated_contents( const item &item_self,  int depth,
        int maxdepth )
{
    constexpr double cutoff = 0.5;

    std::unordered_map<itype_id, item::aggregate_t> types;
    std::unordered_map<item_category_id, item::aggregate_t> cats;
    unsigned int total{};
    item::aggregate_t *running_max{};
    item::aggregate_t *max_type{};
    auto const cont_and_soft = []( item_pocket const & pkt ) {
        return pkt.is_type( pocket_type::CONTAINER ) || pkt.is_type( pocket_type::E_FILE_STORAGE );
    };


    for( item_pocket const *pk : item_self.get_contents().get_pockets( cont_and_soft ) ) {
        if( pk->is_type( pocket_type::E_FILE_STORAGE ) && ( item_self.is_broken() ||
                !ccb::domains::items::is_browsed( item_self ) ) ) {
            continue;
        }
        for( item const *pkit : pk->all_items_top() ) {
            total++;
            item_category_id const cat = ccb::domains::items::get_category_of_contents( *( pkit ),  depth,
                                         maxdepth ).get_id();
            bool const type_ok = pkit->type->category_force != item_category_container ||
                                 cat == item_category_container;
            if( type_ok ) {
                _aggregate( types, pkit->typeId(), pkit, running_max, max_type, depth, maxdepth );
            }
            _aggregate( cats, cat, pkit, running_max, max_type, depth, maxdepth );
        }
    }
    if( running_max == nullptr ) {
        return {};
    }

    unsigned int const cutoff_check =
        total < 3 ? total - 1 : static_cast<int>( std::floor( total * cutoff ) );

    // alow a type to still dominate over its own category
    if( max_type->count > cutoff_check &&
        max_type->header->type->category_force != item_category_container &&
        max_type->header->runtime_state().cached_category.id ==
        running_max->header->runtime_state().cached_category.id ) {

        max_type->info.bits.set( tname::segments::TYPE );
        return *max_type;
    }

    return running_max->count > cutoff_check ? *running_max : item::aggregate_t{};
}

std::list<const item *> ccb::domains::items::all_items_ptr( const item &item_self )
{
    std::list<const item *> all_items_internal;
    for( int i = static_cast<int>( pocket_type::CONTAINER );
         i < static_cast<int>( pocket_type::LAST ); i++ ) {
        std::list<const item *> inserted{ ccb::domains::items::all_items_top_recursive( item_self,  static_cast<pocket_type>( i ) ) };
        all_items_internal.insert( all_items_internal.end(), inserted.begin(), inserted.end() );
    }
    return all_items_internal;
}

std::list<item *> ccb::domains::items::all_items_ptr( item &item_self )
{
    std::list<item *> all_items_internal;
    for( int i = static_cast<int>( pocket_type::CONTAINER );
         i < static_cast<int>( pocket_type::LAST ); i++ ) {
        std::list<item *> inserted{ ccb::domains::items::all_items_top_recursive( item_self,  static_cast<pocket_type>( i ) ) };
        all_items_internal.insert( all_items_internal.end(), inserted.begin(), inserted.end() );
    }
    return all_items_internal;
}

std::list<const item *> ccb::domains::items::all_items_ptr( const item &item_self,
        pocket_type pk_type )
{
    return ccb::domains::items::all_items_top_recursive( item_self,  pk_type );
}

std::list<item *> ccb::domains::items::all_items_ptr( item &item_self,  pocket_type pk_type )
{
    return ccb::domains::items::all_items_top_recursive( item_self,  pk_type );
}

std::list<const item *> ccb::domains::items::all_items_top_recursive( const item &item_self,
        pocket_type pk_type )

{
    std::list<const item *> contained = item_self.get_contents().all_items_top( pk_type );
    std::list<const item *> all_items_internal{ contained };
    for( const item *it : contained ) {
        std::list<const item *> recursion_items = ccb::domains::items::all_items_top_recursive( *( it ),
                pk_type );
        all_items_internal.insert( all_items_internal.end(), recursion_items.begin(),
                                   recursion_items.end() );
    }

    return all_items_internal;
}

std::list<item *> ccb::domains::items::all_items_top_recursive( item &item_self,
        pocket_type pk_type )
{
    std::list<item *> contained = item_self.get_contents().all_items_top( pk_type );
    std::list<item *> all_items_internal{ contained };
    for( item *it : contained ) {
        std::list<item *> recursion_items = ccb::domains::items::all_items_top_recursive( *( it ),
                                            pk_type );
        all_items_internal.insert( all_items_internal.end(), recursion_items.begin(),
                                   recursion_items.end() );
    }

    return all_items_internal;
}

std::list<item *> ccb::domains::items::all_known_contents( item &item_self )
{
    return item_self.get_contents().all_known_contents();
}

std::list<const item *> ccb::domains::items::all_known_contents( const item &item_self )
{
    return item_self.get_contents().all_known_contents();
}

std::list<item *> ccb::domains::items::all_holstered_items( item &item_self )
{
    return item_self.get_contents().all_holstered_items();
}

std::list<const item *> ccb::domains::items::all_holstered_items( const item &item_self )
{
    return item_self.get_contents().all_holstered_items();
}

void ccb::domains::items::clear_items( item &item_self )
{
    item_self.get_contents().clear_items();
}

bool item::empty() const
{
    return contents.empty();
}

bool ccb::domains::items::empty_container( const item &item_self )
{
    return item_self.get_contents().empty_container();
}

item &item::only_item()
{
    return contents.only_item();
}

const item &item::only_item() const
{
    return contents.only_item();
}

item *ccb::domains::items::get_item_with( item &item_self,
        const std::function<bool( const item & )> &filter )
{
    return item_self.get_contents().get_item_with( filter );
}

const item *ccb::domains::items::get_item_with( const item &item_self,
        const std::function<bool( const item & )> &filter )
{
    return item_self.get_contents().get_item_with( filter );
}

item &ccb::domains::items::legacy_front( item &item_self )
{
    return item_self.get_contents().legacy_front();
}

const item &ccb::domains::items::legacy_front( const item &item_self )
{
    return item_self.get_contents().legacy_front();
}

void ccb::domains::items::combine( item &item_self,  const item_contents &read_input, bool convert )
{
    item_self.get_contents().combine( read_input, convert );
}
