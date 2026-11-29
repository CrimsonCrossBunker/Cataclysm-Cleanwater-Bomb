#include "activity_actor.h"
#include "activity_actor_definitions.h"

#include <climits>
#include <cstddef>
#include <iterator>
#include <unordered_set>

#include "activity_liquid_handling.h"
#include "cata_utility.h"
#include "character_action_guard.h"
#include "craft_reservation.h"
#include "debug.h"
#include "enums.h"
#include "faction.h"
#include "line.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "messages.h"
#include "player_activity.h"
#include "translations.h"
#include "trap.h"
#include "vpart_range.h"
#include "vehicle_selector.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"

static const zone_type_id zone_type_LOOT_IGNORE_FAVORITES( "LOOT_IGNORE_FAVORITES" );
static const zone_type_id zone_type_LOOT_UNSORTED( "LOOT_UNSORTED" );

static item_location sorting_source_location( const tripoint_bub_ms &source,
        const zone_sorting::zone_items::value_type &entry )
{
    if( entry.second ) {
        const auto cargo = zone_sorting::cargo_part_from_index( source, *entry.second );
        return cargo ? item_location( vehicle_cursor( cargo->vehicle(), cargo->part_index() ),
                                      entry.first ) : item_location();
    }
    return item_location( map_cursor( source ), entry.first );
}

// Native cargo insertion has no drop callback for non-spillable items. Ground
// insertion settles its source after callbacks and reports partial stacks or
// consumed items even when there is no resulting item_location.
static int transfer_sorted_item( Character &who, item_location source,
                                 const tripoint_bub_ms &destination, bool vehicle_only,
                                 bool *drop_callback = nullptr )
{
    if( !source || source->count() <= 0 || ccb::domains::items::is_bucket_nonempty( *(source) ) ) {
        return 0;
    }
    map &here = get_map();
    item copy( *source );
    activity_helpers::clear_activity_item( copy );
    const int count = copy.count();
    for( const vpart_reference &cargo : zone_sorting::cargo_parts_at( destination ) ) {
        const vehicle_cursor *current = source.veh_cursor();
        if( current && &current->veh == &cargo.vehicle() &&
            current->part == static_cast<std::ptrdiff_t>( cargo.part_index() ) ) {
            activity_helpers::clear_activity_item( *source );
            return count; // The carrier has reached the item's destination.
        }
        if( cargo.vehicle().add_item( here, cargo.part(), copy ) ) {
            source.remove_item();
            return count;
        }
    }
    if( vehicle_only ) {
        return 0;
    }
    if( source.where() == item_location::type::map && source.pos_bub( here ) == destination ) {
        activity_helpers::clear_activity_item( *source );
        return count;
    }
    if( drop_callback ) {
        *drop_callback = static_cast<bool>( copy.type->drop_action );
    }
    return ccb::domains::maps::transfer_item_or_charges( here,  destination, source, std::move( copy ), who );
}

static int sorting_unload_cost( const Character &who, units::mass mass )
{
    const int delta = units::to_gram( mass ) - units::to_gram( who.weight_capacity() );
    const int cost = 50 + ( who.is_armed() ? 20 : 0 ) + std::max( 0, delta / 100 );
    return mass > 0_gram ? std::min( 2 * std::min( 400, cost ), 500 ) : 0;
}

