#include "map_internal.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/vehicles/vehicle.h"


// Crafting/item finding functions

// Note: this is called quite a lot when drawing tiles
// Console build has the most expensive parts optimized out
bool ccb::domains::maps::sees_some_items( const map &map_self,  const tripoint_bub_ms &p,
        const Creature &who )
{
    // Can only see items if there are any items.
    return map_self.has_items( p ) &&
           ccb::domains::maps::could_see_items( map_self,  p, ccb::domains::maps::observer_position( map_self,
                   who ) );
}


bool ccb::domains::maps::sees_some_items( const map &map_self,  const tripoint_bub_ms &p,
        const tripoint_bub_ms &from )
{
    return map_self.has_items( p ) && ccb::domains::maps::could_see_items( map_self,  p, from );
}


bool ccb::domains::maps::could_see_items( const map &map_self,  const tripoint_bub_ms &p,
        const Creature &who )
{
    return ccb::domains::maps::could_see_items( map_self,  p,
            ccb::domains::maps::observer_position( map_self,  who ) );
}


bool ccb::domains::maps::could_see_items( const map &map_self,  const tripoint_bub_ms &p,
        const tripoint_bub_ms &from )
{
    static const std::string container_string( "CONTAINER" );
    const bool container = map_self.has_flag_ter_or_furn( container_string, p );
    const bool sealed = map_self.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SEALED, p );
    if( sealed && container ) {
        // never see inside of sealed containers
        return false;
    }
    if( container ) {
        // can see inside of containers if adjacent or
        // on top of the container
        return std::abs( p.x() - from.x() ) <= 1 &&
               std::abs( p.y() - from.y() ) <= 1 &&
               std::abs( p.z() - from.z() ) <= 1;
    }
    return true;
}


bool map::has_items( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return false;
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to check items at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return false;
    }

    return !std::as_const( *current_submap ).get_items( l ).empty();
}


bool ccb::domains::maps::only_liquid_in_liquidcont( map &map_self,  const tripoint_bub_ms &p )
{
    if( map_self.has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, p ) ) {
        for( const item &it : map_self.i_at( p ) ) {
            if( it.made_of( phase_id::SOLID ) ) {
                return false;
            }
        }
        return true;
    }
    return false;
}


template <typename Stack>
static std::list<item> use_amount_stack( const ccb::sim::WorldRuntime *const world,
        Stack stack, const itype_id &type, int &quantity,
        const std::function<bool( const item & )> &filter )
{
    std::list<item> ret;
    for( auto a = stack.begin(); a != stack.end() && quantity > 0; ) {
        // item::use_amount flattens contents before the filter sees anything, so a
        // reserved provider has to be pruned here, where the root is still one thing.
        if( craft_reservation::contains_reserved( world, *a ) ) {
            ++a;
            continue;
        }
        if( a->use_amount( type, quantity, ret, filter ) ) {
            a = stack.erase( a );
        } else {
            ++a;
        }
    }
    return ret;
}


std::list<item> map::use_amount_square( const tripoint_bub_ms &p, const itype_id &type,
                                        int &quantity, const std::function<bool( const item & )> &filter )
{
    std::list<item> ret;
    // Handle infinite map sources.
    item water = ccb::domains::maps::liquid_from( *this,  p );
    if( water.typeId() == type && water.charges == item::INFINITE_CHARGES ) {
        ret.push_back( water );
        quantity = 0;
        return ret;
    }

    if( const optional_vpart_position vpos = veh_at( p );
        vpos && !vpos->vehicle().is_tile_cargo_locked_from( *this, p ) ) {
        for( const vpart_reference &ovp : vpos.cargo_parts( true, false ) ) {
            std::list<item> tmp = use_amount_stack( world(), ovp.items(), type, quantity, filter );
            ret.splice( ret.end(), tmp );
        }
    }
    std::list<item> tmp = use_amount_stack( world(), i_at( p ), type, quantity, filter );
    if( !tmp.empty() ) {
        ccb::domains::maps::memory_cache_itm_set_dirty( *this, p, true );
    }
    ret.splice( ret.end(), tmp );
    return ret;
}


