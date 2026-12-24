#include "activities/activity_actor.h"
#include "sim/session/viewport_presentation_port.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_sort_mount.h"
#include "activities/actor_defs_zone_multi.h"

#include <climits>
#include <cstddef>
#include <stdexcept>
#include <unordered_set>

#include "activities/activity_liquid_handling.h"
#include "domains/systems/cached_options.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/construction.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/crafting/crafting_internal.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}
} // namespace

static const zone_type_id zone_type_LOOT_UNSORTED( "LOOT_UNSORTED" );

static constexpr int zone_sort_batch_discount_divisor = 4;
// Floor per item so batch handling never becomes free.
static constexpr int zone_sort_batch_min_cost = 10;

int zone_sort_activity_actor::batch_handling_cost( Character &you, const item &it )
{
    int cost = ccb::domains::character::item_handling_cost( you,  it, true, INVENTORY_HANDLING_PENALTY,
               -1,
               /*bulk_cost=*/true );
    if( it.typeId() == last_batch_itype ) {
        cost = std::max( zone_sort_batch_min_cost, cost / zone_sort_batch_discount_divisor );
    } else {
        last_batch_itype = it.typeId();
    }
    return cost;
}

void zone_sort_activity_actor::update_other_activity_items( const ccb::sim::WorldRuntime *world )
{
    other_activity_items.clear();
    if( world == nullptr ) {
        return;
    }

    //store other activity items so they aren't sorted later
    if( world->creatures() != nullptr ) {
        for( const npc &guy : world->creatures()->all_npcs() ) {
            if( !guy.mind().activity.targets.empty() ) {
                for( const item_location &target : guy.mind().activity.targets ) {
                    other_activity_items.push_back( target );
                }
            }
        }
    }
    if( const Character *player = world->primary_character() ) {
        for( const item_location &target : player->mind().activity.targets ) {
            other_activity_items.push_back( target );
        }
    }
}

bool zone_sort_activity_actor::owns_picked_item( const Character &who,
        const item_location &loc ) const
{
    if( !loc || loc->count() <= 0 ||
        activity_helpers::activity_item_reserved_for_other( *loc, who ) ) {
        return false;
    }
    if( loc.carrier() ) {
        return loc.carrier() == &who && who.has_item( *loc );
    }
    const vehicle *cart = zone_sorting::grabbed_cart( who, target_map( who ) );
    const vehicle_cursor *cursor = loc.veh_cursor();
    if( !cart || !cursor || &cursor->veh != cart ||
        cart->uid().get_value() != cargo_vehicle_id ||
        ccb::domains::character::grab_generation( who ) != cargo_grab_generation ||
        cursor->part < 0 || cursor->part >= cart->part_count() || cart->part( cursor->part ).removed ) {
        return false;
    }
    const vehicle_stack items = cart->get_items( cart->part( cursor->part ) );
    return std::any_of( items.begin(), items.end(), [&]( const item & entry ) {
        return &entry == loc.get_item();
    } );
}

void zone_sort_activity_actor::prune_picked_items( Character &who )
{
    // Migration for an older saved batch. Bind its still-held carrier once;
    // never infer ownership from a replacement cart at the old coordinates.
    if( cargo_vehicle_id == 0 ) {
        if( const vehicle *cart = zone_sorting::grabbed_cart( who, target_map( who ) ) ) {
            cargo_vehicle_id = cart->uid().get_value();
            cargo_grab_generation = ccb::domains::character::grab_generation( who );
        }
    }
    picked_up_stuff.erase( std::remove_if( picked_up_stuff.begin(), picked_up_stuff.end(),
    [&]( item_location & loc ) {
        if( owns_picked_item( who, loc ) ) {
            return false;
        }
        if( loc && activity_helpers::activity_item_owned_by( *loc, who ) ) {
            activity_helpers::clear_activity_item( *loc );
        }
        return true;
    } ), picked_up_stuff.end() );
    if( picked_up_stuff.empty() ) {
        cargo_vehicle_id = 0;
        cargo_grab_generation = 0;
    }
}

