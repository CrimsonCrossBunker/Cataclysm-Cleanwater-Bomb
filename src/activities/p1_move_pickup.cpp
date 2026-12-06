#include "activities/activity_actor.h"
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>
#include "activities/activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "activities/activity_item_handling.h"
#include "activities/activity_liquid_handling.h"
#include "domains/character/avatar_action.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_location.h"
#include "domains/items/item_move.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/overmap.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_items_ops.h"
#include "sim/world/world_runtime.h"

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

void move_items_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !operator_id.is_valid() ) {
        operator_id = who.getID();
    }
    if( operator_id != who.getID() ) {
        act.set_to_null();
        return;
    }
    if( owned_selection ) {
        do_owned_item_move( who, act, *owned_selection );
        return;
    }
    if( target_items.size() != quantities.size() ||
    std::any_of( quantities.begin(), quantities.end(), []( int count ) {
    return count < 0;
} ) ) {
        act.set_to_null();
        return;
    }
    const character_action_guard lifetime( who );
    const auto activity_current = [&]() {
        return lifetime && act.actor.get() == this;
    };
    map &here = target_map( who );

    const tripoint_bub_ms dest = relative_destination + who.pos_bub();

    while( who.get_moves() > 0 && !target_items.empty() ) {
        item_location target = std::move( target_items.back() );
        const int quantity = quantities.back();
        target_items.pop_back();
        quantities.pop_back();

        if( !target ) {
            // A haul target can disappear when stacks merge or another action
            // moves it after this activity was queued.  Skip it and continue
            // hauling the remaining items without interrupting the player.
            if( !hauling_mode ) {
                debugmsg( "Lost target item of ACT_MOVE_ITEMS" );
            }
            continue;
        }

        // Check that we can pick it up.
        if( !target->made_of_from_type( phase_id::SOLID ) ||
            ( target.carrier() && target.carrier() != &who ) ||
            activity_helpers::activity_item_reserved_for_other( *target, who ) ) {
            continue;
        }
        // Spill out any invalid contents first
        target.overflow( here );
        if( !activity_current() ) {
            return;
        }
        if( !target ) {
            continue;
        }

        item &leftovers = *target;
        // Make a copy to be put in the destination location
        item newit = leftovers;

        if( newit.is_owned_by( who, true ) ||
            ( ( who.world() != nullptr && who.world()->controls() != nullptr ?
                who.world()->controls()->controlled( who ) : who.has_native_player_control() ) &&
              who.get_value( "THIEF_MODE" ).str() == "THIEF_STEAL" ) ) {
            // There are two distinct reasons we could get here:
            //
            //  1. This item was already owned by our 'who' at top level.
            //  2. This item is NOT owned by 'who,' but 'who' is a player character with a THIEF_STEAL preference.
            //     By setting the preference, the player is explicitly telling us to steal it, so we do.
            //
            // Either way, handle_pickup_ownership() will do the right thing.
            ccb::domains::items::handle_pickup_ownership( newit,  who );
            if( !activity_current() ) {
                return;
            }
            if( !target ) {
                continue;
            }
        } else {
            continue;
        }

        // Handle charges, quantity == 0 means move all
        if( quantity != 0 && newit.count_by_charges() ) {
            newit.charges = std::min( newit.charges, quantity );
            leftovers.charges -= newit.charges;
        } else {
            leftovers.charges = 0;
        }

        // This is for hauling across zlevels, remove when going up and down stairs
        // is no longer teleportation
        const tripoint_bub_ms src = target.pos_bub( here );
        const int distance = src.z() == dest.z() ? std::max( static_cast<int>( trig_dist( src, dest ) ),
            1 ) : 1;
        // Yuck, I'm sticking weariness scaling based on activity level here
        const float weary_mult = ccb::domains::character::exertion_adjusted_move_multiplier( who,  exertion_level() );
        who.mod_moves( -Pickup::cost_to_move_item( who, newit ) * distance / weary_mult );
        if( to_vehicle ) {
            put_into_vehicle_or_drop( who, item_drop_reason::deliberate, { newit }, &here, dest );
        } else {
            std::vector<item_location> dropped_items = drop_on_map( who, item_drop_reason::deliberate, { newit },
                &here, dest );
            if( !activity_current() ) {
                return;
            }
            if( hauling_mode ) {
                who.inventory_state().haul_list.insert( who.inventory_state().haul_list.end(), dropped_items.begin(), dropped_items.end() );
            }
        }
        if( !activity_current() ) {
            return;
        }
        // A drop callback may remove the source or its owner.
        if( target && target->charges <= 0 ) {
            target.remove_item();
        }
    }

    if( target_items.empty() ) {
        // Nuke the current activity, leaving the backlog alone.
        const bool was_hauling = hauling_mode;
        act.set_to_null();
        if( was_hauling ) {
            std::vector<item_location> haulable_items = ccb::domains::maps::get_haulable_items( here,  who.pos_bub() );
            bool overflow = ccb::domains::character::trim_haul_list( who,  haulable_items );
            if( who.is_hauling() && haulable_items.empty() ) {
                ccb::domains::character::stop_hauling( who );
            }

            if( overflow ) {
                who.add_msg_if_player( m_warning,
                                       _( "You lose track of some hauled items as they didn't fit on the current tile." ) );
            }
        }
    }
}

