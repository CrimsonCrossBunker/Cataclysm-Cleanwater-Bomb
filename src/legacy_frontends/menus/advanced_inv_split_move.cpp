#include "legacy_frontends/menus/advanced_inv.h"

#include <algorithm>
#include <climits>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/player_activity.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/character.h"
#include "domains/items/advanced_inv_area.h"
#include "domains/items/advanced_inv_listitem.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_location.h"
#include "domains/items/item_move.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"

namespace
{
const flag_id json_flag_NO_RELOAD( "NO_RELOAD" );
const flag_id json_flag_NO_UNLOAD( "NO_UNLOAD" );
using move_all_entry = std::pair<std::pair<int, int>, drop_or_stash_item_info>;

bool should_skip_move_all_item( Character &player_character, const advanced_inventory_pane &dpane,
                                const item_location &it, bool forbid_buckets,
                                const item_location &wielded, item_location &stashed_bucket,
                                bool &try_unwield )
{
    if( ( it->made_of_from_type( phase_id::LIQUID ) && !ccb::domains::items::is_frozen_liquid( *it ) ) ||
        it->made_of_from_type( phase_id::GAS ) ) {
        return true;
    }
    if( dpane.get_area() == AIM_INVENTORY ) {
        if( !ccb::domains::character::can_stash_partial( player_character, *it ) ) {
            return true;
        }
    } else if( dpane.container &&
               !ccb::domains::items::can_contain_directly( *( dpane.container ), *it ).success() ) {
        return true;
    }
    if( it->is_corpse() && !ccb::domains::items::empty_container( *it ) ) {
        return true;
    }
    if( forbid_buckets && ccb::domains::items::is_bucket_nonempty( *it ) ) {
        stashed_bucket = it;
        return true;
    }
    if( it == wielded ) {
        try_unwield = true;
        return true;
    }
    return false;
}

bool handle_move_all_fallback_items( const item_location &stashed_bucket, bool try_unwield,
                                     const item_location &wielded,
                                     std::vector<drop_or_stash_item_info> &item_list,
                                     std::vector<drop_or_stash_item_info> &fav_list )
{
    if( stashed_bucket ) {
        if( !query_yn( _( "The %s would spill if stored there.  Store its contents first?" ),
                       stashed_bucket->tname() ) ) {
            return false;
        }
        for( const item *it : stashed_bucket->get_contents().all_items_top() ) {
            item_list.emplace_back( item_location( stashed_bucket, const_cast<item *>( it ) ), it->count() );
        }
        if( stashed_bucket->is_favorite ) {
            fav_list.emplace_back( stashed_bucket, stashed_bucket->count() );
        } else {
            item_list.emplace_back( stashed_bucket, stashed_bucket->count() );
        }
        return true;
    }
    if( try_unwield ) {
        if( !query_yn( _( "Unwield the %s?" ), wielded->tname() ) ) {
            return false;
        }
        if( wielded->is_favorite ) {
            fav_list.emplace_back( wielded, wielded->count() );
        } else {
            item_list.emplace_back( wielded, wielded->count() );
        }
        return true;
    }
    popup_getkey( _( "None of the items can be moved there." ) );
    return false;
}

void sort_move_all_entries( bool reverse_for_inventory,
                            std::vector<move_all_entry> &unsorted_item_list,
                            std::vector<move_all_entry> &unsorted_fav_list,
                            std::vector<drop_or_stash_item_info> &item_list,
                            std::vector<drop_or_stash_item_info> &fav_list )
{
    auto sort = [reverse_for_inventory]( const move_all_entry & lhs, const move_all_entry & rhs ) {
        if( lhs.first.first == rhs.first.first ) {
            return reverse_for_inventory ? lhs.first.second > rhs.first.second
                   : lhs.first.second < rhs.first.second;
        }
        return reverse_for_inventory ? lhs.first.first > rhs.first.first
               : lhs.first.first < rhs.first.first;
    };
    std::sort( std::begin( unsorted_item_list ), std::end( unsorted_item_list ), sort );
    std::sort( std::begin( unsorted_fav_list ), std::end( unsorted_fav_list ), sort );

    for( const move_all_entry &entry : unsorted_item_list ) {
        item_list.push_back( entry.second );
    }
    for( const move_all_entry &entry : unsorted_fav_list ) {
        fav_list.push_back( entry.second );
    }
}

void compute_move_all_limitation( const advanced_inventory_pane &spane,
                                  const advanced_inventory_pane &dpane,
                                  const advanced_inv_area &sarea,
                                  const advanced_inv_area &darea,
                                  advanced_inv_sortby &sort_priority,
                                  std::string &limitation )
{
    const units::volume &src_volume = spane.in_vehicle() ? sarea.volume_veh : sarea.volume;
    const units::volume over_volume = src_volume - dpane.free_volume( darea );
    units::mass over_weight = 0_gram;
    if( dpane.get_area() == AIM_INVENTORY || dpane.get_area() == AIM_CONTAINER ) {
        const units::mass &src_weight = spane.in_vehicle() ? sarea.weight_veh : sarea.weight;
        over_weight = src_weight - dpane.free_weight_capacity();
    }

    if( over_volume > 0_ml && over_weight > 0_gram ) {
        limitation = _( "room or weight capacity" );
        sort_priority = units::to_milliliter<int>( over_volume ) < units::to_gram<int>( over_weight ) ?
                        SORTBY_VOLUME : SORTBY_WEIGHT;
    } else if( over_volume > 0_ml ) {
        limitation = pgettext( "As in \"not enough room in the backpack\"", "room" );
        sort_priority = SORTBY_VOLUME;
    } else if( over_weight > 0_gram ) {
        limitation = _( "weight capacity" );
        sort_priority = SORTBY_WEIGHT;
    }
}

bool append_bucket_contents_for_move( advanced_inv_listitem *sitem, Character &player_character,
                                      std::vector<item_location> &target_items,
                                      std::vector<int> &quantities )
{
    if( cata_mp::is_client_mode() ) {
        popup( _( "Empty spillable containers before storing them in multiplayer." ) );
        return false;
    }
    std::vector<item_location> target_buckets = sitem->items;
    if( ccb::domains::items::contains_no_solids( *( target_buckets.front() ) ) ) {
        ccb::domains::items::handle_liquid_or_spill(
            *( target_buckets.front() ), player_character, &*target_buckets.front() );
        return ccb::domains::items::empty_container( *( target_buckets.front() ) );
    }
    if( !query_yn( _( "The %s would spill if stored there.  Store its contents separately first?" ),
                   target_buckets.front()->tname() ) ) {
        return false;
    }
    for( item *it : target_buckets.front()->get_contents().all_items_top() ) {
        target_items.emplace_back( target_buckets.front(), it );
        quantities.emplace_back( it->count() );
    }
    return true;
}

bool append_bucket_contents_for_insert( advanced_inv_listitem *sitem, Character &player_character,
                                        drop_locations &target_inserts )
{
    if( cata_mp::is_client_mode() ) {
        popup( _( "Empty spillable containers before storing them in multiplayer." ) );
        return false;
    }
    std::vector<item_location> target_buckets = sitem->items;
    if( ccb::domains::items::contains_no_solids( *( target_buckets.front() ) ) ) {
        ccb::domains::items::handle_liquid_or_spill(
            *( target_buckets.front() ), player_character, &*target_buckets.front() );
        return ccb::domains::items::empty_container( *( target_buckets.front() ) );
    }
    if( !query_yn( _( "The %s would spill if stored there.  Store its contents separately first?" ),
                   target_buckets.front()->tname() ) ) {
        return false;
    }
    for( item *it : target_buckets.front()->get_contents().all_items_top() ) {
        target_inserts.emplace_front( item_location( target_buckets.front(), it ), it->count() );
    }
    return true;
}
} // namespace