void zone_sort_activity_actor::release_picked_items( Character &who )
{
    for( item_location &loc : picked_up_stuff ) {
        if( loc && activity_helpers::activity_item_owned_by( *loc, who ) ) {
            activity_helpers::clear_activity_item( *loc );
        }
    }
    picked_up_stuff.clear();
    cargo_vehicle_id = 0;
    cargo_grab_generation = 0;
}

void zone_sort_activity_actor::do_turn( player_activity &act, Character &you )
{
    if( zone_owner.is_valid() && zone_owner != you.getID() ) {
        act.set_to_null();
        return;
    }
    if( you.get_grab_type() != object_type::NONE &&
        !ccb::domains::character::validate_grab( you,  target_map( you ) ) ) {
        you.grab( object_type::NONE );
    }
    const character_action_guard lifetime( you );
    if( !personal_origin ) {
        personal_origin = you.pos_abs();
    }
    update_other_activity_items( you.world() );
    // Save viewport state before base call. For NPCs, revert_after_activity()
    // replaces the activity and destroys this actor before returning.
    const bool had_viewport = viewport_was_active;
    const int saved_zoom = viewport_saved_zoom;
    zone_activity_actor::do_turn( act, you );
    if( !lifetime ) {
        return;
    }

    // True completion: activity nulled AND no auto-move destination pending.
    // route_to_destination sets destination before nulling; true end does not.
    // vp_active catches same-turn completion where had_viewport is stale.
    ccb::domains::character::zone_sort_viewport_t *const vp = you.zone_sort_viewport_ptr();
    const bool vp_active = vp != nullptr && vp->active;
    if( act.is_null() && !you.has_destination() ) {
        if( ( had_viewport || vp_active ) && !test_mode ) {
            const int restore_zoom = vp_active ?
                                     vp->saved_zoom : saved_zoom;
            ccb::sim::session::set_zoom( restore_zoom );
            ccb::sim::session::mark_main_ui_resize();
        }
        if( vp_active ) {
            *vp = {};
        }
    }
}

void zone_sort_activity_actor::canceled( player_activity &, Character &you )
{
    release_picked_items( you );
    restore_viewport( you );
}

void zone_sort_activity_actor::restore_viewport( Character &you )
{
    if( !viewport_was_active ||
        you.world() == nullptr || &you != you.world()->primary_avatar() ) {
        return;
    }
    if( !test_mode ) {
        ccb::sim::session::set_zoom( viewport_saved_zoom );
        ccb::sim::session::mark_main_ui_resize();
    }
    if( ccb::domains::character::zone_sort_viewport_t *vp = you.zone_sort_viewport_ptr() ) {
        *vp = {};
    }
    viewport_was_active = false;
}

void zone_sort_activity_actor::stage_init( player_activity &, Character &you )
{
    if( you.world() == nullptr || you.world()->zones() == nullptr ) {
        return;
    }
    zone_manager &mgr = *you.world()->zones();
    if( !personal_origin ) {
        personal_origin = you.pos_abs();
    }
    const zone_query_context query = query_for( you );
    coord_set.clear();
    unreachable_sources.clear();
    const faction_id fac = you.get_faction_id();
    for( const tripoint_abs_ms &p :
         mgr.get_near( zone_type_LOOT_UNSORTED, you.pos_abs(), MAX_VIEW_DISTANCE, nullptr, fac, &query ) ) {
        coord_set.insert( p );
    }

    if( ccb::domains::character::zone_sort_viewport_t *vp = you.zone_sort_viewport_ptr();
        vp != nullptr && !coord_set.empty() ) {
        viewport_was_active = true;
        viewport_saved_zoom = ccb::sim::session::get_zoom();

        zone_sorting::viewport_bbox bbox = zone_sorting::calc_zone_bbox( coord_set );
        const auto [tw_w, tw_h] = ccb::sim::session::terrain_window_size();
        int target = zone_sorting::calc_target_zoom(
                         bbox.width(), bbox.height(),
                         tw_w, tw_h,
                         viewport_saved_zoom, viewport_saved_zoom );

        vp->active = true;
        vp->center = bbox.centroid;
        vp->target_zoom = target;
        vp->saved_zoom = viewport_saved_zoom;
        vp->bbox_min = bbox.min_corner;
        vp->bbox_max = bbox.max_corner;
        if( !test_mode ) {
            ccb::sim::session::set_zoom( target );
            ccb::sim::session::mark_main_ui_resize();
        }
    }

    stage = THINK;
}

