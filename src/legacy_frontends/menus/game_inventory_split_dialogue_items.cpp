#define MP_ENABLED
#include "domains/items/game_inventory.h"

#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/coordinates.h"
#include <imgui/imgui.h>
#include <algorithm>
#include <array>
#include <bitset>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "activities/activity_actor_definitions.h"
#if defined(__ANDROID__)
    #include "legacy_frontends/menus/android_native_ui.h"
    #include "core/android_ui_mode.h"
    #include "legacy_frontends/menus/ui_profile.h" // IWYU pragma: keep
#endif
#include "domains/items/auto_pickup.h"
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/items/contents_change_handler.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "legacy_frontends/menus/game_inventory_ui.h"
#include "legacy_frontends/menus/game_tile_info_ui.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "legacy_frontends/zone_manager_ui.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/character/character_actions.h"
#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_sub_internal.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/sim_world.h"
#include "game.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gunmod_ui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "domains/items/inventory.h"
#include "legacy_frontends/menus/inventory_ui.h"
#include "item.h"
#include "domains/items/item_action.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_unload.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctrade.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/items/pickup.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_extended_description.h"
#include "legacy_frontends/menus/ui_helpers.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/game/view_action.h"
#include "domains/character/vitamin.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/world_ui_session.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vision_ops.h"

#include "legacy_frontends/menus/game_inventory_internal.h"

namespace
{

void add_dialogue_map_items_in_radius( inventory_selector &inv_s, const tripoint_bub_ms &center,
                                       int min_radius, int max_radius, bool accessible )
{
    for( const tripoint_bub_ms &pos : get_map().points_in_radius( center, max_radius ) ) {
        if( rl_dist( center, pos ) >= min_radius ) {
            if( accessible ) {
                inv_s.add_map_items( pos );
            } else {
                inv_s.add_inaccessible_map_items( pos );
            }
        }
    }
}

} // namespace

namespace ccb::legacy_frontends::menus
{

item_location pick_dialogue_map_item(
    Character &guy,
    const std::string &title,
    const tripoint_bub_ms &center,
    int min_radius,
    int max_radius,
    bool accessible,
    const std::function<bool( const item_location & )> &filter )
{
    inventory_filter_preset preset( filter );
    inventory_pick_selector inv_s( guy, preset );
    inv_s.set_title( title );
    inv_s.set_display_stats( false );
    inv_s.clear_items();
    add_dialogue_map_items_in_radius( inv_s, center, min_radius, max_radius, accessible );
    if( inv_s.empty() ) {
        notify_popup( "npctalk::run_inv_eocs",
                      _( "You don't have the necessary item at hand." ),
                      static_cast<int>( PF_GET_KEY ) );
        return item_location();
    }
    if( is_prompt_headless() ) {
        return item_location();
    }
    return inv_s.execute();
}

drop_locations multipick_dialogue_map_items(
    Character &guy,
    const std::string &title,
    const tripoint_bub_ms &center,
    int min_radius,
    int max_radius,
    bool accessible,
    const std::function<bool( const item_location & )> &filter )
{
    inventory_filter_preset preset( filter );
    inventory_multiselector inv_s( guy, preset );
    inv_s.set_title( title );
    inv_s.set_display_stats( false );
    inv_s.clear_items();
    add_dialogue_map_items_in_radius( inv_s, center, min_radius, max_radius, accessible );
    if( inv_s.empty() ) {
        notify_popup( "npctalk::run_inv_eocs",
                      _( "You don't have the necessary item at hand." ),
                      static_cast<int>( PF_GET_KEY ) );
        return drop_locations();
    }
    if( is_prompt_headless() ) {
        return drop_locations();
    }
    return inv_s.execute();
}

item_location prompt_item_pick_nearby(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    const int radius )
{
    const inventory_filter_preset preset( filter );
    inventory_pick_selector selector( who, preset );
    selector.add_nearby_items( radius );
    selector.add_character_items( who );
    selector.set_title( title );
    return selector.empty() ? item_location() : selector.execute();
}

drop_locations prompt_item_multiselect_nearby(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::function<std::vector<std::pair<std::string, std::string>>(
        const std::vector<std::pair<item_location, int>> & )> &make_stats,
    const std::string &column_title,
    const std::string &title,
    const std::string &hint,
    const char *const empty_hook_source,
    const std::string &empty_msg,
    const int radius )
{
    const inventory_filter_preset preset( filter );
    auto wrapped_stats = [&make_stats]( const std::vector<std::pair<item_location, int>> &locs ) {
        const std::vector<std::pair<std::string, std::string>> rows = make_stats( locs );
        inventory_selector::stats formatted{};
        for( size_t i = 0; i < rows.size() && i < formatted.size(); ++i ) {
            formatted[i] = { rows[i].first, rows[i].second };
        }
        return inventory_selector::convert_stats_to_header_stats( formatted );
    };
    inventory_multiselector inv_s( who, preset, column_title, wrapped_stats,
                                   /*allow_select_contained=*/true );
    inv_s.add_character_items( who );
    inv_s.add_nearby_items( radius );
    inv_s.set_title( title );
    inv_s.set_hint( hint );
    if( inv_s.empty() ) {
        if( notify_popup( empty_hook_source, empty_msg, static_cast<int>( PF_GET_KEY ) ) ) {
            who.add_msg_if_player( m_info, empty_msg );
        }
        return {};
    }
    return inv_s.execute();
}

drop_locations prompt_haul_items(
    Character &who,
    const tripoint_bub_ms &pos,
    std::vector<item_location> &current_selection,
    const std::string &title,
    const std::string &hint )
{
    inventory_haul_selector selector( who );
    selector.add_map_items( pos );
    selector.apply_selection( current_selection );
    selector.set_title( title );
    selector.set_hint( hint );
    return selector.execute( true );
}

bool is_inventory_key_bound_for_avatar( const char ch )
{
    return inventory_selector( get_avatar() ).action_bound_to_key( ch ) != "ERROR";
}

void show_auto_pickup_rule_matches_ui(
    const std::string &rule_str,
    const std::vector<std::string> &matching_items )
{
    int iStartPos = 0;
    int iContentHeight = 0;
    int iContentWidth = 0;

    catacurses::window w_test_rule_border;
    catacurses::window w_test_rule_content;

    ui_adaptor ui;

    const auto init_windows = [&]( ui_adaptor & ui ) {
        const point iOffset( 15 + ( TERMX > FULL_SCREEN_WIDTH ? ( TERMX - FULL_SCREEN_WIDTH ) / 2 : 0 ),
                             5 + ( TERMY > FULL_SCREEN_HEIGHT ? ( TERMY - FULL_SCREEN_HEIGHT ) / 2 :
                                   0 ) );
        iContentHeight = FULL_SCREEN_HEIGHT - 8;
        iContentWidth = FULL_SCREEN_WIDTH - 30;

        w_test_rule_border = catacurses::newwin( iContentHeight + 2, iContentWidth,
            iOffset );
        w_test_rule_content = catacurses::newwin( iContentHeight,
            iContentWidth - 2,
            iOffset + point::south_east );

        ui.position_from_window( w_test_rule_border );
    };
    init_windows( ui );
    ui.on_screen_resize( init_windows );

    int nmatch = matching_items.size();
    const std::string buf = string_format( n_gettext( "%1$d item matches: %2$s",
        "%1$d items match: %2$s",
        nmatch ), nmatch, rule_str );

    int iLine = 0;

    input_context ctxt( "AUTO_PICKUP_TEST" );
    ctxt.register_navigate_ui_list();
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );

