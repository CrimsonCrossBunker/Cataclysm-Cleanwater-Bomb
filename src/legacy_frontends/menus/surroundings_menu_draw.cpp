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
#include "item.h"
#include "domains/items/explored_item_memory.h"
#include "domains/items/item_contents.h"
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
#include "domains/npc/npc.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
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


static const trait_id trait_INATTENTIVE( "INATTENTIVE" );

static void center_selection( const tripoint_rel_ms &active_item_position, int ui_width )
{
    Character &u = get_avatar();
    const auto selected_from_actor = active_item_position +
                                     ( ccb::domains::maps::observer_position( get_map(),  u ) - u.pos_bub() );
    if( get_option<std::string>( "SHIFT_LIST_ITEM_VIEW" ) != "false" ) {
        u.mind().view_offset.z() = selected_from_actor.z();
        if( get_option<std::string>( "SHIFT_LIST_ITEM_VIEW" ) == "centered" ) {
            u.mind().view_offset.x() = selected_from_actor.x();
            u.mind().view_offset.y() = selected_from_actor.y();
        } else {
            point_rel_ms pos( selected_from_actor.xy() + point( POSX, POSY ) );

            // item/monster list UI is on the right, so get the difference between its width
            // and the width of the sidebar on the right (if any)
            int sidebar_right_adjusted = ui_width - panel_manager::get_manager().get_width_right();
            // if and only if that difference is greater than zero, use that as offset
            int right_offset = sidebar_right_adjusted > 0 ? sidebar_right_adjusted : 0;

            // Convert offset to tile counts, calculate adjusted terrain window width
            // This lets us account for possible differences in terrain width between
            // the normal sidebar and the list-all-whatever display.
            to_map_font_dim_width( right_offset );
            int terrain_width = TERRAIN_WINDOW_WIDTH - right_offset;

            if( pos.x() < 0 ) {
                u.mind().view_offset.x() = pos.x();
            } else if( pos.x() >= terrain_width ) {
                u.mind().view_offset.x() = pos.x() - ( terrain_width - 1 );
            } else {
                u.mind().view_offset.x() = 0;
            }

            if( pos.y() < 0 ) {
                u.mind().view_offset.y() = pos.y();
            } else if( pos.y() >= TERRAIN_WINDOW_HEIGHT ) {
                u.mind().view_offset.y() = pos.y() - ( TERRAIN_WINDOW_HEIGHT - 1 );
            } else {
                u.mind().view_offset.y() = 0;
            }
        }
    }

}

surroundings_menu::surroundings_menu( avatar &you, map &m, std::optional<tripoint_bub_ms> &path_end,
                                      int min_width ) :
    cataimgui::window( "SURROUNDINGS", ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoNavInputs ),
    you( you ),
    path_end( path_end ),
    stored_view_offset( you.mind().view_offset ),
    observation_origin( ccb::domains::maps::observer_position( m,  you ) ),
    real_origin( you.pos_abs() ),
    map_context( m.get_context_reference() ),
    min_width( min_width )
{
    touch_scrollable = true;
    ccb::domains::items::refresh_visible_explored_items( you, m );
    item_data.init( you, m );
    monster_data.init( you );
    terfurn_data.init( you, m );

    highlight_new = get_option<bool>( "HIGHLIGHT_UNREAD_ITEMS" );
    switch_tab = uistate.vmenu_tab;
    if( you.get_wielded_item() ) {
        max_gun_range = ccb::domains::items::gun_range( *( you.get_wielded_item() ),  &you );
    }
}

cataimgui::bounds surroundings_menu::get_bounds()
{
    // todo: calculate correct creature text width
    int wanted_width = dist_width + std::max( { item_data.get_max_entity_width(),
                       monster_data.get_max_entity_width(),
                       terfurn_data.get_max_entity_width() } );
    width = clamp( wanted_width, min_width, TERMX / 3 );
    // hide info panel on small displays
    info_height = TERMY > 30 ? std::min( 25, TERMY / 2 ) : 0;
    return {
        static_cast<float>( ImGui::GetMainViewport()->Size.x - str_width_to_pixels( width ) ),
        0.f,
        static_cast<float>( str_width_to_pixels( width ) ),
        static_cast<float>( str_height_to_pixels( TERMY ) )
    };
}

void surroundings_menu::draw_controls()
{
    hide_if_hidden();
    if( ImGui::BeginTabBar( "surroundings tabs" ) ) {
        draw_item_tab();
        draw_monster_tab();
        draw_terfurn_tab();
        ImGui::EndTabBar();
    }
}

