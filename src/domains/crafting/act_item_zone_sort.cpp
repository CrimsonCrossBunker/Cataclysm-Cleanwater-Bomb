#include "activities/activity_helpers.h" // IWYU pragma: associated
#include "activity_item_handling.h" // IWYU pragma: associated

#include <line.h>
#include <type_id.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <functional>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "activity_type.h"
#include "butchery.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character_action_guard.h"
#include "chopping_activity.h"
#include "clzones.h"
#include "zone_work.h"
#include "vehicle_uid.h"
#include "construction.h"
#include "coordinates.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "enums.h"
#include "faction.h"
#include "field.h"
#include "field_type.h"
#include "fire.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "iexamine.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_uid.h"
#include "itype.h"
#include "iuse.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "messages.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mtype.h"
#include "options.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "pickup.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "sim/world/world_runtime.h"
#include "stomach.h"
#include "temp_crafting_inventory.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"

static const zone_type_id zone_type_LOOT_CUSTOM( "LOOT_CUSTOM" );
static const zone_type_id zone_type_LOOT_IGNORE( "LOOT_IGNORE" );
static const zone_type_id zone_type_LOOT_IGNORE_FAVORITES( "LOOT_IGNORE_FAVORITES" );
static const zone_type_id zone_type_LOOT_ITEM_GROUP( "LOOT_ITEM_GROUP" );
static const zone_type_id zone_type_LOOT_UNSORTED( "LOOT_UNSORTED" );
static const zone_type_id zone_type_STRIP_CORPSES( "STRIP_CORPSES" );
static const zone_type_id zone_type_UNLOAD_ALL( "UNLOAD_ALL" );

