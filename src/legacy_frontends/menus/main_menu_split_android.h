#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_MAIN_MENU_SPLIT_ANDROID_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_MAIN_MENU_SPLIT_ANDROID_H

#if defined(__ANDROID__)

#include <algorithm>
#include <array>
#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/color.h"
#include "domains/systems/translations.h"
#include "imgui/imgui.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/menus/main_menu_split_internal.h"
#include "legacy_frontends/menus/ui_profile.h"

namespace
{

struct main_menu_snapshot {
    std::vector<std::string> primary_items;
    std::vector<std::string> secondary_items;
    int selected_primary = 0;
    int selected_secondary = 0;
};

enum class main_menu_action_type : int {
    select_primary,
    activate_primary,
    activate_secondary,
};

struct main_menu_action {
    main_menu_action_type type;
    int index;
};

class main_menu_imgui : public cataimgui::window
{
    public:
        main_menu_imgui() : cataimgui::window(
                "Main menu",
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoBackground |
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing ) {
            set_redraw_underlay( true );
        }

        void set_snapshot( main_menu_snapshot next ) {
            if( !has_snapshot || next.selected_primary != snapshot.selected_primary ) {
                expanded_primary = next.selected_primary;
            }
            snapshot = std::move( next );
            has_snapshot = true;
        }

        std::optional<main_menu_action> take_action() {
            if( actions.empty() ) {
                return std::nullopt;
            }
            main_menu_action action = actions.front();
            actions.pop_front();
            return action;
        }

        void set_visible( const bool value ) {
            hide_ui = !value;
            set_redraw_underlay( value );
            if( hide_ui ) {
                close_submenu();
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { 0.0F, 0.0F, 1.0F, 1.0F };
        }

        void draw_controls() override {
            hide_if_hidden();
            if( hide_ui || snapshot.primary_items.empty() ) {
                return;
            }

            const cata::ui::profile profile = cata::ui::current_profile();
            const ImVec2 window_pos = ImGui::GetWindowPos();
            const ImVec2 window_size = ImGui::GetWindowSize();
            const float edge_padding = std::max( profile.frame_padding_x,
                                                 profile.item_spacing_x * 1.5F );
            const float primary_gap = profile.item_spacing_x;
            const float bottom_hint_space = std::max(
                                                profile.row_normal,
                                                ImGui::GetTextLineHeightWithSpacing() * 2.2F );

            const bool scaled_font = profile.text_scale != 1.0F;
            if( scaled_font ) {
                cataimgui::PushGuiFontScaled( profile.text_scale );
            }
            ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, profile.corner_radius );
            ImGui::PushStyleVar( ImGuiStyleVar_FrameBorderSize, 1.0F );
            ImGui::PushStyleVar(
                ImGuiStyleVar_FramePadding,
                ImVec2( profile.frame_padding_x, profile.frame_padding_y ) );
            ImGui::PushStyleVar(
                ImGuiStyleVar_ItemSpacing,
                ImVec2( primary_gap, profile.item_spacing_y ) );

            const float primary_height = std::max(
                                             profile.row_normal,
                                             ImGui::GetTextLineHeight() +
                                             profile.frame_padding_y * 2.0F );
            const float available_width = window_size.x - edge_padding * 2.0F;
            const float primary_width = ( available_width - primary_gap *
                                          ( snapshot.primary_items.size() - 1 ) ) /
                                        snapshot.primary_items.size();
            const float primary_y = window_size.y - bottom_hint_space - primary_height -
                                    profile.item_spacing_y;

            ImDrawList *draw_list = ImGui::GetWindowDrawList();
            const ImVec2 primary_panel_min(
                window_pos.x + edge_padding - profile.frame_padding_y,
                window_pos.y + primary_y - profile.frame_padding_y );
            const ImVec2 primary_panel_max(
                window_pos.x + window_size.x - edge_padding + profile.frame_padding_y,
                window_pos.y + primary_y + primary_height + profile.frame_padding_y );
            draw_list->AddRectFilled( primary_panel_min, primary_panel_max,
                                      IM_COL32( 8, 13, 18, 226 ), profile.corner_radius );
            draw_list->AddRect( primary_panel_min, primary_panel_max,
                                IM_COL32( 74, 111, 122, 180 ),
                                profile.corner_radius, 1.0F );

            std::vector<float> primary_centers;
            primary_centers.reserve( snapshot.primary_items.size() );
            ImGui::SetCursorPos( ImVec2( edge_padding, primary_y ) );
            for( size_t index = 0; index < snapshot.primary_items.size(); ++index ) {
                if( index > 0 ) {
                    ImGui::SameLine( 0.0F, primary_gap );
                }
                const bool selected = static_cast<int>( index ) == snapshot.selected_primary;
                const bool is_quit = static_cast<int>( index ) ==
                                     static_cast<int>( main_menu_opts::QUIT );
                push_button_colors( selected, is_quit );
                const std::string id = snapshot.primary_items[index] + "###main_primary_" +
                                       std::to_string( index );
                if( ImGui::Button( id.c_str(), ImVec2( primary_width, primary_height ) ) ) {
                    const int clicked_index = static_cast<int>( index );
                    if( is_quit ) {
                        close_submenu();
                        actions.push_back( { main_menu_action_type::activate_primary,
                                             clicked_index } );
                    } else {
                        toggle_submenu( clicked_index );
                        actions.push_back( { main_menu_action_type::select_primary,
                                             clicked_index } );
                    }
                }
                primary_centers.push_back( ImGui::GetItemRectMin().x + primary_width * 0.5F );
                ImGui::PopStyleColor( 5 );
            }

            if( !snapshot.secondary_items.empty() && expanded_primary == snapshot.selected_primary &&
                expanded_primary >= 0 && static_cast<size_t>( expanded_primary ) < primary_centers.size() ) {
                draw_secondary_panel( window_pos, window_size, primary_y,
                                      primary_centers[expanded_primary], profile );
            }

            if( expanded_primary >= 0 && ImGui::IsMouseClicked( ImGuiMouseButton_Left ) &&
                !ImGui::IsAnyItemHovered() ) {
                close_submenu();
            }

            ImGui::PopStyleVar( 4 );
            if( scaled_font ) {
                cataimgui::PopGuiFontScaled();
            }
        }

