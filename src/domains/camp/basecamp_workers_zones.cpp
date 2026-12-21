#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <unordered_set>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/map/clzones.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_iterator.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/mapdata.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"

static const flag_id json_flag_PSEUDO( "PSEUDO" );
static const zone_type_id zone_type_CAMP_STORAGE( "CAMP_STORAGE" );

// available companion list manipulation
// get all the companions currently performing missions at this camp
void basecamp::reset_camp_workers()
{
    camp_workers.clear();
    if( world() == nullptr || world()->overmaps() == nullptr ) {
        return;
    }
    overmapbuffer &omb = *world()->overmaps();
    for( const auto &elem : omb.get_companion_mission_npcs() ) {
        npc_companion_mission c_mission = elem->get_companion_mission();
        if( c_mission.position == omt_pos && c_mission.role_id == "FACTION_CAMP" ) {
            camp_workers.push_back( elem );
        }
    }
}

void basecamp::add_assignee( character_id id )
{
    cata_assert( world() != nullptr && world()->overmaps() != nullptr );
    overmapbuffer &omb = *world()->overmaps();
    npc_ptr npc_to_add = omb.find_npc( id );
    if( !npc_to_add ) {
        debugmsg( "cant find npc to assign to basecamp, on the overmap_buffer" );
        return;
    }
    npc_to_add->assigned_camp = omt_pos;
    assigned_npcs.push_back( npc_to_add );
}

bool basecamp::assign_exact_worker( const npc_ptr &worker )
{
    constexpr std::size_t maximum_platform_workers = 256;
    if( !worker || !worker->getID().is_valid() || worker->is_dead() ||
        !is_valid() || assigned_npcs.size() >= maximum_platform_workers ) {
        return false;
    }
    if( worker->assigned_camp || has_exact_worker( *worker ) ) {
        return false;
    }
    std::vector<npc_ptr> staged = assigned_npcs;
    staged.push_back( worker );
    worker->assigned_camp = omt_pos;
    assigned_npcs.swap( staged );
    return true;
}

bool basecamp::recall_exact_worker( const npc_ptr &worker )
{
    if( !worker || !worker->getID().is_valid() || worker->is_dead() ||
        !worker->assigned_camp || *worker->assigned_camp != omt_pos ) {
        return false;
    }
    const auto found = std::find_if(
                           assigned_npcs.begin(), assigned_npcs.end(),
    [&worker]( const npc_ptr & assigned ) {
        return assigned && assigned.get() == worker.get();
    } );
    if( found == assigned_npcs.end() ) {
        return false;
    }
    std::vector<npc_ptr> staged = assigned_npcs;
    staged.erase( staged.begin() + std::distance( assigned_npcs.begin(), found ) );
    worker->assigned_camp = std::nullopt;
    assigned_npcs.swap( staged );
    return true;
}

bool basecamp::has_exact_worker( const npc &worker ) const noexcept
{
    return std::any_of(
               assigned_npcs.begin(), assigned_npcs.end(),
    [&worker]( const npc_ptr & assigned ) {
        return assigned && assigned.get() == &worker;
    } );
}

std::size_t basecamp::exact_worker_count() const noexcept
{
    return assigned_npcs.size();
}

void basecamp::remove_assignee( character_id id )
{
    cata_assert( world() != nullptr && world()->overmaps() != nullptr );
    overmapbuffer &omb = *world()->overmaps();
    npc_ptr npc_to_remove = omb.find_npc( id );
    if( !npc_to_remove ) {
        debugmsg( "cant find npc to remove from basecamp, on the overmap_buffer" );
        return;
    }
    npc_to_remove->assigned_camp = std::nullopt;
    assigned_npcs.erase( std::remove( assigned_npcs.begin(), assigned_npcs.end(), npc_to_remove ),
                         assigned_npcs.end() );
}

void basecamp::validate_assignees()
{
    std::vector<npc_ptr>::iterator iter = assigned_npcs.begin();
    while( iter != assigned_npcs.end() ) {
        if( !( *iter ) || !( *iter )->assigned_camp || *( *iter )->assigned_camp != omt_pos ) {
            iter = assigned_npcs.erase( iter );
        } else {
            ++iter;
        }
    }
    if( world() != nullptr && world()->overmaps() != nullptr ) {
        overmapbuffer &omb = *world()->overmaps();
        for( character_id elem : ccb::domains::game::get_follower_list( *world() ) ) {
            npc_ptr npc_to_add = omb.find_npc( elem );
            if( !npc_to_add ) {
                continue;
            }
            if( std::find( assigned_npcs.begin(), assigned_npcs.end(),
                           npc_to_add ) != assigned_npcs.end() ) {
                continue;
            } else {
                if( npc_to_add->assigned_camp && *npc_to_add->assigned_camp == omt_pos ) {
                    assigned_npcs.push_back( npc_to_add );
                }
            }
        }
    }
    // remove duplicates - for legacy handling.
    std::sort( assigned_npcs.begin(), assigned_npcs.end() );
    auto last = std::unique( assigned_npcs.begin(), assigned_npcs.end() );
    assigned_npcs.erase( last, assigned_npcs.end() );
}