bool advanced_inventory::submit_advanced_move( Character &who,
        const std::vector<item_location> &items, const std::vector<int> &quantities,
        const tripoint_rel_ms &offset, bool cargo )
{
    if( !cata_mp::is_client_mode() ) {
        return false;
    }
    drop_locations selected;
    for( size_t i = 0; i < items.size(); ++i ) {
        selected.emplace_back( items[i], quantities[i] );
    }
    return submit_client_item_move( who, selected, who.pos_bub() + offset,
                                    cargo ? item_move_destination::cargo
                                    : item_move_destination::ground, false );
}

bool advanced_inventory::submit_advanced_drop( Character &who,
        const std::vector<drop_or_stash_item_info> &items,
        const tripoint_rel_ms &offset, bool force_ground )
{
    if( !cata_mp::is_client_mode() ) {
        return false;
    }
    drop_locations selected;
    for( const drop_or_stash_item_info &it : items ) {
        selected.emplace_back( it.loc(), it.count() );
    }
    return submit_client_item_move( who, selected, who.pos_bub() + offset,
                                    force_ground ? item_move_destination::ground
                                    : item_move_destination::cargo, true );
}

bool advanced_inventory::fill_lists_with_pane_items( Character &player_character,
        advanced_inv_sortby sort_priority, advanced_inventory_pane &spane,
        advanced_inventory_pane &dpane, std::vector<drop_or_stash_item_info> &item_list,
        std::vector<drop_or_stash_item_info> &fav_list, bool forbid_buckets )
{
    std::vector<move_all_entry> unsorted_item_list;
    std::vector<move_all_entry> unsorted_fav_list;
    item_location wielded = player_character.get_wielded_item();
    bool try_unwield = false;
    item_location stashed_bucket;

    for( const advanced_inv_listitem &listit : spane.items ) {
        if( listit.items.front() == dpane.container ) {
            continue;
        }
        for( const item_location &it : listit.items ) {
            if( should_skip_move_all_item( player_character, dpane, it, forbid_buckets,
                                           wielded, stashed_bucket, try_unwield ) ) {
                continue;
            }
            if( sort_priority == advanced_inv_sortby::SORTBY_NONE ) {
                ( it->is_favorite ? fav_list : item_list ).emplace_back( it, it->count() );
                continue;
            }
            int weight_int = it->weight().value() > INT_MAX ? INT_MAX :
                             static_cast<int>( it->weight().value() );
            std::pair<int, int> sort_values = sort_priority == advanced_inv_sortby::SORTBY_VOLUME ?
                                              std::make_pair( it->volume().value(), weight_int ) :
                                              std::make_pair( weight_int, it->volume().value() );
            ( it->is_favorite ? unsorted_fav_list : unsorted_item_list ).emplace_back(
                sort_values, drop_or_stash_item_info( it, it->count() ) );
        }
    }

    if( item_list.empty() && fav_list.empty() &&
        unsorted_item_list.empty() && unsorted_fav_list.empty() ) {
        return handle_move_all_fallback_items( stashed_bucket, try_unwield, wielded,
                                               item_list, fav_list );
    }
    if( sort_priority != advanced_inv_sortby::SORTBY_NONE ) {
        sort_move_all_entries( dpane.get_area() == AIM_INVENTORY, unsorted_item_list,
                               unsorted_fav_list, item_list, fav_list );
    }
    return true;
}

