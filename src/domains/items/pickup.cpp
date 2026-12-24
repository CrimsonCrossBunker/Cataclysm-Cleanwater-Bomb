#include "domains/items/pickup.h"

#include "activities/activity_helpers.h"

#include "domains/systems/coordinates.h"
#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_study_loot.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/crafting/crafting.h"
#include "domains/items/contents_change_handler.h"
#include "sim/world/choice_session.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/sim_world.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/game_constants.h"
#include "item.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle.h"

using ItemCount = std::pair<item, int>;
using PickupMap = std::map<std::string, ItemCount>;

static const flag_id json_flag_SHREDDED( "SHREDDED" );
static const zone_type_id zone_type_NO_AUTO_PICKUP( "NO_AUTO_PICKUP" );

//helper function for Pickup::autopickup
static void show_pickup_message( const ccb::sim::WorldRuntime *const world,
                                 const PickupMap &mapPickup )
{
    for( const auto &entry : mapPickup ) {
        const std::string name = ccb::domains::items::display_name_with_count( entry.second.first,
                                 entry.second.second );
        if( entry.second.first.invlet != 0 ) {
            ccb::sim::messages::push( world, _( "You pick up: %s [%c]" ),
                                      name, entry.second.first.invlet );
        } else {
            ccb::sim::messages::push( world, _( "You pick up: %s" ), name );
        }
    }
}

namespace
{
struct pickup_count {
    bool pick = false;
    //count is 0 if the whole stack is being picked up, nonzero otherwise.
    int count = 0;
};

enum pickup_answer : int {
    CANCEL = -1,
    WIELD,
    SPILL,
    STASH,
    NUM_ANSWERS
};
} // namespace

static pickup_answer handle_problematic_pickup( Character &u, const item &it,
        const std::string &explain )
{
    item empty_it( it );
    empty_it.get_contents().clear_items();
    const bool can_pickup = ccb::domains::character::can_stash( u,  empty_it ) &&
                            ccb::domains::character::can_pickWeight( u,  empty_it );

    std::vector<ccb::protocol::ChoiceOption> options;
    std::vector<int> retvals;
    if( ccb::domains::items::is_bucket_nonempty( it ) ) {
        options.push_back( {
            "WIELD", string_format( _( "Wield %s" ), it.display_name() ), true
        } );
        retvals.push_back( WIELD );
        options.push_back( {
            "SPILL",
            string_format( _( "Spill contents of %s, then pick up %s" ), it.tname(), it.display_name() ),
            can_pickup
        } );
        retvals.push_back( SPILL );
    }
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                u.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "pickup::problematic_pickup", explain, std::move( options ) ) );
    int choice = CANCEL;
    if( ans != nullptr && !ans->cancelled && ans->selected_index &&
        *ans->selected_index >= 0 &&
        static_cast<size_t>( *ans->selected_index ) < retvals.size() ) {
        choice = retvals[*ans->selected_index];
    }

    if( choice <= CANCEL || choice >= NUM_ANSWERS ) {
        return CANCEL;
    }

    return static_cast<pickup_answer>( choice );
}

static bool query_thief_for_world( ccb::sim::WorldRuntime *const wr, const item &it )
{
    const std::string stealing_prompt = string_format(
                                            _( "Picking up %s will be considered stealing from %s, continue?" ), it.display_name(),
                                            ccb::domains::items::get_owner_name( it, wr ) );
    const std::vector<ccb::protocol::ChoiceOption> opts = {
        { "YES", _( "Yes" ), true },
        { "NO", _( "No" ), true },
        { "ALWAYS", _( "Always" ), true },
        { "NEVER", _( "Never" ), true }
    };
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                wr, ccb::protocol::ChoiceSpec::select_one( "pickup::query_thief", stealing_prompt, opts ) );
    if( ans == nullptr ) {
        const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( wr );
        if( cs != nullptr && cs->has_pending_choice() ) {
            return false;
        }
    }
    const std::string answer = ( ans != nullptr && !ans->cancelled && !ans->selected_id.empty() )
                               ? ans->selected_id : std::string( "NO" );
    // Get faction info for item so we can set steal persist
    const faction_id owner = it.get_owner();
    faction *owner_fac = ( wr != nullptr && wr->factions() != nullptr ) ?
                         wr->factions()->get( owner, false ) : nullptr;
    if( answer == "YES" ) {
        if( owner_fac ) {
            owner_fac->steal_persist = std::nullopt;
        }
        return true;
    } else if( answer == "NO" ) {
        if( owner_fac ) {
            owner_fac->steal_persist = std::nullopt;
        }
        return false;
    } else if( answer == "ALWAYS" ) {
        if( owner_fac ) {
            owner_fac->steal_persist = true;
        }
        return true;
    } else if( answer == "NEVER" ) {
        if( owner_fac ) {
            owner_fac->steal_persist = false;
        }
        return false;
    } else {
        // error
        debugmsg( "Not a valid option [ %s ]", answer );
    }
    return false;
}

