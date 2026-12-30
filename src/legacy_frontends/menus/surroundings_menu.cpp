#include "legacy_frontends/menus/surroundings_menu.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include "domains/game/view_action.h"
#include <algorithm>
#include <cfloat>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <set>
#include <tuple>
#include <utility>

#include "domains/game/action.h"
#if defined(TILES)
    #include "legacy_frontends/imgui/adaptive_imgui_dialog.h"
#endif
#if defined(__ANDROID__)
    #include "core/android_ui_mode.h"
#endif
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "game.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "legacy_frontends/menus/game_ui.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/map_draw_ui.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "domains/items/explored_item_memory.h"
#include "domains/items/item_contents.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_search.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_entity_stack.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#ifdef MP_ENABLED
    #include "session/multiplayer/mp_gamestate.h"
#endif
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#if defined(TILES)
    #include "legacy_frontends/render3d/render3d.h"
#endif
#include "domains/systems/safemode_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/combat/sling.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_extended_description.h"
#include "legacy_frontends/menus/ui_iteminfo.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vision_ops.h"


static surroundings_menu_tab_enum &operator++( surroundings_menu_tab_enum &c )
{
    c = static_cast<surroundings_menu_tab_enum>( static_cast<int>( c ) + 1 );
    if( c == surroundings_menu_tab_enum::num_tabs ) {
        c = static_cast<surroundings_menu_tab_enum>( 0 );
    }
    return c;
}

static surroundings_menu_tab_enum &operator--( surroundings_menu_tab_enum &c )
{
    if( c == static_cast<surroundings_menu_tab_enum>( 0 ) ) {
        c = surroundings_menu_tab_enum::num_tabs;
    }
    c = static_cast<surroundings_menu_tab_enum>( static_cast<int>( c ) - 1 );
    return c;
}

void surroundings_menu::draw_examine_info()
{
    switch( selected_tab ) {
        case surroundings_menu_tab_enum::items: {
            if( !item_data.selected_entry ) {
                break;
            }
            std::vector<iteminfo> selected_info;
            std::vector<iteminfo> dummy_info;
            const item *selected_item = item_data.selected_entry->get_selected_entity();
            ccb::domains::items::info( *( selected_item ), true, selected_info,
                                       g != nullptr ? &g->runtime() : nullptr );
            item_info_data dummy( selected_item->tname(), selected_item->type_name(), selected_info,
                                  dummy_info );
            dummy.handle_scrolling = true;
            dummy.arrow_scrolling = true;
            iteminfo_window info( dummy, point::zero, width - 5, TERMY );
            info.execute();
        }
        break;
        case surroundings_menu_tab_enum::monsters:
        case surroundings_menu_tab_enum::terfurn:
            break;
        default:
            debugmsg( "invalid tab selected" );
            break;
    }
}

bool surroundings_menu::try_travel_to_selected( const bool defer_action,
        std::optional<view_action> &selection )
{
    you.mind().view_offset = stored_view_offset;
    const bool currently_visible = you.sees( *map_context, *path_end );
    const bool remembered_explored =
        selected_tab == surroundings_menu_tab_enum::items &&
        ccb::domains::items::has_explored_items_at( you, map_context->get_abs( *path_end ) );
    if( !currently_visible && !remembered_explored ) {
        add_msg( _( "You can't see that destination." ) );
        return false;
    }
    if( defer_action ) {
        selection = select_view_action( view_action::kind::travel, you, *map_context, *path_end );
        selection->distance = 1;
        return true;
    }
    // try finding route to the tile, or one tile away from it
    const std::optional<std::vector<tripoint_bub_ms>> try_route =
    g->safe_route_to( you, *path_end, 1, []( const std::string & msg ) {
        popup( msg );
    }, remembered_explored );
    if( try_route.has_value() ) {
        ccb::domains::character::set_destination( you, *try_route );
        return true;
    }
    return false;
}

