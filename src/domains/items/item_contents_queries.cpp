#include "item_sub_internal.h"
#include "domains/items/item_pockets_ops.h"

using namespace ccb::internal::item_sub_split;

void item_contents::casings_handle( const std::function<bool( item & )> &func )
{
    for( item_pocket &pocket : contents ) {
        pocket.casings_handle( func );
    }
}

void item_contents::clear_items()
{
    for( item_pocket &pocket : contents ) {
        pocket.clear_items();
    }
}

void item_contents::begin_bulk_fill()
{
    bulk_filling_ = true;
    for( item_pocket &pocket : contents ) {
        pocket.begin_bulk_fill();
    }
}

void item_contents::end_bulk_fill()
{
    bulk_filling_ = false;
    for( item_pocket &pocket : contents ) {
        pocket.end_bulk_fill();
    }
}

void item_contents::clear_magazines()
{
    for( item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE ) ) {
            pocket.clear_items();
        }
    }
}

void item_contents::clear_pockets_if( const std::function<bool( item_pocket const & )> &filter )
{
    for( item_pocket &pocket : contents ) {
        if( filter( pocket ) ) {
            pocket.clear_items();
        }
    }
}

void item_contents::update_open_pockets()
{
    for( item_pocket &pocket : contents ) {
        if( pocket.empty() ) {
            pocket.unseal();
        }
    }
}

void item_contents::set_item_defaults()
{
    /* For Items with a magazine or battery in its contents */
    for( item_pocket &pocket : contents ) {
        if( !pocket.is_standard_type() ) {
            continue;
        }

        pocket.set_item_defaults();
    }
}

bool item_contents::seal_all_pockets()
{
    bool any_sealed = false;
    for( item_pocket &pocket : contents ) {
        any_sealed = pocket.seal() || any_sealed;
    }
    return any_sealed;
}

bool item_contents::all_pockets_sealed() const
{

    bool all_sealed = false;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) ) {
            if( !pocket.sealed() ) {
                return false;
            } else {
                all_sealed = true;
            }
        }
    }

    return all_sealed;
}

bool item_contents::any_pockets_sealed() const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) ) {
            if( pocket.sealed() ) {
                return true;
            }
        }
    }

    return false;
}

bool item_contents::has_pocket_type( const pocket_type pk_type ) const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pk_type ) ) {
            return true;
        }
    }
    return false;
}

bool item_contents::has_unrestricted_pockets() const
{
    int restricted_pockets_qty = 0;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_restricted() ) {
            restricted_pockets_qty++;
        }
    }
    return restricted_pockets_qty <= static_cast <int>( get_container_pockets().size() );
}

bool item_contents::has_any_with( const std::function<bool( const item &it )> &filter,
                                  pocket_type pk_type ) const
{
    for( const item_pocket &pocket : contents ) {
        if( !pocket.is_type( pk_type ) ) {
            continue;
        }
        if( pocket.has_any_with( filter ) ) {
            return true;
        }
    }
    return false;
}

bool item_contents::stacks_with( const item_contents &rhs, int depth, int maxdepth ) const
{
    if( contents.size() != rhs.contents.size() ) {
        return false;
    }
    return ( empty() && rhs.empty() ) ||
           std::equal( contents.begin(), contents.end(),
                       rhs.contents.begin(),
    [depth, maxdepth]( const item_pocket & a, const item_pocket & b ) {
        return a.stacks_with( b, depth, maxdepth );
    } );
}

bool item_contents::same_contents( const item_contents &rhs ) const
{
    if( contents.size() != rhs.contents.size() ) {
        return false;
    }
    return std::equal( contents.begin(), contents.end(),
                       rhs.contents.begin(), rhs.contents.end(),
    []( const item_pocket & a, const item_pocket & b ) {
        return a.same_contents( b );
    } );
}

bool item_contents::is_funnel_container( units::volume &bigger_than ) const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) ) {
            if( pocket.is_funnel_container( bigger_than ) ) {
                return true;
            }
        }
    }
    return false;
}

bool item_contents::is_restricted_container() const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_restricted() ) {
            return true;
        }
    }
    return false;
}

bool item_contents::is_single_restricted_container() const
{
    std::vector<const item_pocket *> const contained_pockets = get_container_pockets();
    return contained_pockets.size() == 1 && contained_pockets[0]->is_restricted();
}

item &item_contents::first_item()
{
    for( item_pocket &pocket : contents ) {
        if( pocket.empty() || !pocket.is_type( pocket_type::CONTAINER ) ) {
            continue;
        }
        // the first item we come to is the only one.
        return pocket.front();
    }
    return null_item_reference();
}

