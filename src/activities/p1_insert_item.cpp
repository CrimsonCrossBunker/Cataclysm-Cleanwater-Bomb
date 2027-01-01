#include "activities/activity_actor.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_source.h"
#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <string>
#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_common.h"
#include "activities/activity_item_handling.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/items/contents_change_handler.h"
#include "domains/systems/coordinates.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/crafting.h"
#include "domains/systems/debug.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/items/harvest.h"
#include "domains/items/item_category.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/crafting/shearing.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/worldgen/weather_type.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const flag_id json_flag_NO_RELOAD( "NO_RELOAD" );

static int item_move_cost( Character &who, item_location &item, bool bulk_cost )
{
    if( !bulk_cost ) {
        // Cost to take an item from a container or map
        const int obtain_cost = item.obtain_cost( who );
        // Cost to move an item to a container, vehicle or the ground
        const int move_cost = Pickup::cost_to_move_item( who, *item );
        return obtain_cost + move_cost;
    } else {
        // Pure cost to handling item excluding overhead.
        return std::max( ccb::domains::character::item_handling_cost( who,  *item, true, 0, -1, true ), 1 );
    }
}

static bool is_bulk_load( const item_location &lhs, const item_location &rhs )
{
    if( lhs.where() == rhs.where() && lhs->stacks_with( *rhs ) ) {
        switch( lhs.where() ) {
            case item_location::type::container:
                return lhs.parent_item() == rhs.parent_item();
                break;
            case item_location::type::map:
            case item_location::type::vehicle:
                return lhs.pos_abs() == rhs.pos_abs();
                break;
            default:
                break;
        }
    }
    return false;
}

static bool is_empty_stackable_container_stack( const item_location &loc )
{
    return loc && loc->count_by_charges() && loc->charges > 1 &&
           loc->is_container() && ccb::domains::items::container_type_pockets_empty( *( loc ) );
}

static bool is_empty_stackable_container( const item_location &loc )
{
    return loc && loc->count_by_charges() && loc->charges > 0 &&
           loc->is_container() && ccb::domains::items::container_type_pockets_empty( *( loc ) );
}

static item_location single_container_from_stack( item_location &loc )
{
    if( is_empty_stackable_container_stack( loc ) ) {
        item_location split = loc.split_stack( 1 );
        if( split ) {
            return split;
        }
    }
    return loc;
}

insert_item_activity_actor insert_item_activity_actor::client_view()
{
    insert_item_activity_actor actor;
    actor.view_only = true;
    return actor;
}

void insert_item_activity_actor::remember_owned_locations( const Character &who )
{
    owned_selection = capture_insert_selection( who, holster, items,
                      allow_fill_count_by_charge_item_nested );
    owned_unsealed.clear();
    for( const item_location &container : handler.pending_containers() ) {
        if( container ) {
            owned_unsealed.push_back( capture_item_source( who, container ) );
        }
    }
}

bool insert_item_activity_actor::prepare_owned_turn( Character &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    map &here = who.world()->current_map();
    holster = resolve_item_source( who, here, owned_selection.destination );
    items.clear();
    for( const auto &selected : owned_selection.items ) {
        items.emplace_back( resolve_item_source( who, here, selected.first ), selected.second );
    }
    handler = contents_change_handler();
    for( const item_source &source : owned_unsealed ) {
        item_location container = resolve_item_source( who, here, source );
        if( container ) {
            handler.add_unsealed( container );
        }
    }
    return !items.empty() && valid_insert_item( who, holster, items.front().first );
}

void insert_item_activity_actor::do_turn( player_activity &, Character &who )
{
    if( view_only && who.world() != nullptr && who.world()->mp_hooks() != nullptr ) {
        who.world()->mp_hooks()->client_step_inventory_activity( *who.world() );
    }
}