bool Pickup::query_thief( ccb::sim::WorldRuntime *const world, const item &it )
{
    return query_thief_for_world( world, it );
}

static bool is_bulk_load( const Pickup::pick_info &lhs, const Pickup::pick_info &rhs )
{
    // Check if storage is the same
    if( lhs.dst && rhs.dst && lhs.dst->stacks_with( *rhs.dst ) &&
        lhs.dst.where() == item_location::type::container &&
        rhs.dst.where() == item_location::type::container &&
        lhs.dst.parent_item() == rhs.dst.parent_item() ) {
        // Check if source is the same
        if( lhs.src_type == rhs.src_type ) {
            switch( lhs.src_type ) {
                case item_location::type::container:
                    return lhs.src_container == rhs.src_container;
                    break;
                case item_location::type::map:
                case item_location::type::vehicle:
                    return lhs.src_pos == rhs.src_pos;
                    break;
                default:
                    break;
            }
        }
    }
    return false;
}

static bool check_pickup_ownership( Character &player_character, const item &newit,
                                    bool &stash_successful, Pickup::interaction prompts )
{
    if( newit.is_owned_by( player_character, true ) ) {
        return true;
    }
    const std::string thief_mode = player_character.get_value( "THIEF_MODE" ).str();
    if( thief_mode == "THIEF_HONEST" ) {
        return false;
    }
    if( thief_mode != "THIEF_STEAL" ) {
        // Default (THIEF_ASK) - check faction steal_persist
        ccb::sim::WorldRuntime *const wr = player_character.world();
        faction *owner_fac = ( wr != nullptr && wr->factions() != nullptr ) ?
                             wr->factions()->get( newit.get_owner(), false ) : nullptr;
        if( owner_fac && owner_fac->steal_persist.has_value() ) {
            if( !*owner_fac->steal_persist ) {
                return false; // NEVER
            }
            // ALWAYS
        } else if( prompts == Pickup::interaction::unattended ) {
            stash_successful = false;
            return false;
        } else if( !query_thief_for_world( wr, newit ) ) {
            return false;
        }
    }
    return true;
}

static pickup_answer select_pickup_action( Character &player_character, item_location &newloc,
        item &newit, bool autopickup, Pickup::interaction prompts,
        bool &got_water, bool &got_gas, bool &got_frozen_liquid,
        bool &stash_successful, bool &did_prompt )
{
    if( ccb::domains::items::is_frozen_liquid( newit ) ) {
        if( newit.has_flag( json_flag_SHREDDED ) ) {
            return STASH;
        }
        if( prompts == Pickup::interaction::unattended ) {
            // Crushing can require player input; a simulation worker may not
            // borrow the host's tools, decisions, or UI to resolve it.
            stash_successful = false;
            got_frozen_liquid = true;
            return CANCEL;
        }
        if( ccb::domains::character::crush_frozen_liquid( player_character, newloc ) ) {
            newit.set_flag( json_flag_SHREDDED );
            return STASH;
        }
        got_frozen_liquid = true;
        return CANCEL;
    }
    if( newit.made_of_from_type( phase_id::LIQUID ) ) {
        got_water = true;
        return CANCEL;
    }
    if( newit.made_of_from_type( phase_id::GAS ) ) {
        got_gas = true;
        return CANCEL;
    }
    if( ccb::domains::items::is_bucket_nonempty( newit ) ) {
        if( !autopickup && prompts == Pickup::interaction::interactive ) {
            const std::string &explain = string_format( _( "Can't stash %s while it's not empty" ),
                                         newit.display_name() );
            did_prompt = true;
            return handle_problematic_pickup( player_character, newit, explain );
        }
        return CANCEL;
    }
    if( !ccb::domains::character::can_pickWeight_partial( player_character, newit, false ) ||
        !ccb::domains::character::can_stash_partial( player_character, newit, false ) ) {
        stash_successful = false;
        return CANCEL;
    }
    return STASH;
}