namespace
{

std::vector<tripoint_abs_ms> sort_zone_sort_sources(
    Character &you, const map &here,
    const std::unordered_set<tripoint_abs_ms> &coord_set,
    std::unordered_set<tripoint_abs_ms> &unreachable_sources )
{
    // Sort sources by A* route distance. Pre-sort by Chebyshev (lower bound),
    // compute A* lazily, stop when chebyshev > best_route + 1.
    // Tiles past the cutoff are appended in Chebyshev order as fallback.
    std::vector<std::pair<int, tripoint_abs_ms>> candidates;
    candidates.reserve( coord_set.size() );
    for( const tripoint_abs_ms &p : coord_set ) {
        if( unreachable_sources.count( p ) ) {
            continue;
        }
        candidates.emplace_back( square_dist( you.pos_abs(), p ), p );
    }
    std::sort( candidates.begin(), candidates.end(),
    []( const std::pair<int, tripoint_abs_ms> &a, const std::pair<int, tripoint_abs_ms> &b ) {
        return a.first < b.first;
    } );

    std::vector<std::pair<int, tripoint_abs_ms>> computed;
    computed.reserve( candidates.size() );
    std::vector<tripoint_abs_ms> oob_tiles; // out-of-bounds, handled by iteration loop
    int best_route = INT_MAX;
    size_t cutoff = candidates.size();

    for( size_t i = 0; i < candidates.size(); i++ ) {
        const int cheb = candidates[i].first;
        if( best_route != INT_MAX && cheb > best_route + 1 ) {
            cutoff = i;
            break;
        }
        const tripoint_bub_ms p_bub = here.get_bub( candidates[i].second );
        if( !here.inbounds( p_bub ) ) {
            // Skip OOB tiles here - route_with_grab can't clip them.
            // The iteration loop's !inbounds() handler will route closer.
            oob_tiles.emplace_back( candidates[i].second );
            continue;
        }
        if( cheb <= 1 ) {
            // Already adjacent - no pathfinding needed
            computed.emplace_back( 0, candidates[i].second );
            best_route = 0;
        } else {
            const int dist = zone_sorting::route_length( you, p_bub );
            // Budget: each route probe costs 1 move to prevent unbounded
            // A* work in a single frame. Charged before the INT_MAX check
            // because unreachable probes explore the full search space.
            you.mod_moves( -1 );
            if( you.get_moves() <= 0 ) {
                if( dist != INT_MAX ) {
                    computed.emplace_back( dist, candidates[i].second );
                } else {
                    unreachable_sources.emplace( candidates[i].second );
                }
                cutoff = i + 1;
                break;
            }
            if( dist == INT_MAX ) {
                unreachable_sources.emplace( candidates[i].second );
                continue;
            }
            computed.emplace_back( dist, candidates[i].second );
            best_route = std::min( best_route, dist );
        }
    }

    // Sort the computed portion by actual route distance
    std::sort( computed.begin(), computed.end(),
    []( const std::pair<int, tripoint_abs_ms> &a, const std::pair<int, tripoint_abs_ms> &b ) {
        return a.first < b.first;
    } );

    // Build final list: route-sorted, then remaining in Chebyshev order, then OOB tiles
    std::vector<tripoint_abs_ms> src_sorted;
    src_sorted.reserve( candidates.size() );
    for( const auto &entry : computed ) {
        src_sorted.emplace_back( entry.second );
    }
    for( size_t i = cutoff; i < candidates.size(); i++ ) {
        if( !unreachable_sources.count( candidates[i].second ) ) {
            src_sorted.emplace_back( candidates[i].second );
        }
    }
    for( const tripoint_abs_ms &p : oob_tiles ) {
        src_sorted.emplace_back( p );
    }
    return src_sorted;
}

} // namespace