std::list<item_location> map::items_with( const tripoint_bub_ms &p,
        const std::function<bool( const item & )> &filter )
{
    std::list<item_location> ret;
    if( const optional_vpart_position vpos = veh_at( p );
        vpos && !vpos->vehicle().is_tile_cargo_locked_from( *this, p ) ) {
        for( const vpart_reference &vp : vpos.cargo_parts( true, false ) ) {
            for( item &it : vp.items() ) {
                if( filter( it ) ) {
                    ret.emplace_back( vehicle_cursor( vp.vehicle(), vp.part_index() ), &it );
                }
            }
        }
    }
    for( item &it : i_at( p ) ) {
        if( filter( it ) ) {
            ret.emplace_back( map_cursor( *this, p ), &it );
        }
    }
    return ret;
}


namespace
{
int parse_use_amount_choice( const ccb::protocol::ChoiceAnswer &ans,
                             const std::vector<item_location> &locs )
{
    if( ans.cancelled ) {
        return -1;
    }
    if( ans.selected_index && *ans.selected_index >= 0 &&
        static_cast<size_t>( *ans.selected_index ) < locs.size() ) {
        return *ans.selected_index;
    }
    if( !ans.selected_id.empty() ) {
        for( size_t i = 0; i < locs.size(); ++i ) {
            if( std::to_string( i ) == ans.selected_id ) {
                return static_cast<int>( i );
            }
        }
    }
    return -1;
}

std::vector<item_location> pick_use_amount_components( map &here,
        std::vector<item_location> &locs, const itype_id &type,
        int &remaining, const std::function<bool( const item & )> &filter,
        bool &pending_choice )
{
    std::vector<item_location> picked;
    size_t step = 0;
    pending_choice = false;
    while( remaining != static_cast<int>( locs.size() ) && remaining > 0 && !locs.empty() ) {
        //~ Select components from the map to consume. %d = number of components left to consume.
        const std::string title = string_format( _( "Select which component to use (%d left)" ),
                                  remaining );
        std::vector<ccb::protocol::ChoiceOption> opts;
        opts.reserve( locs.size() );
        for( size_t i = 0; i < locs.size(); ++i ) {
            opts.push_back( {
                std::to_string( i ),
                locs[i]->display_name() + " (" + locs[i].describe() + ")",
                true
            } );
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    here.world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "map::use_amount_" + std::to_string( step++ ), title,
                        std::move( opts ), true ) );
        if( ans == nullptr ) {
            if( ccb::sim::active_choice_session( here.world() ) != nullptr &&
                ccb::sim::active_choice_session( here.world() )->has_pending_choice() ) {
                pending_choice = true;
                return picked;
            }
            break;
        }
        const int choice = parse_use_amount_choice( *ans, locs );
        if( choice < 0 || static_cast<size_t>( choice ) >= locs.size() ) {
            break;
        }
        picked.push_back( locs[choice] );
        item sim_copy = *locs[choice];
        std::list<item> sim_ret;
        sim_copy.use_amount( type, remaining, sim_ret, filter );
        locs.erase( locs.begin() + choice );
    }
    return picked;
}

} // namespace

std::list<item> map::use_amount( const std::vector<tripoint_bub_ms> &reachable_pts,
                                 const itype_id &type,
                                 int &quantity, const std::function<bool( const item & )> &filter, bool select_ind )
{
    std::list<item> ret;
    if( select_ind && !type->count_by_charges() ) {
        std::vector<item_location> locs;
        for( const tripoint_bub_ms &p : reachable_pts ) {
            std::list<item_location> tmp = items_with( p, [&filter, &type]( const item & it ) -> bool {
                return filter( it ) && it.typeId() == type;
            } );
            locs.insert( locs.end(), tmp.begin(), tmp.end() );
        }
        int remaining = quantity;
        bool pending_choice = false;
        std::vector<item_location> picked = pick_use_amount_components(
                                                *this, locs, type, remaining, filter, pending_choice );
        if( pending_choice ) {
            return ret;
        }
        for( item_location &chosen : picked ) {
            chosen->use_amount( type, quantity, ret, filter );
            chosen.remove_item();
        }
    }
    for( const tripoint_bub_ms &p : reachable_pts ) {
        if( ccb::domains::maps::accessible_items( *this,  p ) ) {
            std::list<item> tmp = use_amount_square( p, type, quantity, filter );
            ret.splice( ret.end(), tmp );
        }
    }
    return ret;
}