void insert_item_activity_actor::start( player_activity &act, Character &who )
{
    if( view_only ) {
        act.moves_left = act.moves_total = 1;
        return;
    }
    if( server_owned ) {
        remember_owned_locations( who );
    }
    if( items.empty() || !holster || !items.front().first ||
        ( server_owned && !prepare_owned_turn( who ) ) ) {
        act.set_to_null();
        return;
    }
    all_pockets_rigid = ccb::domains::items::all_pockets_rigid( *( holster ) );
    const int total_moves = item_move_cost( who, items.front().first, false );
    act.moves_left = total_moves;
    act.moves_total = total_moves;
}

namespace
{
ret_val<void> try_insert_single_item( item_location &holster, item &it,
                                      item_location *filled_container, Character *carrier )
{
    if( ccb::domains::items::is_bucket_nonempty( it ) ) {
        debugmsg( "ACT_INSERT_ITEM tried to stash a spillable container without spilling its contents first" );
        return ret_val<void>::make_failure( _( "item would spill" ) );
    }
    ret_val<void> ret = ccb::domains::items::can_contain_directly( *holster, it );
    if( !ret.success() ) {
        return ret;
    }
    ret = holster.parents_can_contain_recursive( &it );
    if( !ret.success() && carrier != nullptr && carrier->world() != nullptr &&
        carrier == carrier->world()->primary_character() ) {
        const bool unworn_armor_container =
            holster->is_armor() && !carrier->is_worn( *holster );
        const ret_val<void> wear_check = unworn_armor_container
                                         ? carrier->can_wear( *holster )
                                         : ret_val<void>::make_failure();
        const bool can_wear_container = unworn_armor_container && wear_check.success();
        const bool can_wield_container = !carrier->is_wielding( it );

        if( can_wear_container ) {
            std::vector<ccb::protocol::ChoiceOption> opts;
            opts.push_back( {
                "wear",
                string_format( _( "Wear %s first and store item" ), holster->tname() ),
                true
            } );
            if( can_wield_container ) {
                opts.push_back( {
                    "wield",
                    string_format( _( "Wield %s first and store item" ), holster->tname() ),
                    true
                } );
            }
            const std::string prompt_msg = string_format(
                                               _( "The parent container does not have enough space to fit %1$s into %2$s.  How would you like to proceed?" ),
                                               it.tname(), holster->tname() );
            const std::optional<ccb::protocol::ChoiceAnswer> ans =
                ccb::sim::ChoiceSession::consume_active(
                    carrier->world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "activity::wear_or_wield_to_fit", prompt_msg, std::move( opts ) ) );
            if( ans && !ans->cancelled ) {
                const bool chose_wear = ans->selected_id == "wear" ||
                                        ( ans->selected_id.empty() && ans->selected_index &&
                                          *ans->selected_index == 0 );
                const bool chose_wield = !chose_wear && can_wield_container &&
                                         ( ans->selected_id == "wield" ||
                                           ( ans->selected_index && *ans->selected_index == 1 ) );
                if( chose_wear ) {
                    const std::optional<bool> theft_ok =
                        holster->is_owned_by( *carrier, true )
                        ? std::optional<bool>( true )
                        : std::nullopt;
                    if( std::optional<std::list<item>::iterator> worn_it =
                            carrier->wear( holster, /*interactive=*/true, theft_ok ) ) {
                        holster = item_location( *carrier, & **worn_it );
                        ret = holster.parents_can_contain_recursive( &it );
                    }
                } else if( chose_wield && carrier->wield( *holster.get_item() ) ) {
                    holster = carrier->get_wielded_item();
                    ret = holster.parents_can_contain_recursive( &it );
                }
            }
        } else if( can_wield_container ) {
            const std::string prompt_msg = string_format(
                                               _( "The parent container does not have enough space to fit more items.  Would you like to first wield %s to fit more?" ),
                                               holster->tname() );
            const std::optional<ccb::protocol::ChoiceAnswer> ans =
                ccb::sim::ChoiceSession::consume_active( carrier->world(),
                        ccb::protocol::ChoiceSpec::confirm( "activity::wield_to_fit", prompt_msg ) );
            if( ans && ans->confirmed && !ans->cancelled && carrier->wield( *holster.get_item() ) ) {
                holster = carrier->get_wielded_item();
                ret = holster.parents_can_contain_recursive( &it );
            }
        } else if( unworn_armor_container && !wear_check.str().empty() ) {
            ret = ret_val<void>::make_failure( wear_check.str() );
        }
    }
    if( !ret.success() ) {
        return ret;
    }
    item_location target = single_container_from_stack( holster );
    if( !target ) {
        return ret_val<void>::make_failure( _( "item can't be stored there" ) );
    }
    ret = target->put_in( it, pocket_type::CONTAINER, /*unseal_pockets=*/true, carrier );
    if( ret.success() && filled_container != nullptr ) {
        *filled_container = target;
    }
    return ret;
}