bool zone_sort_activity_actor::stage_think( player_activity &act, Character &you )
{
    const map &here = target_map( you );
    const zone_query_context query = query_for( you );

    num_processed = 0;
    virtual_pickup_active = false;
    picked_up_this_pass = false;
    // Clear stale state from previous source. Fresh destinations are computed
    // in stage_do when items are picked up from the new source.
    dropoff_coords.clear();
    release_picked_items( you );
    distance_fee_charged.clear();
    drag_worst_tile.reset();

    // Clear unreachable_sources when position or grab state changed -
    // both affect which tiles are reachable. force_clear_unreachable handles
    // fresh construction and deserialization (default values could match state).
    const object_type cur_grab_type = you.get_grab_type();
    const tripoint_rel_ms cur_grab_point = you.body_state().grab_point;
    if( force_clear_unreachable ||
        you.pos_abs() != last_think_position ||
        cur_grab_type != last_think_grab_type ||
        cur_grab_point != last_think_grab_point ||
        ccb::domains::character::grab_generation( you ) != last_think_grab_generation ) {
        unreachable_sources.clear();
        force_clear_unreachable = false;
    }
    last_think_position = you.pos_abs();
    last_think_grab_type = cur_grab_type;
    last_think_grab_point = cur_grab_point;
    last_think_grab_generation = ccb::domains::character::grab_generation( you );

    const std::vector<tripoint_abs_ms> src_sorted =
        sort_zone_sort_sources( you, here, coord_set, unreachable_sources );

    // iterate over zone positions and look for items to move
    for( const tripoint_abs_ms &src : src_sorted ) {
        placement = src;

        const tripoint_bub_ms src_bub = here.get_bub( src );
        if( !here.inbounds( src_bub ) ) {
            if( zone_sorting::sorter_out_of_bounds( you, *this ) ) {
                return false;
            }
            zero_move_dispatches = 0;
            if( !zone_sorting::route_to_destination( you, act, src_bub, stage ) ) {
                unreachable_sources.emplace( src );
                continue;
            }
            return false;
        }

        bool ignore_contents = zone_sorting::ignore_contents( you, src, &query );

        if( zone_sorting::ignore_zone_position( you, src, ignore_contents, &query ) ) {
            coord_set.erase( src );
            continue;
        }

        zone_sorting::unload_sort_options zone_unload_options = zone_sorting::set_unload_options( you, src,
                true, &query );

        const zone_sorting::zone_items items = ccb::internal::crafting_split::zone_populate_items(
                here, src_bub );

        // check if there is valid destination for any item of the tile
        bool pickup_failure = false;
        bool spillable_skipped = false;
        bool has_items_to_work_on = zone_sorting::has_items_to_sort( you, src, zone_unload_options,
                                    other_activity_items, items, &pickup_failure, &spillable_skipped, &query );

        if( pickup_failure && !pickup_failure_reported ) {
            pickup_failure_reported = true;
            add_msg_if_player_sees( you,
                                    _( "At least one item to be sorted is too large/heavy for %s to sort.  "
                                       "Emptying the inventory and freeing up the hands will allow for more efficient sorting." ),
                                    you.disp_name() );
        }

        if( spillable_skipped && !spillable_skip_reported ) {
            spillable_skip_reported = true;
            you.add_msg_if_player( m_info,
                                   _( "Some open containers were not sorted to avoid spilling." ) );
        }

        if( !has_items_to_work_on ) {
            coord_set.erase( src );
            continue;
        }

        bool is_adjacent_or_closer = square_dist( you.pos_bub(), src_bub ) <= 1;
        if( !is_adjacent_or_closer ) {
            add_msg_debug( debugmode::DF_ACTIVITY,
                           "zone_sort THINK: routing to source (%d,%d,%d) from (%d,%d)",
                           src.x(), src.y(), src.z(),
                           you.pos_bub().x(), you.pos_bub().y() );
            // Route to source. Can't skip: post-cutoff fallback tiles weren't pre-evaluated by route_length.
            zero_move_dispatches = 0;
            if( !zone_sorting::route_to_destination( you, act, src_bub, stage ) ) {
                add_msg_debug( debugmode::DF_ACTIVITY,
                               "zone_sort THINK: route to source FAILED, trying next" );
                continue;
            }
            return false;
        }
        add_msg_debug( debugmode::DF_ACTIVITY,
                       "zone_sort THINK: adjacent to source (%d,%d,%d), entering DO",
                       src.x(), src.y(), src.z() );
        stage = DO;
        break;
    }
    if( stage != DO && !coord_set.empty() ) {
        // Remaining entries are filtered by unreachable_sources, have
        // full destinations, or were past the route probe cutoff.
        // Clear so the activity ends cleanly instead of re-scanning.
        coord_set.clear();
    }
    return true;
}