    ui.on_redraw( [&]( const ui_adaptor & ) {
        draw_border( w_test_rule_border, BORDER_COLOR, buf, hilite( c_white ) );
        center_print( w_test_rule_border, iContentHeight + 1, red_background( c_white ),
                      _( "Won't display content or suffix matches" ) );
        wnoutrefresh( w_test_rule_border );

        // Clear the lines
        mvwrectf( w_test_rule_content, point::zero, c_black, ' ', 79, iContentHeight );

        calcStartPos( iStartPos, iLine, iContentHeight, matching_items.size() );

        // display auto pickup
        for( int i = iStartPos; i < static_cast<int>( matching_items.size() ); i++ ) {
            if( i >= iStartPos &&
                i < iStartPos + std::min<int>( iContentHeight, matching_items.size() ) ) {
                nc_color cLineColor = c_white;

                mvwprintz( w_test_rule_content, point( 0, i - iStartPos ), cLineColor, "%d", i + 1 );
                mvwprintz( w_test_rule_content, point( 4, i - iStartPos ), cLineColor, "" );

                if( iLine == i ) {
                    wprintz( w_test_rule_content, c_yellow, ">> " );
                } else {
                    wprintz( w_test_rule_content, c_yellow, "   " );
                }

                wprintz( w_test_rule_content, iLine == i ? hilite( cLineColor ) : cLineColor, matching_items[i] );
            }
        }

        wnoutrefresh( w_test_rule_content );
    } );

    while( true ) {
        ui_manager::redraw();

        const int recmax = static_cast<int>( matching_items.size() );
        const int scroll_rate = recmax > 20 ? 10 : 3;
        const std::string action = ctxt.handle_input();
        if( navigate_ui_list( action, iLine, scroll_rate, recmax, true ) ) {
        } else if( action == "QUIT" ) {
            break;
        }
    }
}

} // namespace ccb::legacy_frontends::menus
