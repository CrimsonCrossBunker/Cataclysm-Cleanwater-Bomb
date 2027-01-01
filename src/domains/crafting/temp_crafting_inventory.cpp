#include "domains/crafting/temp_crafting_inventory.h"

#include <item.h>
#include "domains/items/item_location.h"
#include "domains/items/visitable.h"
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/items/pocket_type.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vehicle_types.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"

class vehicle;

static const flag_id json_flag_IS_UPS( "IS_UPS" );
static const flag_id json_flag_PSEUDO( "PSEUDO" );

static const itype_id itype_UPS( "UPS" );

static const itype_id itype_brick_oven_pseudo( "brick_oven_pseudo" );
static const itype_id itype_butchery_tree_pseudo( "butchery_tree_pseudo" );
static const itype_id itype_fire( "fire" );

scoped_crafting_inventory_cache::scoped_crafting_inventory_cache(
    const temp_crafting_inventory &source ) : source( source ), previous( source.active_cache_ )
{
    source.active_cache_ = this;
}

scoped_crafting_inventory_cache::~scoped_crafting_inventory_cache()
{
    source.active_cache_ = previous;
}

void temp_crafting_inventory::invalidate_query_cache() const
{
    for( auto *scope = active_cache_; scope; scope = scope->previous ) {
        if( &scope->source == this ) {
            scope->amounts.reset();
            scope->charges.reset();
        }
    }
}

const std::vector<item *> *temp_crafting_inventory::cached_items( const itype_id &id,
        bool charges ) const
{
    for( auto *scope = active_cache_; scope; scope = scope->previous ) {
        if( &scope->source != this ) {
            continue;
        }
        std::optional<scoped_crafting_inventory_cache::item_index> &index =
            charges ? scope->charges : scope->amounts;
        if( !index ) {
            index.emplace();
            visit_items( [&]( item * node, item * ) {
                ( *index )[node->typeId()].push_back( node );
                if( charges && node->typeId() != itype_UPS && node->has_flag( json_flag_IS_UPS ) ) {
                    ( *index )[itype_UPS].push_back( node );
                }
                // Match scan_tool_charges: do not count ammo underneath a non-container tool.
                return !charges || node->is_container() ? VisitResponse::NEXT : VisitResponse::SKIP;
            } );
        }
        const auto found = index->find( id );
        static const std::vector<item *> empty;
        return found == index->end() ? &empty : &found->second;
    }
    return nullptr;
}

void temp_crafting_inventory::visit_type( const itype_id &id,
        const std::function<VisitResponse( item *, item * )> &func ) const
{
    if( const std::vector<item *> *matches = cached_items( id ) ) {
        for( item *node : *matches ) {
            if( func( node, nullptr ) == VisitResponse::ABORT ) {
                break;
            }
        }
    } else {
        visit_items( func );
    }
}

temp_crafting_inventory::temp_crafting_inventory( const temp_crafting_inventory &v )
    : read_only_visitable( v )
{
    items = v.items;
    for( item *it : v.item_copies ) {
        add_item_copy( *it );
    }
    items_loc = v.items_loc;
    map_crafter_faction = v.map_crafter_faction;
    max_empty_liq_cont = v.max_empty_liq_cont;
    world_ = v.world_;
}

temp_crafting_inventory &temp_crafting_inventory::operator=( const temp_crafting_inventory &v )
{
    if( this == &v ) {
        return *this;
    }
    clear();
    items = v.items;
    for( item *it : v.item_copies ) {
        add_item_copy( *it );
    }
    items_loc = v.items_loc;
    map_crafter_faction = v.map_crafter_faction;
    max_empty_liq_cont = v.max_empty_liq_cont;
    world_ = v.world_;
    return *this;
}

size_t temp_crafting_inventory::size() const
{
    return items.size() + items_loc.size() + item_copies.size();
}

void temp_crafting_inventory::clear()
{
    invalidate_query_cache();
    items.clear();
    items_loc.clear();
    map_crafter_faction.reset();
    item_copies.clear();
    temp_owned_items.clear();
    max_empty_liq_cont.clear();
    pseudo_items.clear();
    pseudo_source_names.clear();
}