ret_val<void> try_insert_charges( item_location &holster, drop_location &holstered_item,
                                  int *charges_added, item_location *filled_container,
                                  Character *carrier, bool allow_fill_charge_item_nested )
{
    item &it = *holstered_item.first;
    ret_val<void> ret = ccb::domains::items::can_contain_partial_directly( *holster, it );
    if( !ret.success() ) {
        return ret;
    }
    ret_val<int> max_parent_charges = holster.max_charges_by_parent_recursive( it );
    if( !max_parent_charges.success() ) {
        return ret_val<void>::make_failure( max_parent_charges.str() );
    }
    if( carrier != nullptr && carrier->world() != nullptr &&
        carrier == carrier->world()->primary_character() &&
        max_parent_charges.value() < holstered_item.second ) {
        const std::string prompt_msg = string_format(
                                           _( "The parent container does not have enough space to fit more than %i %s.  Would you like to first wield %s to fit more?" ),
                                           max_parent_charges.value(), it.tname( max_parent_charges.value() ), holster->tname() );
        const std::optional<ccb::protocol::ChoiceAnswer> ans =
            ccb::sim::ChoiceSession::consume_active( carrier->world(),
                    ccb::protocol::ChoiceSpec::confirm( "activity::wield_to_fit_charges", prompt_msg ) );
        ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( carrier->world() );
        if( !ans && session != nullptr && session->has_pending_choice() ) {
            return ret_val<void>::make_failure( std::string() );
        }
        if( ans && ans->confirmed && !ans->cancelled && carrier->wield( *holster.get_item() ) ) {
            holster = carrier->get_wielded_item();
            max_parent_charges = holster.max_charges_by_parent_recursive( it );
        }
    }
    const int charges_to_insert = std::min( holstered_item.second, max_parent_charges.value() );
    *charges_added = ccb::domains::items::fill_with( *holster, it, charges_to_insert,
                     /*unseal_pockets=*/true, /*allow_sealed=*/true, /*ignore_settings=*/true,
                     /*into_bottom=*/true, /*allow_nested=*/allow_fill_charge_item_nested, carrier );
    if( *charges_added <= 0 ) {
        return ret_val<void>::make_failure( _( "item can't be stored there" ) );
    }
    if( filled_container != nullptr ) {
        *filled_container = holster;
    }
    return ret;
}