std::list<item> map::use_amount( const tripoint_bub_ms &origin, const int range,
                                 const itype_id &type,
                                 int &quantity, const std::function<bool( const item & )> &filter, bool select_ind )
{
    std::vector<tripoint_bub_ms> reachable_pts = ccb::domains::maps::reachable_item_points(
                *this, origin, range, 1, 100 );
    ccb::domains::maps::append_crafting_storage_zone_points(
        *this, origin, range, nullptr, reachable_pts );
    return use_amount( reachable_pts, type, quantity, filter, select_ind );
}


static void use_charges_from_furn( const furn_t &f, const itype_id &type, int &quantity,
                                   map *m, const tripoint_bub_ms &p, std::list<item> &ret,
                                   const std::function<bool( const item & )> &filter, bool in_tools )
{
    if( m->has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, p ) ) {
        map_stack item_list = m->i_at( p );
        auto current_item = item_list.begin();
        for( ; current_item != item_list.end(); ++current_item ) {
            // looking for a liquid that matches
            if( filter( *current_item ) && current_item->made_of( phase_id::LIQUID ) &&
                type == current_item->typeId() ) {
                ret.push_back( *current_item );
                if( current_item->charges - quantity > 0 ) {
                    // Update the returned liquid amount to match the requested amount
                    ret.back().charges = quantity;
                    // Update the liquid item in the world to contain the leftover liquid
                    current_item->charges -= quantity;
                    // All the liquid needed was found, no other sources will be needed
                    quantity = 0;
                } else {
                    // The liquid copy in ret already contains how much was available
                    // The leftover quantity returned will check other sources
                    quantity -= current_item->charges;
                    // Remove liquid item from the world
                    item_list.erase( current_item );
                }
                return;
            }
        }
    }

    // TODO(multimag): furniture pseudo-tool is built here with a single
    // ammo_set; multimag furniture-tools need every MAGAZINE_WELL populated.
    // Workbench/forge-class items can't be converted to multimag yet.
    const itype *itt = f.crafting_pseudo_item_type();
    if( itt != nullptr && itt->tool && !itt->tool->ammo_id.empty() ) {
        const bool using_ammotype = f.has_flag( ter_furn_flag::TFLAG_AMMOTYPE_RELOAD );
        map_stack stack = m->i_at( p );
        for( const itype *ammo_itype : f.crafting_ammo_item_types() ) {
            for( auto iter = stack.begin(); iter != stack.end() && quantity > 0; ) {
                const bool matches = using_ammotype && iter->type->ammo && ammo_itype->ammo ?
                                     iter->type->ammo->type == ammo_itype->ammo->type :
                                     iter->type == ammo_itype;
                if( !matches ) {
                    ++iter;
                    continue;
                }
                // pseudo tools are per-call and have no uid, so an item filter can
                // never reject them.  guard on the tile they come from instead.
                if( const craft_reservation_index *const idx = try_get_craft_reservations( m->world() ) ) {
                    if( idx->provider_tile_reserved( m->get_abs( p ) ) ) {
                        return;
                    }
                }
                item furn_item( itt, calendar::turn_zero );
                if( m != nullptr ) {
                    ccb::domains::items::bind_item_world( furn_item, m->world() );
                }
                furn_item.ammo_set( iter->typeId(), std::max( iter->charges, 0 ) );

                if( !filter( furn_item ) ) {
                    return;
                }
                // Old saves can contain a depleted fuel item. It must not hide later stacks.
                if( iter->charges <= 0 ) {
                    iter = stack.erase( iter );
                    continue;
                }
                const int loaded = furn_item.ammo_remaining();
                furn_item.use_charges( type, quantity, ret, p, return_true<item>, nullptr, in_tools );
                const int consumed = loaded - furn_item.ammo_remaining();
                // The return value of use_charges refers to destroying the pseudo-tool,
                // not its fuel. Debit only actual consumption: ammo_set can cap a legacy
                // overfilled stack at the tool's capacity, and must not discard the excess.
                iter->charges -= consumed;
                if( iter->charges == 0 ) {
                    iter = stack.erase( iter );
                } else if( consumed == 0 ) {
                    ++iter;
                }
            }
        }
    }
}


