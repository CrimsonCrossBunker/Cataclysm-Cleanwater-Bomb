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

namespace auto_pickup
{

namespace
{

struct autopickup_ui_state {
    std::vector<user_interface::tab> &tabs;
    std::string title;
    bool &bStuffChanged;
    size_t iTab = 0;
    int iLine = 0;
    bool bLeftColumn = true;
    int iStartPos = 0;
    int iContentHeight = 0;
    bool allow_swapping = false;
    catacurses::window w_border;
    catacurses::window w_header;
    catacurses::window w;
};

void register_autopickup_actions( input_context &ctxt, size_t tab_count )
{
    ctxt.register_navigate_ui_list();
    ctxt.register_leftright();
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    if( tab_count > 1 ) {
        ctxt.register_action( "NEXT_TAB" );
        ctxt.register_action( "PREV_TAB" );
    }
    ctxt.register_action( "ADD_RULE" );
    ctxt.register_action( "REMOVE_RULE" );
    ctxt.register_action( "COPY_RULE" );
    ctxt.register_action( "ENABLE_RULE" );
    ctxt.register_action( "DISABLE_RULE" );
    ctxt.register_action( "MOVE_RULE_UP" );
    ctxt.register_action( "MOVE_RULE_DOWN" );
    ctxt.register_action( "TEST_RULE" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "SWITCH_AUTO_PICKUP_OPTION" );
    if( tab_count == 2 ) {
        ctxt.register_action( "SWAP_RULE_GLOBAL_CHAR" );
    }
}

void draw_autopickup_ui( autopickup_ui_state &st, const input_context &ctxt )
{
    draw_border( st.w_border, BORDER_COLOR, st.title );
    wattron( st.w, c_light_gray );
    mvwaddch( st.w_border, point( 0, 3 ), LINE_XXXO );
    mvwaddch( st.w_border, point( 79, 3 ), LINE_XOXX );
    mvwaddch( st.w_border, point( 5, FULL_SCREEN_HEIGHT - 1 ), LINE_XXOX );
    mvwaddch( st.w_border, point( 51, FULL_SCREEN_HEIGHT - 1 ), LINE_XXOX );
    mvwaddch( st.w_border, point( 61, FULL_SCREEN_HEIGHT - 1 ), LINE_XXOX );
    wattroff( st.w, c_light_gray );
    wnoutrefresh( st.w_border );

    // NOLINTNEXTLINE(cata-use-named-point-constants)
    mvwhline( st.w_header, point( 0, 0 ), ' ', FULL_SCREEN_WIDTH - 2 );
    const bool enabled = get_option<bool>( "AUTO_PICKUP" );
    nc_color color = c_white;
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    print_colored_text( st.w_header, point( 1, 0 ), color, c_white, string_format( "%s %s",
            ctxt.get_desc( "SWITCH_AUTO_PICKUP_OPTION", _( "Auto pickup enabled:" ) ),
            colorize( enabled ? _( "True" ) : _( "False" ),
                      enabled ? c_light_green : c_light_red ) ) );
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    print_colored_text( st.w_header, point( 1, 1 ), color, c_white,
                        ctxt.get_desc( "HELP_KEYBINDINGS", _( "Display keybindings" ) ) );

    wattron( st.w_header, c_light_gray );
    mvwhline( st.w_header, point( 0, 2 ), LINE_OXOX, 78 );
    for( int x : { 4, 50, 60 } ) {
        mvwaddch( st.w_header, point( x, 2 ), LINE_OXXX );
        mvwaddch( st.w_header, point( x, 3 ), LINE_XOXO );
    }
    wattroff( st.w_header, c_light_gray );
    mvwprintz( st.w_header, point( 1, 3 ), c_white, "#" );
    mvwprintz( st.w_header, point( 8, 3 ), c_white, _( "Rules" ) );
    mvwprintz( st.w_header, point( 52, 3 ), c_white, _( "Inc/Exc" ) );

    rule_list &cur_rules = st.tabs[st.iTab].new_rules;
    int locx = 17;
    for( size_t i = 0; i < st.tabs.size(); i++ ) {
        const nc_color tab_color = st.iTab == i ? hilite( c_white ) : c_white;
        locx += shortcut_print( st.w_header, point( locx, 2 ), c_white, tab_color, st.tabs[i].title ) + 1;
    }
    wnoutrefresh( st.w_header );

    mvwrectf( st.w, point::zero, c_black, ' ', 79, st.iContentHeight );
    for( int x : { 4, 50, 60 } ) {
        mvwvline( st.w, point( x, 0 ), c_light_gray, LINE_XOXO, st.iContentHeight );
    }
    draw_scrollbar( st.w_border, st.iLine, st.iContentHeight, cur_rules.size(), point( 0, 5 ) );
    wnoutrefresh( st.w_border );

    calcStartPos( st.iStartPos, st.iLine, st.iContentHeight, cur_rules.size() );
    const int end = std::min<int>( cur_rules.size(), st.iStartPos + st.iContentHeight );
    for( int i = st.iStartPos; i < end; i++ ) {
        const nc_color cLineColor = cur_rules[i].bActive ? c_white : c_light_gray;
        mvwprintz( st.w, point( 1, i - st.iStartPos ), cLineColor, "%d", i + 1 );
        mvwprintz( st.w, point( 5, i - st.iStartPos ), cLineColor, "" );
        wprintz( st.w, c_yellow, st.iLine == i ? ">> " : "   " );
        wprintz( st.w, st.iLine == i && st.bLeftColumn ? hilite( cLineColor ) : cLineColor, "%s",
                 cur_rules[i].sRule.empty() ? _( "<empty rule>" ) : cur_rules[i].sRule );
        mvwprintz( st.w, point( 52, i - st.iStartPos ),
                   st.iLine == i && !st.bLeftColumn ? hilite( cLineColor ) : cLineColor, "%s",
                   cur_rules[i].bExclude ? _( "Exclude" ) : _( "Include" ) );
    }
    wnoutrefresh( st.w );
}

void edit_autopickup_rule( autopickup_ui_state &st, rule_list &cur_rules, const std::string &action )
{
    const int old_iLine = st.iLine;
    if( action == "ADD_RULE" ) {
        cur_rules.push_back( rule( "", true, false ) );
        st.iLine = cur_rules.size() - 1;
    }
    ui_manager::redraw();
    if( !st.bLeftColumn && action != "ADD_RULE" ) {
        st.bStuffChanged = true;
        cur_rules[st.iLine].bExclude = !cur_rules[st.iLine].bExclude;
        return;
    }
    const std::string description = _(
                                        "* is used as a Wildcard.  A few Examples:\n"
                                        "\n"
                                        "wooden arrow    matches the itemname exactly\n"
                                        "wooden ar*      matches items beginning with wood ar\n"
                                        "*rrow           matches items ending with rrow\n"
                                        "*avy fle*fi*arrow     multiple * are allowed\n"
                                        "heAVY*woOD*arrOW      case insensitive search\n"
                                        "\n"
                                        "Pickup based on item materials:\n"
                                        "m:kevlar        matches items made of Kevlar\n"
                                        "M:copper        matches items made purely of copper\n"
                                        "M:steel,iron    multiple materials allowed (OR search)"
                                    );
    std::string r;
    if( const std::optional<std::string> input = ccb::legacy_frontends::menus::prompt_text_imgui(
            "auto_pickup::edit_rule", 60, cur_rules[st.iLine].sRule,
            _( "Pickup Rule:" ), description, {}, 0, false, true ) ) {
        r = *input;
    }
    if( !r.empty() ) {
        cur_rules[st.iLine].sRule = wildcard_trim_rule( r );
        st.bStuffChanged = true;
    } else if( action == "ADD_RULE" ) {
        cur_rules.pop_back();
        st.iLine = old_iLine;
    }
}

void handle_autopickup_rule_order( autopickup_ui_state &st, rule_list &cur_rules,
                                   const std::string &action, int recmax )
{
    if( action == "REMOVE_RULE" ) {
        st.bStuffChanged = true;
        cur_rules.erase( cur_rules.begin() + st.iLine );
        st.iLine = std::clamp( st.iLine, 0, recmax - 2 );
    } else if( action == "COPY_RULE" ) {
        st.bStuffChanged = true;
        cur_rules.push_back( cur_rules[st.iLine] );
        st.iLine = cur_rules.size() - 1;
    } else if( st.allow_swapping && action == "SWAP_RULE_GLOBAL_CHAR" ) {
        const size_t other_iTab = ( st.iTab + 1 ) % 2;
        rule_list &other_rules = st.tabs[other_iTab].new_rules;
        st.bStuffChanged = true;
        other_rules.push_back( cur_rules[st.iLine] );
        cur_rules.erase( cur_rules.begin() + st.iLine );
        st.iTab = other_iTab;
        st.iLine = other_rules.size() - 1;
    } else if( action == "MOVE_RULE_UP" ) {
        st.bStuffChanged = true;
        if( st.iLine < recmax - 1 ) {
            std::swap( cur_rules[st.iLine], cur_rules[st.iLine + 1] );
            st.iLine++;
        }
    } else if( action == "MOVE_RULE_DOWN" ) {
        st.bStuffChanged = true;
        if( st.iLine > 0 ) {
            std::swap( cur_rules[st.iLine], cur_rules[st.iLine - 1] );
            st.iLine--;
        }
    }
}

bool handle_autopickup_action( autopickup_ui_state &st, const std::string &action,
                               Character &player_character )
{
    rule_list &cur_rules = st.tabs[st.iTab].new_rules;
    const bool non_empty = !cur_rules.empty();
    const int recmax = static_cast<int>( cur_rules.size() );
    const int scroll_rate = recmax > 20 ? 10 : 3;

    if( action == "NEXT_TAB" || action == "PREV_TAB" ) {
        st.iTab = inc_clamp_wrap( st.iTab, action == "NEXT_TAB", st.tabs.size() );
        st.iLine = 0;
    } else if( action == "QUIT" ) {
        return false;
    } else if( navigate_ui_list( action, st.iLine, scroll_rate, recmax, true ) ) {
    } else if( action == "ADD_RULE" || ( action == "CONFIRM" && non_empty ) ) {
        edit_autopickup_rule( st, cur_rules, action );
    } else if( non_empty && ( action == "REMOVE_RULE" || action == "COPY_RULE" ||
                              action == "SWAP_RULE_GLOBAL_CHAR" ||
                              action == "MOVE_RULE_UP" || action == "MOVE_RULE_DOWN" ) ) {
        handle_autopickup_rule_order( st, cur_rules, action, recmax );
    } else if( action == "ENABLE_RULE" && non_empty ) {
        st.bStuffChanged = true;
        cur_rules[st.iLine].bActive = true;
    } else if( action == "DISABLE_RULE" && non_empty ) {
        st.bStuffChanged = true;
        cur_rules[st.iLine].bActive = false;
    } else if( action == "LEFT" || action == "RIGHT" ) {
        st.bLeftColumn = !st.bLeftColumn;
    } else if( action == "TEST_RULE" && non_empty && !player_character.identity().name.empty() ) {
        ccb::legacy_frontends::menus::show_auto_pickup_rule_matches_ui(
            cur_rules[st.iLine].sRule, cur_rules[st.iLine].matching_item_names() );
    } else if( action == "SWITCH_AUTO_PICKUP_OPTION" ) {
        get_options().get_option( "AUTO_PICKUP" ).setNext();
        get_options().save();
    }
    return true;
}

} // namespace

void user_interface::show()
{
    if( tabs.empty() ) {
        return;
    }
    if( ccb::legacy_frontends::menus::is_prompt_headless() ) {
        ccb::legacy_frontends::menus::notify_popup( "auto_pickup::user_interface", title );
        return;
    }
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        show_imgui();
        return;
    }
#endif

