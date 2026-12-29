#include "domains/items/visitable.h"

#include "domains/systems/type_id.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/items/visitable_internal.h"
#include "domains/character/character_attire.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/systems/debug.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/mutation.h"
#include "domains/items/pocket_type.h"
#include "domains/crafting/requirements.h"
#include "domains/character/stomach.h"
#include "domains/map/submap.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"

static VisitResponse visit_internal( const std::function<VisitResponse( item *, item * )> &func,
                                     const item *node, item *parent = nullptr )
{
    // hack to avoid repetition
    item *m_node = const_cast<item *>( node );

    switch( func( m_node, parent ) ) {
        case VisitResponse::ABORT:
            return VisitResponse::ABORT;

        case VisitResponse::NEXT:
            if( ccb::domains::items::visit_contents( *( m_node ),  func, m_node ) == VisitResponse::ABORT ) {
                return VisitResponse::ABORT;
            }
            [[fallthrough]];

        case VisitResponse::SKIP:
            return VisitResponse::NEXT;
    }

    /* never reached but suppresses GCC warning */
    return VisitResponse::ABORT;
}

VisitResponse ccb::domains::items::visit_contents( item &item_self,
        const std::function<VisitResponse( item *, item * )>
        &func, item *parent )
{
    return item_self.get_contents().visit_contents( func, parent );
}

VisitResponse item_contents::visit_contents( const std::function<VisitResponse( item *, item * )>
        &func, item *parent )
{
    for( item_pocket &pocket : contents ) {
        if( !pocket.is_type( pocket_type::CONTAINER ) ) {
            // anything that is not CONTAINER is accessible only via its specific accessor
            continue;
        }
        switch( pocket.visit_contents( func, parent ) ) {
            case VisitResponse::ABORT:
                return VisitResponse::ABORT;
            default:
                break;
        }
    }
    return VisitResponse::NEXT;
}