void zone_sort_activity_actor::return_items_to_source( Character &you,
        const tripoint_bub_ms &src_bub )
{
    const character_action_guard lifetime( you );
    const uint64_t activity_generation = you.mind().activity.identity_generation();
    const auto context = get_map().get_context_reference();
    prune_picked_items( you );
    // Purge stale item_locations (can expire if items merged during multi-turn pickup)
    auto stale = std::remove_if( picked_up_stuff.begin(), picked_up_stuff.end(),
    []( const item_location & loc ) {
        return !loc.get_item();
    } );
    if( stale != picked_up_stuff.end() ) {
        add_msg_debug( debugmode::DF_ACTIVITY,
                       "zone_sort return_items: purged %zu stale item_locations",
                       static_cast<size_t>( std::distance( stale, picked_up_stuff.end() ) ) );
        picked_up_stuff.erase( stale, picked_up_stuff.end() );
    }
    // A callback can invalidate a later handle in this batch. Keep the original
    // at its current location whenever a transfer cannot commit.
    int return_failures = 0;
    for( item_location &item : picked_up_stuff ) {
        if( item.get_item() ) {
            // Skip virtual pickup items still at source - they were never moved.
            if( const vehicle_cursor *vc = item.veh_cursor() ) {
                if( vc->veh.abs_part_pos( vc->part ) == get_map().get_abs( src_bub ) ) {
                    continue;
                }
            }
            // Keep a local handle: a drop callback can destroy this activity. NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
            item_location source = item;
            const int count = source->count();
            const int returned = transfer_sorted_item( you, source, src_bub, false );
            if( !lifetime || !context || you.mind().activity.identity_generation() != activity_generation ||
                you.mind().activity.actor.get() != this ) {
                return;
            }
            if( returned < count ) {
                // Placement failed - keep item on carrier rather than silently destroying it.
                add_msg_debug( debugmode::DF_ACTIVITY,
                               "zone_sort return_items: failed to place '%s' at source, keeping on carrier",
                               source ? source->tname() : "invalidated item" );
                return_failures++;
                continue;
            }
        }
    }
    if( return_failures > 0 ) {
        add_msg_if_player_sees( you, m_warning,
                                _( "%s couldn't return %d item(s) to source during sorting." ),
                                you.disp_name(), return_failures );
        DebugLog( D_WARNING, DC_ALL ) << "zone_sort return_items: " << return_failures
                                      << " items could not be placed at source, kept on carrier";
    }
    release_picked_items( you );
    dropoff_coords.clear();
}