// todo: get ImGui::SeparatorText to draw on the entire row of a table
void surroundings_menu::draw_category_separator( const std::string &category,
        std::string &last_category, int target_col )
{
    if( !category.empty() && ( category != last_category ) ) {
        last_category = category;
        do {
            ImGui::TableNextColumn();
            target_col--;
        } while( target_col >= 0 );
        cataimgui::draw_colored_text( category, c_magenta );

    }
    ImGui::TableNextRow();
}

// return content_newness based on if item is known and nested items are known
static content_newness check_items_newness( const item *itm )
{
    if( !uistate.read_items.count( itm->typeId() ) ) {
        return content_newness::NEW;
    }
    return itm->get_contents().get_content_newness( uistate.read_items );
}

// add item and all visible nested items inside to known items
static void mark_items_read_rec( const item *itm )
{
    uistate.read_items.insert( itm->typeId() );
    for( const item *child : ccb::domains::items::all_known_contents( *( itm ) ) ) {
        mark_items_read_rec( child );
    }
}

static float total_cell_padding( int num_cols )
{
    return ImGui::GetStyle().CellPadding.x * ( num_cols - 1 ) * 2;
}

static float total_menu_padding( bool has_info )
{
    return ImGui::GetStyle().ItemSpacing.y * ( has_info ? 2 : 1 );
}

void surroundings_menu::draw_item_row( map_entity_stack<item> *it, int &entry_no,
                                       std::string &last_category, float name_col_width )
{
    bool prio_plus = entry_no <= item_data.priority_plus_end;
    bool prio_minus = entry_no >= item_data.priority_minus_start;
    if( item_data.sort_flags & surroundings_menu_sort_flags::CATEGORY ) {
        std::string cat = prio_plus ? _( "HIGH PRIORITY" ) : prio_minus ? _( "LOW PRIORITY" ) :
                          it->get_category();
        draw_category_separator( cat, last_category, 0 );
    }
    bool is_selected = it == item_data.selected_entry;
    const item *itm = it->get_selected_entity();

    ImGui::TableNextColumn();
    ImGui::PushID( entry_no++ );
    ImGui::Selectable( "", &is_selected,
                       ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_SpanAllColumns, ImVec2( 0, 0 ) );
    if( is_selected ) {
        if( auto_scroll || item_data.selected_entry != it ) {
            // auto_scroll marks keyboard selected items
            // the other condition marks mouse selected items
            mark_items_read_rec( itm );
        }
        if( auto_scroll ) {
            ImGui::SetScrollHereY();
            auto_scroll = false;
        }
        item_data.selected_entry = it;
        center_selection( *item_data.get_selected_pos(), width );
    }
    ImGui::SameLine( 0, 0 );
    ImGui::PopID();
    const bool is_tracked = item_data.tracked_stacks.count( it ) > 0;
    const bool is_remembered = item_data.remembered_stacks.count( it ) > 0;
    nc_color color = is_tracked ? c_cyan : prio_plus ? c_yellow : prio_minus ? c_red :
                     is_remembered ? c_light_gray : it->get_selected_color( calendar::turn );
    std::string display_name = it->get_selected_name();
    if( is_remembered ) {
        display_name = string_format( "%s %s", pgettext( "surroundings menu", "[SEEN]" ),
                                      display_name );
    }
    if( is_tracked ) {
        display_name = string_format( "%s %s", pgettext( "surroundings menu", "[TRACKED]" ),
                                      display_name );
    }
    std::string newness_str;
    nc_color newness_color;
    if( highlight_new ) {
        switch( check_items_newness( itm ) ) {
            case content_newness::NEW:
                newness_str = item_new_str;
                newness_color = item_new_col;
                break;
            case content_newness::MIGHT_BE_HIDDEN:
                newness_str = item_maybe_new_str;
                newness_color = item_maybe_new_col;
                break;
            default:
                break;
        }
    }

    // FIXME: these width calculations somehow work for variable-width but not for fixed-width fonts
    ImFont *font = ImGui::GetFont();
    float newness_str_width = font->CalcTextSizeA( ImGui::GetFontSize(), FLT_MAX, 0.f,
                              newness_str.c_str() ).x + ImGui::GetStyle().ItemSpacing.x;
    float wrap_width_subtrahend = ImGui::GetStyle().ItemSpacing.x;
    if( highlight_new && !newness_str.empty() ) {
        wrap_width_subtrahend += newness_str_width;
    }

    cataimgui::TextColoredTrimmed( display_name, color,
                                   name_col_width - wrap_width_subtrahend );

    if( highlight_new && !newness_str.empty() ) {
        ImGui::SameLine( name_col_width - newness_str_width, -1.0f );
        cataimgui::draw_colored_text( newness_str, newness_color );
    }

    ImGui::TableNextColumn();
    cataimgui::draw_colored_text( it->get_selected_distance_string(), c_light_gray );
}