std::list<item> map::use_charges( const std::vector<tripoint_bub_ms> &reachable_pts,
                                  const itype_id &type, int &quantity,
                                  const std::function<bool( const item & )> &filter,
                                  basecamp *bcp, bool in_tools )
{
    std::list<item> ret;

    // We prefer infinite map sources where available, so search for those
    // first
    for( const tripoint_bub_ms &p : reachable_pts ) {
        // Handle infinite map sources.
        item water = ccb::domains::maps::liquid_from( *this,  p );
        if( water.typeId() == type && water.charges == item::INFINITE_CHARGES ) {
            water.charges = quantity;
            ret.push_back( water );
            quantity = 0;
            return ret;
        }
    }

    if( bcp ) {
        ret = bcp->use_charges( type, quantity );
        if( quantity <= 0 ) {
            return ret;
        }
    }

    for( const tripoint_bub_ms &p : reachable_pts ) {
        item water = finite_water::finite_liquid_from( *this, get_abs( p ) );
        if( water.typeId() != type || water.charges <= 0 || !filter( water ) ) {
            continue;
        }
        const int requested = std::min( quantity, water.charges );
        const int withdrawn = finite_water::withdraw_finite_liquid( *this, get_abs( p ), requested );
        if( withdrawn <= 0 ) {
            continue;
        }
        water.charges = withdrawn;
        ret.push_back( std::move( water ) );
        quantity -= withdrawn;
        if( quantity <= 0 ) {
            return ret;
        }
    }

    for( const tripoint_bub_ms &p : reachable_pts ) {
        if( ccb::domains::maps::accessible_items( *this,  p ) ) {
            std::list<item> tmp = i_at( p ).use_charges( *this, type, quantity, p, filter, in_tools );
            if( !tmp.empty() ) {
                ccb::domains::maps::memory_cache_itm_set_dirty( *this, p, true );
            }
            ret.splice( ret.end(), tmp );
            if( quantity <= 0 ) {
                return ret;
            }
        }

        if( has_furn( p ) ) {
            use_charges_from_furn( furn( p ).obj(), type, quantity, this, p, ret, filter, in_tools );
            if( quantity <= 0 ) {
                return ret;
            }
        }

        const optional_vpart_position vp = veh_at( p );
        if( vp ) {
            std::list<item> tmp = vp->vehicle().use_charges( *this, *vp, type, quantity, filter, in_tools );
            ret.splice( ret.end(), tmp );
            if( quantity <= 0 ) {
                return ret;
            }
        }
    }

    return ret;
}


std::list<item> map::use_charges( const tripoint_bub_ms &origin, const int range,
                                  const itype_id &type, int &quantity,
                                  const std::function<bool( const item & )> &filter,
                                  basecamp *bcp, bool in_tools )
{
    // populate a grid of spots that can be reached
    const std::vector<tripoint_bub_ms> reachable_pts = ccb::domains::maps::reachable_item_points(
                *this, origin, range, 1, 100 );
    std::list<item> ret = use_charges( reachable_pts, type, quantity, filter, bcp, in_tools );
    if( quantity <= 0 || range < pickup_range - 1 ) {
        return ret;
    }
    for( const tripoint_bub_ms &p :
         ccb::domains::maps::crafting_storage_zone_points( *this, origin, nullptr ) ) {
        if( std::find( reachable_pts.begin(), reachable_pts.end(), p ) != reachable_pts.end() ) {
            continue;
        }
        if( ccb::domains::maps::accessible_items( *this, p ) ) {
            std::list<item> tmp = i_at( p ).use_charges( *this, type, quantity, p, filter,
                                  in_tools );
            if( !tmp.empty() ) {
                ccb::domains::maps::memory_cache_itm_set_dirty( *this, p, true );
            }
            ret.splice( ret.end(), tmp );
            if( quantity <= 0 ) {
                return ret;
            }
        }
        if( has_furn( p ) && has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, p ) ) {
            use_charges_from_furn( furn( p ).obj(), type, quantity, this, p, ret, filter,
                                   in_tools );
            if( quantity <= 0 ) {
                return ret;
            }
        }
        for( const vpart_reference &cargo_vp : veh_at( p ).cargo_parts( true, true ) ) {
            std::list<item> tmp = cargo_vp.items().use_charges(
                                      *this, type, quantity, p, filter, in_tools );
            ret.splice( ret.end(), tmp );
            if( quantity <= 0 ) {
                return ret;
            }
        }
    }
    return ret;
}


