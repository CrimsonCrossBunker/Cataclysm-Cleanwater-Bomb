#include "domains/items/item_move.h"

#include <algorithm>
#include <cstddef>
#include <list>
#include <optional>
#include <set>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_study_loot.h"
#include "activities/activity_helpers.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/items/contents_change_handler.h"
#include "domains/crafting/crafting.h"
#include "domains/items/flag.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "sim/world/world_session_hooks.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Character &who )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    return wr->current_map();
}
} // namespace

namespace
{
constexpr size_t max_selection = 4096;

bool adjacent( const tripoint_abs_ms &origin, const tripoint_abs_ms &target )
{
    const int64_t dx = static_cast<int64_t>( target.x() ) - origin.x();
    const int64_t dy = static_cast<int64_t>( target.y() ) - origin.y();
    return origin.z() == target.z() && dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1;
}

bool usable_cargo( const vpart_reference &cargo )
{
    return cargo.part().is_available() && !cargo.part().is_cleaner_on();
}

bool destination_matches( Character &who, map &here, const item_move_selection &selection )
{
    if( who.pos_abs() != selection.origin ||
        !adjacent( selection.origin, selection.target.position ) ||
        selection.target.tool_source || !selection.target.matches( here ) ) {
        return false;
    }
    const auto pos = here.get_bub( selection.target.position );
    if( selection.cargo == 0 ) {
        return here.can_put_items_ter_furn( pos );
    }
    const optional_vpart_position target_vp = here.veh_at( pos );
    if( !target_vp || target_vp->vehicle().is_tile_cargo_locked_from( here, pos, &who ) ) {
        return false;
    }
    const auto cargo_parts = target_vp.cargo_parts( false, true );
    return std::any_of( cargo_parts.begin(), cargo_parts.end(), [&]( const vpart_reference & c ) {
        return usable_cargo( c ) && c.part().get_base().uid().get_value() == selection.cargo;
    } );
}

item_location resolve_movable( Character &who, map &here, const item_move_selection &selection,
                               const item_source &identity, int quantity )
{
    if( quantity <= 0 || identity.path.empty() ||
        ( identity.kind != "carried" && identity.kind != "map" && identity.kind != "vehicle" ) ||
        ( identity.kind != "carried" && !adjacent( selection.origin, identity.position ) ) ) {
        return item_location();
    }
    item_location source = resolve_item_source( who, here, identity );
    if( !source || source->count() < quantity || !who.can_drop( *source ).success() ||
        activity_helpers::activity_item_reserved_for_other( *source, who ) ||
        ( !source->is_owned_by( who, true ) &&
          who.get_value( "THIEF_MODE" ).str() != "THIEF_STEAL" ) ||
        ( !selection.dropping && !source->made_of_from_type( phase_id::SOLID ) ) ||
        ( selection.cargo != 0 && ccb::domains::items::is_bucket_nonempty( *( source ) ) ) ||
        ( who.is_worn( *source ) && ( source->count() != 1 || !who.can_takeoff( *source ).success() ) ) ) {
        return item_location();
    }
    if( !can_remove_from_item_pockets( who, source ) ) {
        return item_location();
    }
    if( !source.held_by( who ) ) {
        const tripoint_bub_ms pos = source.pos_bub( here );
        const tripoint_bub_ms origin = who.pos_bub( here );
        if( !here.inbounds( pos ) || !ccb::domains::maps::accessible_items( here,  pos ) ||
            ( pos != origin && !here.clear_path( origin, pos, 1, 1, 100 ) ) ||
            ( selection.dropping && !source.has_parent() ) ) {
            return item_location();
        }
        if( identity.kind == "vehicle" ) {
            item_location root = source;
            while( root.has_parent() ) {
                root = root.parent_item();
            }
            const vehicle_cursor *cursor = root.veh_cursor();
            const optional_vpart_position src_vp = here.veh_at( pos );
            if( !src_vp || src_vp->vehicle().is_tile_cargo_locked_from( here, pos, &who ) ) {
                return item_location();
            }
            const std::vector<vpart_reference> cargo_parts = src_vp.cargo_parts( false, true );
            const bool valid_cursor = cursor && cursor->part >= 0 &&
            std::any_of( cargo_parts.begin(), cargo_parts.end(), [&]( const vpart_reference & c ) {
                return &cursor->veh == &c.vehicle() &&
                       static_cast<size_t>( cursor->part ) == c.part_index() &&
                       usable_cargo( c );
            } );
            if( !valid_cursor ) {
                return item_location();
            }
        }
        if( !source.has_parent() && source.pos_abs() == selection.target.position &&
            ( ( identity.kind == "vehicle" ) == ( selection.cargo != 0 ) ) ) {
            return item_location();
        }
    }
    return source;
}

int insert_cargo( map &here, const vpart_reference &cargo, item &portion )
{
    vehicle &veh = cargo.vehicle();
    vehicle_part &part = cargo.part();
    if( portion.made_of( phase_id::LIQUID ) ) {
        return 0;
    }
    const int fits = veh.get_items( part ).amount_can_fit( portion );
    if( fits <= 0 ) {
        return 0;
    }
    const int count = std::min( portion.count(), fits );
    item fitted( portion );
    if( fitted.count_by_charges() ) {
        fitted.charges = count;
    }
    // The source validator excludes open buckets. Cargo insertion for other
    // items only updates the stack and its caches, so debit can follow it.
    const auto added = veh.add_item( here, part, fitted );
    if( !added ) {
        return 0;
    }
    craft_relocated( item_location( vehicle_cursor( veh, cargo.part_index() ), & **added ) );
    if( portion.count_by_charges() ) {
        portion.charges -= count;
    }
    return count;
}

int insert_cargo_at_tile( map &here, const std::vector<vpart_reference> &cargo_parts,
                          const int64_t preferred_uid, item &portion )
{
    int total_loaded = 0;
    const auto try_part = [&]( const vpart_reference & cand ) {
        if( !usable_cargo( cand ) ) {
            return;
        }
        const int added = insert_cargo( here, cand, portion );
        total_loaded += added;
    };
    if( preferred_uid != 0 ) {
        for( const vpart_reference &cand : cargo_parts ) {
            if( cand.part().get_base().uid().get_value() == preferred_uid ) {
                try_part( cand );
                break;
            }
        }
    }
    if( portion.count_by_charges() ? portion.charges > 0 : total_loaded == 0 ) {
        for( const vpart_reference &cand : cargo_parts ) {
            if( preferred_uid != 0 && cand.part().get_base().uid().get_value() == preferred_uid ) {
                continue;
            }
            try_part( cand );
            if( portion.count_by_charges() ? portion.charges <= 0 : total_loaded > 0 ) {
                break;
            }
        }
    }
    return total_loaded;
}

int place_item( Character &who, map &here, const item_move_selection &selection,
                item_location source, item portion )
{
    const tripoint_bub_ms dest = here.get_bub( selection.target.position );
    const optional_vpart_position dest_vp = here.veh_at( dest );
    if( selection.cargo != 0 &&
        ( !dest_vp || dest_vp->vehicle().is_tile_cargo_locked_from( here, dest, &who ) ) ) {
        return 0;
    }
    const std::vector<vpart_reference> cargo_parts =
        selection.cargo != 0 ? dest_vp.cargo_parts( false, true )
        : std::vector<vpart_reference>();
    if( who.is_worn( *source ) ) {
        std::list<item> removed;
        const character_action_guard lifetime( who );
        const auto context = here.get_context_reference();
        if( !who.takeoff( source, &removed ) || removed.empty() || !lifetime || !context ) {
            return 0;
        }
        const int count = removed.front().count();
        portion = std::move( removed.front() );
        const bool destination_available = destination_matches( who, here, selection );
        const std::vector<vpart_reference> current_cargo =
            destination_available && selection.cargo != 0 ?
            here.veh_at( here.get_bub( selection.target.position ) ).cargo_parts( false, true ) :
            std::vector<vpart_reference>();
        const int loaded = !current_cargo.empty() ?
                           insert_cargo_at_tile( here, current_cargo, selection.cargo, portion ) : 0;
        if( loaded == count ) {
            return count;
        }
        // Takeoff events already ran. Retain an item whose selected destination
        // was replaced by an event, or which does not fit there.
        if( destination_available ) {
            const item_location placed = here.add_item_or_charges_ret_loc( here.get_bub(
                                             selection.target.position ), portion, true );
            if( placed ) {
                craft_relocated( placed );
                return count;
            }
        }
        who.i_add( portion );
        return loaded;
    }

    const int loaded = !cargo_parts.empty() ?
                       insert_cargo_at_tile( here, cargo_parts, selection.cargo, portion ) : 0;
    if( loaded > 0 ) {
        if( source->count_by_charges() && source->charges > loaded ) {
            source->charges -= loaded;
            source.on_contents_changed();
        } else {
            source.remove_item();
            return loaded;
        }
    }
    if( !portion.count_by_charges() || portion.charges > 0 ) {
        item_location placed;
        const int dropped = ccb::domains::maps::transfer_item_or_charges( here,  dest, source,
                            std::move( portion ),
                            who, 1, true, &placed );
        if( placed ) {
            craft_relocated( placed );
        }
        return loaded + dropped;
    }
    return loaded;
}
} // namespace