void zone_sort_activity_actor::on_no_progress( Character &you )
{
    const character_action_guard lifetime( you );
    const uint64_t activity_generation = you.mind().activity.identity_generation();
    // stage_think clears picked_up_stuff and dropoff_coords, so a staged batch
    // has to go back to its source tile or it rides along untracked
    if( !picked_up_stuff.empty() ) {
        return_items_to_source( you, target_map( you ).get_bub( placement ) );
        if( !lifetime || you.mind().activity.identity_generation() != activity_generation ||
            you.mind().activity.actor.get() != this ) {
            return;
        }
    }
    unreachable_sources.emplace( placement );
}

bool zone_sort_activity_actor::rebuild_dropoff_coords( Character &you,
        const std::unordered_set<tripoint_abs_ms> &dest_set,
        const zone_type_id &zt_id, const tripoint_abs_ms &abspos )
{
    map &here = target_map( you );

    dropoff_coords.clear();
    std::vector<std::pair<int, tripoint_abs_ms>> dest_candidates;
    dest_candidates.reserve( dest_set.size() );
    for( const tripoint_abs_ms &possible_dest : dest_set ) {
        const tripoint_bub_ms dest_bub = here.get_bub( possible_dest );
        if( !here.inbounds( dest_bub ) || ccb::domains::maps::is_open_air( here,  dest_bub ) ) {
            continue;
        }
        dest_candidates.emplace_back( square_dist( abspos, possible_dest ), possible_dest );
    }
    std::sort( dest_candidates.begin(), dest_candidates.end(),
    []( const std::pair<int, tripoint_abs_ms> &a, const std::pair<int, tripoint_abs_ms> &b ) {
        return a.first < b.first;
    } );
    for( const auto &[cheb, possible_dest] : dest_candidates ) {
        if( cheb <= 1 ) {
            // Adjacent - always reachable, skip A* probe
            dropoff_coords.emplace_back( possible_dest );
            continue;
        }
        const tripoint_bub_ms dest_bub = here.get_bub( possible_dest );
        const int dist = zone_sorting::route_length( you, dest_bub );
        if( dist == INT_MAX ) {
            continue;
        }
        dropoff_coords.emplace_back( possible_dest );
    }

    current_dropoff_zt_id = zt_id;
    if( !drag_worst_tile ) {
        drag_worst_tile = zone_sorting::worst_drag_tile_on_route( you, dropoff_coords );
    }

    // Expand viewport bbox to include newly discovered destinations.
    if( ccb::domains::character::zone_sort_viewport_t *vp = you.zone_sort_viewport_ptr();
        vp != nullptr && vp->active ) {
        bool grew = false;
        for( const tripoint_abs_ms &d : dropoff_coords ) {
            grew |= zone_sorting::expand_bbox_raw( vp->bbox_min, vp->bbox_max, d );
        }
        if( grew ) {
            const int bbox_w = vp->bbox_max.x() - vp->bbox_min.x();
            const int bbox_h = vp->bbox_max.y() - vp->bbox_min.y();
            vp->center.x() = ( vp->bbox_min.x() + vp->bbox_max.x() ) / 2;
            vp->center.y() = ( vp->bbox_min.y() + vp->bbox_max.y() ) / 2;
            const auto [tw_w, tw_h] = ccb::sim::session::terrain_window_size();
            vp->target_zoom = zone_sorting::calc_target_zoom(
                                  bbox_w, bbox_h,
                                  tw_w, tw_h,
                                  ccb::sim::session::get_zoom(), viewport_saved_zoom );
            if( !test_mode ) {
                ccb::sim::session::set_zoom( vp->target_zoom );
                ccb::sim::session::mark_main_ui_resize();
            }
        }
    }

    return !dropoff_coords.empty();
}