std::optional<view_action> surroundings_menu::execute( bool defer_action )
{
    std::optional<view_action> selection;
    while( true ) {
        if( !map_context || you.pos_abs() != real_origin ) {
            break;
        }
        update_path_end();
        g->invalidate_main_ui_adaptor();

        ui_manager::redraw();

        std::string action;
        if( has_button_action() ) {
            action = get_button_action();
        } else {
            action = get_selected_data()->ctxt.handle_input();
        }

        if( action == "UP" ) {
            select_prev();
        } else if( action == "DOWN" ) {
            select_next();
        } else if( action == "PAGE_UP" ) {
            select_page_up();
        } else if( action == "PAGE_DOWN" ) {
            select_page_down();
        } else if( action == "SCROLL_ITEM_INFO_UP" ) {
            info_scroll = cataimgui::scroll::page_up;
        } else if( action == "SCROLL_ITEM_INFO_DOWN" ) {
            info_scroll = cataimgui::scroll::page_down;
        } else if( action == "NEXT_TAB" ) {
            switch_tab = selected_tab;
            ++switch_tab;
        } else if( action == "PREV_TAB" ) {
            switch_tab = selected_tab;
            --switch_tab;
        } else if( action == "fire" ) {
            tab_data *data = get_selected_data();
            if( defer_action && data->can_fire_at_selected( you, max_gun_range ) &&
                monster_data.selected_entry ) {
                const Creature *selected = monster_data.selected_entry->get_selected_entity();
                Creature *subject = selected ? get_creature_tracker().creature_at(
                                        selected->pos_bub(), true ) : nullptr;
                if( !subject || subject != selected ) {
                    continue;
                }
                selection = select_view_action( view_action::kind::fire, you, *map_context,
                                                subject->pos_bub( *map_context ), subject );
                break;
            }
            if( !defer_action && data->fire_at_selected( you, max_gun_range, stored_view_offset ) ) {
                break;
            }
        } else if( action == "QUIT" ) {
            you.mind().view_offset = stored_view_offset;
            break;
        } else if( action == "TRAVEL_TO" && path_end ) {
            if( try_travel_to_selected( defer_action, selection ) ) {
                break;
            }
        } else if( action == "look" && defer_action ) {
            tripoint_bub_ms center = observation_origin;
            const look_around_result result =
                g->look_around( { true, center, center, false, false, true, true } );
            selection = result.selection;
            if( result.peek_action && ( *result.peek_action == PA_BLIND_THROW ||
                                        *result.peek_action == PA_BLIND_THROW_WIELDED ) ) {
                selection = select_view_action( *result.peek_action == PA_BLIND_THROW ?
                                                view_action::kind::blind_throw : view_action::kind::blind_throw_wielded,
                                                you, *map_context, observation_origin );
            }
            // The nested look can process network updates. Do not reuse the
            // outer list's borrowed item/creature pointers after it closes.
            break;
        } else if( action == "EXAMINE" ) {
            draw_examine_info();
        } else if( action == "COMPARE" ) {
            hide_ui = true;
            std::optional<tripoint_rel_ms> rel_pos;
            if( path_end ) {
                rel_pos = ( *path_end - you.pos_bub() );
            }
            game_menus::inv::compare( rel_pos );
            hide_ui = false;
        } else if( action == "SORT" ) {
            change_selected_tab_sorting();
        } else if( action == "FILTER" || action == "FILTER_MONSTERS" ) {
            get_filter();
        } else if( action == "RESET_FILTER" ) {
            reset_filter();
        } else if( action == "PRIORITY_INCREASE" ) {
            get_filter_priority( true );
        } else if( action == "PRIORITY_DECREASE" ) {
            get_filter_priority( false );
        } else {
            handle_list_input( action );
        }
    }

    uistate.vmenu_tab = selected_tab;
    you.mind().view_offset = stored_view_offset;
    return selection;
}

void surroundings_menu::get_filter()
{
    tab_data *data = get_selected_data();
    data->filter_popup();
    data->apply_filter();
    // FIXME: hack to prevent tab switching after filtering
    switch_tab = selected_tab;
}

void surroundings_menu::reset_filter()
{
    tab_data *data = get_selected_data();
    data->reset_filter();
    data->apply_filter();
    // FIXME: hack to prevent tab switching after filtering
    switch_tab = selected_tab;
}

void surroundings_menu::get_filter_priority( bool high )
{
    switch( selected_tab ) {
        case surroundings_menu_tab_enum::items: {
            tab_data *data = get_selected_data();
            data->priority_popup( high );
            data->apply_filter();
            break;
        }
        default:
            //priority only implemented for items
            break;
    }
}

void surroundings_menu::update_path_end()
{
    std::optional<tripoint_rel_ms> p = get_selected_pos();

    if( p ) {
        path_end = observation_origin + *p;
        // The 3D view centers on the selected entry (SHIFT_LIST_ITEM_VIEW) and
        // the camera follows the view center, so the raw mouse hover would
        // sweep across the map while the list pans. Push the selection as a
        // game cursor: the renderer draws it on the selected tile and skips
        // the stale hover marker.
#if defined(TILES)
        render3d::push_cursor( *path_end, true );
#endif
    } else {
        path_end = std::nullopt;
    }
}