void surroundings_menu::draw_item_info_pane()
{
    if( ImGui::BeginChild( "info", ImVec2( 0.0f, str_height_to_pixels( info_height ) ) ) ) {
        if( item_data.selected_entry ) {
            const item *selected_it = item_data.selected_entry->get_selected_entity();
            // using table so we get a (pre-styled) header
            if( ImGui::BeginTable( "iteminfo", 1, ImGuiTableFlags_None, ImVec2( 0.0f, 0.0f ) ) ) {
                ImGui::TableSetupColumn( remove_color_tags( selected_it->display_name() ).c_str() );
                ImGui::TableHeadersRow();
                ImGui::TableNextColumn();
                // embedded info for selected item
                auto cached = item_info_cache.try_emplace( selected_it );
                if( cached.second ) {
                    ccb::domains::items::info( *( selected_it ), true, cached.first->second,
                                               g != nullptr ? &g->runtime() : nullptr );
                }
                const std::vector<iteminfo> &selected_info = cached.first->second;
                std::vector<iteminfo> dummy_info;
                item_info_data dummy( "", "", selected_info, dummy_info );
                dummy.without_getch = true;
                dummy.without_border = true;
                cataimgui::set_scroll( info_scroll );
                display_item_info( dummy.get_item_display(), dummy.get_item_compare() );
                ImGui::EndTable();
            }
        }
    }
    ImGui::EndChild();
}

void surroundings_menu::draw_item_tab()
{
    ImGuiTabItemFlags_ flags = ImGuiTabItemFlags_None;
    if( switch_tab == surroundings_menu_tab_enum::items ) {
        flags = ImGuiTabItemFlags_SetSelected;
        switch_tab = surroundings_menu_tab_enum::num_tabs;
    }

    std::string title = string_format( "%s (%d)", item_data.title, item_data.filtered_list.size() );

    if( ImGui::BeginTabItem( title.c_str(), nullptr, flags ) ) {
        selected_tab = surroundings_menu_tab_enum::items;

        // list of nearby items
        float list_height = ImGui::GetContentRegionAvail().y - str_height_to_pixels( info_height ) -
                            get_hotkey_buttons_height( &item_data ) - total_menu_padding( info_height > 0 );
        const int num_cols = 2;
        if( ImGui::BeginTable( "items", num_cols, ImGuiTableFlags_ScrollY, ImVec2( 0.0f, list_height ) ) ) {
            float dir_col_width = str_width_to_pixels( dist_width );
            float name_col_width = ImGui::GetContentRegionAvail().x - dir_col_width -
                                   total_cell_padding( num_cols );
            ImGui::TableSetupColumn( "it_name",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, name_col_width );
            ImGui::TableSetupColumn( "it_distance",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, dir_col_width );
            if( item_data.item_list.empty() ) {
                item_data.selected_entry = nullptr;
                ImGui::TableNextColumn();
                cataimgui::draw_colored_text( _( "You don't see any items around you!" ), c_white );
            } else {
                if( item_data.filtered_list.empty() ) {
                    item_data.selected_entry = nullptr;
                } else if( !item_data.selected_entry ||
                           std::find( item_data.filtered_list.begin(), item_data.filtered_list.end(),
                                      item_data.selected_entry ) == item_data.filtered_list.end() ) {
                    item_data.selected_entry = item_data.filtered_list.front();
                }
                std::string last_category;
                int entry_no = 0;
                for( map_entity_stack<item> *it : item_data.filtered_list ) {
                    draw_item_row( it, entry_no, last_category, name_col_width );
                }
            }
            ImGui::EndTable();
        }

        draw_hotkey_buttons( &item_data );

        if( info_height > 0 ) {
            draw_item_info_pane();
        }
        ImGui::EndTabItem();
    }
}