void temp_crafting_inventory::add_item_ref( item &item )
{
    invalidate_query_cache();
    items.insert( &item );
}

void temp_crafting_inventory::add_item_loc( const item_location &loc )
{
    invalidate_query_cache();
    items_loc.insert( loc );
}

item &temp_crafting_inventory::add_item_copy( const item &item )
{
    invalidate_query_cache();
    const auto iter = temp_owned_items.insert( item );
    item_copies.insert( &( *iter ) );
    return *iter;
}

item &temp_crafting_inventory::add_pseudo_item( const itype_id &id )
{
    auto iter = pseudo_items.find( id );
    if( iter == pseudo_items.end() ) {
        item it( id );
        it.set_flag( json_flag_PSEUDO );
        item &it_copy = add_item_copy( it );
        pseudo_items[it.typeId()] = &it_copy;
        return it_copy;
    } else {
        return *iter->second;
    }
}

void temp_crafting_inventory::add_pseudo_source( const itype_id &id, const std::string &source )
{
    pseudo_source_names[id].insert( source );
}

const std::set<std::string> &temp_crafting_inventory::pseudo_sources( const item &it ) const
{
    static const std::set<std::string> none;
    const auto pseudo = pseudo_items.find( it.typeId() );
    if( pseudo == pseudo_items.end() || pseudo->second != &it ) {
        return none;
    }
    const auto found = pseudo_source_names.find( it.typeId() );
    return found == pseudo_source_names.end() ? none : found->second;
}

item &temp_crafting_inventory::add_pseudo_item( const item &it )
{
    auto iter = pseudo_items.find( it.typeId() );
    if( iter == pseudo_items.end() ) {
        item &it_copy = add_item_copy( it );
        pseudo_items[it.typeId()] = &it_copy;
        if( ccb::domains::items::has_ammo( it ) && !ccb::domains::items::loaded_ammo( it ).is_null() ) {
            if( ccb::domains::items::uses_magazine( it ) ) {
                ccb::domains::items::force_insert_item( it_copy,  ccb::domains::items::loaded_ammo( it ),
                                                        pocket_type::MAGAZINE_WELL );
            } else {
                ccb::domains::items::force_insert_item( it_copy,  ccb::domains::items::loaded_ammo( it ),
                                                        pocket_type::MAGAZINE );
            }
        }
        return it_copy;
    } else {
        return *iter->second;
    }
}

void temp_crafting_inventory::add_all_ref( const read_only_visitable &v )
{
    v.visit_items( [&]( item * it, item * ) {
        add_item_ref( *it );
        return VisitResponse::SKIP;
    } );
}

void temp_crafting_inventory::add_all_ref( const Character &guy )
{
    if( world_ == nullptr ) {
        world_ = guy.world();
    }
    // we are getting item_location here which requires non-const
    Character &non_const_guy = const_cast<Character &>( guy );
    if( guy.is_armed() ) {
        add_item_loc( non_const_guy.get_wielded_item() );
    }
    for( const item_location &fit : non_const_guy.inventory_state().worn.top_items_loc(
             non_const_guy ) ) {
        add_item_loc( fit );
    }
    non_const_guy.inventory_state().inv->visit_items(
    [&]( item * node, item * ) {
        add_item_loc( item_location( non_const_guy, node ) );
        return VisitResponse::SKIP;
    }
    );
}

void temp_crafting_inventory::add_all_ref( const map_cursor &cur )
{
    cur.visit_items(
    [ & ]( item * node, item * ) {
        add_item_loc( item_location( cur, node ) );
        return VisitResponse::SKIP;
    }
    );
}

void temp_crafting_inventory::add_all_ref( const vehicle_cursor &cur )
{
    cur.visit_items(
    [ & ]( item * node, item * ) {
        add_item_loc( item_location( cur, node ) );
        return VisitResponse::SKIP;
    }
    );
}

int temp_crafting_inventory::count_item( const itype_id &item_type ) const
{
    int num = 0;
    visit_type( item_type,
    [&]( item * node, item * ) {
        if( node->typeId() == item_type ) {
            num += node->count();
        }
        return VisitResponse::NEXT;
    } );
    return num;
}