std::optional<tripoint_rel_ms> surroundings_menu::get_selected_pos()
{
    tab_data *data = get_selected_data();
    return data->get_selected_pos();
}

static void toggle_safemode_entry( const map_entity_stack<Creature> *mstack, bool add )
{
    safemode &sm = get_safemode();
    if( !mstack || sm.empty() ) {
        return;
    }
    const Creature *mon = mstack->get_selected_entity();
    if( !mon ) {
        return;
    }
    std::string mon_name = "human";
    if( mon->is_monster() ) {
        mon_name = mon->as_monster()->name();
    }

    if( add ) {
        sm.add_rule( mon_name, Creature::Attitude::ANY, get_option<int>( "SAFEMODEPROXIMITY" ),
                     rule_state::BLACKLISTED );
    } else if( get_safemode().has_rule( mon_name, Creature::Attitude::ANY ) ) {
        get_safemode().remove_rule( mon_name, Creature::Attitude::ANY );
    }
}

void surroundings_menu::handle_list_input( const std::string &action )
{
    if( action == "LEFT" ) {
        select_prev_internal();
    } else if( action == "RIGHT" ) {
        select_next_internal();
    } else if( action == "look" ) {
        hide_ui = true;
        g->look_around();
        hide_ui = false;
    } else if( action == "zoom_in" ) {
        g->zoom_in();
        g->mark_main_ui_adaptor_resize();
    } else if( action == "zoom_out" ) {
        g->zoom_out();
        g->mark_main_ui_adaptor_resize();
    } else if( action == "SAFEMODE_BLACKLIST_ADD" &&
               selected_tab == surroundings_menu_tab_enum::monsters ) {
        toggle_safemode_entry( monster_data.selected_entry, true );
    } else if( action == "SAFEMODE_BLACKLIST_REMOVE" &&
               selected_tab == surroundings_menu_tab_enum::monsters ) {
        toggle_safemode_entry( monster_data.selected_entry, false );
    }
}

tab_data *surroundings_menu::get_tab_data( surroundings_menu_tab_enum tab )
{
    switch( tab ) {
        case surroundings_menu_tab_enum::items:
            return &item_data;
        case surroundings_menu_tab_enum::monsters:
            return &monster_data;
        case surroundings_menu_tab_enum::terfurn:
            return &terfurn_data;
        default:
            debugmsg( "invalid tab selected, defaulting to items" );
            return &item_data;
    }
}

tab_data *surroundings_menu::get_selected_data()
{
    return get_tab_data( selected_tab );
}

void surroundings_menu::select_prev()
{
    auto_scroll = true;
    tab_data *selected = get_selected_data();
    selected->move_selection( -1 );
    info_scroll = cataimgui::scroll::begin;
}

void surroundings_menu::select_next()
{
    auto_scroll = true;
    tab_data *selected = get_selected_data();
    selected->move_selection( 1 );
    info_scroll = cataimgui::scroll::begin;
}

void surroundings_menu::select_page_up()
{
    auto_scroll = true;
    tab_data *selected = get_selected_data();
    selected->move_selection( -page_scroll );
    info_scroll = cataimgui::scroll::begin;
}

void surroundings_menu::select_page_down()
{
    auto_scroll = true;
    tab_data *selected = get_selected_data();
    selected->move_selection( page_scroll );
    info_scroll = cataimgui::scroll::begin;
}

void surroundings_menu::select_prev_internal()
{
    tab_data *selected = get_selected_data();
    selected->select_prev_internal();
}

void surroundings_menu::select_next_internal()
{
    tab_data *selected = get_selected_data();
    selected->select_next_internal();
}

void surroundings_menu::change_selected_tab_sorting()
{
    auto_scroll = true;
    tab_data *data = get_selected_data();
    ++data->sort_flags;
    data->apply_filter();
}