    bStuffChanged = false;
    autopickup_ui_state st { tabs, title, bStuffChanged };
    st.allow_swapping = tabs.size() == 2;
    const int iHeaderHeight = 4;
    ui_adaptor ui;
    const auto init_windows = [&]( ui_adaptor & adaptor ) {
        ui_helpers::full_screen_window( adaptor, &st.w, &st.w_border, &st.w_header, nullptr,
                                        &st.iContentHeight, 1, iHeaderHeight, 0 );
    };
    init_windows( ui );
    ui.on_screen_resize( init_windows );

    input_context ctxt( "AUTO_PICKUP" );
    register_autopickup_actions( ctxt, tabs.size() );
    ui.on_redraw( [&]( const ui_adaptor & ) {
        draw_autopickup_ui( st, ctxt );
    } );

    Character &player_character = get_player_character();
    while( true ) {
        ui_manager::redraw();
        if( !handle_autopickup_action( st, ctxt.handle_input(), player_character ) ) {
            break;
        }
    }

    if( !bStuffChanged ) {
        return;
    }
    const std::string save_msg = _( "Save changes?" );
    if( !ccb::legacy_frontends::menus::confirm_yn( "auto_pickup::save_changes", save_msg ) ) {
        return;
    }
    for( tab &t : tabs ) {
        t.rules.get() = t.new_rules;
    }
}


} // namespace auto_pickup