std::vector<npc_ptr> basecamp::get_npcs_assigned()
{
    validate_assignees();
    return assigned_npcs;
}

void basecamp::hide_mission( ui_mission_id id )
{
    const base_camps::direction_data &base_data = base_camps::all_directions.at( id.id.dir.value() );
    for( ui_mission_id &miss_id : hidden_missions[size_t( base_data.tab_order )] ) {
        if( is_equal( miss_id, id ) ) {
            return;
        }  //  The UI shouldn't allow us to hide something already hidden, but check anyway.
    }
    hidden_missions[size_t( base_data.tab_order )].push_back( id );
}

void basecamp::reveal_mission( ui_mission_id id )
{
    const base_camps::direction_data &base_data = base_camps::all_directions.at( id.id.dir.value() );
    for( auto it = hidden_missions[size_t( base_data.tab_order )].begin();
         it != hidden_missions[size_t( base_data.tab_order )].end(); it++ ) {
        if( is_equal( id.id, it->id ) ) {
            hidden_missions[size_t( base_data.tab_order )].erase( it );
            return;
        }
    }
    debugmsg( "Trying to reveal revealed mission.  Has no effect." );
}

bool basecamp::is_hidden( ui_mission_id id )
{
    if( hidden_missions.empty() ) {
        return false;
    }

    if( !id.id.dir ) {
        return false;
    }

    const base_camps::direction_data &base_data = base_camps::all_directions.at( id.id.dir.value() );
    for( ui_mission_id &miss_id : hidden_missions[size_t( base_data.tab_order )] ) {
        if( is_equal( miss_id, id ) ) {
            return true;
        }
    }
    return false;
}

// get the subset of companions working on a specific task
comp_list basecamp::get_mission_workers( const mission_id &miss_id, bool contains )
{
    comp_list available;
    for( const auto &elem : camp_workers ) {
        npc_companion_mission c_mission = elem->get_companion_mission();
        if( is_equal( c_mission.miss_id, miss_id ) ||
            ( contains && c_mission.miss_id.id == miss_id.id &&
              c_mission.miss_id.dir == miss_id.dir ) ) {
            available.push_back( elem );
        }
    }
    return available;
}


std::list<item> basecamp::use_charges( const itype_id &fake_id, int &quantity )
{
    std::list<item> ret;
    if( quantity <= 0 ) {
        return ret;
    }
    for( basecamp_resource &bcp_r : resources ) {
        if( bcp_r.fake_id == fake_id ) {
            item camp_item( bcp_r.fake_id, calendar::turn_zero );
            camp_item.charges = std::min( bcp_r.available, quantity );
            quantity -= camp_item.charges;
            bcp_r.available -= camp_item.charges;
            bcp_r.consumed += camp_item.charges;
            ret.push_back( camp_item );
            if( quantity <= 0 ) {
                break;
            }
        }
    }
    return ret;
}