void surroundings_menu::draw_monster_row( map_entity_stack<Creature> *it, int &entry_no,
        std::string &last_category )
{
    if( monster_data.sort_flags & surroundings_menu_sort_flags::CATEGORY ) {
        draw_category_separator( it->get_category(), last_category, 1 );
    }
    bool is_selected = it == monster_data.selected_entry;
    ImGui::TableNextColumn();
    ImGui::PushID( entry_no++ );
    ImGui::Selectable( "", &is_selected,
                       ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_SpanAllColumns, ImVec2( 0, 0 ) );
    if( is_selected ) {
        if( auto_scroll ) {
            ImGui::SetScrollHereY();
            auto_scroll = false;
        }
        monster_data.selected_entry = it;
        center_selection( *monster_data.get_selected_pos(), width );
    }
    ImGui::SameLine( 0, 0 );
    ImGui::PopID();
    const Creature *mon = it->get_selected_entity();
    const Character &you = get_player_character();
    const bool inattentive = you.has_trait( trait_INATTENTIVE );
    bool sees = mon->sees( get_map(), you ) && !inattentive;
    cataimgui::draw_colored_text( sees ? "!" : " ", c_yellow );

    ImGui::TableNextColumn();
    nc_color mon_color = it->get_selected_color( calendar::turn );
    cataimgui::TextColoredTrimmed( it->get_selected_name(), mon_color );

    ImGui::TableNextColumn();
    nc_color hp_color = c_white;
    std::string hp_text;

    if( mon->is_monster() ) {
        mon->as_monster()->get_HP_Bar( hp_color, hp_text );
    } else {
        std::tie( hp_text, hp_color ) = get_hp_bar( mon->as_npc()->hp_percentage(), 100 );
    }
    const int bar_max_width = 5;
    const int bar_width = utf8_width( hp_text );
    if( bar_width < bar_max_width ) {
        hp_text += "<color_c_white>";
        for( int i = bar_max_width - bar_width; i > 0; i-- ) {
            hp_text += ".";
        }
        hp_text += "</color>";
    }
    cataimgui::draw_colored_text( hp_text, hp_color );

    ImGui::TableNextColumn();
    nc_color att_color;
    std::string att_text;

    if( inattentive ) {
        att_text = _( "Unknown" );
        att_color = c_yellow;
    } else if( mon->is_monster() ) {
        const std::pair<std::string, nc_color> att = mon->as_monster()->get_attitude();
        att_text = att.first;
        att_color = att.second;
    } else if( mon->is_npc() ) {
        att_text = npc_attitude_name( mon->as_npc()->get_attitude() );
        att_color = mon->symbol_color();
    }
    cataimgui::TextColoredTrimmed( att_text, att_color );

    ImGui::TableNextColumn();
    cataimgui::draw_colored_text( it->get_selected_distance_string(), c_light_gray );
}

void surroundings_menu::draw_monster_tab()
{
    ImGuiTabItemFlags_ flags = ImGuiTabItemFlags_None;
    if( switch_tab == surroundings_menu_tab_enum::monsters ) {
        flags = ImGuiTabItemFlags_SetSelected;
        switch_tab = surroundings_menu_tab_enum::num_tabs;
    }

    std::string title = string_format( "%s (%d)", monster_data.title,
                                       monster_data.filtered_list.size() );

    if( ImGui::BeginTabItem( title.c_str(), nullptr, flags ) ) {
        selected_tab = surroundings_menu_tab_enum::monsters;

        // list of nearby monsters
        float list_height = ImGui::GetContentRegionAvail().y - str_height_to_pixels( info_height ) -
                            get_hotkey_buttons_height( &monster_data ) - total_menu_padding( info_height > 0 );
        const int num_cols = 5;
        if( ImGui::BeginTable( "monsters", num_cols, ImGuiTableFlags_ScrollY, ImVec2( 0.0f,
                               list_height ) ) ) {
            float sees_col_width = str_width_to_pixels( 1 );
            float health_col_width = str_width_to_pixels( 5 );
            float att_col_width = str_width_to_pixels( 12 );
            float dir_col_width = str_width_to_pixels( dist_width );
            float name_col_width = ImGui::GetContentRegionAvail().x - sees_col_width - health_col_width -
                                   att_col_width - dir_col_width - total_cell_padding( num_cols );
            ImGui::TableSetupColumn( "mon_sees",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, sees_col_width );
            ImGui::TableSetupColumn( "mon_name",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, name_col_width );
            ImGui::TableSetupColumn( "mon_health",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, health_col_width );
            ImGui::TableSetupColumn( "mon_attitude",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, att_col_width );
            ImGui::TableSetupColumn( "mon_distance",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, dir_col_width );
            if( monster_data.filtered_list.empty() ) {
                monster_data.selected_entry = nullptr;
            } else if( !monster_data.selected_entry ||
                       std::find( monster_data.filtered_list.begin(), monster_data.filtered_list.end(),
                                  monster_data.selected_entry ) == monster_data.filtered_list.end() ) {
                monster_data.selected_entry = monster_data.filtered_list.front();
            }
            std::string last_category;
            int entry_no = 0;
            for( map_entity_stack<Creature> *it : monster_data.filtered_list ) {
                draw_monster_row( it, entry_no, last_category );
            }
            ImGui::EndTable();
        }

        draw_hotkey_buttons( &monster_data );

        // embedded info for selected monster
        if( info_height > 0 ) {
            if( ImGui::BeginChild( "info", ImVec2( 0.0f, str_height_to_pixels( info_height ) ) ) ) {
                if( monster_data.selected_entry ) {
                    draw_extended_description(
                        monster_data.selected_entry->get_selected_entity()->extended_description(), info_scroll );
                }
            }
            ImGui::EndChild();
        }
        ImGui::EndTabItem();
    }
}