bool advanced_inventory::validate_move_all_panes( const advanced_inventory_pane &spane,
        const advanced_inventory_pane &dpane ) const
{
    if( !squares[dpane.get_area()].canputitems( dpane.container ) ) {
        popup_getkey( _( "You can't put items there." ) );
        return false;
    }
    const advanced_inv_area &sarea = squares[spane.get_area()];
    const advanced_inv_area &darea = squares[dpane.get_area()];

    if( dpane.get_area() == AIM_DRAGGED && sarea.pos == darea.pos &&
        spane.in_vehicle() == dpane.in_vehicle() ) {
        return false;
    }
    if( spane.get_area() == dpane.get_area() && spane.in_vehicle() == dpane.in_vehicle() &&
        spane.container == dpane.container ) {
        return false;
    }
    if( spane.get_area() == AIM_INVENTORY || spane.get_area() == AIM_WORN ) {
        if( dpane.get_area() == AIM_INVENTORY ) {
            popup_getkey( _( "You try to put your bags into themselves, but physics won't let you." ) );
            return false;
        }
        if( dpane.get_area() == AIM_WORN ) {
            popup_getkey(
                _( "Putting on everything from your inventory would be tricky.  Try equipping one by one." ) );
            return false;
        }
    }
    if( dpane.get_area() == AIM_WORN ) {
        popup_getkey(
            _( "You look at the items, then your clothes, and scratch your head…  Try equipping one by one." ) );
        return false;
    }
    return true;
}