bool zone_sort_activity_actor::find_dropoff_destination( Character &you,
        const tripoint_bub_ms &src_bub,
        tripoint_abs_ms &destination )
{
    ( void )src_bub;
    map &here = target_map( you );
    if( you.world() == nullptr || you.world()->zones() == nullptr ) {
        return false;
    }
    const zone_manager &mgr = *you.world()->zones();
    const zone_query_context query = query_for( you );
    const faction_id fac_id = you.get_faction_id();

    // Non-destructive capacity check. The old probe-and-undo approach
    // (place items then remove them) destroyed count_by_charges items at
    // the destination via merge_charges. This volume check is conservative
    // but safe; the actual dropoff loop handles edge cases if we're wrong.
    auto dest_free_volume = [this, &here, &mgr, fac_id, &query]( const tripoint_bub_ms & dest_bub )
    -> units::volume {
        const bool dest_vehicle_only = current_dropoff_zt_id != zone_type_id::NULL_ID() &&
        mgr.has_vehicle( current_dropoff_zt_id, here.get_abs( dest_bub ), fac_id, &query ) &&
        !mgr.has_terrain( current_dropoff_zt_id, here.get_abs( dest_bub ), fac_id, &query );
        units::volume avail = 0_ml;
        for( const vpart_reference &vp_dest :
             ccb::internal::crafting_split::zone_cargo_parts_at( here, dest_bub ) )
        {
            avail += vp_dest.items().free_volume();
        }
        if( !dest_vehicle_only )
        {
            avail += ccb::domains::maps::free_volume( here,  dest_bub );
        }
        return avail;
    };

    // Find a dropoff location that can take all the items picked up.
    units::volume batch_volume = 0_ml;
    for( const item_location &loc : picked_up_stuff ) {
        if( loc.get_item() ) {
            batch_volume += loc->volume();
        }
    }
    for( const tripoint_abs_ms &dest : dropoff_coords ) {
        if( batch_volume <= dest_free_volume( here.get_bub( dest ) ) ) {
            destination = dest;
            return true;
        }
    }

    // No single destination can hold everything. Fallback: find one
    // that can accept at least the first item. The dropoff loop handles
    // partial delivery and tries remaining destinations for leftovers.
    units::volume first_vol = 0_ml;
    for( const item_location &loc : picked_up_stuff ) {
        if( loc.get_item() ) {
            first_vol = loc->volume();
            break;
        }
    }
    for( const tripoint_abs_ms &dest : dropoff_coords ) {
        if( first_vol <= dest_free_volume( here.get_bub( dest ) ) ) {
            destination = dest;
            return true;
        }
    }

    return false;
}