void surroundings_menu::draw_terfurn_row( map_entity_stack<map_data_common_t> *it, int &entry_no,
        std::string &last_category )
{
    if( terfurn_data.sort_flags & surroundings_menu_sort_flags::CATEGORY ) {
        draw_category_separator( it->get_category(), last_category, 0 );
    }
    bool is_selected = it == terfurn_data.selected_entry;
    ImGui::TableNextColumn();
    ImGui::PushID( entry_no++ );
    ImGui::Selectable( "", &is_selected,
                       ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_SpanAllColumns, ImVec2( 0, 0 ) );
    if( is_selected ) {
        if( auto_scroll ) {
            ImGui::SetScrollHereY();
            auto_scroll = false;
        }
        terfurn_data.selected_entry = it;
        center_selection( *terfurn_data.get_selected_pos(), width );
    }
    ImGui::SameLine( 0, 0 );
    ImGui::PopID();
    nc_color color = it->get_selected_color( calendar::turn );
    cataimgui::TextColoredTrimmed( it->get_selected_name(), color );

    ImGui::TableNextColumn();
    cataimgui::draw_colored_text( it->get_selected_distance_string(), c_light_gray );
}

void surroundings_menu::draw_terfurn_tab()
{
    ImGuiTabItemFlags_ flags = ImGuiTabItemFlags_None;
    if( switch_tab == surroundings_menu_tab_enum::terfurn ) {
        flags = ImGuiTabItemFlags_SetSelected;
        switch_tab = surroundings_menu_tab_enum::num_tabs;
    }

    std::string title = string_format( "%s (%d)", terfurn_data.title,
                                       terfurn_data.filtered_list.size() );

    if( ImGui::BeginTabItem( title.c_str(), nullptr, flags ) ) {
        selected_tab = surroundings_menu_tab_enum::terfurn;

        float list_height = ImGui::GetContentRegionAvail().y - str_height_to_pixels( info_height ) -
                            get_hotkey_buttons_height( &terfurn_data ) - total_menu_padding( info_height > 0 );
        const int num_cols = 2;
        if( ImGui::BeginTable( "terfurn", num_cols, ImGuiTableFlags_ScrollY, ImVec2( 0.0f,
                               list_height ) ) ) {
            float dir_col_width = str_width_to_pixels( dist_width );
            float name_col_width = ImGui::GetContentRegionAvail().x - dir_col_width -
                                   total_cell_padding( num_cols );
            ImGui::TableSetupColumn( "tf_name",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, name_col_width );
            ImGui::TableSetupColumn( "tf_distance",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, dir_col_width );
            if( terfurn_data.filtered_list.empty() ) {
                terfurn_data.selected_entry = nullptr;
            } else if( !terfurn_data.selected_entry ||
                       std::find( terfurn_data.filtered_list.begin(), terfurn_data.filtered_list.end(),
                                  terfurn_data.selected_entry ) == terfurn_data.filtered_list.end() ) {
                terfurn_data.selected_entry = terfurn_data.filtered_list.front();
            }
            std::string last_category;
            int entry_no = 0;
            for( map_entity_stack<map_data_common_t> *it : terfurn_data.filtered_list ) {
                draw_terfurn_row( it, entry_no, last_category );
            }
            ImGui::EndTable();
        }

        draw_hotkey_buttons( &terfurn_data );

        // embedded info for selected terrain/furniture
        if( info_height > 0 ) {
            if( ImGui::BeginChild( "info", ImVec2( 0.0f, str_height_to_pixels( info_height ) ) ) ) {
                if( terfurn_data.selected_entry ) {
                    const Character *const viewer =
                        ( g != nullptr && g->runtime().primary_avatar() != nullptr ) ? &g->runtime().player() : nullptr;
                    draw_extended_description(
                        terfurn_data.selected_entry->get_selected_entity()->extended_description( calendar::turn, viewer ),
                        info_scroll );
                }
            }
            ImGui::EndChild();
        }
        ImGui::EndTabItem();
    }
}