ret_val<void> try_insert( item_location &holster, drop_location &holstered_item,
                          int *charges_added, item_location *filled_container,
                          Character *carrier, bool allow_fill_charge_item_nested )
{
    item &it = *holstered_item.first;
    if( holster.get_item()->has_flag( json_flag_NO_RELOAD ) ) {
        return ret_val<void>::make_failure( _( "destination can't be reloaded" ) );
    }
    if( charges_added == nullptr ) {
        return try_insert_single_item( holster, it, filled_container, carrier );
    }
    if( is_empty_stackable_container( holster ) ) {
        item_location stack = holster;
        item_location first_filled = item_location::nowhere;
        int total_added = 0;
        ret_val<void> last_ret = ret_val<void>::make_failure( _( "item can't be stored there" ) );
        while( is_empty_stackable_container( stack ) && holstered_item.second > total_added ) {
            last_ret = ccb::domains::items::can_contain_partial_directly( *stack, it );
            if( !last_ret.success() ) {
                break;
            }
            ret_val<int> max_parent_charges = stack.max_charges_by_parent_recursive( it );
            if( !max_parent_charges.success() ) {
                last_ret = ret_val<void>::make_failure( max_parent_charges.str() );
                break;
            }
            const int charges_to_insert = std::min( holstered_item.second - total_added,
                                                    max_parent_charges.value() );
            if( charges_to_insert <= 0 ) {
                break;
            }
            item_location target = single_container_from_stack( stack );
            if( !target ) {
                break;
            }
            const int added = ccb::domains::items::fill_with( *target, it, charges_to_insert,
                              /*unseal_pockets=*/true, /*allow_sealed=*/true, /*ignore_settings=*/true,
                              /*into_bottom=*/true, /*allow_nested=*/allow_fill_charge_item_nested, carrier );
            if( added <= 0 ) {
                last_ret = ret_val<void>::make_failure( _( "item can't be stored there" ) );
                break;
            }
            if( !first_filled ) {
                first_filled = target;
            }
            total_added += added;
            last_ret = ret_val<void>::make_success();
        }
        if( total_added > 0 ) {
            *charges_added = total_added;
            if( filled_container != nullptr ) {
                *filled_container = first_filled;
            }
            return ret_val<void>::make_success();
        }
        return last_ret;
    }
    return try_insert_charges( holster, holstered_item, charges_added, filled_container,
                               carrier, allow_fill_charge_item_nested );
}
} // namespace

void insert_item_activity_actor::finish( player_activity &act, Character &who )
{
    if( view_only ) {
        return;
    }
    if( ( server_owned && !prepare_owned_turn( who ) ) || !holster || items.empty() ) {
        who.cancel_activity();
        return;
    }
    bool success = false;
    bool bulk_load = false;
    Character *carrier = holster.carrier();
    drop_location &holstered_item = items.front();
    if( holstered_item.first ) {
        success = true;
        item &it = *holstered_item.first;
        if( it.count_by_charges() ) {
            // The selected stack may have shrunk since this activity began.
            holstered_item.second = std::min( holstered_item.second, it.charges );
        }
        // Check if next is bulk load before moving item.
        auto itr = std::next( items.begin() );
        if( itr != items.end() && itr->first ) {
            bulk_load = is_bulk_load( holstered_item.first, itr->first );
        }
        ret_val<void> ret = ret_val<void>::make_failure( _( "item can't be stored there" ) );
        item_location filled_container = item_location::nowhere;

        if( !it.count_by_charges() ) {
            ret = try_insert( holster, holstered_item, nullptr, &filled_container, carrier, false );

            if( ret.success() ) {
                //~ %1$s: item to put in the container, %2$s: container to put item in
                who.add_msg_if_player( string_format( _( "You put your %1$s into the %2$s." ),
                                                      holstered_item.first->display_name(), filled_container->type->nname( 1 ) ) );
                handler.add_unsealed( filled_container );
                handler.unseal_pocket_containing( holstered_item.first );
                holstered_item.first.remove_item();
            }
        } else {
            int charges_added = 0;
            ret = try_insert( holster, holstered_item, &charges_added, &filled_container, carrier,
                              allow_fill_count_by_charge_item_nested );

            if( ret.success() ) {
                item copy( it );
                copy.charges = charges_added;
                //~ %1$s: item to put in the container, %2$s: container to put item in
                who.add_msg_if_player( string_format( _( "You put your %1$s into the %2$s." ),
                                                      copy.display_name(), filled_container->type->nname( 1 ) ) );
                handler.add_unsealed( filled_container );
                handler.unseal_pocket_containing( holstered_item.first );
                it.charges -= charges_added;
                if( it.charges == 0 ) {
                    holstered_item.first.remove_item();
                }
            }
        }

        if( !ret.success() &&
            ccb::sim::active_choice_session( who.world() ) != nullptr &&
            ccb::sim::active_choice_session( who.world() )->has_pending_choice() ) {
            return;
        }
        if( !ret.success() ) {
            success = false;
            std::string error = ret.str().empty() ?
                                //~ %1$s: item we failed to put in the container, %2$s: container to put item in
                                string_format( _( "Could not put %1$s into %2$s." ),
                                               it.tname(), holster->tname() ) :
                                //~ %1$s: item we failed to put in the container, %2$s: container to put item in, %3$s: reason it failed
                                string_format( _( "Could not put %1$s into %2$s, %3$s." ),
                                               it.tname(), holster->tname(), ret.str() );
            who.add_msg_if_player( error );
        }
    } else {
        // item was lost, so just go to next item
        success = true;
    }

    drop_locations items_remain;
    if( who.world() != nullptr && &who == who.world()->primary_character() &&
        !server_owned && reopen_menu && !success ) {
        items_remain.insert( items_remain.end(), items.begin(), items.end() );
    }

    items.pop_front();
    if( success ) {
        // The post-insertion holster: recovering capacity can wield the container and
        // rebind it.  May be map-backed, which is what reaches a container on the ground.
        craft_relocated( holster );
    }
    if( items.empty() || !success || items.front().first == item_location::nowhere ) {
        holster.make_active();
        handler.handle_by( who );
        act.set_to_null();
        if( !items_remain.empty() && who.world() != nullptr ) {
            ccb::domains::game::insert_item( *who.world(), items_remain );
        }
        return;
    }

    if( server_owned ) {
        remember_owned_locations( who );
    }
    // Restart the activity
    const int total_moves = item_move_cost( who, items.front().first, bulk_load );
    act.moves_left = total_moves;
    act.moves_total = total_moves;
}