// todo: better solution for this
bool surroundings_menu::is_monster_hotkey_hidden( const tab_data *tab,
        const std::string &button ) const
{
    if( !tab->is_monster_tab() ) {
        return false;
    }
    const monster_tab_data *mdata = static_cast<const monster_tab_data *>( tab );
    map_entity_stack<Creature> *mstack = mdata->selected_entry;
    if( !mstack ) {
        return false;
    }
    if( button == "fire" && !tab->can_fire_at_selected( you, max_gun_range ) ) {
        return true;
    }
    if( button != "SAFEMODE_BLACKLIST_ADD" && button != "SAFEMODE_BLACKLIST_REMOVE" ) {
        return false;
    }
    const Creature *critter = mstack->get_selected_entity();
    if( !critter || !critter->is_monster() ) {
        return false;
    }
    const std::string mon_name = critter->as_monster()->name();
    const bool has_rule = get_safemode().has_rule( mon_name, Creature::Attitude::ANY );
    return ( has_rule && button == "SAFEMODE_BLACKLIST_ADD" ) ||
           ( !has_rule && button == "SAFEMODE_BLACKLIST_REMOVE" );
}

std::vector<std::unordered_set<std::string>> surroundings_menu::get_shown_hotkeys(
            const tab_data *tab )
{
    std::vector<std::unordered_set<std::string>> ret;
    for( const std::unordered_set<std::string> &group : tab->hotkey_groups ) {
        std::unordered_set<std::string> shown_group;
        for( const std::string &button : group ) {
            if( button == "RESET_FILTER" && !tab->has_filter() ) {
                continue;
            }
            if( is_monster_hotkey_hidden( tab, button ) ) {
                continue;
            }
            shown_group.emplace( button );
        }
        if( !shown_group.empty() ) {
            ret.emplace_back( shown_group );
        }
    }

    return ret;
}

void surroundings_menu::draw_hotkey_buttons( const tab_data *tab )
{
    float pos = ImGui::GetStyle().WindowPadding.x;
    float button_inner_padding = ImGui::GetStyle().FramePadding.x;
    float posy = ImGui::GetCursorPosY();
    float line_height = str_height_to_pixels( 1 ) + ImGui::GetStyle().FramePadding.y +
                        ImGui::GetStyle().ItemSpacing.y;
    for( const std::unordered_set<std::string> &group : get_shown_hotkeys( tab ) ) {
        for( const std::string &button : group ) {
            std::string buttontxt = tab->ctxt.get_button_text( button );
            float next_pos = get_text_width( buttontxt ) + button_inner_padding +
                             ImGui::GetStyle().ItemSpacing.x;

            if( pos + next_pos > str_width_to_pixels( width ) ) {
                posy += line_height;
                pos = ImGui::GetStyle().WindowPadding.x;
            }

            ImGui::SetCursorPosX( pos );
            ImGui::SetCursorPosY( posy );
            action_button( button, buttontxt );

            pos += next_pos;
        }
        pos = ImGui::GetStyle().WindowPadding.x;
        posy += line_height;
    }
}

float surroundings_menu::get_hotkey_buttons_height( const tab_data *tab )
{
    if( tab->hotkey_groups.empty() ) {
        return 0;
    }

    int lines = 0;
    for( const std::unordered_set<std::string> &group : get_shown_hotkeys( tab ) ) {
        int pos = 0;
        for( const std::string &button : group ) {
            pos += ImGui::GetStyle().FramePadding.x;

            std::string buttontxt = tab->ctxt.get_button_text( button );
            float next_pos = get_text_width( buttontxt ) + ImGui::GetStyle().FramePadding.x +
                             ImGui::GetStyle().ItemSpacing.x;

            if( pos + next_pos > str_width_to_pixels( width ) ) {
                lines++;
                pos = ImGui::GetStyle().FramePadding.x;
            }

            pos += next_pos;
        }
        lines++;
    }

    float line_height = str_height_to_pixels( 1 ) + ImGui::GetStyle().FramePadding.y +
                        ImGui::GetStyle().ItemSpacing.y;

    return lines * line_height;
}

#include "legacy_frontends/menus/legacy_prompt_ports.h"

namespace ccb::legacy_frontends::menus
{

bool camera_map_to_screen_delta( int &dx, int &dy )
{
#if defined(TILES)
    return render3d::camera_map_to_screen_delta( dx, dy );
#else
    ( void )dx;
    ( void )dy;
    return false;
#endif
}

bool camera_screen_to_map_delta( int &dx, int &dy )
{
#if defined(TILES)
    return render3d::camera_screen_to_map_delta( dx, dy );
#else
    ( void )dx;
    ( void )dy;
    return false;
#endif
}

} // namespace ccb::legacy_frontends::menus

