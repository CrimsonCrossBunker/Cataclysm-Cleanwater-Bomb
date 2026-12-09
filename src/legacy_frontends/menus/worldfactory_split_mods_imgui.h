#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_WORLDFACTORY_SPLIT_MODS_IMGUI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_WORLDFACTORY_SPLIT_MODS_IMGUI_H

#if defined(__ANDROID__)

#include <array>
#include <deque>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/translations.h"
#include "imgui/imgui.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/menus/ui_profile.h"

namespace ccb::legacy_frontends::menus::worldfactory_detail
{

struct adaptive_mod_entry_snapshot {
    std::string name;
    std::string category;
    bool active = false;
    bool warning = false;
    bool can_move_up = false;
    bool can_move_down = false;
};

struct adaptive_mod_snapshot {
    std::string title;
    std::vector<std::string> categories;
    std::vector<adaptive_mod_entry_snapshot> available;
    std::vector<adaptive_mod_entry_snapshot> active;
    std::string filter;
    std::string description;
    int selected_category = 0;
    int selected_available = -1;
    int selected_active = -1;
    bool active_pane = false;
    bool read_only = false;
    bool with_tabs = false;
};

enum class adaptive_mod_action_type : int {
    select_category,
    select_available,
    select_active,
    add,
    remove,
    move_up,
    move_down,
    filter,
    save_default,
    previous_tab,
    next_tab,
    close,
};

struct adaptive_mod_action {
    adaptive_mod_action_type type;
    int index = 0;
};

class adaptive_mod_imgui : public cataimgui::window
{
    public:
        adaptive_mod_imgui() : cataimgui::window(
                "Adaptive world mods",
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings ) {}

        void set_snapshot( adaptive_mod_snapshot next ) {
            snapshot_ = std::move( next );
        }

        std::optional<adaptive_mod_action> take_action() {
            if( actions_.empty() ) {
                return std::nullopt;
            }
            adaptive_mod_action result = actions_.front();
            actions_.pop_front();
            return result;
        }

    protected:
        cataimgui::bounds get_bounds() override {
            const cata::ui::profile profile = cata::ui::current_profile();
            return profile.is_touch() ? cataimgui::bounds{ 0.0F, 0.0F, 1.0F, 1.0F } :
                   cataimgui::bounds{ -1.0F, -1.0F, profile.page_width, profile.page_height };
        }