namespace zone_sorting
{

bool sort_skip_item( Character &you, const item *it,
                     const std::vector<item_location> &other_activity_items,
                     bool ignore_favorite, const tripoint_abs_ms &src,
                     const float base_spoil_multiplier,
                     bool *spillable_skipped, const zone_query_context *query )
{
    if( you.world() == nullptr || you.world()->zones() == nullptr ) {
        return true;
    }
    const zone_manager &mgr = *you.world()->zones();

    // skip unpickable liquid
    if( !it->made_of_from_type( phase_id::SOLID ) ) {
        return true;
    }

    // skip nonempty spillable containers -- picking them up triggers the
    // interactive liquid dialog, which is inappropriate during automated
    // sorting.  Normal pickup also refuses these (pickup.cpp, ACT_INSERT_ITEM).
    if( ccb::domains::items::is_bucket_nonempty( *(it) ) ) {
        if( spillable_skipped ) {
            *spillable_skipped = true;
        }
        return true;
    }

    // don't steal disassembly in progress
    if( it->has_var( "activity_var" ) ) {
        return true;
    }

    // don't move a provider a live unattended step has claimed, and don't copy a live
    // craft, which would strand its schedule under a dead uid
    if( craft_reservation::contains_reserved_or_live_craft( *it ) ) {
        return true;
    }

    // don't steal items from other activities, e.g. crafts in progress
    if( std::find_if( other_activity_items.begin(), other_activity_items.end(),
    [&it]( const item_location & activity_it ) {
    return activity_it.get_item() == it;
    } ) != other_activity_items.end() ) {
        return true;
    }

    // skip items not owned by you
    if( !it->is_owned_by( you, true ) ) {
        return true;
    }

    if( it->is_favorite && ignore_favorite ) {
        return true;
    }

    const faction_id fac_id = ccb::internal::crafting_split::act_item_fac_id( you );
    const zone_type_id zt_id = mgr.get_near_zone_type_for_item( *it, you.pos_abs(),
        MAX_VIEW_DISTANCE, fac_id, base_spoil_multiplier, query );
    // Skip items already at their destination regardless of whether the zone
    // is bound to terrain or vehicle cargo. Delivery tries cargo first, so
    // items often land in vehicle storage even at terrain-bound zones (e.g.,
    // a fridge appliance on a LOOT_FOOD tile). Binding-agnostic check
    // prevents infinite re-sort loops in that situation.
    if( zt_id != zone_type_LOOT_CUSTOM && zt_id != zone_type_LOOT_ITEM_GROUP &&
        mgr.has( zt_id, src, fac_id, query ) ) {
        return true;
    }
    if( ( zt_id == zone_type_LOOT_CUSTOM || zt_id == zone_type_LOOT_ITEM_GROUP ) &&
        mgr.custom_loot_has( src, it, zt_id, fac_id, std::nullopt, nullptr, query ) ) {
        return true;
    }

    return false;
}

unload_sort_options set_unload_options( Character &you, const tripoint_abs_ms &src,
                                        bool use_zone_type, const zone_query_context *query )
{
    if( you.world() == nullptr || you.world()->zones() == nullptr ) {
        return {};
    }
    const zone_manager &mgr = *you.world()->zones();
    unload_sort_options zone_sort_options;

    std::vector<zone_data const *> const zones = mgr.get_zones_at( src, zone_type_UNLOAD_ALL,
        ccb::internal::crafting_split::act_item_fac_id( you ), query );

    // set rules from all zones in stack
    for( zone_data const *zone : zones ) {
        if( !zone->get_enabled() ) {
            continue;
        };
        zone_options const &options = zone->options();
        zone_sort_options.unload_molle |= options.unload_molle();
        zone_sort_options.unload_mods |= options.unload_mods();
        zone_sort_options.unload_always |= options.unload_always();

        zone_sort_options.unload_sparse_only |= options.unload_sparse_only();
        if( options.unload_sparse_only() &&
            options.unload_sparse_threshold() > zone_sort_options.unload_sparse_threshold ) {
            zone_sort_options.unload_sparse_threshold = options.unload_sparse_threshold();
        }

        if( use_zone_type ) {
            // These zone types are independent of UNLOAD_ALL; check them directly.
            zone_sort_options.unload_all |= zone->get_type() == zone_type_UNLOAD_ALL;
        }
    }

    if( use_zone_type ) {
        const faction_id fac = ccb::internal::crafting_split::act_item_fac_id( you );
        zone_sort_options.ignore_favorite = mgr.has( zone_type_LOOT_IGNORE_FAVORITES, src, fac, query );
        zone_sort_options.unload_corpses = mgr.has( zone_type_STRIP_CORPSES, src, fac, query );
    }

    return zone_sort_options;
}

std::vector<vpart_reference> cargo_parts_at( const tripoint_bub_ms &pos )
{
    return ccb::internal::crafting_split::zone_cargo_parts_at(
               g->runtime().current_map(), pos ); // STEP3-LEGACY-WRAPPER
}

std::optional<vpart_reference> cargo_part_from_index( const tripoint_bub_ms &pos,
        int part_index )
{
    return ccb::internal::crafting_split::zone_cargo_part_from_index(
               g->runtime().current_map(), pos, part_index ); // STEP3-LEGACY-WRAPPER
}

zone_items populate_items( const tripoint_bub_ms &src_bub )
{
    return ccb::internal::crafting_split::zone_populate_items(
               g->runtime().current_map(), src_bub ); // STEP3-LEGACY-WRAPPER
}

bool ignore_contents( Character &you, const tripoint_abs_ms &src, const zone_query_context *query )
{
    if( you.world() == nullptr || you.world()->zones() == nullptr ) {
        return false;
    }
    const zone_manager &mgr = *you.world()->zones();
    // check ignorable zones for ignore_contents enabled
    for( const auto &zone_type : ignorable_zone_types ) {
        // add zones using mgr.get_zones_at
        for( zone_data const *zone : mgr.get_zones_at( src, zone_type,
                ccb::internal::crafting_split::act_item_fac_id( you ), query ) ) {
            if( zone->options().get_ignore_contents() ) {
                return true;
            }
        }
    }
    return false;
}

bool ignore_zone_position( Character &you, const tripoint_abs_ms &src,
                           bool ignore_contents, const zone_query_context *query )
{
    if( you.world() == nullptr || !you.world()->active_map_context() || you.world()->zones() == nullptr ) {
        return true;
    }
    const zone_manager &mgr = *you.world()->zones();
    map &here = you.world()->current_map();
    const tripoint_bub_ms src_bub = here.get_bub( src );

    return mgr.has( zone_type_LOOT_IGNORE, src, ccb::internal::crafting_split::act_item_fac_id( you ),
                    query ) ||
           ignore_contents ||
           here.get_field( src_bub, fd_fire ) != nullptr ||
           !here.can_put_items_ter_furn( src_bub ) ||
           ccb::domains::maps::impassable_field_at( here,  src_bub );
}

carry_gate_result carry_gate_check( Character &you, const item &it,
                                    const bool have_staged_items )
{
    // can_add(), not can_stash(): try_add() wields an item when no pocket fits,
    // so bulky things stay sortable with free hands
    if( !you.can_add( it ) ) {
        return carry_gate_result::no_space;
    }
    // TODO: haul items instead of skipping
    if( you.weight_carried() + it.weight() > ccb::domains::character::max_pickup_capacity( you ) ) {
        return carry_gate_result::knockdown;
    }
    if( have_staged_items &&
        you.weight_carried() + it.weight() > you.weight_capacity() ) {
        return carry_gate_result::over_capacity;
    }
    return carry_gate_result::ok;
}

// vehicle::add_item and map::add_item_or_charges silently fail at the count
// limits even when volume fits, so sort must pre-check to avoid bounce loops.
bool dest_has_capacity( const tripoint_abs_ms &dest, const zone_type_id &ztype,
                        const item &sample, const faction_id &fac, const zone_query_context *query )
{
    return ccb::internal::crafting_split::zone_dest_has_capacity(
               g->runtime().current_map(), dest, ztype, sample, fac, query ); // STEP3-LEGACY-WRAPPER
}

static bool any_dest_has_capacity( map &here,
                                   const std::unordered_set<tripoint_abs_ms> &dests,
                                   const zone_type_id &ztype, const item &sample,
                                   const faction_id &fac, const zone_query_context *query )
{
    for( const tripoint_abs_ms &dest : dests ) {
        if( ccb::internal::crafting_split::zone_dest_has_capacity(
                here, dest, ztype, sample, fac, query ) ) {
            return true;
        }
    }
    return false;
}

bool has_items_to_sort( Character &you, const tripoint_abs_ms &src,
                        unload_sort_options zone_unload_options,
                        const std::vector<item_location> &other_activity_items,
                        const zone_items &items, bool *pickup_failure,
                        bool *spillable_skipped, const zone_query_context *query )
{
    if( you.world() == nullptr || !you.world()->active_map_context() || you.world()->zones() == nullptr ) {
        return false;
    }
    const zone_manager &mgr = *you.world()->zones();
    const faction_id fac_id = ccb::internal::crafting_split::act_item_fac_id( you );
    const tripoint_abs_ms &abspos = you.pos_abs();

    *pickup_failure = false;

    // Any UNSORTED zone at src (terrain or vehicle) makes all items at that
    // tile eligible for sorting. The terrain/vehicle distinction only matters
    // at the destination (where items get placed), not at the source.
    const bool src_has_unsorted = mgr.has( zone_type_LOOT_UNSORTED, src, fac_id, query );
    const bool src_has_vehicle_unsorted = mgr.has_vehicle( zone_type_LOOT_UNSORTED, src, fac_id,
        query );

    // When grabbed cart sits on the source tile, items stay in cart cargo
    // (virtual pickup) so the player carry capacity check doesn't apply.
    map &here = you.world()->current_map();
    bool virtual_pickup_available = false;
    if( grabbed_cart( you, here ) ) {
        const tripoint_bub_ms cart_pos = you.pos_bub() + you.body_state().grab_point;
        if( here.get_abs( cart_pos ) == src ) {
            virtual_pickup_available = here.veh_at( cart_pos ).cargo().has_value();
        }
    }

    // When the grabbed cart is at a terrain-only unsorted zone (no vehicle
    // zone), it's being used for transport - don't re-sort its cargo.
    // If there IS a vehicle zone on the cart, the user explicitly wants
    // the cart's cargo sorted.
    const bool skip_cart_cargo = virtual_pickup_available && !src_has_vehicle_unsorted;

    for( std::pair<item *, std::optional<int>> it_pair : items ) {
        if( !src_has_unsorted ) {
            continue;
        }
        if( it_pair.second && skip_cart_cargo ) {
            continue;
        }

        item *it = it_pair.first;
        float spoil_multiplier = 1.0f;
        if( it_pair.second ) {
            const std::optional<vpart_reference> ovp =
                ccb::internal::crafting_split::zone_cargo_part_from_index(
                    here, here.get_bub( src ), *it_pair.second );
            if( ovp ) {
                spoil_multiplier = ovp->info().cargo_spoil_multiplier / 100.0f;
            }
        }
        const zone_type_id dest_zone_type_id = mgr.get_near_zone_type_for_item( *it, abspos,
            MAX_VIEW_DISTANCE, fac_id, spoil_multiplier, query );

        if( dest_zone_type_id == zone_type_id::NULL_ID() ) {
            continue;
        }

        // Virtual pickup only applies to vehicle items
        if( !( virtual_pickup_available && it_pair.second ) && !you.can_add( *it ) ) {
            bool vehicle_can_hold = false;
            if( grabbed_cart( you, here ) ) {
                const tripoint_bub_ms cart_pos = you.pos_bub() + you.body_state().grab_point;
                if( std::optional<vpart_reference> ovp = here.veh_at( cart_pos ).cargo() ) {
                    // Approximation: only checks volume, not weight or other cargo constraints.
                    // If this over-reports, the empty-pickup guard in stage_do handles it.
                    vehicle_can_hold = ovp->items().free_volume() >= it->volume();
                }
            }
            if( !vehicle_can_hold ) {
                *pickup_failure = true;
                continue;
            }
        }

        if( sort_skip_item( you, it, other_activity_items,
                            zone_unload_options.ignore_favorite, src, spoil_multiplier,
                            spillable_skipped, query ) ) {
            continue;
        }

        const std::unordered_set<tripoint_abs_ms> dest_set =
            mgr.get_near( dest_zone_type_id, abspos, MAX_VIEW_DISTANCE, it, fac_id, query );

        //if we're unloading all or a corpse
        if( zone_unload_options.unload_all || ( zone_unload_options.unload_corpses && it->is_corpse() ) ) {
            if( dest_set.empty() || zone_unload_options.unload_always ) {
                if( ccb::domains::character::rate_action_unload( you,  *it ) == hint_rating::good &&
                    !ccb::domains::items::any_pockets_sealed( *(it) ) ) {
                    //we can unload this item, so stop here
                    return true;
                }

                // if unloading mods
                if( zone_unload_options.unload_mods ) {
                    // remove each mod, skip irremovable
                    for( const item *mod : ccb::domains::items::gunmods( *(it) ) ) {
                        if( ccb::domains::items::is_irremovable( *(mod) ) ) {
                            continue;
                        }
                        // we can remove a mod, so stop here
                        return true;
                    }
                }

                // if unloading molle
                if( zone_unload_options.unload_molle && !it->get_contents().get_added_pockets().empty() ) {
                    // we can unload the MOLLE, so stop here
                    return true;
                }
            }
        }
        if( !dest_set.empty() &&
            any_dest_has_capacity( here, dest_set, dest_zone_type_id, *it, fac_id, query ) ) {
            return true;
        }
    }
    return false;
}

bool can_unload( item *it )
{
    return it->made_of( phase_id::SOLID );
}

void add_item( const std::optional<vpart_reference> &vp,
               const tripoint_bub_ms &src_bub,
               const item &it )
{
    ccb::internal::crafting_split::zone_add_item(
        g->runtime().current_map(), vp, src_bub, it ); // STEP3-LEGACY-WRAPPER
}

void remove_item( const std::optional<vpart_reference> &vp,
                  const tripoint_bub_ms &src_bub,
                  item *it )
{
    ccb::internal::crafting_split::zone_remove_item(
        g->runtime().current_map(), vp, src_bub, it ); // STEP3-LEGACY-WRAPPER
}

namespace
{

bool unload_item_pockets_batch( Character &you, map &here, const tripoint_bub_ms &src_bub,
                                const unload_sort_options &zone_unload_options,
                                const std::optional<vpart_reference> &vpr_src, item *it,
                                int &num_processed, bool &moved_something )
{
    //first, count items by type at top-level
    std::unordered_map<itype_id, int> item_counts;
    if( zone_unload_options.unload_sparse_only ) {
        for( item *contained : it->all_items_top( pocket_type::CONTAINER ) ) {
            if( zone_sorting::can_unload( contained ) ) {
                item_counts[contained->typeId()]++;
            }
            if( you.get_moves() <= 0 ) {
                return false;
            }
        }
    }

    // Collect all items to unload in batch instead of moving them one
    // by one.  Each individual move_item() call costs moves via
    // Pickup::cost_to_move_item (~50+ moves per item, even when src==dest
    // on the same tile).  Batching pays that cost once for the whole pile.
    std::vector<item *> items_to_collect;

    //unload all containers
    //if the item count is below the sparse threshold set above, don't unload
    for( item *contained : it->all_items_top( pocket_type::CONTAINER ) ) {
        if( zone_sorting::can_unload( contained ) ) {
            if( zone_unload_options.unload_sparse_only &&
                item_counts[contained->typeId()] > zone_unload_options.unload_sparse_threshold ) {
                continue;
            }
            items_to_collect.push_back( contained );
            moved_something = true;
        }
    }

    //unload all magazines
    for( item *contained : it->all_items_top( pocket_type::MAGAZINE ) ) {
        if( zone_sorting::can_unload( contained ) ) {
            // Ammo belt linkage: create one link item per magazine,
            // keeping the same individual-dispersion behavior as before.
            if( ccb::domains::items::is_ammo_belt( *( it ) ) && it->type->magazine->linkage ) {
                item link( *it->type->magazine->linkage, calendar::now( you.world() ), contained->count() );
                ccb::internal::crafting_split::zone_add_item( here, vpr_src, src_bub, link );
            }
            items_to_collect.push_back( contained );
            moved_something = true;
        }
    }

    //unload all magazine wells
    for( item *contained : it->all_items_top( pocket_type::MAGAZINE_WELL ) ) {
        if( zone_sorting::can_unload( contained ) ) {
            items_to_collect.push_back( contained );
            moved_something = true;
        }
    }

    // Batch-remove from container and drop on ground
    if( !items_to_collect.empty() ) {
        // Copy items out before removing originals from the container.
        std::list<item> items_to_drop;
        int total_weight_gram = 0;
        for( item *cp : items_to_collect ) {
            items_to_drop.push_back( *cp );
            total_weight_gram += units::to_gram( cp->weight() );
        }

        // Calculate combined move cost once based on total weight.
        // Mirrors Pickup::cost_to_move_item() but uses the batch total.
        int pickup_cost = 50;
        if( you.is_armed() ) {
            pickup_cost += 20;
        }
        int delta = total_weight_gram - units::to_gram( you.weight_capacity() );
        pickup_cost += std::max( 0, delta / 100 );
        pickup_cost = std::min( 400, pickup_cost );
        // move_cost = pickup + drop (+ move, but src==dest so move=0)
        you.mod_moves( -std::min( 2 * pickup_cost, 500 ) );

        // Remove originals from the container
        for( item *cp : items_to_collect ) {
            it->remove_item( *cp );
        }

        // Place all items on ground/vehicle at source tile at once
        put_into_vehicle_or_drop( you, item_drop_reason::deliberate,
                                  items_to_drop, &here, src_bub );
    }

    // destroy fully unloaded magazines (e.g. disposable ammo belts)
    if( it->has_flag( flag_MAG_DESTROY ) && it->ammo_remaining() == 0 ) {
        ccb::internal::crafting_split::zone_remove_item( here, vpr_src, src_bub, it );
        num_processed = std::max( num_processed - 1, 0 );
        return false;
    }
    return you.get_moves() > 0;
}

} // namespace

std::optional<bool> unload_item( Character &you, const tripoint_abs_ms &src,
                                 unload_sort_options zone_unload_options, const std::optional<vpart_reference> &vpr_src,
                                 item *it, const std::unordered_set<tripoint_abs_ms> &dest_set,
                                 int &num_processed, const zone_query_context *query )
{
    if( you.world() == nullptr || !you.world()->active_map_context() || you.world()->zones() == nullptr ) {
        return std::nullopt;
    }
    const zone_manager &mgr = *you.world()->zones();
    const faction_id fac_id = ccb::internal::crafting_split::act_item_fac_id( you );
    map &here = you.world()->current_map();
    const tripoint_bub_ms src_bub = here.get_bub( src );
    const tripoint_abs_ms &abspos = you.pos_abs();
    // if this item isn't going anywhere and its not sealed
    // check if it is in a unload zone or a strip corpse zone
    // then we should unload it and see what is inside
    bool move_and_reset = false;
    bool moved_something = false;

    if( mgr.has_near( zone_type_UNLOAD_ALL, abspos, 1, fac_id, query ) ||
        ( mgr.has_near( zone_type_STRIP_CORPSES, abspos, 1, fac_id, query ) && it->is_corpse() ) ) {
        if( dest_set.empty() || zone_unload_options.unload_always ) {
            if( ccb::domains::character::rate_action_unload( you, *it ) == hint_rating::good &&
                !ccb::domains::items::any_pockets_sealed( *( it ) ) ) {
                if( !unload_item_pockets_batch( you, here, src_bub, zone_unload_options, vpr_src,
                                                it, num_processed, moved_something ) ) {
                    return std::nullopt;
                }
            }

            // if unloading mods
            if( zone_unload_options.unload_mods ) {
                // remove each mod, skip irremovable
                for( item *mod : ccb::domains::items::gunmods( *( it ) ) ) {
                    if( ccb::domains::items::is_irremovable( *( mod ) ) ) {
                        continue;
                    }
                    const item_location gun_loc = vpr_src ?
                                                  item_location( vehicle_cursor( vpr_src->vehicle(), vpr_src->part_index() ), it ) :
                                                  item_location( map_cursor( here, src_bub ), it );
                    // Keep the zone activity in the backlog while the removable
                    // mod is processed, including its viewport and tile progress.
                    const bool was_auto_resume = you.mind().activity.auto_resume;
                    you.mind().activity.auto_resume = true;
                    if( ccb::domains::character::gunmod_remove( you, gun_loc, *mod ) ) {
                        return std::nullopt;
                    }
                    you.mind().activity.auto_resume = was_auto_resume;
                }
            }

            // if unloading molle
            if( zone_unload_options.unload_molle ) {
                while( !it->get_contents().get_added_pockets().empty() ) {
                    item removed = it->get_contents().remove_pocket( 0 );
                    ccb::internal::crafting_split::act_move_item( you, removed, 1, src_bub, src_bub, vpr_src );
                    moved_something = true;
                    if( you.get_moves() <= 0 ) {
                        return std::nullopt;
                    }
                }
            }

            // after dumping items go back to start of activity loop
            // so that can re-assess the items in the tile
            // perhaps move the last item first however
            if( moved_something ) {
                move_and_reset = true;
            }
        }
    }
    return move_and_reset;
}

//TODO: teleports item without picking it up; remove this behavior
void move_item( Character &you, const std::optional<vpart_reference> &vpr_src,
                const tripoint_bub_ms &src_bub, const std::unordered_set<tripoint_abs_ms> &dest_set,
                item &it, int &num_processed )
{
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return;
    }
    map &here = you.world()->current_map();

