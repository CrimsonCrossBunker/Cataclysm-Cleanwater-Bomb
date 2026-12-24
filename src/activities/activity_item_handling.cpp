#include "activities/activity_helpers.h" // IWYU pragma: associated
#include "activities/activity_item_handling.h" // IWYU pragma: associated
#include "activities/activity_actor.h"

#include "domains/systems/type_id.h"
#include <algorithm>
#include <functional>
#include <list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_type.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/map/clzones.h"
#include "domains/map/zone_work.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/field.h"
#include "domains/systems/game_constants.h"
#include "domains/iexamine/iexamine.h"
#include "item.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/character/stomach.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"

#include "sim/world/world_runtime.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

namespace multi_activity_actor
{
void check_npc_revert( Character &you )
{
    if( !( you.world() != nullptr && you.world()->controls() != nullptr ?
           you.world()->controls()->controlled( you ) : you.has_native_player_control() ) ) {
        you.revert_after_activity();
    }
}
} //namespace multi_activity_actor

// TODO: Deliberately unified with multidrop. Unify further.
static bool same_type( const std::list<item> &items )
{
    return std::all_of( items.begin(), items.end(), [&items]( const item & it ) {
        return it.type == items.begin()->type;
    } );
}

// Deprecated. See `contents_change_handler` and `Character::handle_contents_changed`
// for contents handling with item_location.
static bool handle_spillable_contents( Character &c, item &it, map &m )
{
    if( ccb::domains::items::is_bucket_nonempty( it ) ) {
        ccb::domains::items::spill_open_pockets( it,  c, /*avoid=*/&it );

        // If bucket is still not empty then player opted not to handle the
        // rest of the contents
        if( !it.empty() ) {
            c.add_msg_player_or_npc(
                _( "To avoid spilling its contents, you set your %1$s on the %2$s." ),
                _( "To avoid spilling its contents, <npcname> sets their %1$s on the %2$s." ),
                it.display_name(), m.name( c.pos_bub() )
            );
            m.add_item_or_charges( c.pos_bub(), it );
            return true;
        }
    }

    return false;
}

//try to put items into_vehicle .If fail,first try to add to character bag, then character try wield  it, last drop.
namespace
{
map &target_map( const Creature &who )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    return wr->current_map();
}
} // namespace

static bool insert_item_into_cargo_parts( Character &c, map &here, vehicle &veh,
        const std::vector<vpart_reference> &cargo_parts, item &it,
        std::vector<item_location> &result, int &into_vehicle_count, std::string &part_name )
{
    for( const vpart_reference &cand : cargo_parts ) {
        if( std::optional<vehicle_stack::iterator> maybe_item = veh.add_item( here, cand.part(), it ) ) {
            into_vehicle_count += it.count();
            result.emplace_back( vehicle_cursor( veh, cand.part_index() ), &*maybe_item.value() );
            craft_relocated( result.back() );
            if( into_vehicle_count == it.count() ) {
                part_name = cand.info().name();
            }
            return true;
        }
    }
    if( it.count_by_charges() ) {
        for( const vpart_reference &cand : cargo_parts ) {
            const int charges_added = veh.add_charges( here, cand.part(), it );
            if( charges_added > 0 ) {
                ccb::domains::items::mod_charges( it, -charges_added );
                into_vehicle_count += charges_added;
                if( into_vehicle_count == charges_added ) {
                    part_name = cand.info().name();
                }
                if( it.charges <= 0 ) {
                    ccb::domains::items::handle_pickup_ownership( it, c );
                    return true;
                }
            }
        }
    }
    return false;
}