void zone_sort_activity_actor::deliver_picked_items( Character &you,
        const tripoint_bub_ms &src_bub )
{
    map &here = get_map();
    const character_action_guard lifetime( you );
    const uint64_t activity_generation = you.mind().activity.identity_generation();
    const auto context = here.get_context_reference();
    const zone_manager &mgr = zone_manager::get_manager();
    const zone_query_context query = query_for( you );
    const faction_id fac_id = you.get_faction_id();
    const tripoint_abs_ms abspos = you.pos_abs();
    prune_picked_items( you );

    if( dropoff_coords.empty() || picked_up_stuff.empty() ) {
        return;
    }

    auto dest_iter = dropoff_coords.begin();
    while( dest_iter != dropoff_coords.end() ) {
        const tripoint_abs_ms drop_dest = *dest_iter;
        const tripoint_bub_ms drop_bub = here.get_bub( drop_dest );
        if( !here.inbounds( drop_bub ) || ccb::domains::maps::is_open_air( here,  drop_bub ) ||
            ( square_dist( abspos, drop_dest ) > 1 &&
              zone_sorting::route_length( you, drop_bub ) == INT_MAX ) ) {
            dest_iter = dropoff_coords.erase( dest_iter ); // No longer reachable or valid.
            continue;
        }

        // Item locations can be invalidated by inventory restacking / charge-merging
        // between pickup and delivery. Purge stale entries once, then deliver.
        auto stale = std::remove_if( picked_up_stuff.begin(), picked_up_stuff.end(),
        []( const item_location & loc ) {
            return !loc.get_item();
        } );
        if( stale != picked_up_stuff.end() ) {
            add_msg_debug( debugmode::DF_ACTIVITY,
                           "zone_sort deliver_picked_items: purged %zu stale item_locations",
                           static_cast<size_t>( std::distance( stale, picked_up_stuff.end() ) ) );
            picked_up_stuff.erase( stale, picked_up_stuff.end() );
        }
        if( picked_up_stuff.empty() ) {
            return;
        }

        // Deliver the batch. Each item is placed individually because it needs
        // its own cargo part / capacity check, but handling time is charged
        // once per destination as a bulk unload instead of per item.
        units::mass placed_mass = 0_gram;
        auto iter = picked_up_stuff.begin();
        while( iter != picked_up_stuff.end() ) {
            // Skip locations invalidated by an earlier removal in this loop;
            // their items were merged into other stacks on the carrier.
            if( !owns_picked_item( you, *iter ) ) {
                iter = picked_up_stuff.erase( iter );
                continue;
            }

            // Place item at destination directly. Zone binding
            // determines the fallback chain: vehicle-only zones skip
            // ground, everything else tries cargo then ground.
            const zone_type_id drop_zt = mgr.get_near_zone_type_for_item( **iter,
                drop_dest, 0, fac_id, iter->spoil_multiplier(), &query );
            if( drop_zt.is_null() ) {
                ++iter;
                continue;
            }
            const bool vehicle_only = drop_zt != zone_type_id::NULL_ID() &&
                                      mgr.has_vehicle( drop_zt, drop_dest, fac_id, &query ) &&
                                      !mgr.has_terrain( drop_zt, drop_dest, fac_id, &query );
            item_location source = *iter;
            const int count = source->count();
            const units::mass mass = source->weight();
            const bool distance_unpaid = square_dist( abspos, drop_dest ) > 1 &&
                                         distance_fee_charged.count( drop_dest ) == 0;
            const int placed = transfer_sorted_item( you, source, drop_bub, vehicle_only );
            placed_mass += mass * placed / count;
            if( !lifetime || !context || you.mind().activity.identity_generation() != activity_generation ||
                you.mind().activity.actor.get() != this ) {
                if( lifetime ) {
                    if( placed > 0 && distance_unpaid ) {
                        you.mod_moves( -std::min( 100 * rl_dist( src_bub, drop_bub ), 500 ) );
                    }
                    you.mod_moves( -sorting_unload_cost( you, placed_mass ) );
                }
                return;
            }
            if( placed == 0 ) {
                ++iter; // Didn't fit - remaining destinations get a chance at it.
                continue;
            }
            if( square_dist( abspos, drop_dest ) > 1 &&
                distance_fee_charged.insert( drop_dest ).second ) {
                you.mod_moves( -std::min( 100 * rl_dist( src_bub, drop_bub ), 500 ) );
            }
            if( placed < count && source ) {
                ++iter; // The unplaced remainder is still on the carrier.
            } else {
                iter = picked_up_stuff.erase( iter );
            }
        }

        // Single bulk unload cost based on the total weight delivered here,
        // mirroring the batched drop cost in zone_sorting::unload_item().
        you.mod_moves( -sorting_unload_cost( you, placed_mass ) );
        dest_iter = dropoff_coords.erase( dest_iter ); // Done dropping stuff here.
    }
}

bool zone_sort_activity_actor::try_adjacent_delivery( Character &you, item &thisitem,
        const zone_type_id &zt_id,
        const std::unordered_set<tripoint_abs_ms> &dest_set,
        const tripoint_bub_ms &src_bub,
        zone_sorting::zone_items::iterator it, bool &drop_callback )
{
    map &here = get_map();
    const zone_manager &mgr = zone_manager::get_manager();
    const zone_query_context query = query_for( you );
    const faction_id fac_id = you.get_faction_id();
    const tripoint_abs_ms abspos = you.pos_abs();
    const tripoint_abs_ms src( placement );

    item_location source = sorting_source_location( src_bub, *it );
    const character_action_guard lifetime( you );
    const uint64_t activity_generation = you.mind().activity.identity_generation();
    const auto context = here.get_context_reference();

    for( const tripoint_abs_ms &dest : dest_set ) {
        if( dest == src ) {
            continue;
        }
        if( square_dist( abspos, dest ) > 1 ) {
            continue;
        }
        const tripoint_bub_ms dest_bub = here.get_bub( dest );
        if( !here.inbounds( dest_bub ) || ccb::domains::maps::is_open_air( here,  dest_bub ) ) {
            continue;
        }
        // Vehicle-only zones don't fall back to ground placement.
        // All other zones (terrain, dual-bound) try cargo first, then ground.
        // No overflow to adjacent tiles in either case.
        const bool vehicle_only = mgr.has_vehicle( zt_id, dest, fac_id, &query ) &&
                                  !mgr.has_terrain( zt_id, dest, fac_id, &query );
        const itype_id previous_batch = last_batch_itype;
        const int handling_cost = batch_handling_cost( you, thisitem );
        const int placed = transfer_sorted_item( you, source, dest_bub, vehicle_only, &drop_callback );
        if( lifetime && placed > 0 ) {
            you.mod_moves( -handling_cost );
        }
        if( !lifetime || !context || you.mind().activity.identity_generation() != activity_generation ||
            you.mind().activity.actor.get() != this ) {
            return placed > 0;
        }
        if( placed == 0 ) {
            last_batch_itype = previous_batch;
            if( drop_callback ) {
                return false;
            }
            continue;
        }
        if( !source ) {
            num_processed--;
        }
        note_progress();
        return true;
    }
    return false;
}

