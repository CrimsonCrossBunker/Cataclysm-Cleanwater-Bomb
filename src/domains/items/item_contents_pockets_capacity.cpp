#include "item_sub_internal.h"
#include "domains/items/item_pockets_ops.h"

using namespace ccb::internal::item_sub_split;

void item_contents::update_modified_pockets(
    std::vector<const pocket_data *> mag_or_mag_wells,
    std::vector<const pocket_data *> container_pockets )
{
    const auto migration_pocket = std::find_if( contents.begin(), contents.end(),
    []( const item_pocket & pocket ) {
        return pocket.is_type( pocket_type::MIGRATION );
    } );

    for( auto pocket_iter = contents.begin(); pocket_iter != contents.end(); ) {
        item_pocket &pocket = *pocket_iter;
        if( pocket.is_type( pocket_type::CONTAINER ) ) {

            const pocket_data *current = pocket.get_pocket_data();
            bool found = false;
            // this loop is to make sure the pockets on the current item are already here from @container_pockets,
            // so we don't need to clear them (saving the favorite data)
            for( auto container_pocket = container_pockets.begin(); container_pocket != container_pockets.end();
               ) {
                // comparing pointers because each pocket is uniquely defined in json as its own.
                if( *container_pocket == current ) {
                    container_pocket = container_pockets.erase( container_pocket );
                    found = true;
                    // there will not be more than one pocket with the same pocket_data pointer, so exit early
                    break;
                } else {
                    ++container_pocket;
                }
            }

            if( !found ) {
                if( !pocket.empty() ) {
                    // A removed mod can legitimately take away a non-empty pocket.  Preserve the
                    // item nodes until the caller can unload or spill them.
                    if( migration_pocket == contents.end() ) {
                        ++pocket_iter;
                        continue;
                    }
                    pocket.move_contents_to( *migration_pocket );
                }
                pocket_iter = contents.erase( pocket_iter );
            } else {
                ++pocket_iter;
            }

        } else if( pocket.is_type( pocket_type::MAGAZINE ) ||
                   pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            const pocket_data *current = pocket.get_pocket_data();
            bool matched = false;
            for( auto it = mag_or_mag_wells.begin(); it != mag_or_mag_wells.end(); ++it ) {
                if( *it == current ) {
                    mag_or_mag_wells.erase( it );
                    matched = true;
                    break;
                }
            }
            if( matched ) {
                ++pocket_iter;
            } else {
                if( !pocket.empty() ) {
                    if( migration_pocket == contents.end() ) {
                        ++pocket_iter;
                        continue;
                    }
                    pocket.move_contents_to( *migration_pocket );
                }
                pocket_iter = contents.erase( pocket_iter );
            }
        } else {
            ++pocket_iter;
        }
    }

    // we've deleted all of the superfluous copies already, so time to add the new pockets
    for( const pocket_data *container_pocket : container_pockets ) {
        contents.emplace_back( container_pocket );
    }
    for( const pocket_data *mw : mag_or_mag_wells ) {
        contents.emplace_back( mw );
    }
}

std::set<itype_id> item_contents::magazine_compatible() const
{
    std::set<itype_id> ret;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            for( const itype_id &id : pocket.item_type_restrictions() ) {
                if( item_is_blacklisted( id ) ) {
                    continue;
                }
                ret.emplace( id );
            }
        }
    }
    return ret;
}

itype_id item_contents::magazine_default() const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            return pocket.magazine_default();
        }
    }
    return itype_id::NULL_ID();
}

std::vector<itype_id> item_contents::magazines_default() const
{
    std::vector<itype_id> result;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            result.push_back( pocket.magazine_default() );
        }
    }
    return result;
}

units::mass item_contents::total_container_weight_capacity( const bool unrestricted_pockets_only )
const
{
    units::mass total_weight = 0_gram;

    for( const item_pocket &pocket : contents ) {
        if( pocket.is_forbidden() ) {
            continue;
        }
        bool restriction_condition = pocket.is_type( pocket_type::CONTAINER ) &&
                                     !pocket.is_ablative() && pocket.weight_capacity() <= pocket_data::max_weight_for_container;
        if( unrestricted_pockets_only ) {
            restriction_condition = restriction_condition && !pocket.is_restricted();
        }
        if( restriction_condition ) {
            total_weight += pocket.weight_capacity();
        }
    }
    return total_weight;
}

std::vector<const item_pocket *> item_contents::get_pockets( const
        std::function<bool( const item_pocket & )> &filter ) const
{
    std::vector<const item_pocket *> pockets;

    for( const item_pocket &pocket : contents ) {
        if( filter( pocket ) ) {
            pockets.push_back( &pocket );
        }
    }
    return pockets;
}

std::vector<item_pocket *> item_contents::get_pockets( const
        std::function<bool( const item_pocket & )> &filter )
{
    std::vector<item_pocket *> pockets;

    for( item_pocket &pocket : contents ) {
        if( filter( pocket ) ) {
            pockets.push_back( &pocket );
        }
    }
    return pockets;
}