static void report_vehicle_put_result( Character &c, const item_drop_reason reason,
                                       const std::list<item> &items, const vehicle &veh,
                                       const std::string &part_name,
                                       const int items_did_not_fit_count,
                                       const int into_vehicle_count )
{
    if( same_type( items ) ) {
        const item &it = items.front();
        const int dropcount = items.size() * it.count();
        const std::string it_name = it.tname( dropcount );
        switch( reason ) {
            case item_drop_reason::deliberate:
                if( items_did_not_fit_count == 0 ) {
                    c.add_msg_player_or_npc(
                        n_gettext( "You put your %1$s in the %2$s's %3$s.",
                                   "You put your %1$s in the %2$s's %3$s.", dropcount ),
                        n_gettext( "<npcname> puts their %1$s in the %2$s's %3$s.",
                                   "<npcname> puts their %1$s in the %2$s's %3$s.", dropcount ),
                        it_name, veh.name, part_name );
                } else if( into_vehicle_count > 0 ) {
                    c.add_msg_player_or_npc(
                        n_gettext( "You put some of your %1$s in the %2$s's %3$s.",
                                   "You put some of your %1$s in the %2$s's %3$s.", dropcount ),
                        n_gettext( "<npcname> puts some of their %1$s in the %2$s's %3$s.",
                                   "<npcname> puts some of their %1$s in the %2$s's %3$s.", dropcount ),
                        it_name, veh.name, part_name );
                }
                break;
            case item_drop_reason::too_large:
                c.add_msg_if_player(
                    n_gettext(
                        "There's no room in your inventory for the %1$s, so you drop it into the %2$s's %3$s.",
                        "There's no room in your inventory for the %1$s, so you drop them into the %2$s's %3$s.",
                        dropcount ),
                    it_name, veh.name, part_name );
                break;
            case item_drop_reason::too_heavy:
                c.add_msg_if_player(
                    n_gettext( "The %1$s is too heavy to carry, so you drop it into the %2$s's %3$s.",
                               "The %1$s are too heavy to carry, so you drop them into the %2$s's %3$s.", dropcount ),
                    it_name, veh.name, part_name );
                break;
            case item_drop_reason::tumbling:
                c.add_msg_if_player(
                    m_bad,
                    n_gettext( "Your %1$s tumbles into the %2$s's %3$s.",
                               "Your %1$s tumble into the %2$s's %3$s.", dropcount ),
                    it_name, veh.name, part_name );
                break;
        }
        return;
    }
    switch( reason ) {
        case item_drop_reason::deliberate:
            c.add_msg_player_or_npc(
                _( "You put several items in the %1$s's %2$s." ),
                _( "<npcname> puts several items in the %1$s's %2$s." ),
                veh.name, part_name );
            break;
        case item_drop_reason::too_large:
        case item_drop_reason::too_heavy:
        case item_drop_reason::tumbling:
            c.add_msg_if_player(
                m_bad, _( "Some items tumble into the %1$s's %2$s." ),
                veh.name, part_name );
            break;
    }
}

static std::vector<item_location> try_to_put_into_vehicle( Character &c, item_drop_reason reason,
        const std::list<item> &items,
        const std::vector<vpart_reference> &cargo_parts )
{
    map &here = target_map( c );
    std::vector<item_location> result;
    if( items.empty() || cargo_parts.empty() ) {
        return result;
    }
    c.invalidate_weight_carried_cache();
    const vpart_reference &primary_vpr = cargo_parts.front();
    vehicle &veh = primary_vpr.vehicle();
    const tripoint_bub_ms where = veh.bub_part_pos( here, primary_vpr.part() );
    int items_did_not_fit_count = 0;
    int into_vehicle_count = 0;
    std::string part_name = primary_vpr.info().name();
    // can't use constant reference here because of the spill_contents()
    for( item it : items ) {
        if( handle_spillable_contents( c, it, here ) ) {
            continue;
        }

        if( it.made_of( phase_id::LIQUID ) ) {
            here.add_item_or_charges( c.pos_bub(), it );
            it.charges = 0;
        }

        if( !insert_item_into_cargo_parts( c, here, veh, cargo_parts, it,
                                           result, into_vehicle_count, part_name ) ) {
            items_did_not_fit_count += it.count();
            //~ %1$s is item name, %2$s is vehicle name, %3$s is vehicle part name
            ccb::sim::messages::push( here.world(), m_mixed, _( "Unable to fit %1$s in the %2$s's %3$s." ),
                                      it.tname(), veh.name, part_name );
            if( reason != item_drop_reason::deliberate &&
                c.can_pickVolume( it ) && ccb::domains::character::can_pickWeight( c, it, false ) ) {
                result.push_back( c.i_add( it ) );
                craft_relocated( result.back() );
            } else if( reason != item_drop_reason::deliberate &&
                       !c.has_wield_conflicts( it ) && c.can_wield( it ).success() ) {
                c.wield( it );
                result.emplace_back( c.get_wielded_item() );
                craft_relocated( result.back() );
            } else {
                const std::string ter_name = here.name( where );
                //~ %1$s - item name, %2$s - terrain name
                ccb::sim::messages::push( here.world(), _( "The %1$s falls to the %2$s." ), it.tname(),
                                          ter_name );
                result.push_back( here.add_item_or_charges_ret_loc( where, it ) );
                craft_relocated( result.back() );
            }
        } else if( it.count_by_charges() && it.charges <= 0 ) {
            continue;
        }
        ccb::domains::items::handle_pickup_ownership( it, c );
    }

    report_vehicle_put_result( c, reason, items, veh, part_name,
                               items_did_not_fit_count, into_vehicle_count );
    return result;
}