void temp_crafting_inventory::form_from_zone( map &m, std::unordered_set<tripoint_abs_ms> &zone_pts,
        const Character *pl )
{
    std::vector<tripoint_bub_ms> pts;
    pts.reserve( zone_pts.size() );
    for( const tripoint_abs_ms &elem : zone_pts ) {
        pts.push_back( m.get_bub( elem ) );
    }
    form_from_map( m, pts, pl );
}

void temp_crafting_inventory::form_from_map( const tripoint_bub_ms &origin, int range,
        const Character *pl,
        bool clear_path )
{
    ccb::sim::WorldRuntime *const wr = pl != nullptr ? pl->world() : world_;
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    temp_crafting_inventory::form_from_map( &here, origin, range, pl, clear_path );
}

void temp_crafting_inventory::form_from_map( map *here, const tripoint_bub_ms &origin, int range,
        const Character *pl,
        bool clear_path )
{
    // Populate a grid of spots that can be reached
    // If we need a clear path we care about the reachability of points
    std::vector<tripoint_bub_ms> local_pts;
    if( clear_path ) {
        local_pts = ccb::domains::maps::reachable_item_points( *here, origin, range, 1, 100 );
    } else {
        // Fill reachable points with points_in_radius
        for( const tripoint_bub_ms &p : here->points_in_radius( origin, range ) ) {
            local_pts.emplace_back( p );
        }
    }
    form_from_map( *here, local_pts, pl );

    if( range < pickup_range - 1 ) {
        return;
    }
    std::set<std::pair<const vehicle *, int>> seen_cargo;
    for( const tripoint_bub_ms &p : local_pts ) {
        for( const vpart_reference &vp_cargo : here->veh_at( p ).cargo_parts( true, true ) ) {
            seen_cargo.emplace( &vp_cargo.vehicle(), static_cast<int>( vp_cargo.part_index() ) );
        }
    }
    for( const tripoint_bub_ms &p :
         ccb::domains::maps::crafting_storage_zone_points( *here, origin, pl ) ) {
        if( std::find( local_pts.begin(), local_pts.end(), p ) != local_pts.end() ) {
            continue;
        }
        if( ccb::domains::maps::accessible_items( *here, p ) ) {
            for( item &i : here->i_at( p ) ) {
                if( pl && !i.is_owned_by( *pl, true ) ) {
                    continue;
                }
                if( craft_reservation::contains_reserved( i ) ) {
                    continue;
                }
                if( !i.made_of( phase_id::LIQUID ) ) {
                    if( ccb::domains::items::empty_container( i ) &&
                        ccb::domains::items::is_watertight_container( i ) ) {
                        const int count = i.count_by_charges() ? i.charges : 1;
                        update_liq_container_count( i.typeId(), count );
                    }
                    add_item_loc( item_location( map_cursor( *here, p ), &i ) );
                }
            }
        }
        if( here->furn( p )->has_examine( iexamine::keg ) ) {
            for( item &i : here->i_at( p ) ) {
                if( i.made_of( phase_id::LIQUID ) ) {
                    add_item_loc( item_location( map_cursor( *here, p ), &i ) );
                }
            }
        }
        for( const vpart_reference &vp_cargo : here->veh_at( p ).cargo_parts( true, true ) ) {
            if( !seen_cargo.emplace( &vp_cargo.vehicle(),
                                     static_cast<int>( vp_cargo.part_index() ) ).second ) {
                continue;
            }
            for( item &it : vp_cargo.items() ) {
                if( craft_reservation::contains_reserved( here->world(), it ) ) {
                    continue;
                }
                if( ccb::domains::items::empty_container( it ) &&
                    ccb::domains::items::is_watertight_container( it ) ) {
                    const int count = it.count_by_charges() ? it.charges : 1;
                    update_liq_container_count( it.typeId(), count );
                }
                add_item_loc( item_location( vehicle_cursor( vp_cargo.vehicle(),
                                             vp_cargo.part_index() ), &it ) );
            }
        }
    }
}

bool tile_has_sufficient_sunlight( const map &m, const tripoint_bub_ms &p )
{
    if( !m.is_outside( p ) || p.z() < 0 ) {
        return false;
    }
    ccb::sim::WorldRuntime *const wr = m.world();
    cata_assert( wr != nullptr && wr->weather() != nullptr );
    const weather_type_id wtype = current_weather(
                                      *wr->weather(), m.get_abs( p ), calendar::now( wr ) );
    return incident_sun_irradiance( wr, wtype, calendar::now( wr ) ) > irradiance::high;
}