void insert_item_activity_actor::canceled( player_activity &/*act*/, Character &who )
{
    if( view_only ) {
        if( who.world() != nullptr && who.world()->mp_hooks() != nullptr ) {
            who.world()->mp_hooks()->client_cancel_inventory_activity( *who.world() );
        }
        return;
    }
    if( server_owned ) {
        prepare_owned_turn( who );
    }
    handler.handle_by( who );
}

void insert_item_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "server_owned", server_owned );
    jsout.member( "view_only", view_only );
    if( server_owned ) {
        jsout.member( "owned_selection", owned_selection );
        jsout.member( "owned_unsealed", owned_unsealed );
    } else if( !view_only ) {
        jsout.member( "holster", holster );
        jsout.member( "items", items );
        jsout.member( "handler", handler );
    }
    jsout.member( "all_pockets_rigid", all_pockets_rigid );
    jsout.member( "reopen_menu", reopen_menu );
    jsout.member( "allow_fill_charge_item_nested", allow_fill_count_by_charge_item_nested );

    jsout.end_object();
}

std::unique_ptr<activity_actor> insert_item_activity_actor::deserialize( JsonValue &jsin )
{
    insert_item_activity_actor actor;

    JsonObject data = jsin.get_object();

    data.read( "server_owned", actor.server_owned );
    data.read( "view_only", actor.view_only );
    data.read( "owned_selection", actor.owned_selection );
    data.read( "owned_unsealed", actor.owned_unsealed );
    data.read( "holster", actor.holster );
    data.read( "items", actor.items );
    data.read( "handler", actor.handler );
    data.read( "all_pockets_rigid", actor.all_pockets_rigid );
    data.read( "reopen_menu", actor.reopen_menu );
    data.read( "allow_fill_charge_item_nested", actor.allow_fill_count_by_charge_item_nested );

    return actor.clone();
}