void advanced_inventory::dispatch_move_all_transfer( const advanced_inventory_pane &spane,
        const advanced_inventory_pane &dpane, const advanced_inv_area &darea,
        const std::vector<drop_or_stash_item_info> &pane_items )
{
    Character &player_character = get_player_character();
    if( dpane.get_area() == AIM_CONTAINER ) {
        if( !dpane.container ) {
            return;
        }
        drop_locations items_to_insert;
        for( const drop_or_stash_item_info &drop : pane_items ) {
            items_to_insert.emplace_back( drop.loc(), drop.count() );
        }
        do_return_entry();
        start_item_insert( player_character, dpane.container, items_to_insert );
        return;
    }
    if( spane.get_area() == AIM_INVENTORY || spane.get_area() == AIM_WORN ) {
        const tripoint_rel_ms placement = darea.off;
        const bool force_ground = !dpane.in_vehicle();
        do_return_entry();
        if( !submit_advanced_drop( player_character, pane_items, placement, force_ground ) ) {
            player_character.assign_activity( drop_activity_actor( pane_items, placement, force_ground ) );
        }
        return;
    }
    std::vector<item_location> target_items;
    std::vector<int> quantities;
    target_items.reserve( pane_items.size() );
    quantities.reserve( pane_items.size() );
    for( const drop_or_stash_item_info &drop : pane_items ) {
        target_items.emplace_back( drop.loc() );
        quantities.emplace_back( 0 );
    }
    do_return_entry();
    if( dpane.get_area() == AIM_INVENTORY ) {
        if( cata_mp::is_client_mode() ) {
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                cata_mp::client_request_pickup( { std::move( target_items ), std::move( quantities ), false } );
            } );
        } else {
            player_character.assign_activity( pickup_activity_actor(
                                                  target_items, quantities, player_character.pos_bub(), false ) );
        }
        return;
    }
    const tripoint_rel_ms relative_destination = darea.off;
    if( !submit_advanced_move( player_character, target_items, quantities,
                               relative_destination, dpane.in_vehicle() ) ) {
        player_character.assign_activity( move_items_activity_actor(
                                              target_items, quantities, dpane.in_vehicle(), relative_destination ) );
    }
}

bool advanced_inventory::move_all_items()
{
    advanced_inventory_pane &spane = panes[src];
    advanced_inventory_pane &dpane = panes[dest];
    Character &player_character = get_player_character();

    if( spane.get_area() == AIM_CONTAINER && dpane.get_area() == AIM_INVENTORY &&
        spane.container.held_by( player_character ) ) {
        popup_getkey( _( "You already have everything in that container." ) );
        return false;
    }
    if( spane.get_area() == AIM_CONTAINER && spane.container.get_item() == nullptr ) {
        popup_getkey( _( "Source container isn't valid." ) );
        return false;
    }
    if( spane.get_area() == AIM_CONTAINER &&
        spane.container.get_item()->has_flag( json_flag_NO_UNLOAD ) ) {
        popup_getkey( _( "Source container can't be unloaded." ) );
        return false;
    }
    if( dpane.get_area() == AIM_CONTAINER &&
        dpane.container.get_item()->has_flag( json_flag_NO_RELOAD ) ) {
        popup_getkey( _( "Destination container can't be reloaded." ) );
        return false;
    }
    size_t liquid_items = 0;
    for( const advanced_inv_listitem &elem : spane.items ) {
        for( const item_location &elemit : elem.items ) {
            if( ( elemit->made_of_from_type( phase_id::LIQUID ) &&
                  !ccb::domains::items::is_frozen_liquid( *elemit ) ) ||
                elemit->made_of_from_type( phase_id::GAS ) ) {
                liquid_items++;
            }
        }
    }
    if( spane.items.empty() || liquid_items == spane.items.size() ) {
        if( !is_processing() ) {
            popup_getkey( _( "No eligible items found to be moved." ) );
        } else if( spane.get_area() != AIM_ALL ) {
            spane.set_area( AIM_ALL );
        }
        return false;
    }

    std::unique_ptr<on_out_of_scope> restore_area;
    if( dpane.get_area() == AIM_ALL ) {
        aim_location loc = dpane.get_area();
        if( !query_destination( loc ) ) {
            return false;
        }
        restore_area = std::make_unique<on_out_of_scope>( [&]() {
            dpane.restore_area();
        } );
    }
    if( !validate_move_all_panes( spane, dpane ) ) {
        return false;
    }

    advanced_inv_sortby sort_priority = advanced_inv_sortby::SORTBY_NONE;
    std::string limitation;
    if( !is_processing() ) {
        compute_move_all_limitation( spane, dpane, squares[spane.get_area()],
                                     squares[dpane.get_area()], sort_priority, limitation );
    }
    std::vector<drop_or_stash_item_info> pane_items;
    std::vector<drop_or_stash_item_info> pane_favs;
    const bool forbid_buckets = dpane.get_area() == AIM_INVENTORY || dpane.get_area() == AIM_WORN ||
                                dpane.get_area() == AIM_CONTAINER || dpane.in_vehicle();
    if( !fill_lists_with_pane_items( player_character, sort_priority, spane, dpane,
                                     pane_items, pane_favs, forbid_buckets ) ) {
        return false;
    }
    if( pane_items.empty() ) {
        if( pane_favs.empty() ) {
            popup( _( "None of the items can be moved there." ) );
            return false;
        }
        if( ( spane.get_area() == AIM_INVENTORY || spane.get_area() == AIM_WORN ) &&
            !query_yn( _( "Really drop all your favorite items?" ) ) ) {
            return false;
        }
        pane_items = pane_favs;
    }
    if( !limitation.empty() &&
        !query_yn( _( "There isn't enough %s.  Attempt to move as much as you can?" ), limitation ) ) {
        return false;
    }
    dispatch_move_all_transfer( spane, dpane, squares[dpane.get_area()], pane_items );
    return true;
}