std::vector<const item_pocket *> item_contents::get_container_pockets() const
{
    return get_pockets( []( item_pocket const & pocket ) {
        return pocket.is_type( pocket_type::CONTAINER );
    } );
}

std::vector<item_pocket *> item_contents::get_container_pockets()
{
    return get_pockets( []( item_pocket const & pocket ) {
        return pocket.is_type( pocket_type::CONTAINER );
    } );
}

std::vector<const item_pocket *> item_contents::get_standard_pockets() const
{
    return get_pockets( []( item_pocket const & pocket ) {
        return pocket.is_standard_type();
    } );
}

std::vector<item_pocket *> item_contents::get_standard_pockets()
{
    return get_pockets( []( item_pocket const & pocket ) {
        return pocket.is_standard_type();
    } );
}

std::vector<const item_pocket *> item_contents::get_ablative_pockets() const
{
    return get_pockets( []( item_pocket const & pocket ) {
        return pocket.is_ablative();
    } );
}

std::vector<item_pocket *> item_contents::get_ablative_pockets()
{
    return get_pockets( []( item_pocket const & pocket ) {
        return pocket.is_ablative();
    } );
}

std::vector<const item_pocket *> item_contents::get_container_and_mod_pockets() const
{
    return get_pockets( []( item_pocket const & pocket ) {
        return pocket.is_type( pocket_type::CONTAINER ) || pocket.is_type( pocket_type::MOD );
    } );
}

std::vector<item_pocket *> item_contents::get_container_and_mod_pockets()
{
    return get_pockets( []( item_pocket const & pocket ) {
        return pocket.is_type( pocket_type::CONTAINER ) || pocket.is_type( pocket_type::MOD );
    } );
}

std::vector<const item *> item_contents::get_added_pockets() const
{
    std::vector<const item *> items_added;

    items_added.reserve( additional_pockets.size() );
    for( const item &it : additional_pockets ) {
        items_added.push_back( &it );
    }

    return items_added;
}

std::vector<item *> item_contents::get_added_pockets_mutable()
{
    std::vector<item *> items_added;

    items_added.reserve( additional_pockets.size() );
    for( item &it : additional_pockets ) {
        items_added.push_back( &it );
    }

    return items_added;
}

void item_contents::add_pocket( const item &pocket_item )
{
    item copied_pocket( pocket_item );
    add_pocket( std::move( copied_pocket ) );
}

void item_contents::add_pocket( item &&pocket_item )
{
    units::volume total_nonrigid_volume = 0_ml;
    units::volume effective_nonrigid_volume = 0_ml;
    for( const item_pocket *i_pocket : ccb::domains::items::get_container_pockets( pocket_item ) ) {

        // need to insert before the end since the final pocket is the migration pocket
        contents.insert( --contents.end(), *i_pocket );
        // these pockets should fallback to using the item name as a description
        // need to update it once it's stored in the contents list
        ( ++contents.rbegin() )->name_as_description = true;
        total_nonrigid_volume += i_pocket->volume_capacity();
        effective_nonrigid_volume += ( i_pocket->volume_capacity() - i_pocket->magazine_well() ) *
                                     i_pocket->get_pocket_data()->volume_encumber_modifier;
    }
    additional_pockets_volume += total_nonrigid_volume;
    additional_pockets_effective_volume += effective_nonrigid_volume;
    additional_pockets_space_used += ccb::domains::items::get_pocket_size( pocket_item );
    additional_pockets.push_back( std::move( pocket_item ) );
    ccb::domains::items::clear_items( additional_pockets.back() );

}

item item_contents::remove_pocket( int index )
{
    // start at the first pocket
    auto rit = contents.rbegin();

    // find the pockets to remove from the item
    for( int i = additional_pockets.size() - 1; i >= index; --i ) {
        // move the iterator past all the pockets we aren't removing
        std::advance( rit, ccb::domains::items::get_container_pockets( additional_pockets[i] ).size() );
    }

    // at this point reversed past the pockets we want to get rid of so now start going forward
    auto it = std::next( rit ).base();
    units::volume total_nonrigid_volume = 0_ml;
    units::volume effective_nonrigid_volume = 0_ml;
    for( item_pocket *i_pocket : ccb::domains::items::get_container_pockets( additional_pockets[index] ) ) {
        total_nonrigid_volume += i_pocket->volume_capacity();
        effective_nonrigid_volume += ( i_pocket->volume_capacity() - i_pocket->magazine_well() ) *
                                     i_pocket->get_pocket_data()->volume_encumber_modifier;

        // move items from the consolidated pockets to the item that will be returned
        for( const item *item_to_move : it->all_items_top() ) {
            i_pocket->add( *item_to_move );
        }

        // finally remove the pocket data
        contents.erase( it++ );
    }
    additional_pockets_volume -= total_nonrigid_volume;
    additional_pockets_effective_volume -= effective_nonrigid_volume;
    additional_pockets_space_used -= ccb::domains::items::get_pocket_size( additional_pockets[index] );

    // create a copy of the item to return and delete the old items entry
    item it_return( additional_pockets[index] );
    additional_pockets.erase( additional_pockets.begin() + index );

    return it_return;
}