std::optional<item_location> zone_sort_activity_actor::pick_up_item( Character &you,
        item &thisitem,
        zone_sorting::zone_items::iterator it,
        const tripoint_bub_ms &src_bub,
        bool &cart_or_carry_blocked,
        bool &drag_gate_fired,
        bool &knockdown_gate_fired )
{
    map &here = get_map();
    const character_action_guard lifetime( you );
    const uint64_t activity_generation = you.mind().activity.identity_generation();
    const auto context = here.get_context_reference();
    item_location source = sorting_source_location( src_bub, *it );
    if( !source ) {
        return std::nullopt;
    }
    item_location thisitem_loc;
    bool cart_at_source = false;
    if( zone_sorting::grabbed_cart( you, here ) ) {
        const tripoint_bub_ms cart_position = you.pos_bub() + you.body_state().grab_point;
        cart_at_source = ( cart_position == src_bub );
    }

    if( cart_at_source && it->second ) {
        // Virtual pickup: cart IS the transport. Leave item in cart cargo,
        // just create an item_location pointing at the original.
        const std::optional<vpart_reference> src_vp = zone_sorting::cargo_part_from_index(
                src_bub, *it->second );
        if( !src_vp ) {
            return std::nullopt;
        }
        thisitem_loc = item_location( vehicle_cursor( src_vp->vehicle(), src_vp->part_index() ),
                                      &thisitem );
        cargo_vehicle_id = src_vp->vehicle().uid().get_value();
        cargo_grab_generation = ccb::domains::character::grab_generation( you );
        activity_helpers::reserve_activity_item( you, thisitem_loc );
        virtual_pickup_active = true;
        you.mod_moves( -batch_handling_cost( you, thisitem ) );
        return thisitem_loc;
    }

    // Physical pickup: copy item to cart or inventory, remove from source.
    item copy_thisitem( thisitem );
    // Keep a pending sorting batch separate from ordinary cargo stacks.
    activity_helpers::mark_activity_item( copy_thisitem, you );
    if( zone_sorting::grabbed_cart( you, here ) ) {
        const tripoint_bub_ms cart_position = you.pos_bub() + you.body_state().grab_point;
        if( std::optional<vpart_reference> ovp = here.veh_at( cart_position ).cargo() ) {
            vehicle &veh = ovp->vehicle();
            bool drag_ok = true;
            if( drag_worst_tile ) {
                units::mass projected = veh.total_mass( here ) + copy_thisitem.weight();
                if( ccb::domains::vehicles::kinematics::drag_str_req_at( veh,  here, *drag_worst_tile, projected ) >
                    ccb::domains::character::get_arm_str( you ) ) {
                    drag_ok = false;
                }
            }
            if( drag_ok ) {
                std::optional<vehicle_stack::iterator> vehstack = veh.add_item( here, ovp->part(),
                    copy_thisitem );
                if( vehstack ) {
                    thisitem_loc = item_location( vehicle_cursor( veh, ovp->part_index() ),
                                                  &*vehstack.value() );
                    cargo_vehicle_id = veh.uid().get_value();
                    cargo_grab_generation = ccb::domains::character::grab_generation( you );
                    source.remove_item();
                }
            } else {
                // At the cart's drag limit, try carrying the item instead.
                cart_or_carry_blocked = true;
                drag_gate_fired = true;
            }
        }
    }
    if( !thisitem_loc ) {
        const zone_sorting::carry_gate_result gate =
            zone_sorting::carry_gate_check( you, copy_thisitem, !picked_up_stuff.empty() );
        if( gate != zone_sorting::carry_gate_result::ok ) {
            cart_or_carry_blocked = true;
            if( gate == zone_sorting::carry_gate_result::knockdown ) {
                knockdown_gate_fired = true;
            }
            return std::nullopt;
        }
        // Charge the batch's handling only if native placement commits. All
        // member state needed for the cost is read before acquisition events.
        const itype_id previous_batch = last_batch_itype;
        const int handling_cost = batch_handling_cost( you, copy_thisitem );
        thisitem_loc = ccb::domains::character::transfer_item_to_inventory( you,  source, copy_thisitem );
        if( lifetime && !source ) {
            you.mod_moves( -handling_cost );
        }
        if( !lifetime || !context || you.mind().activity.identity_generation() != activity_generation ||
            you.mind().activity.actor.get() != this ) {
            if( thisitem_loc ) {
                activity_helpers::clear_activity_item( *thisitem_loc );
            }
            return std::nullopt;
        }
        if( source ) {
            last_batch_itype = previous_batch;
            cart_or_carry_blocked = true;
            return std::nullopt;
        }
    } else {
        you.mod_moves( -batch_handling_cost( you, copy_thisitem ) );
    }
    num_processed--;
    if( !thisitem_loc ) {
        // Acquisition succeeded, but a callback consumed or replaced the item.
        return std::nullopt;
    }
    activity_helpers::reserve_activity_item( you, thisitem_loc );
    return thisitem_loc;
}