units::energy ccb::domains::maps::consume_ups( map &map_self,
        const std::vector<tripoint_bub_ms> &reachable_pts,
        units::energy qty )
{
    const units::energy wanted_qty = qty;

    // populate a grid of spots that can be reached

    for( const tripoint_bub_ms &p : reachable_pts ) {
        if( !ccb::domains::maps::accessible_items( map_self, p ) ) {
            continue;
        }
        map_stack items = map_self.i_at( p );
        for( item &elem : items ) {
            if( !elem.has_flag( flag_IS_UPS ) ) {
                continue;
            }
            qty -= ccb::domains::items::energy_consume( elem, qty, &map_self, p, nullptr );
            if( qty <= 0_J ) {
                break;
            }
        }
    }

    return wanted_qty - qty;
}


units::energy ccb::domains::maps::consume_ups( map &map_self,  const tripoint_bub_ms &origin,
        const int range, units::energy qty )
{
    // populate a grid of spots that can be reached
    std::vector<tripoint_bub_ms> reachable_pts = ccb::domains::maps::reachable_item_points(
                map_self, origin, range, 1, 100 );
    ccb::domains::maps::append_crafting_storage_zone_points(
        map_self, origin, range, nullptr, reachable_pts );
    return ccb::domains::maps::consume_ups( map_self,  reachable_pts, qty );
}


std::list<std::pair<tripoint_bub_ms, item *> > ccb::domains::maps::get_rc_items( map &map_self,
        const tripoint_bub_ms &p )
{
    std::list<std::pair<tripoint_bub_ms, item *> > rc_pairs;
    tripoint_bub_ms pos;
    pos.z() = map_self.abs_sub.z();
    for( pos.x() = 0; pos.x() < MAPSIZE_X; pos.x()++ ) {
        if( p.x() != -1 && p.x() != pos.x() ) {
            continue;
        }
        for( pos.y() = 0; pos.y() < MAPSIZE_Y; pos.y()++ ) {
            if( p.y() != -1 && p.y() != pos.y() ) {
                continue;
            }
            map_stack items = map_self.i_at( pos );
            for( item &elem : items ) {
                if( elem.has_flag( flag_RADIO_ACTIVATION ) || elem.has_flag( flag_RADIO_CONTAINER ) ) {
                    rc_pairs.emplace_back( pos, &elem );
                }
            }
        }
    }

    return rc_pairs;
}


std::list<item_location> ccb::domains::maps::get_active_items_in_radius( map &map_self,
        const tripoint_bub_ms &center, int radius )
{
    return ccb::domains::maps::get_active_items_in_radius( map_self,  center, radius,
            special_item_type::none );
}


std::list<item_location> ccb::domains::maps::get_active_items_in_radius( map &map_self,
        const tripoint_bub_ms &center, int radius,
        special_item_type type )
{
    std::list<item_location> result;

    const point_bub_ms minp( center.xy() + point( -radius, -radius ) );
    const point_bub_ms maxp( center.xy() + point( radius, radius ) );

    const point_sm_ms ming( std::max( minp.x() / SEEX, 0 ),
                            std::max( minp.y() / SEEY, 0 ) );
    const point_sm_ms maxg( std::min( maxp.x() / SEEX, map_self.getmapsize() - 1 ),
                            std::min( maxp.y() / SEEY, map_self.getmapsize() - 1 ) );

    for( const tripoint_abs_sm &abs_submap_loc : map_self.indices().submaps_with_active_items ) {
        const tripoint_rel_sm submap_loc = ( abs_submap_loc - map_self.abs_sub.xy() );
        if( submap_loc.x() < ming.x() || submap_loc.y() < ming.y() ||
            submap_loc.x() > maxg.x() || submap_loc.y() > maxg.y() ) {
            continue;
        }
        const point_bub_ms sm_offset( submap_loc.x() * SEEX, submap_loc.y() * SEEY );

        submap *sm = map_self.get_submap_at_grid( submap_loc );
        if( sm == nullptr ) {
            debugmsg( "Tried get active items in radius of (%d,%d,%d) but the submap is not loaded",
                      submap_loc.x(), submap_loc.y(), submap_loc.z() );
            continue;
        }
        std::vector<item_reference> items = type == special_item_type::none ? sm->active_items.get() :
                                            sm->active_items.get_special( type );
        for( const item_reference &elem : items ) {
            const tripoint_bub_ms pos( sm_offset + elem.location, submap_loc.z() );

            if( rl_dist( pos, center ) > radius ) {
                continue;
            }

            if( elem.item_ref ) {
                result.emplace_back( map_cursor( map_self, pos ), elem.item_ref.get() );
            }
        }
    }

    return result;
}