void zone_sort_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "moves", moves );
    jsout.member( "num_processed", num_processed );
    jsout.member( "stage", stage );
    jsout.member( "scope", static_cast<int>( scope ) );
    jsout.member( "personal_origin", personal_origin );
    jsout.member( "zone_owner", zone_owner );
    jsout.member( "coord_set", coord_set );
    jsout.member( "placement", placement );
    jsout.member( "other_activity_items", other_activity_items );
    // Purge stale item_locations before serializing - items on vehicles that
    // are no longer on the map would trigger debugmsg during serialization.
    std::vector<item_location> valid_picked;
    for( const item_location &loc : picked_up_stuff ) {
        if( !loc.get_item() ) {
            continue;
        }
        if( const vehicle_cursor *vc = loc.veh_cursor() ) {
            const ccb::sim::WorldRuntime *const world = vc->veh.world();
            if( world == nullptr || world->active_map_context() == nullptr ) {
                continue;
            }
            const VehicleList &vehicles = world->current_map().get_vehicles();
            bool on_map = std::any_of( vehicles.begin(), vehicles.end(),
            [vc]( const wrapped_vehicle & wv ) {
                return wv.v == &vc->veh;
            } );
            if( !on_map ) {
                continue;
            }
        }
        valid_picked.push_back( loc );
    }
    jsout.member( "picked_up_stuff", valid_picked );
    jsout.member( "cargo_vehicle_id", cargo_vehicle_id );
    jsout.member( "cargo_grab_generation", cargo_grab_generation );
    jsout.member( "dropoff_coords", dropoff_coords );
    jsout.member( "current_dropoff_zt_id", current_dropoff_zt_id );
    jsout.member( "pickup_failure_reported", pickup_failure_reported );
    jsout.member( "virtual_pickup_active", virtual_pickup_active );
    jsout.member( "viewport_was_active", viewport_was_active );
    jsout.member( "viewport_saved_zoom", viewport_saved_zoom );
    jsout.member( "last_batch_itype", last_batch_itype );

    jsout.end_object();
}

std::unique_ptr<activity_actor> zone_sort_activity_actor::deserialize( JsonValue &jsin )
{
    zone_sort_activity_actor actor;

    JsonObject data = jsin.get_object();

    data.read( "moves", actor.moves );
    data.read( "num_processed", actor.num_processed );
    data.read( "stage", actor.stage );
    const int scope = data.get_int( "scope", 0 );
    if( scope < 0 || scope > static_cast<int>( zone_scope::personal_only ) ) {
        data.throw_error_at( "scope", "Invalid sorting scope" );
    }
    actor.scope = static_cast<zone_scope>( scope );
    data.read( "personal_origin", actor.personal_origin );
    data.read( "zone_owner", actor.zone_owner );
    data.read( "coord_set", actor.coord_set );
    data.read( "placement", actor.placement );
    data.read( "other_activity_items", actor.other_activity_items );
    data.read( "picked_up_stuff", actor.picked_up_stuff );
    data.read( "cargo_vehicle_id", actor.cargo_vehicle_id );
    data.read( "cargo_grab_generation", actor.cargo_grab_generation );
    data.read( "dropoff_coords", actor.dropoff_coords );
    if( data.has_member( "current_dropoff_zt_id" ) ) {
        data.read( "current_dropoff_zt_id", actor.current_dropoff_zt_id );
    }
    // Element introduced 2026-01-26. Existence check to be removed when support for older saves is dropped.
    if( data.has_bool( "pickup_failure_reported" ) ) {
        data.read( "pickup_failure_reported", actor.pickup_failure_reported );
    }
    if( data.has_member( "virtual_pickup_active" ) ) {
        data.read( "virtual_pickup_active", actor.virtual_pickup_active );
    }
    if( data.has_member( "viewport_was_active" ) ) {
        data.read( "viewport_was_active", actor.viewport_was_active );
    }
    if( data.has_member( "viewport_saved_zoom" ) ) {
        data.read( "viewport_saved_zoom", actor.viewport_saved_zoom );
    }
    if( data.has_member( "last_batch_itype" ) ) {
        data.read( "last_batch_itype", actor.last_batch_itype );
    }
    return actor.clone();
}