    private:
        main_menu_snapshot snapshot;
        std::deque<main_menu_action> actions;
        int expanded_primary = -1;
        bool has_snapshot = false;

        void close_submenu() {
            expanded_primary = -1;
        }

        void toggle_submenu( const int index ) {
            expanded_primary = expanded_primary == index ? -1 : index;
        }

        static void push_button_colors( const bool selected, const bool danger ) {
            const ImVec4 normal = danger ? ImVec4( 0.24F, 0.09F, 0.09F, 0.92F ) :
                                  selected ? ImVec4( 0.09F, 0.30F, 0.34F, 0.96F ) :
                                  ImVec4( 0.07F, 0.10F, 0.13F, 0.90F );
            const ImVec4 hovered = danger ? ImVec4( 0.48F, 0.14F, 0.12F, 0.98F ) :
                                   ImVec4( 0.12F, 0.40F, 0.44F, 0.98F );
            const ImVec4 active = danger ? ImVec4( 0.62F, 0.18F, 0.15F, 1.00F ) :
                                  ImVec4( 0.16F, 0.50F, 0.54F, 1.00F );
            ImGui::PushStyleColor( ImGuiCol_Button, normal );
            ImGui::PushStyleColor( ImGuiCol_ButtonHovered, hovered );
            ImGui::PushStyleColor( ImGuiCol_ButtonActive, active );
            ImGui::PushStyleColor( ImGuiCol_Border,
                                   selected ? ImVec4( 0.34F, 0.82F, 0.84F, 0.92F ) :
                                   ImVec4( 0.26F, 0.36F, 0.40F, 0.72F ) );
            ImGui::PushStyleColor( ImGuiCol_Text,
                                   selected ? ImVec4( 0.88F, 1.00F, 1.00F, 1.00F ) :
                                   ImVec4( 0.90F, 0.94F, 0.96F, 1.00F ) );
        }

        void draw_secondary_panel( const ImVec2 &window_pos, const ImVec2 &window_size,
                                   const float primary_y, const float anchor_x,
                                   const cata::ui::profile &profile ) {
            const float item_gap = profile.item_spacing_y;
            const float item_height = std::max(
                                          profile.row_compact,
                                          ImGui::GetTextLineHeight() +
                                          profile.frame_padding_y * 2.0F );
            float widest_label = 0.0F;
            for( const std::string &label : snapshot.secondary_items ) {
                widest_label = std::max( widest_label, ImGui::CalcTextSize( label.c_str() ).x );
            }
            const float panel_padding = profile.frame_padding_x;
            const float panel_width_max = std::max(
                                              1.0F,
                                              std::min( profile.width_wide,
                                                  window_size.x -
                                                  panel_padding * 2.0F ) );
            const float panel_width_min = std::min( profile.width_normal,
                                                    panel_width_max );
            const float panel_width = std::clamp(
                                          widest_label + profile.frame_padding_x * 4.0F,
                                          panel_width_min, panel_width_max );
            const float panel_height = panel_padding * 2.0F + item_height *
                                       snapshot.secondary_items.size() + item_gap *
                                       ( snapshot.secondary_items.size() - 1 );
            const float panel_x = std::clamp(
                                      anchor_x - panel_width * 0.5F, panel_padding,
                                      std::max( panel_padding,
                                                window_size.x - panel_width -
                                                panel_padding ) );
            const float panel_y = std::max(
                                      panel_padding,
                                      primary_y - panel_height - profile.item_spacing_y );

            ImDrawList *draw_list = ImGui::GetWindowDrawList();
            const ImVec2 panel_min( window_pos.x + panel_x, window_pos.y + panel_y );
            const ImVec2 panel_max( panel_min.x + panel_width, panel_min.y + panel_height );
            draw_list->AddRectFilled( panel_min, panel_max, IM_COL32( 7, 12, 17, 238 ),
                                      profile.corner_radius );
            draw_list->AddRect( panel_min, panel_max, IM_COL32( 70, 113, 125, 205 ),
                                profile.corner_radius, 1.0F );

            for( size_t index = 0; index < snapshot.secondary_items.size(); ++index ) {
                const float item_y = panel_y + panel_padding + index * ( item_height + item_gap );
                ImGui::SetCursorPos( ImVec2( panel_x + panel_padding, item_y ) );
                const bool selected = static_cast<int>( index ) == snapshot.selected_secondary;
                push_button_colors( selected, false );
                const std::string id = snapshot.secondary_items[index] +
                                       "###main_secondary_" + std::to_string( index );
                if( ImGui::Button( id.c_str(),
                                   ImVec2( panel_width - panel_padding * 2.0F, item_height ) ) ) {
                    close_submenu();
                    actions.push_back( { main_menu_action_type::activate_secondary,
                                         static_cast<int>( index ) } );
                }
                ImGui::PopStyleColor( 5 );
            }
        }
};

} // namespace

#endif // defined(__ANDROID__)
#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_MAIN_MENU_SPLIT_ANDROID_H