std::vector<item_location> drop_on_map( Character &you, item_drop_reason reason,
                                        const std::list<item> &items,
                                        map *here, const tripoint_bub_ms &where )
{
    if( items.empty() ) {
        return {};
    }
    const std::string ter_name = here->name( where );
    const bool can_move_there = here->passable_through( where );

    if( same_type( items ) ) {
        const item &it = items.front();
        const int dropcount = items.size() * it.count();
        const std::string it_name = it.tname( dropcount );

        switch( reason ) {
            case item_drop_reason::deliberate:
                if( can_move_there ) {
                    you.add_msg_player_or_npc(
                        n_gettext( "You drop your %1$s on the %2$s.",
                                   "You drop your %1$s on the %2$s.", dropcount ),
                        n_gettext( "<npcname> drops their %1$s on the %2$s.",
                                   "<npcname> drops their %1$s on the %2$s.", dropcount ),
                        it_name, ter_name
                    );
                } else {
                    you.add_msg_player_or_npc(
                        n_gettext( "You put your %1$s in the %2$s.",
                                   "You put your %1$s in the %2$s.", dropcount ),
                        n_gettext( "<npcname> puts their %1$s in the %2$s.",
                                   "<npcname> puts their %1$s in the %2$s.", dropcount ),
                        it_name, ter_name
                    );
                }
                break;
            case item_drop_reason::too_large:
                you.add_msg_if_player(
                    n_gettext( "There's no room in your inventory for the %s, so you drop it.",
                               "There's no room in your inventory for the %s, so you drop them.", dropcount ),
                    it_name
                );
                break;
            case item_drop_reason::too_heavy:
                you.add_msg_if_player(
                    n_gettext( "The %s is too heavy to carry, so you drop it.",
                               "The %s is too heavy to carry, so you drop them.", dropcount ),
                    it_name
                );
                break;
            case item_drop_reason::tumbling:
                you.add_msg_if_player(
                    m_bad,
                    n_gettext( "Your %1$s tumbles to the %2$s.",
                               "Your %1$s tumble to the %2$s.", dropcount ),
                    it_name, ter_name
                );
                break;
        }

        ccb::sim::WorldRuntime *const wr = you.world();
        if( options_manager::get_option<bool>( wr != nullptr ? wr->options() : nullptr,
                                               "AUTO_NOTES_DROPPED_FAVORITES" )
            && ( it.is_favorite
        || ccb::domains::items::has_any_with( it,  []( const item & it ) {
        return it.is_favorite;
    }, pocket_type::CONTAINER ) ) ) {
            const tripoint_abs_omt your_pos = you.pos_abs_omt();
            if( wr != nullptr && wr->overmaps() != nullptr ) {
                overmapbuffer &omb = *wr->overmaps();
                if( !omb.has_note( your_pos ) ) {
                    omb.add_note( your_pos, it.display_name() );
                } else {
                    omb.add_note( your_pos, omb.note( your_pos ) + "; " + it.display_name() );
                }
            }
        }
    } else {
        switch( reason ) {
            case item_drop_reason::deliberate:
                if( can_move_there ) {
                    you.add_msg_player_or_npc(
                        _( "You drop several items on the %s." ),
                        _( "<npcname> drops several items on the %s." ),
                        ter_name
                    );
                } else {
                    you.add_msg_player_or_npc(
                        _( "You put several items in the %s." ),
                        _( "<npcname> puts several items in the %s." ),
                        ter_name
                    );
                }
                break;
            case item_drop_reason::too_large:
            case item_drop_reason::too_heavy:
            case item_drop_reason::tumbling:
                you.add_msg_if_player( m_bad, _( "Some items tumble to the %s." ), ter_name );
                break;
        }
    }
    std::vector<item_location> items_dropped;
    for( const item &it : items ) {
        // Use ret_loc variant so the item_location tracks the actual position,
        // which may differ from 'where' if the tile overflowed to an adjacent one.
        item_location dropped_loc = here->add_item_or_charges_ret_loc( where, it );
        if( dropped_loc.get_item() ) {
            craft_relocated( dropped_loc );
            items_dropped.push_back( std::move( dropped_loc ) );
        }
        // Create a new temporary, handle pickup ownership on it, immediately throw away the temporary??
        item owner_tmp( it );
        ccb::domains::items::handle_pickup_ownership( owner_tmp, you );
    }

    you.body_state().recoil = MAX_RECOIL;
    you.invalidate_weight_carried_cache();

    return items_dropped;
}