namespace
{
void add_furniture_pseudo_items( temp_crafting_inventory &inv, map &m, const tripoint_bub_ms &p,
                                 bool pseudo_tools_reserved )
{
    const furn_t &fo = m.furn( p ).obj();
    const itype_id &pseudo_id = fo.crafting_pseudo_item;
    if( pseudo_tools_reserved || !pseudo_id.is_valid() ) {
        return;
    }
    if( pseudo_id->has_flag( flag_NEEDS_SUNLIGHT ) && !tile_has_sufficient_sunlight( m, p ) ) {
        return;
    }
    item &furn_item = inv.add_pseudo_item( fo.crafting_pseudo_item );
    //~ Source of a crafting tool. %s: furniture name.
    inv.add_pseudo_source( fo.crafting_pseudo_item, string_format( _( "%s (furniture)" ), fo.name() ) );
    if( !ccb::domains::items::has_pocket_type( furn_item, pocket_type::MAGAZINE ) ) {
        return;
    }
    const bool using_ammotype = fo.has_flag( ter_furn_flag::TFLAG_AMMOTYPE_RELOAD );
    for( const itype *ammo : fo.crafting_ammo_item_types() ) {
        // NOTE: This only works if the pseudo item has a MAGAZINE pocket, not a MAGAZINE_WELL!
        itype_id ammo_id = ammo->get_id();
        // Some furniture can consume more than one item type.
        // This might be redundant now that we iterate over the ammotypes.
        const int amount = using_ammotype ?
                           count_charges_in_list( &ammo->ammo->type, m.i_at( p ), ammo_id ) :
                           count_charges_in_list( ammo, m.i_at( p ) );
        if( amount > 0 ) {
            item furn_ammo( ammo_id, calendar::now( m.world() ), amount );
            ccb::domains::items::force_insert_item( furn_item, furn_ammo, pocket_type::MAGAZINE );
        }
    }
}

void add_map_tile_items( temp_crafting_inventory &inv, map &m, const tripoint_bub_ms &p,
                         const Character *pl )
{
    if( !ccb::domains::maps::accessible_items( m, p ) ) {
        return;
    }
    for( item &i : m.i_at( p ) ) {
        // if it's *the* player requesting this from from map inventory
        // then don't allow items owned by another faction to be factored into recipe components etc.
        if( pl && !i.is_owned_by( *pl, true ) ) {
            continue;
        }
        // crafting query walks the whole tree under each entry, so a container holding
        // a reserved provider is hidden with it. before the liquid count too
        if( craft_reservation::contains_reserved( i ) ) {
            continue;
        }
        if( !i.made_of( phase_id::LIQUID ) ) {
            if( ccb::domains::items::empty_container( i ) &&
                ccb::domains::items::is_watertight_container( i ) ) {
                const int count = i.count_by_charges() ? i.charges : 1;
                inv.update_liq_container_count( i.typeId(), count );
            }
            inv.add_item_loc( item_location( map_cursor( m, p ), &i ) );
        }
    }
}
} // namespace