void zone_sort_activity_actor::stage_do( player_activity &act, Character &you )
{
    ( void )act;
    map &here = get_map();
    const character_action_guard lifetime( you );
    const uint64_t activity_generation = you.mind().activity.identity_generation();
    const auto context = here.get_context_reference();
    const auto still_sorting = [&]() {
        return lifetime && context && you.mind().activity.identity_generation() == activity_generation &&
               you.mind().activity.actor.get() == this;
    };
    const zone_manager &mgr = zone_manager::get_manager();
    const zone_query_context query = query_for( you );

    const faction_id fac_id = you.get_faction_id();
    const tripoint_abs_ms src( placement );
    const tripoint_bub_ms src_bub = here.get_bub( src );
    const tripoint_abs_ms abspos = you.pos_abs();

    add_msg_debug( debugmode::DF_ACTIVITY,
                   "zone_sort DO: pos=(%d,%d) src=(%d,%d,%d) has_dest=%d picked=%zu dropoffs=%zu",
                   you.pos_bub().x(), you.pos_bub().y(),
                   src.x(), src.y(), src.z(),
                   you.has_destination() ? 1 : 0,
                   picked_up_stuff.size(), dropoff_coords.size() );

    // Dropping off.  CCB keeps the reachability checks from route-based
    // sorting, but performs the actual delivery directly so YO remains a
    // fast sorting command instead of a walking-haul simulator.
    deliver_picked_items( you, src_bub );
    if( !still_sorting() ) {
        return;
    }

    // Reset iteration state when a batch has been fully delivered.
    // Must happen before items.begin() + num_processed arithmetic below.
    if( picked_up_stuff.empty() ) {
        virtual_pickup_active = false;
        num_processed = 0;
        distance_fee_charged.clear();
    }

    // A vehicle zone may have moved, or the operator may have disabled it.
    // Pending cargo belongs to the previous batch, but fresh pickup needs a
    // source zone that still exists at this tile.
    if( !mgr.has( zone_type_LOOT_UNSORTED, src, fac_id, &query ) ) {
        coord_set.erase( src );
        stage = THINK;
        return;
    }

    bool is_adjacent_or_closer = square_dist( you.pos_bub(), src_bub ) <= 1;
    // before we move any item, check if player is at or
    // adjacent to the loot source tile
    if( !is_adjacent_or_closer ) {
        add_msg_debug( debugmode::DF_ACTIVITY,
                       "zone_sort DO: NOT adjacent to src (dist=%d), back to THINK",
                       square_dist( you.pos_bub(), src_bub ) );
        stage = THINK;
        you.mod_moves( -1 );
        return;
    }

    zone_sorting::zone_items items = zone_sorting::populate_items( src_bub );
    std::vector<item_location> sources;
    sources.reserve( items.size() );
    for( const auto &entry : items ) {
        sources.push_back( sorting_source_location( src_bub, entry ) );
    }

    zone_sorting::unload_sort_options zone_unload_options = zone_sorting::set_unload_options( you, src,
        false, &query );

    // When the grabbed cart is at a terrain-only unsorted zone (no vehicle
    // zone), it's being used for transport - don't re-sort its cargo.
    // If there IS a vehicle zone on the cart, the user explicitly wants
    // the cart's cargo sorted.
    const bool src_has_vehicle_unsorted = mgr.has_vehicle( zone_type_LOOT_UNSORTED, src, fac_id,
        &query );
    bool skip_cart_cargo = false;
    if( !src_has_vehicle_unsorted && zone_sorting::grabbed_cart( you, here ) ) {
        const tripoint_bub_ms cart_pos = you.pos_bub() + you.body_state().grab_point;
        skip_cart_cargo = ( cart_pos == src_bub );
    }

    // Track whether any sortable item failed pickup due to carry/cart capacity.
    bool cart_or_carry_blocked = false;
    // Track whether the drag gate specifically blocked any item (no first-item
    // exception, so items can be permanently unsortable via cart).
    bool drag_gate_fired = false;
    // Track whether the knock-down gate blocked any item (item so heavy it
    // would cause the character to collapse under its weight).
    bool knockdown_gate_fired = false;
    // whether this call took anything or only staged state
    bool picked_anything_this_call = false;
    // picked_up_this_pass is a member variable that persists across do_turn
    // calls so batching still fires when move exhaustion splits pickup and
    // batching into separate turns. Reset after the batching check evaluates.
    //Skip items that have already been processed
    num_processed = std::clamp( num_processed, 0, static_cast<int>( items.size() ) );
    for( zone_sorting::zone_items::iterator it = items.begin() + num_processed; it < items.end();
         ++it ) {
        ++num_processed;
        item_location source = sources[std::distance( items.begin(), it )];
        if( !source || source.pos_bub( here ) != src_bub ) {
            continue;
        }
        it->first = source.get_item();
        item &thisitem = *it->first;

        if( it->second && skip_cart_cargo ) {
            continue;
        }

        float spoil_multiplier = 1.0f;
        if( it->second ) {
            if( const std::optional<vpart_reference> ovp =
                    zone_sorting::cargo_part_from_index( src_bub, *it->second ) ) {
                spoil_multiplier = ovp->info().cargo_spoil_multiplier / 100.0f;
            }
        }

        if( zone_sorting::sort_skip_item( you, it->first, other_activity_items,
                                          mgr.has( zone_type_LOOT_IGNORE_FAVORITES, src, fac_id, &query ),
                                          src, spoil_multiplier, nullptr, &query ) ) {
            continue;
        }

        const zone_type_id zt_id = mgr.get_near_zone_type_for_item( thisitem, abspos,
            MAX_VIEW_DISTANCE, fac_id, spoil_multiplier, &query );

        std::unordered_set<tripoint_abs_ms> dest_set =
            mgr.get_near( zt_id, abspos, MAX_VIEW_DISTANCE, &thisitem, fac_id, &query );
        // Drop count-full destinations so pickup does not bounce.
        for( auto dit = dest_set.begin(); dit != dest_set.end(); ) {
            if( zt_id != zone_type_id::NULL_ID() &&
                !zone_sorting::dest_has_capacity( *dit, zt_id, thisitem, fac_id, &query ) ) {
                dit = dest_set.erase( dit );
            } else {
                ++dit;
            }
        }

        std::optional<bool> move_and_reset = zone_sorting::unload_item( you, src,
            zone_unload_options,
            it->second ? zone_sorting::cargo_part_from_index( src_bub, *it->second ) : std::nullopt,
            it->first, dest_set, num_processed, &query );
        if( !still_sorting() || !source ) {
            return;
        }
        // out of moves, or unloaded item container was destroyed or prompted an activity restart
        if( !move_and_reset ) {
            return;
        }
        if( *move_and_reset ) {
            return;
        }

        if( zt_id == zone_type_id::NULL_ID() ) {
            // After unloading, this item isn't going anywhere else.
            continue;
        }

        // Adjacent delivery: if any destination is adjacent to the player,
        // place items directly without the full pickup-route-dropoff cycle.
        bool drop_callback = false;
        const bool delivered = try_adjacent_delivery( you, thisitem, zt_id, dest_set, src_bub, it,
            drop_callback );
        if( !still_sorting() || drop_callback ) {
            return;
        }
        if( delivered ) {
            if( you.get_moves() <= 0 || *move_and_reset ) {
                return;
            }
            continue;
        }

        // Picking up

        if( !picked_up_stuff.empty() ) {
            bool thisitem_shares_existing_dest = false;
            for( const tripoint_abs_ms &possible_dest : dropoff_coords ) {
                zone_type_id zt_dest = mgr.get_near_zone_type_for_item( thisitem, possible_dest, 0, fac_id, 1.0f,
                    &query );
                if( zt_dest == zt_id ) {
                    // Found a valid destination.
                    thisitem_shares_existing_dest = true;
                    break;
                }
            }
            if( !thisitem_shares_existing_dest ) {
                // Skip evaluating this item. If we picked it up, we would have two separate destinations. This loop only works with *one* (set of) destination.
                // Everything we're must holding for dropoff must be valid for the existing destination.
                continue;
            }
        }

        // For first item: build dropoff_coords with route probing before pickup.
        // Always rebuild - previous item may have failed pickup and left stale coords.
        if( picked_up_stuff.empty() ) {
            if( !rebuild_dropoff_coords( you, dest_set, zt_id, abspos ) ) {
                add_msg_debug( debugmode::DF_ACTIVITY,
                               "zone_sort DO: item '%s' has no routable dests (%zu checked), skip",
                               thisitem.tname(), dest_set.size() );
                continue;
            }
        }

        std::optional<item_location> maybe_picked = pick_up_item( you, thisitem, it, src_bub,
            cart_or_carry_blocked, drag_gate_fired, knockdown_gate_fired );
        if( !still_sorting() ) {
            return;
        }
        if( !maybe_picked ) {
            continue;
        }
        item_location thisitem_loc = *maybe_picked;

        if( dropoff_coords.empty() ) {
            // Defensive fallback - 4a normally handles this. Probe fresh.
            rebuild_dropoff_coords( you, dest_set, zt_id, abspos );
        }

        if( dropoff_coords.empty() ) {
            you.add_msg_if_player( m_info,
                                   _( "You have items to sort.  However, there are no valid locations to sort to." ) );
            stage = LAST;
            return;
        }

        // OK, we can sort this!
        if( std::find( picked_up_stuff.begin(), picked_up_stuff.end(), thisitem_loc ) ==
            picked_up_stuff.end() ) {
            picked_up_stuff.emplace_back( thisitem_loc );
        }
        picked_up_this_pass = true;
        picked_anything_this_call = true;
        note_progress();
        // out of moves or item was unloaded
        if( you.get_moves() <= 0 || *move_and_reset ) {
            return;
        }
    }

    if( !picked_anything_this_call && drag_gate_fired ) {
        // cart is at its drag limit and nothing here fits the character, so
        // this tile stays unusable until the load or the position changes.
        // stage_think clears unreachable_sources on either
        unreachable_sources.emplace( src );
    }

    if( picked_up_stuff.empty() ) {
        if( drag_gate_fired ) {
            you.add_msg_if_player( m_info,
                                   _( "Could not sort some items: the cart would be too heavy to drag." ) );
        }
        if( knockdown_gate_fired ) {
            you.add_msg_if_player( m_info,
                                   _( "Could not sort some items: too heavy to carry." ) );
        }
        bool cart_at_source = false;
        if( zone_sorting::grabbed_cart( you, here ) ) {
            const tripoint_bub_ms cart_pos = you.pos_bub() + you.body_state().grab_point;
            cart_at_source = ( cart_pos == src_bub );
        }
        if( cart_or_carry_blocked && cart_at_source ) {
            // Items exist and are sortable, but cart is on source tile blocking
            // vehicle pickup and inventory couldn't hold them. Don't erase -
            // mark unreachable so THINK skips until state changes.
            add_msg_debug( debugmode::DF_ACTIVITY,
                           "zone_sort DO: cart on source blocked sortable items" );
            unreachable_sources.emplace( src );
        } else {
            // No items picked up - remove source to prevent infinite THINK/DO loop.
            add_msg_debug( debugmode::DF_ACTIVITY,
                           "zone_sort DO: no items picked up at src, erasing src, back to THINK" );
            coord_set.erase( src );
        }
        stage = THINK;
        you.mod_moves( -1 );
        dropoff_coords.clear();
    } else if( !dropoff_coords.empty() && !you.has_destination() )  {
        // Purge item_locations invalidated by inventory restacking.
        auto stale = std::remove_if( picked_up_stuff.begin(), picked_up_stuff.end(),
        []( const item_location & loc ) {
            return !loc.get_item();
        } );
        if( stale != picked_up_stuff.end() ) {
            add_msg_debug( debugmode::DF_ACTIVITY,
                           "zone_sort DO: purged %zu stale item_locations from picked_up_stuff",
                           static_cast<size_t>( std::distance( stale, picked_up_stuff.end() ) ) );
            picked_up_stuff.erase( stale, picked_up_stuff.end() );
        }
        if( picked_up_stuff.empty() ) {
            // All items merged into stacks, nothing to deliver.
            add_msg_debug( debugmode::DF_ACTIVITY,
                           "zone_sort DO: all picked items lost (merged?), back to THINK" );
            coord_set.erase( src );
            stage = THINK;
            you.mod_moves( -1 );
            dropoff_coords.clear();
            return;
        }

        picked_up_this_pass = false;

        tripoint_abs_ms destination;
        if( !find_dropoff_destination( you, src_bub, destination ) ) {
            add_msg( m_bad, _( "None of the items picked up can be sorted because they won't fit anywhere." ) );
            return_items_to_source( you, src_bub );
            if( !still_sorting() ) {
                return;
            }
            unreachable_sources.emplace( src );
            stage = THINK;
            you.mod_moves( -1 );
            return;
        }

        add_msg_debug( debugmode::DF_ACTIVITY,
                       "zone_sort DO: fast delivery to dest (%d,%d,%d) with %zu items",
                       destination.x(), destination.y(), destination.z(),
                       picked_up_stuff.size() );
        return;

    } else if( !you.has_destination() ) {
        // This can happen legitimately when all destination zones are full
        // (e.g. vehicle-only dest with full cargo). Return items and move on.
        return_items_to_source( you, src_bub );
        if( !still_sorting() ) {
            return;
        }
        unreachable_sources.emplace( src );
        stage = THINK;
        you.mod_moves( -1 );
    }
}