void put_into_vehicle_or_drop( Character &you, item_drop_reason reason,
                               const std::list<item> &items )
{
    map &here = target_map( you );

    put_into_vehicle_or_drop( you, reason, items, &here, you.pos_bub( here ) );
}

void put_into_vehicle_or_drop( Character &you, item_drop_reason reason,
                               const std::list<item> &items,
                               map *here, const tripoint_bub_ms &where, bool force_ground )
{
    const optional_vpart_position vp = here->veh_at( where );
    const std::vector<vpart_reference> cargo_parts = vp.cargo_parts( false, true );
    if( !cargo_parts.empty() && !force_ground &&
        !vp->vehicle().is_tile_cargo_locked_from( *here, where, &you ) ) {
        try_to_put_into_vehicle( you, reason, items, cargo_parts );
        return;
    }
    drop_on_map( you, reason, items, here, where );
}

std::vector<item_location> put_into_vehicle_or_drop_ret_locs( Character &you,
        item_drop_reason reason,
        const std::list<item> &items, tripoint_bub_ms dest )
{
    map &here = target_map( you );

    // If they didn't specify somewhere to place, drop at the character's feet.
    if( dest == tripoint_bub_ms::invalid ) {
        dest = you.pos_bub( here );
    }

    return put_into_vehicle_or_drop_ret_locs( you, reason, items, &here, dest );
}

std::vector<item_location> put_into_vehicle_or_drop_ret_locs( Character &you,
        item_drop_reason reason,
        const std::list<item> &items,
        map *here, const tripoint_bub_ms &where, bool force_ground )
{
    const optional_vpart_position vp = here->veh_at( where );
    const std::vector<vpart_reference> cargo_parts = vp.cargo_parts( false, true );
    if( !cargo_parts.empty() && !force_ground &&
        !vp->vehicle().is_tile_cargo_locked_from( *here, where, &you ) ) {
        return try_to_put_into_vehicle( you, reason, items, cargo_parts );
    }
    return drop_on_map( you, reason, items, here, where );
}

static double get_capacity_fraction( int capacity, int volume )
{
    // fraction of capacity the item would occupy
    // fr = 1 is for capacity smaller than is size of item
    // in such case, let's assume player does the trip for full cost with item in hands
    double fr = 1;

    if( capacity > volume ) {
        fr = static_cast<double>( volume ) / capacity;
    }

    return fr;
}

int activity_helpers::move_cost_inv( const Character &who, const item &it,
                                     const tripoint_bub_ms &src,
                                     const tripoint_bub_ms &dest )
{
    // to prevent potentially ridiculous number
    const int MAX_COST = 500;

    // it seems that pickup cost is flat 100
    // in function pick_one_up, variable moves_taken has initial value of 100
    // and never changes until it is finally used in function
    // remove_from_map_or_vehicle
    const int pickup_cost = 100;

    // drop cost for non-tumbling items (from inventory overload) is also flat 100
    // according to convert_to_items (it does contain todo to use calculated costs)
    const int drop_cost = 100;

    // typical flat ground move cost
    const int mc_per_tile = 100;

    // Only the operator's free inventory capacity affects their work cost.
    const int inventory_capacity = units::to_milliliter( ccb::domains::character::free_space( who ) );

    const int item_volume = units::to_milliliter( it.volume() );

    const double fr = get_capacity_fraction( inventory_capacity, item_volume );

    // approximation of movement cost between source and destination
    const int move_cost = mc_per_tile * rl_dist( src, dest ) * fr;

    return std::min( pickup_cost + drop_cost + move_cost, MAX_COST );
}

int activity_helpers::move_cost_cart(
    const Character &who, const item &it, const tripoint_bub_ms &src, const tripoint_bub_ms &dest,
    const units::volume &capacity )
{
    // to prevent potentially ridiculous number
    const int MAX_COST = 500;

    // cost to move item into the cart
    const int pickup_cost = Pickup::cost_to_move_item( who, it );

    // cost to move item out of the cart
    const int drop_cost = pickup_cost;

    // typical flat ground move cost
    const int mc_per_tile = 100;

    // only free cart capacity
    const int cart_capacity = units::to_milliliter( capacity );

    const int item_volume = units::to_milliliter( it.volume() );

    const double fr = get_capacity_fraction( cart_capacity, item_volume );

    // approximation of movement cost between source and destination
    const int move_cost = mc_per_tile * rl_dist( src, dest ) * fr;

    return std::min( pickup_cost + drop_cost + move_cost, MAX_COST );
}