static bool finalize_picked_up_item( Character &player_character, map &here, item_location &loc,
                                     const item &newit, int quantity,
                                     const Pickup::pick_info &pre_info, Pickup::pick_info &info,
                                     bool &stash_successful )
{
    info.set_src( here, loc );
    info.total_bulk_volume += loc->volume( false, false, quantity );
    int distance = square_dist( player_character.pos_bub(), loc.pos_bub( here ) );
    info.picked_up_volume += newit.volume();
    info.picked_up_mass += newit.weight();
    if( !is_bulk_load( pre_info, info ) ) {
        // Cost to take an item from a container or map
        player_character.mod_moves( -( loc.obtain_cost( player_character,
                                       quantity ) + ( distance * info.extra_moves_per_distance ) ) );
    } else {
        // Pure cost to handling item excluding overhead.
        player_character.mod_moves( ( -std::max( ccb::domains::character::item_handling_cost(
                                          player_character, *loc, true, 0, quantity, true ), 1 ) +
                                      ( distance * info.extra_moves_per_distance ) ) );
    }
    contents_change_handler handler;
    handler.unseal_pocket_containing( loc );
    if( !loc ) {
        stash_successful = false;
        return false;
    }
    item &orig_it = *loc.get_item();
    // Subtract moved charges instead of assigning leftover charges,
    // since the total charges of the original item may have changed
    // due to merging.
    if( orig_it.charges > newit.charges ) {
        orig_it.charges -= newit.charges;
        loc.on_contents_changed();
    } else {
        loc.remove_item();
    }
    ccb::domains::character::flag_encumbrance( player_character );
    player_character.invalidate_weight_carried_cache();

    // Remove DROPPED_FAVORITES autonote if exists.
    if( player_character.world() != nullptr && player_character.world()->overmaps() != nullptr ) {
        const tripoint_abs_omt note_pos = player_character.pos_abs_omt();
        overmapbuffer &omb = *player_character.world()->overmaps();
        if( omb.note( note_pos ) == newit.display_name() ) {
            omb.delete_note( note_pos );
        }
    }
    return true;
}

static bool is_locked_vehicle_cargo_pickup( Character &player_character, map &here,
        const item_location &loc, Pickup::interaction prompts )
{
    if( loc.where() != item_location::type::vehicle ) {
        return false;
    }
    const tripoint_bub_ms vpos = loc.pos_bub( here );
    const optional_vpart_position ovp = here.veh_at( vpos );
    if( !ovp || !ovp->vehicle().is_tile_cargo_locked_from( here, vpos, &player_character ) ) {
        return false;
    }
    if( prompts == Pickup::interaction::interactive ) {
        player_character.add_msg_if_player( m_info, _( "That compartment is locked." ) );
    }
    return true;
}

static bool stash_picked_up_item( Character &player_character,
                                  const character_action_guard &lifetime,
                                  const safe_reference<map> &context, item_location &loc, item &newit,
                                  item &it, PickupMap &mapPickup, bool &stash_successful,
                                  Pickup::pick_info &info, bool &picked_up )
{
    int last_charges = newit.charges;
    ret_val<item_location> ret = ccb::domains::character::i_add_or_fill( player_character, newit, true,
                                 nullptr, &it, /*allow_drop=*/false, /*allow_wield=*/false, false );
    if( !lifetime || !context || !loc ) {
        stash_successful = false;
        return false;
    }
    item_location added_it = ret.value();
    if( ret.success() ) {
        craft_relocated( added_it );
        if( added_it == item_location::nowhere ) {
            newit.charges = last_charges - newit.charges;
            if( newit.charges != 0 ) {
                auto &entry = mapPickup[newit.tname()];
                entry.second += newit.charges;
                entry.first = newit;
                picked_up = true;
            }
        } else if( &*added_it == &it ) {
            it.charges = last_charges;
        } else {
            auto &entry = mapPickup[newit.tname()];
            entry.second += newit.count();
            entry.first = newit;
            picked_up = true;
        }
    }
    if( picked_up ) {
        info.set_dst( added_it );
    }
    return true;
}