void basecamp::form_storage_zones( map &here, const tripoint_abs_ms &abspos )
{
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->zones() != nullptr );
    zone_manager &mgr = *rt->zones();
    if( ccb::domains::maps::check_vehicle_zones( here,  here.get_abs_sub().z() ) ) {
        mgr.cache_vzones();
    }
    // NPC camps may never have had bb_pos registered
    validate_bb_pos( project_to<coords::ms>( omt_pos ) );
    tripoint_bub_ms src_loc = here.get_bub( bb_pos ) + point::north;
    std::vector<tripoint_abs_ms> possible_liquid_dumps;
    if( mgr.has_near( zone_type_CAMP_STORAGE, abspos, MAX_VIEW_DISTANCE ) ) {
        const std::vector<const zone_data *> zones = mgr.get_near_zones( zone_type_CAMP_STORAGE, abspos,
            MAX_VIEW_DISTANCE, get_owner() );
        // Find the nearest unsorted zone to dump objects at
        if( !zones.empty() ) {
            std::unordered_set<tripoint_abs_ms> src_set;
            for( const zone_data *zone : zones ) {
                for( const tripoint_abs_ms &p : tripoint_range<tripoint_abs_ms>(
                         zone->get_start_point(), zone->get_end_point() ) ) {
                    src_set.emplace( p );
                }
            }
            set_storage_tiles( src_set );
            src_loc = here.get_bub( zones.front()->get_center_point() );
        }
        for( const zone_data *zone : zones ) {
            if( zone->get_type() == zone_type_CAMP_STORAGE ) {
                for( const tripoint_abs_ms &p : tripoint_range<tripoint_abs_ms>(
                         zone->get_start_point(), zone->get_end_point() ) ) {
                    if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_LIQUIDCONT, here.get_bub( p ) ) ) {
                        possible_liquid_dumps.emplace_back( p );
                    }
                }
            }
        }
    }
    set_dumping_spot( here.get_abs( src_loc ) );
    set_liquid_dumping_spot( possible_liquid_dumps );

}
void basecamp::form_crafting_inventory( map &target_map )
{
    _inv.clear();
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : target_map.world();
    if( rt != nullptr && rt->zones() != nullptr ) {
        zone_manager &mgr = *rt->zones();
        map &here = rt->active_map_context() != nullptr ? rt->current_map() : target_map;
        if( ccb::domains::maps::check_vehicle_zones( here, here.get_abs_sub().z() ) ) {
            mgr.cache_vzones();
        }
    }
    if( !src_set.empty() ) {
        _inv.form_from_zone( target_map, src_set, nullptr );
    }
    /*
     * something of a hack: add the resources we know the camp has
     * the hacky part is that we're adding resources based on the camp's flags, which were
     * generated based on upgrade missions, instead of having resources added when the
     * map changes
     */
    // make sure the array is empty
    fuels.clear();
    for( const itype_id &fuel_id : fuel_types ) {
        basecamp_fuel bcp_f;
        bcp_f.ammo_id = fuel_id;
        fuels.emplace_back( bcp_f );
    }

    // find available fuel

    for( const tripoint_abs_ms &abs_ms_pt : src_set ) {
        const tripoint_bub_ms &pt = target_map.get_bub( abs_ms_pt );
        if( ccb::domains::maps::accessible_items( target_map,  pt ) ) {
            for( const item &i : target_map.i_at( pt ) ) {
                for( basecamp_fuel &bcp_f : fuels ) {
                    if( bcp_f.ammo_id == i.typeId() ) {
                        bcp_f.available += i.charges;
                        break;
                    }
                }
            }
        }

    }
    for( basecamp_resource &bcp_r : resources ) {
        bcp_r.consumed = 0;
        item camp_item( bcp_r.fake_id, calendar::turn_zero );
        camp_item.set_flag( json_flag_PSEUDO );
        if( !bcp_r.ammo_id.is_null() ) {
            for( basecamp_fuel &bcp_f : fuels ) {
                if( bcp_f.ammo_id == bcp_r.ammo_id ) {
                    if( bcp_f.available > 0 ) {
                        bcp_r.available = bcp_f.available;
                        camp_item = camp_item.ammo_set( bcp_f.ammo_id, bcp_f.available );
                    }
                    break;
                }
            }
        }
        _inv.add_item_copy( camp_item );
    }

    //  We're potentially adding the same item multiple times if present in multiple expansions,
    //  but we're already that with the resources above. The resources are stored in expansions
    //  rather than in a common pool to allow them to apply only to their respective expansion
    //  in the future.
    for( auto &expansion : expansions ) {
        for( itype_id &it : expansion.second.available_pseudo_items ) {
            item camp_item = item( it );
            if( camp_item.is_magazine() ) {
                for( basecamp_fuel &bcp_f : fuels ) {
                    if( ccb::domains::items::can_reload_with( camp_item,  item( bcp_f.ammo_id ), false ) ) {
                        if( bcp_f.available > 0 ) {
                            camp_item = camp_item.ammo_set( bcp_f.ammo_id, bcp_f.available );
                        }
                        break;
                    }
                }
            }

            _inv.add_item_copy( camp_item );
        }
    }
}

map &basecamp::get_camp_map()
{
    cata_assert( world() != nullptr );
    if( by_radio ) {
        if( !camp_map.map_ ) {
            camp_map.map_ = std::make_unique<map>();
            camp_map.map_->bind_world( world() );
            camp_map.map_->load( project_to<coords::sm>( omt_pos ) - point( 5, 5 ), false );
        }
        return *camp_map.map_;
    }
    return world()->current_map();
}

void basecamp::unload_camp_map()
{
    if( camp_map.map_ ) {
        camp_map.map_.reset();
    }
}