int activity_helpers::move_cost( const Character &who, const item &it,
                                 const tripoint_bub_ms &src, const tripoint_bub_ms &dest )
{
    const map &here = target_map( who );
    if( zone_sorting::grabbed_cart( who, here ) ) {
        const tripoint_bub_ms cart_position = who.pos_bub() + who.body_state().grab_point;
        if( const std::optional<vpart_reference> ovp = here.veh_at( cart_position ).cargo() ) {
            return move_cost_cart( who, it, src, dest, ovp->items().free_volume() );
        }
    }
    return move_cost_inv( who, it, src, dest );
}

bool activity_helpers::activity_item_owned_by( const item &it, const Character &who )
{
    if( it.has_var( "activity_owner_id" ) ) {
        return activity_item_owned_by( it, who.getID() );
    }
    // Old saves stored only a display name. New claims always record identity.
    return it.has_var( "activity_var" ) && it.get_var( "activity_var" ) == who.identity().name;
}

bool activity_helpers::activity_item_owned_by( const item &it, character_id owner )
{
    return owner.is_valid() && it.has_var( "activity_owner_id" ) &&
           it.get_var( "activity_owner_id" ) == std::to_string( owner.get_value() );
}

bool activity_helpers::activity_item_reserved_for_other( const item &it, const Character &who )
{
    return ( it.has_var( "activity_owner_id" ) || it.has_var( "activity_var" ) ) &&
           !activity_item_owned_by( it, who );
}

void activity_helpers::mark_activity_item( item &it, const Character &who )
{
    it.set_var( "activity_var", who.identity().name );
    it.set_var( "activity_owner_id", std::to_string( who.getID().get_value() ) );
}

void activity_helpers::clear_activity_item( item &it )
{
    it.erase_var( "activity_var" );
    it.erase_var( "activity_owner_id" );
}

void activity_helpers::reserve_activity_item( Character &you, item_location loc )
{
    if( !loc || activity_item_reserved_for_other( *loc, you ) ) {
        return;
    }
    mark_activity_item( *loc, you );
    auto &reserved = you.inventory_state().may_activity_occupancy_after_end_items_loc;
    if( std::find( reserved.begin(), reserved.end(), loc ) == reserved.end() ) {
        reserved.push_back( loc );
    }
}

void activity_helpers::clean_may_activity_occupancy_items_var_if_is_avatar_and_no_activity_now(
    Character &you )
{
    if( ( you.world() != nullptr && you.world()->controls() != nullptr ?
          you.world()->controls()->controlled( you ) : you.has_native_player_control() ) &&
        !you.mind().activity && !ccb::domains::character::get_destination_activity( you ) &&
        ( you.mind().backlog.empty() || !you.mind().backlog.front().auto_resume ) ) {
        clean_may_activity_occupancy_items_var( you );
    }
}
void activity_helpers::clean_may_activity_occupancy_items_var( Character &you )
{
    for( item_location &loc : you.inventory_state().may_activity_occupancy_after_end_items_loc ) {
        if( loc && activity_item_owned_by( *loc, you ) ) {
            clear_activity_item( *loc );
        }
    }
    you.inventory_state().may_activity_occupancy_after_end_items_loc.clear();

}

namespace
{
template <typename T>
bool sorter_out_of_bounds_impl( Character &you, const T &act )
{
    ccb::sim::WorldRuntime *const wr = you.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    if( !here.inbounds( you.pos_bub() ) ) {
        // p is implicitly an NPC that has been moved off the map, so reset the activity
        // and unload them
        you.cancel_activity();
        you.assign_activity( act );
        you.set_moves( 0 );
        ccb::domains::game::reload_npcs( *wr );
        return true;
    }
    return false;
}
} // namespace

bool zone_sorting::sorter_out_of_bounds( Character &you, const player_activity &act )
{
    return sorter_out_of_bounds_impl( you, act );
}

bool zone_sorting::sorter_out_of_bounds( Character &you, const activity_actor &act )
{
    return sorter_out_of_bounds_impl( you, act );
}

bool zone_sorting::sorter_out_of_bounds( Character &you, const activity_id &act )
{
    return sorter_out_of_bounds_impl( you, act );
}