// Returns false if pickup caused a prompt and the player selected to cancel pickup
static bool pick_one_up( Character &player_character, item_location &loc, int quantity,
                         bool &got_water, bool &got_gas,
                         PickupMap &mapPickup, bool autopickup, bool &stash_successful, bool &got_frozen_liquid,
                         Pickup::pick_info &info, Pickup::interaction prompts )
{
    ccb::sim::WorldRuntime *const wr = player_character.world() != nullptr ?
                                       player_character.world() : loc.world();
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        stash_successful = false;
        return false;
    }
    map &here = wr->current_map();
    const character_action_guard lifetime( player_character );
    const auto context = here.get_context_reference();
    bool picked_up = false;
    Pickup::pick_info pre_info( info );

    // We already checked in do_pickup if this was a nullptr
    // Make copies so the original remains untouched if we bail out
    item_location newloc = loc;
    if( is_locked_vehicle_cargo_pickup( player_character, here, newloc, prompts ) ) {
        return true;
    }
    //original item reference
    item &it = *newloc.get_item();
    //new item (copy)
    item newit = it;

    // The picked-up copy no longer belongs to the reservation at this location.
    // Also release orphaned marks from older activities, including our own.
    // Leave the source unchanged if pickup is cancelled or only takes a portion.
    activity_helpers::clear_activity_item( newit );
    if( !check_pickup_ownership( player_character, newit, stash_successful, prompts ) ) {
        return true;
    }
    if( newit.invlet != '\0' &&
        ccb::domains::character::invlet_to_item( player_character, newit.invlet ) != nullptr ) {
        // Existing invlet is not re-usable, remove it and let the code in player.cpp/inventory.cpp
        // add a new invlet, otherwise keep the (usable) invlet.
        newit.invlet = '\0';
    }

    // Handle charges, quantity == 0 means move all
    if( quantity != 0 && newit.count_by_charges() ) {
        if( newit.charges > quantity ) {
            newit.charges = quantity;
        }
    }

    if( ( info.max_volume != -1_ml && newit.volume() + info.picked_up_volume > info.max_volume ) ||
        ( info.max_mass != -1_gram && newit.weight() + info.picked_up_mass > info.max_mass ) ) {
        stash_successful = false;
        return false;
    }

    bool did_prompt = false;
    const pickup_answer option = select_pickup_action(
                                     player_character, newloc, newit, autopickup, prompts,
                                     got_water, got_gas, got_frozen_liquid, stash_successful, did_prompt );

    switch( option ) {
        case NUM_ANSWERS:
            // Some other option
            break;
        case CANCEL:
            picked_up = false;
            break;
        case WIELD:
            picked_up = player_character.wield( newit );
            break;
        case SPILL:
            if( ccb::domains::items::is_container_empty( newit ) ) {
                debugmsg( "Tried to spill contents from an empty container" );
                break;
            }
            //using original item, possibly modifying it
            picked_up = ccb::domains::items::spill_contents( it, player_character );
            if( !picked_up ) {
                break;
            } else {
                const char invlet = newit.invlet;
                newit = it;
                newit.invlet = invlet;
            }
            [[fallthrough]];
        case STASH:
            if( !stash_picked_up_item( player_character, lifetime, context, loc, newit, it,
                                       mapPickup, stash_successful, info, picked_up ) ) {
                return false;
            }
            break;
    }

    if( !lifetime || !context || !loc ) {
        stash_successful = false;
        return false;
    }
    if( picked_up &&
        !finalize_picked_up_item( player_character, here, loc, newit, quantity, pre_info, info,
                                  stash_successful ) ) {
        return false;
    }

    return picked_up || !did_prompt;
}