void item_move_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "origin", origin );
    out.member( "target", target );
    out.member( "cargo", cargo );
    out.member( "dropping", dropping );
    out.member( "items", items );
    out.end_object();
}

void item_move_selection::deserialize( const JsonObject &data )
{
    data.read( "origin", origin, true );
    data.read( "target", target, true );
    cargo = data.get_int64( "cargo" );
    dropping = data.get_bool( "dropping" );
    if( data.get_array( "items" ).size() > max_selection ) {
        data.throw_error_at( "items", "Too many items to move" );
    }
    data.read( "items", items, true );
}

bool submit_client_item_move( Character &who, const drop_locations &items,
                              const tripoint_bub_ms &target, item_move_destination mode, bool dropping )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    if( wr == nullptr || wr->mp_hooks() == nullptr ||
        !wr->mp_hooks()->is_client_mode( *wr ) ||
        wr->primary_avatar() == nullptr || &who != &wr->u() ) {
        return false;
    }
    map &here = target_map( who );
    if( items.empty() || !here.inbounds( target ) ) {
        return true;
    }
    item_move_selection selection;
    selection.origin = who.pos_abs();
    selection.target = tool_activity_target::capture( here, here.get_abs( target ) );
    selection.dropping = dropping;
    if( mode != item_move_destination::ground ) {
        const optional_vpart_position vp = here.veh_at( target );
        const std::vector<vpart_reference> cparts =
            ( vp && !vp->vehicle().is_tile_cargo_locked_from( here, target, &who ) )
            ? vp.cargo_parts( false, true ) : std::vector<vpart_reference>();
        if( !cparts.empty() ) {
            selection.cargo = cparts.front().part().get_base().uid().get_value();
        } else if( mode == item_move_destination::cargo ) {
            return true;
        }
    }
    for( const auto &[source, requested] : items ) {
        if( source && source->count() > 0 && requested >= 0 ) {
            if( selection.cargo && ccb::domains::items::is_bucket_nonempty( *( source ) ) ) {
                who.add_msg_if_player( _( "Empty spillable containers before storing them in multiplayer." ) );
                continue;
            }
            const int quantity = requested > 0 && source->count_by_charges() ? requested : source->count();
            selection.items.emplace_back( capture_item_source( who, source ), quantity );
        }
    }
    if( !selection.items.empty() ) {
        wr->mp_hooks()->client_start_item_move( *wr, selection );
    }
    return true;
}