const item_pocket *item_contents::get_added_pocket( int index ) const
{
    if( additional_pockets.empty() || index >= static_cast<int>( additional_pockets.size() ) ) {
        return nullptr;
    }

    // start at the first pocket
    auto rit = contents.rbegin();

    // find the pockets to remove from the item
    for( int i = additional_pockets.size() - 1; i >= index; --i ) {
        // move the iterator past all the pockets we aren't removing
        std::advance( rit, ccb::domains::items::get_container_pockets( additional_pockets[i] ).size() );
    }

    // at this point reversed past the pockets we want to get rid of so now start going forward
    auto it = std::next( rit ).base();

    return &*it;
}

bool item_contents::has_additional_pockets() const
{
    // if there are additional pockets return true
    return !additional_pockets.empty();
}

int item_contents::get_additional_pocket_encumbrance( float mod ) const
{
    return additional_pockets_effective_volume * mod / 250_ml;
}

int item_contents::get_additional_space_used() const
{
    return additional_pockets_space_used;
}

units::mass item_contents::get_additional_weight() const
{
    units::mass ret = 0_kilogram;
    for( const item &it : additional_pockets ) {
        ret += it.weight( false );
    }
    return ret;
}

units::volume item_contents::get_additional_volume() const
{
    units::volume ret = 0_ml;
    for( const item &it : additional_pockets ) {
        ret += it.volume( false, true );
    }
    return ret;
}

std::vector< const item_pocket *> item_contents::get_all_reloadable_pockets() const
{
    std::vector<const item_pocket *> pockets;

    for( const item_pocket &pocket : contents ) {
        if( ( pocket.is_type( pocket_type::CONTAINER ) && pocket.watertight() ) ||
            pocket.is_type( pocket_type::MAGAZINE ) ||
            pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            pockets.push_back( &pocket );
        }
    }
    return pockets;
}

int item_contents::get_used_holsters() const
{
    int holsters = 0;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) && pocket.holster_full() ) {
            holsters++;
        }
    }
    return holsters;
}

int item_contents::get_total_holsters() const
{
    int holsters = 0;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) && pocket.is_holster() ) {
            holsters++;
        }
    }
    return holsters;
}

units::volume item_contents::get_used_holster_volume() const
{
    units::volume holster_volume = 0_ml;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) && pocket.holster_full() ) {
            holster_volume += pocket.volume_capacity();
        }
    }
    return holster_volume;
}

units::volume item_contents::get_total_holster_volume() const
{
    units::volume holster_volume = 0_ml;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) && pocket.is_holster() ) {
            holster_volume += pocket.volume_capacity();
        }
    }
    return holster_volume;
}

units::mass item_contents::get_used_holster_weight() const
{
    units::mass holster_weight = units::mass();
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) && pocket.is_holster() ) {
            holster_weight += pocket.contains_weight();
        }
    }
    return holster_weight;
}

units::mass item_contents::get_total_holster_weight() const
{
    units::mass holster_weight = units::mass();
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) && pocket.is_holster() ) {
            holster_weight += pocket.weight_capacity();
        }
    }
    return holster_weight;
}

units::volume item_contents::volume_capacity( const std::function<bool( const item_pocket & )> &
        include_pocket ) const
{
    units::volume total_vol = 0_ml;
    for( const item_pocket *pocket : get_pockets( include_pocket ) ) {
        total_vol += pocket->volume_capacity();
    }
    return total_vol;
}

units::volume item_contents::volume_capacity_recursive( const
        std::function<bool( const item_pocket & )> &
        include_pocket,
        const std::function<bool( const item_pocket & )> &check_pocket_tree,
        units::volume &out_volume_expansion ) const
{
    units::volume ret = 0_ml;
    for( const item_pocket *pocket : get_pockets( check_pocket_tree ) ) {
        units::volume pocket_capacity = pocket->volume_capacity();
        units::volume pocket_adds_capacity = 0_ml;
        if( include_pocket( *pocket ) ) {
            pocket_adds_capacity = pocket_capacity;
            // assume child pockets can't be larger than their parent pocket
            ret += pocket_adds_capacity;
        } else {
            units::volume nested_capacity = 0_ml;
            units::volume nested_expansion = 0_ml;
            for( const auto *it : pocket->all_items_top() ) {
                nested_capacity += ccb::domains::items::get_volume_capacity_recursive( *(it),  include_pocket, check_pocket_tree,
                    nested_expansion );
            }
            units::volume rigid_child_capacity = nested_capacity - nested_expansion;
            units::volume pocket_adds_capacity = std::min( pocket_capacity,
                nested_expansion ); //the pocket can't be used directly, but it's children can expand into it

            ret += pocket_adds_capacity + rigid_child_capacity;
        }

        if( !pocket->rigid() ) {
            out_volume_expansion += pocket_adds_capacity;
        }
    }
    return ret;
}