void temp_crafting_inventory::form_from_map( map &m, std::vector<tripoint_bub_ms> pts,
        const Character *pl )
{
    clear();
    world_ = m.world();
    if( pl ) {
        const faction *owner = pl->get_faction();
        map_crafter_faction = owner ? owner->id : faction_id::NULL_ID();
    }

    std::set<vehicle *> vehicles_found;
    std::set<tripoint_abs_ms> finite_liquid_tiles_seen;
    for( const tripoint_bub_ms &p : pts ) {
        // only this tile's pseudo tools, not its items, fire or cargo. not the union
        // with craft sites, or a craft would hide the bench it stands on
        const bool pseudo_tools_reserved =
            get_craft_reservations( m.world() ).provider_tile_reserved( m.get_abs( p ) );
        const ter_id &t = m.ter( p );
        // a temporary hack while trees are terrain
        if( !pseudo_tools_reserved && t->has_flag( ter_furn_flag::TFLAG_TREE ) ) {
            add_pseudo_item( itype_butchery_tree_pseudo );
            //~ Source of a crafting tool. %s: terrain name.
            add_pseudo_source( itype_butchery_tree_pseudo, string_format( _( "%s (terrain)" ), t->name() ) );
        }
        // Another terrible hack, as terrain can't provide pseudo items, and construction can't do multi-step furniture
        ter_id brick_oven( "t_brick_oven" );
        if( !pseudo_tools_reserved && t == brick_oven ) {
            add_pseudo_item( itype_brick_oven_pseudo );
            //~ Source of a crafting tool. %s: terrain name.
            add_pseudo_source( itype_brick_oven_pseudo, string_format( _( "%s (terrain)" ), t->name() ) );
        }
        add_furniture_pseudo_items( *this, m, p, pseudo_tools_reserved );
        add_map_tile_items( *this, m, p, pl );
        // Kludges for now!
        if( ccb::domains::maps::has_nearby_fire( m, p, 0 ) ) {
            item &fire = add_pseudo_item( itype_fire );
            fire.charges = 1;
        }
        // A finite body contributes its remaining supply only once, even when
        // several of its tiles are reachable from the crafting position.
        const tripoint_abs_ms abs_p = m.get_abs( p );
        if( finite_liquid_tiles_seen.count( abs_p ) == 0 ) {
            item water = ccb::domains::maps::liquid_from( m, p );
            if( water.is_null() ) {
                std::vector<tripoint_abs_ms> body_tiles;
                item finite = finite_water::finite_liquid_from( m, abs_p, &body_tiles );
                if( !finite.is_null() ) {
                    finite_liquid_tiles_seen.insert( body_tiles.begin(), body_tiles.end() );
                    water = std::move( finite );
                } else {
                    finite_liquid_tiles_seen.insert( abs_p );
                }
            }
            if( !water.is_null() ) {
                add_item_copy( water );
            }
        }

        // keg-kludge
        if( m.furn( p )->has_examine( iexamine::keg ) ) {
            for( item &i : m.i_at( p ) ) {
                if( i.made_of( phase_id::LIQUID ) ) {
                    add_item_loc( item_location( map_cursor( m, p ), &i ) );
                }
            }
        }

        // form from vehicle
        if( optional_vpart_position vp = m.veh_at( p ) ) {
            vp->form_inventory( m, *this, vehicles_found );
        }
    }

    pts.clear();
}

void temp_crafting_inventory::dump( std::vector<item *> &dest ) const
{
    visit_items(
    [&]( item * node, item * ) {
        dest.push_back( node );
        return VisitResponse::NEXT;
    }
    );
}

void temp_crafting_inventory::update_liq_container_count( const itype_id &id, int count )
{
    max_empty_liq_cont[id] += count;
}

bool temp_crafting_inventory::must_use_liq_container( const itype_id &id, int to_use ) const
{
    const int total = count_item( id );
    auto iter = max_empty_liq_cont.find( id );
    if( iter == max_empty_liq_cont.end() ) {
        return total > 0;
    }
    const int leftover = iter->second - to_use;
    return leftover < 0 && leftover * -1 <= total - iter->second;
}

bool temp_crafting_inventory::must_use_hallu_poison( const itype_id &id, int to_use ) const
{
    const int total = count_item( id );
    int bad = 0;
    visit_type( id,
    [&]( item * node, item * ) {
        const item &it = *node;
        if( it.typeId() == id && ( it.has_flag( flag_HIDDEN_POISON ) ||
                                   it.has_flag( flag_HIDDEN_HALLU ) ) ) {
            if( it.count_by_charges() ) {
                bad += it.charges;
            } else {
                bad += it.count();
            }
        }
        return VisitResponse::NEXT;
    }
              );
    return total - bad < to_use;
}

void temp_crafting_inventory::replace_liq_container_count( const std::map<itype_id, int> &newmap,
        bool use_max )
{
    for( const auto &it : newmap ) {
        if( !use_max || max_empty_liq_cont.find( it.first ) == max_empty_liq_cont.end() ||
            max_empty_liq_cont.at( it.first ) < it.second ) {
            max_empty_liq_cont[it.first] = it.second;
        }
    }
}