bool Pickup::do_pickup( Character &player_character, std::vector<item_location> &targets,
                        std::vector<int> &quantities, bool autopickup, bool &stash_successful,
                        Pickup::pick_info &info, interaction prompts )
{
    if( targets.size() != quantities.size() ||
    std::any_of( quantities.begin(), quantities.end(), []( int quantity ) {
    return quantity < 0;
} ) ) {
        stash_successful = false;
        return false;
    }
    bool got_water = false;
    bool got_gas = false;
    bool got_frozen_liquid = false;
    bool weight_is_okay = ( player_character.weight_carried() <= player_character.weight_capacity() );

    // Map of items picked up so we can output them all at the end and
    // merge dropping items with the same name.
    PickupMap mapPickup;

    const character_action_guard lifetime( player_character );
    bool problem = false;
    while( !problem && lifetime && player_character.get_moves() >= 0 && !targets.empty() ) {
        item_location target = std::move( targets.back() );
        int quantity = quantities.back();
        // Whether we pick the item up or not, we're done trying to do so,
        // so remove it from the list.
        targets.pop_back();
        quantities.pop_back();

        if( !target ) {
            // The item may legitimately burn up or otherwise disappear while pickup is queued.
            add_msg_debug( debugmode::DF_ACTIVITY, "lost target item of ACT_PICKUP" );
            continue;
        }
        problem = !pick_one_up( player_character, target, quantity, got_water, got_gas, mapPickup,
                                autopickup, stash_successful, got_frozen_liquid, info, prompts );
        if( !lifetime ) {
            return false;
        }
        if( problem ) {
            const ccb::sim::ChoiceSession *const cs =
                ccb::sim::active_choice_session( player_character.world() );
            if( cs != nullptr && cs->has_pending_choice() ) {
                targets.push_back( std::move( target ) );
                quantities.push_back( quantity );
                got_frozen_liquid = false;
                return true;
            }
        }
        if( info.total_bulk_volume > 200_ml ) {
            // Bulk loading is not allowed beyond a certain volume
            info = Pickup::pick_info();
        }
    }

    if( prompts == interaction::interactive && !mapPickup.empty() ) {
        show_pickup_message( player_character.world(), mapPickup );
    }
    if( prompts == interaction::interactive && got_frozen_liquid ) {
        ccb::sim::messages::push( player_character.world(),  m_info,
                                  _( "Chunks of frozen liquid cannot be picked up without the correct tools." ) );
    }
    if( prompts == interaction::interactive && got_water ) {
        ccb::sim::messages::push( player_character.world(),  m_info,
                                  _( "Spilt liquid cannot be picked back up.  Try mopping it instead." ) );
    }
    if( prompts == interaction::interactive && got_gas ) {
        ccb::sim::messages::push( player_character.world(),  m_info,
                                  _( "Spilt gasses cannot be picked up.  They will disappear over time." ) );
    }
    if( prompts == interaction::interactive && weight_is_okay &&
        player_character.weight_carried() > player_character.weight_capacity() ) {
        ccb::sim::messages::push( player_character.world(),  m_bad, _( "You're overburdened!" ) );
    }

    player_character.body_state().recoil = MAX_RECOIL;

    return !problem;
}

static void autopickup_on_world( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    Character &player = wr.player();
    map &local = wr.current_map();

    if( local.i_at( p ).empty() &&
        !options_manager::get_option<bool>( wr.options(),
                                            "AUTO_PICKUP_ADJACENT" ) ) {
        return;
    }
    // which items are we grabbing?
    std::vector<item_stack::iterator> here;
    map_stack mapitems = local.i_at( p );
    here.reserve( mapitems.size() );
    for( item_stack::iterator it = mapitems.begin(); it != mapitems.end(); ++it ) {
        here.push_back( it );
    }
    // Recursively pick up adjacent items if that option is on.
    if( options_manager::get_option<bool>( wr.options(),
                                           "AUTO_PICKUP_ADJACENT" ) && player.pos_bub() == p ) {
        //Autopickup adjacent
        std::array<direction, 8> adjacentDir = {
            direction::NORTH, direction::NORTHEAST, direction::EAST,
            direction::SOUTHEAST, direction::SOUTH, direction::SOUTHWEST,
            direction::WEST, direction::NORTHWEST
        };
        for( direction &elem : adjacentDir ) {

            tripoint_rel_ms apos = tripoint_rel_ms( point_rel_ms( displace_XY( elem ) ), 0 );

            autopickup_on_world( wr, p + apos );
        }
    }
    // Bail out if this square cannot be auto-picked-up
    if( ccb::domains::game::check_zone( wr, zone_type_NO_AUTO_PICKUP, tripoint_bub_ms( p ) ) ||
        local.has_flag( ter_furn_flag::TFLAG_SEALED, p ) ) {
        return;
    }
    drop_locations selected_items = auto_pickup::select_items( local, here, tripoint_bub_ms( p ) );
    if( selected_items.empty() ) {
        return;
    }
    // At this point we've selected our items, register an activity to pick them up.
    std::vector<int> quantities;
    std::vector<item_location> target_items;
    target_items.reserve( selected_items.size() );
    quantities.reserve( selected_items.size() );
    for( drop_location selected : selected_items ) {
        item *it = selected.first.get_item();
        if( ccb::domains::character::can_pickWeight_partial( player,  *it, false ) &&
            ccb::domains::character::can_stash_partial( player,  *it, false ) ) {
            target_items.push_back( selected.first );
            quantities.push_back( it->count_by_charges() ? it->charges : 0 );
        }
    }
    if( target_items.empty() ) {
        return;
    }
    pickup_activity_actor actor( target_items, quantities, player.pos_bub(), true );
    player.assign_activity( actor );

    // Auto pickup will need to auto resume since there can be several of them on the stack.
    player.mind().activity.auto_resume = true;
}