bool start_owned_item_move( Character &who, map &here, item_move_selection selection )
{
    if( who.mind().activity || who.get_moves() <= 0 || who.is_dead_state() || selection.cargo < 0 ||
        selection.items.empty() || selection.items.size() > max_selection ||
        !destination_matches( who, here, selection ) ) {
        return false;
    }
    std::set<int64_t> seen;
    for( const auto &[source, quantity] : selection.items ) {
        if( source.path.empty() || !seen.insert( source.path.back() ).second || quantity <= 0 ) {
            return false;
        }
    }
    const auto available = [&]( const auto & entry ) {
        return static_cast<bool>( resolve_movable( who, here, selection, entry.first, entry.second ) );
    };
    if( std::none_of( selection.items.begin(), selection.items.end(), available ) ) {
        return false;
    }
    if( selection.dropping ) {
        std::reverse( selection.items.begin(), selection.items.end() );
    }
    player_activity activity{ move_items_activity_actor( std::move( selection ), who.getID() ) };
    activity.set_execution( activity_execution::authoritative );
    who.assign_activity( activity );
    return static_cast<bool>( who.mind().activity );
}

void do_owned_item_move( Character &who, player_activity &activity, item_move_selection &selection )
{
    map &here = target_map( who );
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const uint64_t generation = activity.identity_generation();
    const auto active = [&]() {
        return lifetime && context && who.mind().activity.identity_generation() == generation;
    };
    // Snapshot the endpoint independently of the queue. A drop effect may
    // cancel or replace the activity while the transfer is in progress.
    item_move_selection endpoint;
    endpoint.origin = selection.origin;
    endpoint.target = selection.target;
    endpoint.cargo = selection.cargo;
    endpoint.dropping = selection.dropping;
    contents_change_handler containers;
    while( active() && who.get_moves() > 0 && !selection.items.empty() ) {
        if( !destination_matches( who, here, endpoint ) ) {
            break;
        }
        auto [identity, quantity] = std::move( selection.items.back() );
        selection.items.pop_back();
        item_location source = resolve_movable( who, here, endpoint, identity, quantity );
        if( !source ) {
            continue;
        }
        item portion( *source );
        if( portion.count_by_charges() ) {
            portion.charges = quantity;
        }
        const int distance = std::max( 1, static_cast<int>( trig_dist( source.pos_bub( here ),
                                       here.get_bub( endpoint.target.position ) ) ) );
        const int cost = endpoint.dropping ? source.obtain_cost( who, quantity ) :
                         Pickup::cost_to_move_item( who, portion ) * distance /
                         ccb::domains::character::exertion_adjusted_move_multiplier( who,  activity.exertion_level() );
        ccb::domains::items::handle_pickup_ownership( portion,  who );
        if( !active() || !destination_matches( who, here, endpoint ) ) {
            break;
        }
        source = resolve_movable( who, here, endpoint, identity, quantity );
        if( !source ) {
            continue;
        }
        containers.unseal_pocket_containing( source );
        if( !active() ) {
            break;
        }
        source = resolve_movable( who, here, endpoint, identity, quantity );
        if( !source ) {
            continue;
        }
        // Re-read the item after ownership and pocket handling, which can
        // replace its contents even when the selected UID is still live.
        const faction_id owner = portion.get_owner();
        item moving( *source );
        if( moving.get_owner() != owner ) {
            moving.set_owner( owner );
        }
        if( moving.count_by_charges() ) {
            moving.charges = quantity;
        }
        const std::string name = moving.tname();
        const int placed = place_item( who, here, endpoint, source, std::move( moving ) );
        if( !active() ) {
            break;
        }
        if( placed > 0 ) {
            who.mod_moves( -std::max( 1, cost ) );
            who.invalidate_weight_carried_cache();
            who.invalidate_crafting_inventory();
            ccb::domains::character::set_check_encumbrance( who,  true );
            who.add_msg_if_player( _( "You move %s." ), name );
        }
    }
    if( lifetime && context ) {
        containers.handle_by( who );
    }
    if( active() && ( selection.items.empty() || !destination_matches( who, here, endpoint ) ) ) {
        activity.set_to_null();
    }
}

void append_item_move_tiles( const item_move_selection &selection,
                             std::vector<tripoint_abs_ms> &changed_tiles )
{
    std::set<tripoint_abs_ms> affected{ selection.target.position };
    for( const auto &entry : selection.items ) {
        if( entry.first.kind != "carried" && adjacent( selection.origin, entry.first.position ) ) {
            affected.insert( entry.first.position );
        }
    }
    changed_tiles.insert( changed_tiles.end(), affected.begin(), affected.end() );
}
