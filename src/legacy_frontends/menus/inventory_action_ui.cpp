#include "legacy_frontends/menus/inventory_action_ui.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "avatar.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character_martial_arts.h"
#include "domains/character/martial_style_selection.h"
#include "domains/game/action.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/items/game_inventory.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_location.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/choice_spec_ui_internal.h"
#include "legacy_frontends/output_ui.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"

namespace ccb::legacy_frontends::menus
{

void pickup_tile_interactive( game &g_inst, const tripoint_bub_ms &p )
{
    if( !choice_ui_detail::use_full_interactive_l3_ui( &g_inst.runtime() ) ) {
        ccb::domains::game::pickup( g_inst.runtime(), p );
        return;
    }
    const drop_locations picked = game_menus::inv::pickup( { p } );
    if( !picked.empty() ) {
        run_with_interactive_choices( g_inst.runtime(), [&]() {
            g_inst.sim_world().u.pick_up( picked );
        } );
    }
}

void pickup_all_interactive( game &g_inst )
{
    if( !choice_ui_detail::use_full_interactive_l3_ui( &g_inst.runtime() ) ) {
        ccb::domains::game::pickup_all( g_inst.runtime() );
        return;
    }
    const drop_locations picked = game_menus::inv::pickup( {} );
    if( !picked.empty() ) {
        run_with_interactive_choices( g_inst.runtime(), [&]() {
            g_inst.sim_world().u.pick_up( picked );
        } );
    }
}

void pickup_interactive( game &g_inst )
{
    if( !choice_ui_detail::use_full_interactive_l3_ui( &g_inst.runtime() ) ) {
        ccb::domains::game::pickup( g_inst.runtime() );
        return;
    }
    map &here = g_inst.runtime().current_map();
    avatar &you = g_inst.sim_world().u;
    std::vector<tripoint_bub_ms> candidates;
    for( const tripoint_bub_ms &cand : here.points_in_radius( you.pos_bub( here ), 1 ) ) {
        if( can_interact_at( ACTION_PICKUP, here, cand ) ) {
            candidates.push_back( cand );
        }
    }
    if( candidates.empty() ) {
        add_msg( m_info, _( "There is nothing to pick up nearby." ) );
        return;
    }
    tripoint_bub_ms wp = candidates.front();
    if( candidates.size() > 1 ||
        !options_manager::get_option<bool>( g_inst.runtime().options(),
                                           "AUTOSELECT_SINGLE_VALID_TARGET" ) ) {
        const std::optional<tripoint_bub_ms> chosen = ::choose_adjacent_highlight(
                    here, _( "Pick up items where?" ), _( "There is nothing to pick up nearby." ),
        [&candidates]( const tripoint_bub_ms & pt ) {
            return std::find( candidates.begin(), candidates.end(), pt ) != candidates.end();
        }, false, false );
        if( !chosen ) {
            return;
        }
        wp = *chosen;
    }
    pickup_tile_interactive( g_inst, wp );
}

void drop_in_direction_interactive( game &g_inst, const tripoint_bub_ms &pnt )
{
    if( !choice_ui_detail::use_full_interactive_l3_ui( &g_inst.runtime() ) ) {
        ccb::domains::game::drop_in_direction( g_inst.runtime(), pnt );
        return;
    }
    avatar &you = g_inst.sim_world().u;
    const drop_locations dropped = game_menus::inv::multidrop( you );
    if( !dropped.empty() ) {
        run_with_interactive_choices( g_inst.runtime(), [&]() {
            you.drop( dropped, pnt );
        } );
    }
}

void unload_container_interactive( game &g_inst, const std::optional<tripoint_bub_ms> &p )
{
    if( !choice_ui_detail::use_full_interactive_l3_ui( &g_inst.runtime() ) ) {
        ccb::domains::game::unload_container( g_inst.runtime(), p );
        return;
    }
    std::optional<tripoint_bub_ms> pnt = p;
    if( !pnt ) {
        pnt = ::choose_adjacent( _( "Unload where?" ) );
    }
    if( !pnt ) {
        return;
    }
    const drop_locations dropped = game_menus::inv::unload_container();
    if( !dropped.empty() ) {
        run_with_interactive_choices( g_inst.runtime(), [&]() {
            g_inst.sim_world().u.drop( dropped, *pnt );
        } );
    }
}

void insert_item_interactive( game &g_inst )
{
    if( !choice_ui_detail::use_full_interactive_l3_ui( &g_inst.runtime() ) ) {
        ccb::domains::game::insert_item( g_inst.runtime() );
        return;
    }
    avatar &you = g_inst.sim_world().u;
    item_location item_loc = g_inst.inv_map_splice(
    [&you]( const item_location & it ) {
        return it->is_container() && !it->is_corpse() &&
               ccb::domains::character::rate_action_insert( you, it ) == hint_rating::good;
    }, _( "Insert item" ), 1, _( "You have no container to insert items." ) );
    if( !item_loc ) {
        add_msg( _( "Never mind." ) );
        return;
    }
    run_with_interactive_choices( g_inst.runtime(), [&]() {
        game_menus::inv::insert_items( item_loc );
    } );
}

void insert_item_targets_interactive( game &g_inst, drop_locations &targets )
{
    if( !choice_ui_detail::use_full_interactive_l3_ui( &g_inst.runtime() ) ) {
        ccb::domains::game::insert_item( g_inst.runtime(), targets );
        return;
    }
    if( targets.empty() || !targets.front().first ) {
        return;
    }
    avatar &you = g_inst.sim_world().u;
    const std::string title = string_format(
                                  _( "%s: %s and %d items" ), _( "Insert item" ),
                                  targets.front().first->tname(),
                                  static_cast<int>( targets.size() ) - 1 );
    item_location item_loc = g_inst.inv_map_splice(
    [&you, &targets]( const item_location & it ) {
        if( targets.front().first.parent_item() == it ) {
            return false;
        }
        return it->is_container() && !it->is_corpse() &&
               ccb::domains::character::rate_action_insert( you, it ) == hint_rating::good;
    }, title, 1, _( "You have no container to insert items." ) );
    if( !item_loc ) {
        add_msg( _( "Never mind." ) );
        return;
    }
    run_with_interactive_choices( g_inst.runtime(), [&]() {
        start_item_insert( you, item_loc, targets, true );
    } );
}

void disassemble_interactive( avatar &you )
{
    if( !choice_ui_detail::use_full_interactive_l3_ui( you.world() ) ) {
        ccb::domains::character::disassemble( you );
        return;
    }
    const item_location target = game_menus::inv::disassemble( you );
    if( target ) {
        run_with_interactive_choices( *you.world(), [&]() {
            ccb::domains::character::disassemble( you, target, false );
        } );
    }
}

void pick_martial_style_interactive( avatar &you )
{
    if( !choice_ui_detail::use_full_interactive_l3_ui( you.world() ) ) {
        you.progression().martial_arts_data->pick_style( you );
        return;
    }
    for( ;; ) {
        const std::optional<martial_style_choice> choice =
            ::query_martial_style_choice( you, std::nullopt );
        if( !choice || !valid_martial_style_choice( you, *choice ) ) {
            return;
        }
        const bool is_toggle = choice->action == martial_style_action::toggle_auto ||
                               choice->action == martial_style_action::toggle_hands_free;
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_select_martial_style( *choice );
        } else {
            execute_martial_style_choice( you, *choice );
        }
        if( !is_toggle ) {
            return;
        }
    }
}

} // namespace ccb::legacy_frontends::menus