item &item_contents::only_item()
{
    if( num_item_stacks() != 1 ) {
        debugmsg( "ERROR: item_contents::only_item called with %d items contained", num_item_stacks() );
        return null_item_reference();
    }
    return first_item();
}

const item &item_contents::first_item() const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.empty() || !pocket.is_type( pocket_type::CONTAINER ) ) {
            continue;
        }
        // the first item we come to is the only one.
        return pocket.front();
    }

    return null_item_reference();
}

const item &item_contents::only_item() const
{
    if( num_item_stacks() != 1 ) {
        debugmsg( "ERROR: item_contents::only_item called with %d items contained", num_item_stacks() );
        return null_item_reference();
    }
    return first_item();
}

item *item_contents::get_item_with( const std::function<bool( const item &it )> &filter )
{
    for( item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CABLE ) ) {
            continue;
        }
        item *it = pocket.get_item_with( filter );
        if( it != nullptr ) {
            return it;
        }
    }
    return nullptr;
}

const item *item_contents::get_item_with( const std::function<bool( const item &it )> &filter )
const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CABLE ) ) {
            continue;
        }
        const item *it = pocket.get_item_with( filter );
        if( it != nullptr ) {
            return it;
        }
    }
    return nullptr;
}

void item_contents::remove_items_if( const std::function<bool( item & )> &filter )
{
    for( item_pocket &pocket : contents ) {
        pocket.remove_items_if( filter );
    }
}

std::list<item *> item_contents::all_items_top( const std::function<bool( item_pocket & )> &filter )
{
    std::list<item *> all_items_internal;
    for( item_pocket &pocket : contents ) {
        if( filter( pocket ) ) {
            std::list<item *> contained_items = pocket.all_items_top();
            all_items_internal.splice( all_items_internal.end(), std::move( contained_items ) );
        }
    }
    return all_items_internal;
}

std::list<item *> item_contents::all_items_top( pocket_type pk_type,
        bool unloading )
{
    if( unloading ) {
        return all_items_top( [pk_type]( item_pocket & pocket ) {
            return pocket.is_type( pk_type ) && pocket.settings.is_unloadable();
        } );
    }
    return all_items_top( [pk_type]( item_pocket & pocket ) {
        return pocket.is_type( pk_type );
    } );

}

std::list<const item *> item_contents::all_items_top( const
        std::function<bool( const item_pocket & )> &filter ) const
{
    std::list<const item *> all_items_internal;
    for( const item_pocket &pocket : contents ) {
        if( filter( pocket ) ) {
            std::list<const item *> contained_items = pocket.all_items_top();
            all_items_internal.splice( all_items_internal.end(), std::move( contained_items ) );
        }
    }
    return all_items_internal;
}

content_newness item_contents::get_content_newness( const std::set<itype_id> &read_items ) const
{
    content_newness ret = content_newness::SEEN;
    for( const item_pocket *pocket : get_standard_pockets() ) {
        // taking transparent from item_contents::all_known_contents()
        if( !pocket->transparent() ) {
            ret = content_newness::MIGHT_BE_HIDDEN;
            continue;
        }
        for( const item *itm : pocket->all_items_top() ) {
            if( !read_items.count( itm->typeId() ) ) {
                return content_newness::NEW;
            }
            switch( itm->get_contents().get_content_newness( read_items ) ) {
                case content_newness::NEW:
                    return content_newness::NEW;
                case content_newness::MIGHT_BE_HIDDEN:
                    ret = content_newness::MIGHT_BE_HIDDEN;
                    break;
                case content_newness::SEEN:
                    break;
            }
        }
    }
    return ret;
}

std::list<const item *> item_contents::all_items_top( pocket_type pk_type ) const
{
    return all_items_top( [pk_type]( const item_pocket & pocket ) {
        return pocket.is_type( pk_type );
    } );
}

std::list<item *> item_contents::all_items_top()
{
    return all_items_top( []( const item_pocket & pocket ) {
        return pocket.is_standard_type();
    } );
}

std::list<const item *> item_contents::all_items_top() const
{
    return all_items_top( []( const item_pocket & pocket ) {
        return pocket.is_standard_type();
    } );
}

std::list<const item *> item_contents::all_items_container_top() const
{
    return all_items_top( []( const item_pocket & pocket ) {
        return pocket.is_container_like_type();
    } );
}

std::list<item *> item_contents::all_items_container_top()
{
    return all_items_top( []( const item_pocket & pocket ) {
        return pocket.is_container_like_type();
    } );
}

std::list<item *> item_contents::all_known_contents()
{
    return all_items_top( []( const item_pocket & pocket ) {
        return pocket.is_standard_type() && pocket.transparent();
    } );
}