        void draw_controls() override {
            const ImVec2 window_pos = ImGui::GetWindowPos();
            const ImVec2 window_size = ImGui::GetWindowSize();
            const cata::ui::profile profile = cata::ui::current_profile();
            const float edge_padding = std::max( profile.frame_padding_x,
                                                 profile.item_spacing_x * 1.5F );
            const float footer_height = snapshot_.read_only || !snapshot_.with_tabs ?
                                        profile.row_wide :
                                        profile.row_normal * 2.0F +
                                        profile.item_spacing_y + profile.frame_padding_y;
            const bool scaled_font = profile.text_scale != 1.0F;
            const float panel_width = std::max( 1.0F,
                                                window_size.x - edge_padding * 2.0F );
            const float panel_height = std::max( 1.0F,
                                                 window_size.y - edge_padding * 2.0F );

            ImGui::GetWindowDrawList()->AddRectFilled(
                window_pos, ImVec2( window_pos.x + window_size.x, window_pos.y + window_size.y ),
                IM_COL32( 6, 9, 12, 255 ) );
            if( scaled_font ) {
                cataimgui::PushGuiFontScaled( profile.text_scale );
            }
            ImGui::PushStyleVar( ImGuiStyleVar_ChildRounding, profile.corner_radius );
            ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, profile.corner_radius );
            ImGui::PushStyleVar( ImGuiStyleVar_FrameBorderSize, 1.0F );
            ImGui::PushStyleVar(
                ImGuiStyleVar_FramePadding,
                ImVec2( profile.frame_padding_x, profile.frame_padding_y ) );
            ImGui::PushStyleVar(
                ImGuiStyleVar_ItemSpacing,
                ImVec2( profile.item_spacing_x, profile.item_spacing_y ) );
            ImGui::PushStyleVar(
                ImGuiStyleVar_WindowPadding,
                ImVec2( edge_padding, profile.frame_padding_y * 1.5F ) );
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ImVec4( 0.035F, 0.050F, 0.062F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 0.22F, 0.36F, 0.40F, 0.78F ) );
            ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.065F, 0.085F, 0.105F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.10F, 0.28F, 0.31F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_ButtonActive, ImVec4( 0.13F, 0.39F, 0.42F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.90F, 0.94F, 0.95F, 1.0F ) );

            ImGui::SetCursorPos( ImVec2( ( window_size.x - panel_width ) * 0.5F,
                                         ( window_size.y - panel_height ) * 0.5F ) );
            if( ImGui::BeginChild( "##adaptive_mod_panel", ImVec2( panel_width, panel_height ),
                                   ImGuiChildFlags_Borders ) ) {
                ImGui::TextUnformatted( snapshot_.title.c_str() );
                if( !snapshot_.read_only ) {
                    ImGui::SameLine();
                    draw_filter( profile );
                }
                ImGui::Separator();
                if( !snapshot_.read_only ) {
                    draw_categories( profile );
                    ImGui::Separator();
                }

                const float body_height = std::max(
                                              1.0F,
                                              ImGui::GetContentRegionAvail().y -
                                              footer_height - profile.item_spacing_y );
                draw_lists( body_height, profile );
                ImGui::Separator();
                draw_footer( profile );
            }
            ImGui::EndChild();

            ImGui::PopStyleColor( 6 );
            ImGui::PopStyleVar( 6 );
            if( scaled_font ) {
                cataimgui::PopGuiFontScaled();
            }
        }

    private:
        adaptive_mod_snapshot snapshot_;
        std::deque<adaptive_mod_action> actions_;
        bool dragging_ = false;
        int dragging_pane_ = -1;
        ImVec2 drag_start_;

        void draw_categories( const cata::ui::profile &profile ) {
            if( ImGui::BeginChild(
                    "##adaptive_mod_categories",
                    ImVec2( 0.0F, profile.row_compact + profile.item_spacing_y ),
                    ImGuiChildFlags_None,
                    ImGuiWindowFlags_HorizontalScrollbar |
                    ImGuiWindowFlags_NoScrollWithMouse ) ) {
                for( size_t index = 0; index < snapshot_.categories.size(); ++index ) {
                    if( index > 0 ) {
                        ImGui::SameLine();
                    }
                    const bool selected = static_cast<int>( index ) == snapshot_.selected_category;
                    if( selected ) {
                        ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.08F, 0.30F, 0.34F, 1.0F ) );
                        ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 0.32F, 0.72F, 0.75F, 1.0F ) );
                    }
                    const std::string label = snapshot_.categories[index] +
                                              "###adaptive_mod_category_" + std::to_string( index );
                    const float width =
                        ImGui::CalcTextSize( snapshot_.categories[index].c_str() ).x +
                        profile.frame_padding_x * 2.0F;
                    if( ImGui::Button(
                            label.c_str(), ImVec2( width, profile.row_compact ) ) &&
                        !selected ) {
                        actions_.push_back( { adaptive_mod_action_type::select_category,
                                              static_cast<int>( index ) } );
                    }
                    if( selected ) {
                        ImGui::PopStyleColor( 2 );
                    }
                }
                if( profile.allow_swipe &&
                    ImGui::IsWindowHovered( ImGuiHoveredFlags_AllowWhenBlockedByActiveItem ) &&
                    ImGui::IsMouseDragging( ImGuiMouseButton_Left ) ) {
                    ImGui::SetScrollX( ImGui::GetScrollX() - ImGui::GetIO().MouseDelta.x );
                }
            }
            ImGui::EndChild();
        }

        void draw_filter( const cata::ui::profile &profile ) {
            if( ImGui::Button(
                    _( "Filter" ),
                    ImVec2( profile.width_compact, profile.row_compact ) ) ) {
                actions_.push_back( { adaptive_mod_action_type::filter, 0 } );
            }
            ImGui::SameLine();
            const std::string value = snapshot_.filter.empty() ? _( "All mods" ) : snapshot_.filter;
            ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.06F, 0.17F, 0.17F, 1.0F ) );
            ImGui::Button( value.c_str(),
                           ImVec2( profile.width_normal, profile.row_compact ) );
            ImGui::PopStyleColor();
        }

        void draw_lists( const float height, const cata::ui::profile &profile ) {
            const float gap = profile.item_spacing_x;
            const float available_width = ImGui::GetContentRegionAvail().x;
            const float details_upper = std::max(
                                            1.0F,
                                            std::min( profile.width_wide,
                                                available_width -
                                                profile.width_compact * 2.0F -
                                                gap * 2.0F ) );
            const float details_lower = std::min( profile.width_normal, details_upper );
            const float details_width = std::clamp(
                                            available_width * 0.27F,
                                            details_lower, details_upper );
            const float lists_width = std::max( 1.0F,
                                                available_width - details_width - gap );
            const float first_list_width = snapshot_.read_only ? lists_width : lists_width * 0.56F;
            if( ImGui::BeginChild( "##adaptive_mod_available", ImVec2( first_list_width, height ),
                                   ImGuiChildFlags_Borders,
                                   ImGuiWindowFlags_AlwaysVerticalScrollbar ) ) {
                ImGui::TextUnformatted( snapshot_.read_only ? _( "Load order" ) : _( "Available mods" ) );
                ImGui::Separator();
                const bool suppress_click = handle_vertical_drag( 0, profile );
                if( snapshot_.read_only ) {
                    draw_entries( snapshot_.active, snapshot_.selected_active, true,
                                  suppress_click, profile );
                } else {
                    draw_entries( snapshot_.available, snapshot_.selected_available, false,
                                  suppress_click, profile );
                }
            }
            ImGui::EndChild();
            if( !snapshot_.read_only ) {
                ImGui::SameLine( 0.0F, gap );
                if( ImGui::BeginChild( "##adaptive_mod_active",
                                       ImVec2( std::max( 1.0F,
                                               lists_width - first_list_width - gap ), height ),
                                       ImGuiChildFlags_Borders,
                                       ImGuiWindowFlags_AlwaysVerticalScrollbar ) ) {
                    ImGui::TextUnformatted( _( "Mod load order" ) );
                    ImGui::Separator();
                    const bool suppress_click = handle_vertical_drag( 1, profile );
                    draw_entries( snapshot_.active, snapshot_.selected_active, true,
                                  suppress_click, profile );
                }
                ImGui::EndChild();
            }
            ImGui::SameLine( 0.0F, gap );
            draw_description( details_width, height );
        }

        void draw_description( const float width, const float height ) {
            if( ImGui::BeginChild( "##adaptive_mod_description", ImVec2( width, height ),
                                   ImGuiChildFlags_Borders,
                                   ImGuiWindowFlags_AlwaysVerticalScrollbar ) ) {
                ImGui::TextUnformatted( _( "Details" ) );
                ImGui::Separator();
                const adaptive_mod_entry_snapshot *selected = nullptr;
                if( snapshot_.active_pane && snapshot_.selected_active >= 0 ) {
                    selected = &snapshot_.active[snapshot_.selected_active];
                } else if( !snapshot_.read_only && snapshot_.selected_available >= 0 ) {
                    selected = &snapshot_.available[snapshot_.selected_available];
                } else if( snapshot_.read_only && snapshot_.selected_active >= 0 ) {
                    selected = &snapshot_.active[snapshot_.selected_active];
                }
                if( selected ) {
                    ImGui::TextWrapped( "%s", selected->name.c_str() );
                    if( !selected->category.empty() ) {
                        ImGui::TextColored( ImVec4( 0.50F, 0.78F, 0.80F, 1.0F ), "%s",
                                            selected->category.c_str() );
                    }
                    ImGui::Separator();
                }
                if( snapshot_.description.empty() ) {
                    ImGui::TextWrapped( "%s", _( "Select a mod to view its details." ) );
                } else {
                    ImGui::TextWrapped( "%s", snapshot_.description.c_str() );
                }
            }
            ImGui::EndChild();
        }

        bool handle_vertical_drag( const int pane, const cata::ui::profile &profile ) {
            if( !profile.allow_swipe ) {
                return false;
            }
            ImGuiIO &io = ImGui::GetIO();
            if( ImGui::IsWindowHovered( ImGuiHoveredFlags_AllowWhenBlockedByActiveItem ) &&
                ImGui::IsMouseClicked( ImGuiMouseButton_Left ) ) {
                dragging_ = true;
                dragging_pane_ = pane;
                drag_start_ = io.MousePos;
            }
            if( !dragging_ || dragging_pane_ != pane ) {
                return false;
            }
            const ImVec2 distance( io.MousePos.x - drag_start_.x, io.MousePos.y - drag_start_.y );
            const bool moved = std::hypot( distance.x, distance.y ) >
                               profile.frame_padding_x;
            if( ImGui::IsMouseDown( ImGuiMouseButton_Left ) &&
                std::abs( distance.y ) > std::abs( distance.x ) ) {
                ImGui::SetScrollY( ImGui::GetScrollY() - io.MouseDelta.y );
            }
            if( ImGui::IsMouseReleased( ImGuiMouseButton_Left ) ) {
                dragging_ = false;
                dragging_pane_ = -1;
            }
            return moved;
        }

        void draw_entries( const std::vector<adaptive_mod_entry_snapshot> &entries,
                           const int selected_index, const bool active_list,
                           const bool suppress_click, const cata::ui::profile &profile ) {
            if( entries.empty() ) {
                ImGui::TextWrapped( "%s", active_list ? _( "No active mods." ) : _( "No matching mods." ) );
                return;
            }
            for( size_t index = 0; index < entries.size(); ++index ) {
                const adaptive_mod_entry_snapshot &entry = entries[index];
                ImGui::PushID( static_cast<int>( index ) );
                const bool selected = selected_index == static_cast<int>( index );
                if( selected ) {
                    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.08F, 0.30F, 0.34F, 1.0F ) );
                    ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 0.32F, 0.72F, 0.75F, 1.0F ) );
                } else if( entry.warning ) {
                    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.26F, 0.09F, 0.07F, 1.0F ) );
                    ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 0.62F, 0.25F, 0.17F, 0.9F ) );
                }
                std::string label;
                if( entry.active && !active_list ) {
                    label += "✓ ";
                }
                if( entry.warning ) {
                    label += "⚠ ";
                }
                label += entry.name;
                label += "###adaptive_mod_entry";
                if( ImGui::Button(
                        label.c_str(), ImVec2( -1.0F, profile.row_compact ) ) &&
                    !suppress_click ) {
                    actions_.push_back( { active_list ? adaptive_mod_action_type::select_active :
                                          adaptive_mod_action_type::select_available,
                                          static_cast<int>( index ) } );
                }
                if( selected || entry.warning ) {
                    ImGui::PopStyleColor( 2 );
                }
                ImGui::PopID();
            }
        }

        void draw_footer( const cata::ui::profile &profile ) {
            if( snapshot_.read_only ) {
                draw_single_back_button( profile );
                return;
            }
            const float gap = profile.item_spacing_x;
            const float available = ImGui::GetContentRegionAvail().x;
            const std::array<std::pair<adaptive_mod_action_type, const char *>, 6> edit_buttons = {{
                    { adaptive_mod_action_type::add, _( "Add" ) },
                    { adaptive_mod_action_type::remove, _( "Remove" ) },
                    { adaptive_mod_action_type::move_up, _( "Move up" ) },
                    { adaptive_mod_action_type::move_down, _( "Move down" ) },
                    { adaptive_mod_action_type::save_default, _( "Save default" ) },
                    { adaptive_mod_action_type::close, _( "Back" ) },
                }
            };
            const size_t edit_count = snapshot_.with_tabs ? edit_buttons.size() - 1 :
                                      edit_buttons.size();
            const float width = std::max(
                                    1.0F,
                                    std::min( profile.width_normal,
                                              ( available - gap * ( edit_count - 1 ) ) /
                                              edit_count ) );
            const float row_width = width * edit_count + gap * ( edit_count - 1 );
            ImGui::SetCursorPosX( ImGui::GetCursorPosX() +
                                  std::max( 0.0F, ( available - row_width ) * 0.5F ) );
            for( size_t index = 0; index < edit_count; ++index ) {
                if( index > 0 ) {
                    ImGui::SameLine( 0.0F, gap );
                }
                bool enabled = true;
                switch( edit_buttons[index].first ) {
                    case adaptive_mod_action_type::add:
                        enabled = snapshot_.selected_available >= 0;
                        break;
                    case adaptive_mod_action_type::remove:
                        enabled = snapshot_.selected_active >= 0;
                        break;
                    case adaptive_mod_action_type::move_up:
                        enabled = snapshot_.selected_active >= 0 &&
                                  snapshot_.active[snapshot_.selected_active].can_move_up;
                        break;
                    case adaptive_mod_action_type::move_down:
                        enabled = snapshot_.selected_active >= 0 &&
                                  snapshot_.active[snapshot_.selected_active].can_move_down;
                        break;
                    default:
                        break;
                }
                if( edit_buttons[index].first == adaptive_mod_action_type::close ) {
                    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.28F, 0.08F, 0.08F, 1.0F ) );
                }
                if( !enabled ) {
                    ImGui::BeginDisabled();
                }
                if( ImGui::Button(
                        edit_buttons[index].second,
                        ImVec2( width, profile.row_compact ) ) && enabled ) {
                    actions_.push_back( { edit_buttons[index].first, 0 } );
                }
                if( !enabled ) {
                    ImGui::EndDisabled();
                }
                if( edit_buttons[index].first == adaptive_mod_action_type::close ) {
                    ImGui::PopStyleColor();
                }
            }
            if( !snapshot_.with_tabs ) {
                return;
            }
            const float nav_width = std::max(
                                        1.0F,
                                        std::min( profile.width_normal,
                                                  ( available - gap * 2.0F ) / 3.0F ) );
            const float nav_row_width = nav_width * 3.0F + gap * 2.0F;
            const std::array<std::pair<adaptive_mod_action_type, const char *>, 3> nav_buttons = {{
                    { adaptive_mod_action_type::close, _( "Cancel" ) },
                    { adaptive_mod_action_type::previous_tab, _( "Previous" ) },
                    { adaptive_mod_action_type::next_tab, _( "Next" ) },
                }
            };
            ImGui::SetCursorPosX( ImGui::GetCursorPosX() +
                                  std::max( 0.0F, ( available - nav_row_width ) * 0.5F ) );
            for( size_t index = 0; index < nav_buttons.size(); ++index ) {
                if( index > 0 ) {
                    ImGui::SameLine( 0.0F, gap );
                }
                if( nav_buttons[index].first == adaptive_mod_action_type::close ) {
                    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.28F, 0.08F, 0.08F, 1.0F ) );
                }
                if( ImGui::Button(
                        nav_buttons[index].second,
                        ImVec2( nav_width, profile.row_compact ) ) ) {
                    actions_.push_back( { nav_buttons[index].first, 0 } );
                }
                if( nav_buttons[index].first == adaptive_mod_action_type::close ) {
                    ImGui::PopStyleColor();
                }
            }
        }

        void draw_single_back_button( const cata::ui::profile &profile ) {
            const float available = ImGui::GetContentRegionAvail().x;
            const float width = std::max(
                                    1.0F, std::min( profile.width_normal, available ) );
            ImGui::SetCursorPosX( ImGui::GetCursorPosX() +
                                  std::max( 0.0F, ( available - width ) * 0.5F ) );
            if( ImGui::Button( _( "Back" ),
                               ImVec2( width, profile.row_compact ) ) ) {
                actions_.push_back( { adaptive_mod_action_type::close, 0 } );
            }
        }
};

} // namespace ccb::legacy_frontends::menus::worldfactory_detail

#endif // defined(__ANDROID__)
#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_WORLDFACTORY_SPLIT_MODS_IMGUI_H