    for( const tripoint_abs_ms &dest : dest_set ) {
        const tripoint_bub_ms dest_loc = here.get_bub( dest );
        units::volume free_space;

        //Check destination for cargo part
        if( const std::optional<vpart_reference> ovp = here.veh_at( dest_loc ).cargo() ) {
            free_space = ovp->items().free_volume();
        } else {
            free_space = ccb::domains::maps::free_volume( here,  dest_loc );
        }

        // skip tiles with inaccessible furniture, like filled charcoal kiln
        if( !here.can_put_items_ter_furn( dest_loc ) ||
            static_cast<int>( here.i_at( dest_loc ).size() ) >= max_item_in_square ) {
            continue;
        }

        // check free space at destination
        if( free_space >= it.volume() ) {
            ccb::internal::crafting_split::act_move_item( you, it, it.count(), src_bub, dest_loc, vpr_src );

            // moved item away from source so decrement
            if( num_processed > 0 ) {
                --num_processed;
            }
            break;
        }
    }
}

} // namespace zone_sorting

namespace ccb::internal::crafting_split
{
std::vector<vpart_reference> zone_cargo_parts_at(
    const map &here, const tripoint_bub_ms &pos )
{
    std::vector<vpart_reference> res;
    if( const std::optional<vpart_position> vp = here.veh_at( pos ) ) {
        const point_rel_ms mount = vp->mount_pos();
        for( const vpart_reference &vpr : vp->vehicle().get_any_parts( VPFLAG_CARGO ) ) {
            if( vpr.mount_pos() == mount ) {
                res.emplace_back( vpr );
            }
        }
    }
    return res;
}

std::optional<vpart_reference> zone_cargo_part_from_index(
    const map &here, const tripoint_bub_ms &pos, int part_index )
{
    const optional_vpart_position ovp = here.veh_at( pos );
    if( !ovp ) {
        return std::nullopt;
    }
    vehicle &veh = ovp->vehicle();
    if( part_index < 0 ||
        static_cast<size_t>( part_index ) >= static_cast<size_t>( veh.part_count() ) ) {
        return std::nullopt;
    }
    return vpart_reference( veh, static_cast<size_t>( part_index ) );
}

std::vector<std::pair<item *, std::optional<int>>> zone_populate_items(
    const map &here, const tripoint_bub_ms &src_bub )
{
    std::vector<std::pair<item *, std::optional<int>>> items;
    for( const vpart_reference &vpr : zone_cargo_parts_at( here, src_bub ) ) {
        const int part_index = static_cast<int>( vpr.part_index() );
        for( item &it : vpr.items() ) {
            items.emplace_back( &it, part_index );
        }
    }
    for( item &it : const_cast<map &>( here ).i_at( src_bub ) ) {
        items.emplace_back( &it, std::nullopt );
    }
    return items;
}

bool zone_dest_has_capacity( map &here, const tripoint_abs_ms &dest,
                             const zone_type_id &ztype, const item &sample,
                             const faction_id &fac, const zone_query_context *query )
{
    if( here.world() == nullptr || here.world()->zones() == nullptr ) {
        return false;
    }
    const zone_manager &mgr = *here.world()->zones();
    const tripoint_bub_ms dest_bub = here.get_bub( dest );
    const bool has_veh_zone = mgr.has_vehicle( ztype, dest, fac, query );
    const bool has_ter_zone = mgr.has_terrain( ztype, dest, fac, query );
    if( has_veh_zone ) {
        for( const vpart_reference &vp_dest : zone_cargo_parts_at( here, dest_bub ) ) {
            if( vp_dest.items().amount_can_fit( sample ) > 0 ) {
                return true;
            }
        }
        if( !has_ter_zone ) {
            return false;
        }
    }
    return static_cast<int>( here.i_at( dest_bub ).size() ) < max_item_in_square &&
           ccb::domains::maps::free_volume( here, dest_bub ) >= sample.volume();
}

void zone_add_item( map &here, const std::optional<vpart_reference> &vp,
                    const tripoint_bub_ms &src_bub, const item &it )
{
    if( vp ) {
        vp->vehicle().add_item( here, vp->part(), it );
    } else {
        here.add_item_or_charges( src_bub, it );
    }
}

void zone_remove_item( map &here, const std::optional<vpart_reference> &vp,
                       const tripoint_bub_ms &src_bub, item *it )
{
    if( vp ) {
        vp->vehicle().remove_item( vp->part(), it );
    } else {
        here.i_rem( src_bub, it );
    }
}
} // namespace ccb::internal::crafting_split