void move_items_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "target_items", target_items );
    jsout.member( "quantities", quantities );
    jsout.member( "to_vehicle", to_vehicle );
    jsout.member( "relative_destination", relative_destination );
    jsout.member( "hauling_mode", hauling_mode );
    jsout.member( "operator_id", operator_id );
    if( owned_selection ) {
        jsout.member( "owned_selection", *owned_selection );
    }

    jsout.end_object();
}

std::unique_ptr<activity_actor> move_items_activity_actor::deserialize( JsonValue &jsin )
{
    move_items_activity_actor actor( {}, {}, false, tripoint_rel_ms::zero );

    JsonObject data = jsin.get_object();

    data.read( "target_items", actor.target_items );
    data.read( "quantities", actor.quantities );
    data.read( "to_vehicle", actor.to_vehicle );
    data.read( "relative_destination", actor.relative_destination );
    data.read( "hauling_mode", actor.hauling_mode );
    data.read( "operator_id", actor.operator_id );
    data.read( "owned_selection", actor.owned_selection );

    return actor.clone();
}

static void cancel_pickup( Character &who )
{
    who.cancel_activity();
    if( who.is_hauling() &&
        !ccb::domains::maps::has_haulable_items( target_map( who ),  who.pos_bub() ) ) {
        ccb::domains::character::stop_hauling( who );
    }
    ccb::domains::character::drop_invalid_inventory( who );
}

void pickup_activity_actor::do_turn( player_activity &, Character &who )
{
    // If we don't have target items bail out
    if( target_items.empty() ) {
        cancel_pickup( who );
        return;
    }

    // If the player moves while picking up (i.e.: in a moving vehicle) cancel
    // the activity, only populate starting_pos when grabbing from the ground
    if( starting_pos && *starting_pos != who.pos_bub() ) {
        who.add_msg_if_player( _( "Moving canceled auto-pickup." ) );
        cancel_pickup( who );
        return;
    }

    // False indicates that the player canceled pickup when met with some prompt
    const bool is_primary_player =
        who.world() != nullptr && &who == who.world()->primary_character();
    const bool keep_going = Pickup::do_pickup( who, target_items, quantities, autopickup,
        stash_successful, info,
        is_primary_player ? Pickup::interaction::interactive : Pickup::interaction::unattended );

    // If there are items left we ran out of moves, so continue the activity
    // Otherwise, we are done.
    if( !keep_going || target_items.empty() ) {
        if( !stash_successful && !autopickup ) {
            who.add_msg_if_player( m_bad, _( "Some items were not picked up!" ) );
        }

        cancel_pickup( who );

        if( !keep_going && is_primary_player ) {
            // The user canceled the activity, so we're done
            // AIM might have more pickup activities pending, also cancel them.
            if( who.world() != nullptr ) {
                who.world()->activity_ui().aim_transfer_reset_pending = true;
            }
        }
    }
}

void pickup_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "target_items", target_items );
    jsout.member( "quantities", quantities );
    jsout.member( "starting_pos", starting_pos );
    jsout.member( "stash_successful", stash_successful );
    jsout.member( "autopickup", autopickup );
    jsout.member( "info", info );

    jsout.end_object();
}

std::unique_ptr<activity_actor> pickup_activity_actor::deserialize( JsonValue &jsin )
{
    pickup_activity_actor actor( {}, {}, std::nullopt, false );

    JsonObject data = jsin.get_object();

    data.read( "target_items", actor.target_items );
    data.read( "quantities", actor.quantities );
    data.read( "starting_pos", actor.starting_pos );
    data.read( "stash_successful", actor.stash_successful );
    data.read( "autopickup", actor.autopickup );
    data.read( "info", actor.info );

    return actor.clone();
}