void advanced_inventory::start_non_container_activity( aim_location destarea,
        advanced_inv_listitem *sitem, int &amount_to_move, bool from_vehicle, bool to_vehicle ) const
{
    Character &player_character = get_player_character();
    std::vector<item_location> target_items;
    std::vector<int> quantities;
    if( sitem->items.front()->count_by_charges() ) {
        target_items.emplace_back( sitem->items.front() );
        quantities.push_back( amount_to_move );
    } else {
        for( auto it = sitem->items.begin(); amount_to_move > 0 && it != sitem->items.end(); ++it ) {
            target_items.emplace_back( *it );
            quantities.push_back( 0 );
            --amount_to_move;
        }
        if( to_vehicle && ccb::domains::items::is_bucket_nonempty( *( sitem->items.front() ) ) &&
            !append_bucket_contents_for_move( sitem, player_character, target_items, quantities ) ) {
            return;
        }
    }

    if( destarea == AIM_WORN ) {
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_select_wear( target_items, quantities );
        } else {
            player_character.assign_activity( wear_activity_actor( target_items, quantities ) );
        }
    } else if( destarea == AIM_WIELD ) {
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_select_equipment( "wield", target_items.front(), true, quantities.front() );
        } else {
            player_character.assign_activity(
                wield_activity_actor( target_items.front(), quantities.front() ) );
        }
    } else if( destarea == AIM_INVENTORY ) {
        const std::optional<tripoint_bub_ms> starting_pos = from_vehicle
                ? std::nullopt : std::optional<tripoint_bub_ms>( player_character.pos_bub() );
        if( cata_mp::is_client_mode() ) {
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                cata_mp::client_request_pickup( { std::move( target_items ), std::move( quantities ), false } );
            } );
        } else {
            player_character.assign_activity( pickup_activity_actor(
                                                  target_items, quantities, starting_pos, false ) );
        }
    } else {
        const tripoint_rel_ms relative_destination = squares[destarea].off;
        if( !submit_advanced_move( player_character, target_items, quantities,
                                   relative_destination, to_vehicle ) ) {
            player_character.assign_activity( move_items_activity_actor(
                                                  target_items, quantities, to_vehicle, relative_destination ) );
        }
    }
}

void advanced_inventory::start_container_activity( advanced_inv_listitem *sitem,
        int &amount_to_move ) const
{
    Character &player_character = get_player_character();
    if( !panes[dest].container.get_item() ) {
        debugmsg( "Active container is null, failed to insert!" );
        return;
    }
    if( sitem->items.front() == panes[dest].container ||
        sitem->items.front().eventually_contains( panes[dest].container ) ) {
        popup_getkey( _( "You can't put the %s inside itself." ), sitem->items.front()->type_name() );
        return;
    }
    if( ccb::domains::items::will_spill_if_unsealed( *( panes[dest].container ) ) &&
        panes[dest].container.where() != item_location::type::map &&
        !player_character.is_wielding( *panes[dest].container ) ) {
        popup_getkey( _( "The %s would spill; it must be on the ground or wielded." ),
                      panes[dest].container->type_name() );
        return;
    }

    drop_locations target_inserts;
    if( sitem->items.front()->count_by_charges() ) {
        target_inserts.emplace_back( std::make_pair( sitem->items.front(), amount_to_move ) );
    } else {
        for( auto it = sitem->items.begin(); amount_to_move > 0 && it != sitem->items.end(); ++it ) {
            target_inserts.emplace_back( std::make_pair( *it, 0 ) );
            --amount_to_move;
        }
        if( ccb::domains::items::is_bucket_nonempty( *( sitem->items.front() ) ) &&
            !append_bucket_contents_for_insert( sitem, player_character, target_inserts ) ) {
            return;
        }
    }
    start_item_insert( player_character, panes[dest].container, target_inserts, false, false );
}

void advanced_inventory::start_activity( const aim_location destarea,
        const aim_location /*srcarea*/, advanced_inv_listitem *sitem, int &amount_to_move,
        const bool from_vehicle, const bool to_vehicle ) const
{
    if( destarea != AIM_CONTAINER ) {
        start_non_container_activity( destarea, sitem, amount_to_move, from_vehicle, to_vehicle );
    } else {
        start_container_activity( sitem, amount_to_move );
    }
}