std::list<const item *> item_contents::all_known_contents() const
{
    return all_items_top( []( const item_pocket & pocket ) {
        return pocket.is_standard_type() && pocket.transparent();
    } );
}

std::list<item *> item_contents::all_holstered_items()
{
    return all_items_top( []( const item_pocket & pocket ) {
        return pocket.is_type( pocket_type::CONTAINER ) && pocket.is_holster();
    } );
}

std::list<const item *> item_contents::all_holstered_items() const
{
    return all_items_top( []( const item_pocket & pocket ) {
        return pocket.is_type( pocket_type::CONTAINER ) && pocket.is_holster();
    } );
}

std::list<item *> item_contents::all_ablative_armor()
{
    return all_items_top( []( const item_pocket & pocket ) {
        return pocket.is_ablative();
    } );
}

std::list<const item *> item_contents::all_ablative_armor() const
{
    return all_items_top( []( const item_pocket & pocket ) {
        return pocket.is_ablative();
    } );
}

item &item_contents::legacy_front()
{
    if( empty() ) {
        debugmsg( "naively asked for first content item and will get a nullptr" );
        return null_item_reference();
    }
    return *all_items_top().front();
}

const item &item_contents::legacy_front() const
{
    if( empty() ) {
        debugmsg( "naively asked for first content item and will get a nullptr" );
        return null_item_reference();
    }
    return *all_items_top().front();
}

std::vector<item *> item_contents::gunmods()
{
    std::vector<item *> mods;
    for( item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MOD ) ) {
            std::vector<item *> internal_mods{ pocket.gunmods() };
            mods.insert( mods.end(), internal_mods.begin(), internal_mods.end() );
        }
    }
    return mods;
}

std::vector<const item *> item_contents::gunmods() const
{
    std::vector<const item *> mods;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MOD ) ) {
            std::vector<const item *> internal_mods{ pocket.gunmods() };
            mods.insert( mods.end(), internal_mods.begin(), internal_mods.end() );
        }
    }
    return mods;
}

bool item_contents::allows_speedloader( const itype_id &speedloader_id ) const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE ) ) {
            return pocket.allows_speedloader( speedloader_id );
        }
    }
    return false;
}

std::vector<const item *> item_contents::mods() const
{
    std::vector<const item *> mods;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MOD ) ) {
            for( const item *it : pocket.all_items_top() ) {
                mods.insert( mods.end(), it );
            }
        }
    }
    return mods;
}

std::vector<const item *> item_contents::softwares() const
{
    std::vector<const item *> softwares;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::E_FILE_STORAGE ) ) {
            for( const item *it : pocket.all_items_top() ) {
                if( ccb::domains::items::is_software( *( it ) ) ) {
                    softwares.insert( softwares.end(), it );
                }
            }
        }
    }
    return softwares;
}

std::vector<item *> item_contents::ebooks()
{
    std::vector<item *> ebooks;
    for( item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::E_FILE_STORAGE ) ) {
            for( item *it : pocket.all_items_top() ) {
                if( it->is_book() ) {
                    ebooks.emplace_back( it );
                }
            }
        }
    }
    return ebooks;
}

std::vector<const item *> item_contents::ebooks() const
{
    std::vector<const item *> ebooks;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::E_FILE_STORAGE ) ) {
            for( const item *it : pocket.all_items_top() ) {
                if( it->is_book() ) {
                    ebooks.emplace_back( it );
                }
            }
        }
    }
    return ebooks;
}

std::vector<item *> item_contents::efiles()
{
    std::vector<item *> efiles;
    for( item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::E_FILE_STORAGE ) ) {
            for( item *it : pocket.all_items_top() ) {
                efiles.emplace_back( it );
            }
        }
    }
    return efiles;
}

std::vector<const item *> item_contents::efiles() const
{
    std::vector<const item *> efiles;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::E_FILE_STORAGE ) ) {
            for( const item *it : pocket.all_items_top() ) {
                efiles.emplace_back( it );
            }
        }
    }
    return efiles;
}

units::ememory item_contents::occupied_ememory() const
{
    units::ememory total = 0_KB;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::E_FILE_STORAGE ) ) {
            total += pocket.occupied_ememory();
        }
    }
    return total;
}

std::vector<item *> item_contents::cables()
{
    std::vector<item *> cables;
    for( item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CABLE ) ) {
            for( item *it : pocket.all_items_top() ) {
                cables.emplace_back( it );
            }
        }
    }
    return cables;
}

std::vector<const item *> item_contents::cables() const
{
    std::vector<const item *> cables;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CABLE ) ) {
            for( const item *it : pocket.all_items_top() ) {
                cables.emplace_back( it );
            }
        }
    }
    return cables;
}