VisitResponse item_pocket::visit_contents( const std::function<VisitResponse( item *, item * )>
        &func, item *parent )
{
    for( item &e : contents ) {
        switch( visit_internal( func, &e, parent ) ) {
            case VisitResponse::ABORT:
                return VisitResponse::ABORT;
            default:
                break;
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
VisitResponse item::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    return visit_internal( func, this );
}

/** @relates visitable */
VisitResponse inventory::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    for( const auto &stack : items ) {
        for( const item &it : stack ) {
            if( visit_internal( func, &it ) == VisitResponse::ABORT ) {
                return VisitResponse::ABORT;
            }
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
VisitResponse temp_crafting_inventory::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    for( item *it : items ) {
        if( visit_internal( func, it ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    for( item *it : item_copies ) {
        if( visit_internal( func, it ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    for( const item_location &loc : items_loc ) {
        const item *it = loc.get_item();
        if( it == nullptr ) {
            continue;
        }
        if( map_crafter_faction && loc.where_recursive() != item_location::type::character ) {
            const auto available = [&]( item * node, item * parent ) {
                const faction_id owner = node->get_owner();
                if( !owner.is_null() && owner != *map_crafter_faction ) {
                    return VisitResponse::NEXT;
                }
                return func( node, parent );
            };
            if( visit_internal( available, it ) == VisitResponse::ABORT ) {
                return VisitResponse::ABORT;
            }
        } else if( visit_internal( func, it ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    return VisitResponse::NEXT;
}

VisitResponse outfit::visit_items( const std::function<VisitResponse( item *, item * )> &func )
const
{
    for( const item &e : worn ) {
        if( visit_internal( func, &e ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
VisitResponse Character::visit_items( const std::function<VisitResponse( item *, item * )> &func )
const
{
    if( !inventory_.weapon.is_null() &&
        visit_internal( func, &inventory_.weapon ) == VisitResponse::ABORT ) {
        return VisitResponse::ABORT;
    }

    if( inventory_.worn.visit_items( func ) == VisitResponse::ABORT ) {
        return VisitResponse::ABORT;
    }

    for( const item *e : ccb::domains::character::get_pseudo_items( *this ) ) {
        if( visit_internal( func, e ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }

    return inventory_.inv->visit_items( func );
}

static VisitResponse visit_items_internal( map *here,
        const tripoint_bub_ms p, const std::function<VisitResponse( item *, item * )> &func )
{
    // check furniture pseudo items
    if( here->furn( p ) != furn_str_id::NULL_ID() ) {
        itype_id it_id = here->furn( p )->crafting_pseudo_item;
        if( it_id.is_valid() ) {
            item it( it_id );
            if( visit_internal( func, &it ) == VisitResponse::ABORT ) {
                return VisitResponse::ABORT;
            }
        }
    }

    // skip inaccessible items
    if( here->has_flag( ter_furn_flag::TFLAG_SEALED, p ) &&
        !here->has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, p ) ) {
        return VisitResponse::NEXT;
    }

    for( item &e : here->i_at( p ) ) {
        if( visit_internal( func, &e ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
VisitResponse map_cursor::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return VisitResponse::NEXT;
    }
    map &here = wr->current_map();
    if( here.inbounds( pos_bub() ) ) {
        return visit_items_internal( &here, pos_bub(), func );
    } else {
        // Tinymap is sufficient. Only looking at single location, so no Z level need.
        tinymap here_tiny( wr );
        // pos returns the pos_bub location of the target relative to the reality bubble
        // even though the location isn't actually inside of it. Thus, we're loading a map
        // around that location to do our work.
        const tripoint_abs_ms abs_pos = pos_abs();
        here_tiny.load( project_to<coords::omt>( abs_pos ), false );
        tripoint_omt_ms p = here_tiny.get_omt( abs_pos );
        return visit_items_internal( here_tiny.cast_to_map(), rebase_bub( p ), func );
    }
}

/** @relates visitable */
VisitResponse map_selector::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    for( map_cursor &cursor : * ( const_cast<map_selector *>( this ) ) ) {
        if( cursor.visit_items( func ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
VisitResponse vehicle_cursor::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    const vehicle_part &vp = veh.part( part );
    int idx = -1;
    if( !vp.removed && !vp.is_fake && !vp.is_broken() && vp.info().has_flag( VPFLAG_CARGO ) ) {
        idx = static_cast<int>( part );
    } else {
        idx = veh.part_with_feature( vp.mount_pos3(), VPFLAG_CARGO, true );
    }
    if( idx >= 0 ) {
        for( item &e : veh.get_items( veh.part( idx ) ) ) {
            if( visit_internal( func, &e ) == VisitResponse::ABORT ) {
                return VisitResponse::ABORT;
            }
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
VisitResponse vehicle_selector::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    for( const vehicle_cursor &cursor :  *this ) {
        if( cursor.visit_items( func ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
item visitable::remove_item( item &it )
{
    auto obj = remove_items_with( [&it]( const item & e ) {
        return &e == &it;
    }, 1 );
    if( !obj.empty() ) {
        return obj.front();

    } else {
        debugmsg( "Tried removing item '%s' (typeId=%s, charges=%d) "
                  "from object which did not contain it",
                  it.tname(), it.typeId().str(), it.charges );
        return item();
    }
}

/** @relates visitable */
std::list<item> item::remove_items_with( const std::function<bool( const item &e )>
        &filter, int count )
{
    std::list<item> res;

    if( count <= 0 ) {
        // nothing to do
        return res;
    }

    contents.remove_internal( filter, count, res );

    // updating pockets is only necessary when removing mods,
    // but no way to determine where something got removed here
    ccb::domains::items::update_modified_pockets( *this );

    if( !res.empty() ) {
        on_contents_changed();
    }

    return res;
}

/** @relates visitable */
std::list<item> inventory::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;

    if( count <= 0 ) {
        // nothing to do
        return res;
    }

    for( auto stack = items.begin(); stack != items.end() && count > 0; ) {
        std::list<item> &istack = *stack;
        const char original_invlet = istack.front().invlet;

        for( auto istack_iter = istack.begin(); istack_iter != istack.end() && count > 0; ) {
            if( filter( *istack_iter ) ) {
                count--;
                res.splice( res.end(), istack, istack_iter++ );
                // The non-first items of a stack may have different invlets, the code
                // in inventory only ever checks the invlet of the first item. This
                // ensures that the first item of a stack always has the same invlet, even
                // after the original first item was removed.
                if( istack_iter == istack.begin() && istack_iter != istack.end() ) {
                    istack_iter->invlet = original_invlet;
                }

            } else {
                ccb::domains::items::remove_internal( *( istack_iter ),  filter, count, res );
                ++istack_iter;
            }
        }

        if( istack.empty() ) {
            stack = items.erase( stack );
        } else {
            ++stack;
        }
    }

    // Invalidate binning cache
    binned = false;

    return res;
}

// note this doesn't remove items from the copy list - this list will just contain extra items
// until the temp_crafting_inventory goes away (since this is an ephemeral class
std::list<item> temp_crafting_inventory::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    invalidate_query_cache();
    std::list<item> res;

    if( count <= 0 ) {
        // nothing to do
        return res;
    }

    for( auto iter = items.begin(); iter != items.end(); ) {
        if( filter( **iter ) ) {
            const int c = ( *iter )->count();
            res.push_back( **iter );
            iter = items.erase( iter );
            count -= c;
        } else {
            ++iter;
        }
        if( count <= 0 ) {
            if( count < 0 ) {
                debugmsg( "temp_crafting_inventory::remove_items_with removed too many items" );
            }
            return res;
        }
    }

    for( auto iter = temp_owned_items.begin(); iter != temp_owned_items.end(); ) {
        if( filter( *iter ) ) {
            const int c = iter->count();
            res.push_back( *iter );
            for( auto it = item_copies.begin(); it != item_copies.end(); ) {
                if( *it == &*iter ) {
                    item_copies.erase( it );
                    break;
                }
                ++it;
            }
            iter = temp_owned_items.erase( iter );
            count -= c;
        } else {
            ++iter;
        }
        if( count <= 0 ) {
            if( count < 0 ) {
                debugmsg( "temp_crafting_inventory::remove_items_with removed too many item copies" );
            }
            return res;
        }
    }

    for( auto iter = items_loc.begin(); iter != items_loc.end(); ) {
        if( filter( **iter ) ) {
            const int c = ( *iter )->count();
            res.push_back( **iter );
            iter = items_loc.erase( iter );
            count -= c;
        } else {
            ++iter;
        }
        if( count <= 0 ) {
            if( count < 0 ) {
                debugmsg( "temp_crafting_inventory::remove_items_with removed too many item locs" );
            }
            return res;
        }
    }

    return res;
}

std::list<item> outfit::remove_items_with( Character &guy,
        const std::function<bool( const item & )> &filter, int &count )
{
    std::list<item> res;
    for( auto iter = worn.begin(); iter != worn.end(); ) {
        if( filter( *iter ) ) {
            ccb::domains::items::on_takeoff( *( iter ),  guy );
            res.splice( res.end(), worn, iter++ );
            if( --count == 0 ) {
                return res;
            }
        } else {
            ccb::domains::items::remove_internal( *( iter ),  filter, count, res );
            if( count == 0 ) {
                return res;
            }
            ++iter;
        }
    }
    return res;
}

/** @relates visitable */
std::list<item> Character::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;

    if( count <= 0 ) {
        // nothing to do
        return res;
    }

    invalidate_weight_carried_cache();

    // first try and remove items from the inventory
    res = inventory_.inv->remove_items_with( filter, count );
    count -= res.size();
    if( count == 0 ) {
        return res;
    }

    // then try any worn items
    std::list<item> worn_res = inventory_.worn.remove_items_with( *this, filter, count );
    res.insert( res.end(), worn_res.begin(), worn_res.end() );

    if( count > 0 ) {
        // finally try the currently wielded item (if any)
        if( filter( inventory_.weapon ) ) {
            res.push_back( remove_weapon() );
            count--;
        } else {
            ccb::domains::items::remove_internal( inventory_.weapon,  filter, count, res );
        }
    }

    return res;
}

/** @relates visitable */
std::list<item> map_cursor::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;

    if( count <= 0 ) {
        // nothing to do
        return res;
    }

    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return res;
    }
    map &here = wr->current_map();
    if( !here.inbounds( pos_bub() ) ) {
        debugmsg( "cannot remove items from map: cursor out-of-bounds" );
        return res;
    }

    // fetch the appropriate item stack
    point_sm_ms offset;
    submap *sub = here.get_submap_at( pos_bub(), offset );
    cata::colony<item> &stack = sub->get_items( offset );

    for( auto iter = stack.begin(); iter != stack.end(); ) {
        if( filter( *iter ) ) {
            // if necessary remove item from the luminosity map
            sub->update_lum_rem( offset, *iter );
            if( iter->is_emissive() ) {
                ccb::domains::maps::set_lightmap_cache_dirty( here,  pos_bub().z() );
            }

            // finally remove the item
            res.push_back( *iter );
            iter = stack.erase( iter );

            if( --count == 0 ) {
                break;
            }
        } else {
            ccb::domains::items::remove_internal( *( iter ),  filter, count, res );
            if( count == 0 ) {
                break;
            }
            ++iter;
        }
    }
    return res;
}

/** @relates visitable */
std::list<item> map_selector::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;

    for( map_cursor &cursor : *this ) {
        std::list<item> out = cursor.remove_items_with( filter, count );
        count -= out.size();
        res.splice( res.end(), out );
    }

    return res;
}

/** @relates visitable */
std::list<item> vehicle_cursor::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;

    if( count <= 0 ) {
        // nothing to do
        return res;
    }
    const vehicle_part &vp = veh.part( part );
    int idx = -1;
    if( !vp.removed && !vp.is_fake && vp.info().has_flag( VPFLAG_CARGO ) ) {
        idx = static_cast<int>( part );
    } else {
        idx = veh.part_with_feature( vp.mount_pos3(), VPFLAG_CARGO, false );
    }
    if( idx < 0 ) {
        return res;
    }

    cata::colony<item> &items = veh.part( idx ).items;
    for( auto iter = items.begin(); iter != items.end(); ) {
        if( filter( *iter ) ) {
            if( iter->is_emissive() ) {
                if( veh.world() != nullptr && veh.world()->active_map_context() != nullptr ) {
                    map &here = veh.world()->current_map();
                    ccb::domains::maps::set_lightmap_cache_dirty( here, veh.bub_part_pos( here,
                            veh.part( part ) ).z() );
                }
            }
            res.push_back( *iter );
            iter = items.erase( iter );

            if( --count == 0 ) {
                return res;
            }
        } else {
            ccb::domains::items::remove_internal( *( iter ),  filter, count, res );
            if( count == 0 ) {
                return res;
            }
            ++iter;
        }
    }

    if( !res.empty() ) {
        // if we removed any items then invalidate the cached mass
        ccb::domains::vehicles::kinematics::invalidate_mass( veh );
    }

    return res;
}

/** @relates visitable */
std::list<item> vehicle_selector::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;

    for( vehicle_cursor &cursor : *this ) {
        std::list<item> out = cursor.remove_items_with( filter, count );
        count -= out.size();
        res.splice( res.end(), out );
    }

    return res;
}