// Auto pickup items at given location
void Pickup::autopickup( ccb::sim::WorldRuntime &world, const tripoint_bub_ms &p )
{
    autopickup_on_world( world, p );
}

int Pickup::cost_to_move_item( const Character &who, const item &it )
{
    // Do not involve inventory capacity, it's not like you put it in backpack
    int ret = 50;
    if( who.is_armed() ) {
        // No free hand? That will cost you extra
        ret += 20;
    }
    const int delta_weight = units::to_gram( it.weight() - who.weight_capacity() );
    // Is it too heavy? It'll take 10 moves per kg over limit
    ret += std::max( 0, delta_weight / 100 );

    // Keep it sane - it's not a long activity
    return std::min( 400, ret );
}

void Pickup::pick_info::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "total_bulk_volume", total_bulk_volume );
    jsout.member( "src_type", static_cast<int>( src_type ) );
    jsout.member( "src_pos", src_pos );
    jsout.member( "src_container", src_container );
    jsout.member( "dst", dst );
    jsout.member( "highlight", highlight );
    jsout.member( "extra_moves_per_distance", extra_moves_per_distance );
    jsout.member( "picked_up_volume", picked_up_volume );
    jsout.member( "max_volume", max_volume );
    jsout.member( "picked_up_mass", picked_up_mass );
    jsout.member( "max_mass", max_mass );
    jsout.end_object();
}

void Pickup::pick_info::deserialize( const JsonObject &jsobj )
{
    int src_type_ = 0;
    jsobj.read( "total_bulk_volume", total_bulk_volume );
    jsobj.read( "src_type", src_type_ );
    src_type = static_cast<item_location::type>( src_type_ );
    jsobj.read( "src_pos", src_pos );
    jsobj.read( "src_container", src_container );
    jsobj.read( "dst", dst );
    jsobj.read( "highlight", highlight );
    jsobj.read( "extra_moves_per_distance", extra_moves_per_distance );
    jsobj.read( "picked_up_volume", picked_up_volume );
    jsobj.read( "max_volume", max_volume );
    jsobj.read( "picked_up_mass", picked_up_mass );
    jsobj.read( "max_mass", max_mass );
}

void Pickup::pick_info::set_src( const map &here, const item_location &src_ )
{
    // item_location of source may become invalid after the item is moved, so save the information separately.
    src_pos = src_.pos_bub( here );
    src_container = src_.parent_item();
    src_type = src_.where();
}

void Pickup::pick_info::set_dst( const item_location &dst_ )
{
    dst = dst_;
}

bool Pickup::give_item( Character &giver, Character &receiver, item_location source )
{
    if( &giver == &receiver || !source || !source.held_by( giver ) ||
        giver.posz() != receiver.posz() || rl_dist( giver.pos_abs(), receiver.pos_abs() ) > 1 ||
        source->made_of( phase_id::LIQUID ) ||
        ( !ccb::domains::character::can_stash( receiver,  *source ) &&
          ( receiver.has_weapon() || !receiver.can_wield( *source ).success() ) ) ) {
        return false;
    }
    const int receiver_moves = receiver.get_moves();
    const on_out_of_scope restore_receiver_moves( [&]() {
        receiver.set_moves( receiver_moves );
    } );
    // Native obtain handles container removal, ownership and craft relocation.
    // Preflight above excludes the interactive overflow/drop fallback.
    if( !source.obtain( receiver ) ) {
        return false;
    }
    giver.mod_moves( -100 );
    return true;
}
