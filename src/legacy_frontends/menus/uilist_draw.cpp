#include "legacy_frontends/menus/uilist.h"

#include <algorithm>
#include <string>

#include "domains/systems/cached_options.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/menus/uilist_layout.h"
#include "imgui/imgui_internal.h"

#if defined(TILES) && !defined(__ANDROID__)
    #include "legacy_frontends/sdl/sdl_wrappers.h"
#endif

void uilist_impl::draw_controls()
{
#if defined(TILES)
    hide_if_hidden();
    using cata::options::mouse;
    bool cursor_shown = IsCursorVisible();
    if( mouse.hidekb && !cursor_shown ) {
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouse;
    } else {
        ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    }
#endif
    if( !parent.text.empty() ) {
        cataimgui::draw_colored_text( parent.text, std::max( 0.0F, ImGui::GetContentRegionAvail().x ) );
        ImGui::Separator();
    }

    if( !parent.categories.empty() ) {
        if( ImGui::BeginTabBar( "##categories",
                                ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_NoCloseWithMiddleMouseButton ) ) {
            for( size_t i = 0; i < parent.categories.size(); i++ ) {
                auto cat = parent.categories[ i ];
                bool selected = i == parent.switch_to_category;
                ImGuiTabItemFlags_ flags = ImGuiTabItemFlags_None;
                if( selected ) {
                    flags = ImGuiTabItemFlags_SetSelected;
                    parent.switch_to_category = -1;
                }
                if( ImGui::BeginTabItem( cat.second.c_str(), nullptr, flags ) ) {
                    if( parent.current_category != i ) {
                        parent.current_category = i;
                        parent.filterlist();
                    }
                    ImGui::EndTabItem();
                }
            }
            ImGui::EndTabBar();
        }
    }

    ImVec2 menu_size = parent.calculated_menu_size;
    if( parent.force_desired_bounds && parent.desired_bounds.has_value() ) {
        menu_size = uilist_menu_size_for_available_region( ImGui::GetContentRegionAvail(),
                    parent.extra_space_left, parent.extra_space_right );
    }

    draw_menu_entries( menu_size );

    if( parent.desc_enabled ) {
        ImGui::Separator();
        std::string description;
        if( !parent.footer_text.empty() ) {
            description = parent.footer_text;
        } else if( parent.previewing >= 0 &&
                   static_cast<size_t>( parent.previewing ) < parent.entries.size() ) {
            description = parent.entries[parent.previewing].desc;
        }
        cataimgui::draw_colored_text( description, std::max( 0.0F, ImGui::GetContentRegionAvail().x ) );
    }
}

void uilist_impl::draw_menu_entries( const ImVec2 &menu_size )
{
    ImVec2 list_size = menu_size;
    const auto draw_entries = [&]() {
        const float entry_height = uilist_entry_height();
        ImGuiStyle &style = ImGui::GetStyle();
        if( !ImGui::BeginChild( "scroll", list_size, ImGuiChildFlags_None,
                                ImGuiWindowFlags_NoNavInputs ) ) {
            ImGui::EndChild();
            return;
        }
        if( ImGui::BeginTable( "menu items", 3, ImGuiTableFlags_SizingFixedFit ) ) {
            ImGui::TableSetupColumn( "hotkey", ImGuiTableColumnFlags_WidthFixed,
                                     parent.calculated_hotkey_width );
            ImGui::TableSetupColumn( "primary", ImGuiTableColumnFlags_WidthFixed,
                                     parent.calculated_label_width );
            ImGui::TableSetupColumn( "secondary", ImGuiTableColumnFlags_WidthFixed,
                                     parent.calculated_secondary_width );

            ImGuiListClipper clipper;
            clipper.Begin( parent.fentries.size(), entry_height );
            clipper.IncludeItemsByIndex( parent.fselected, parent.fselected + 1 );
            while( clipper.Step() ) {
                // It would be natural to make the entries into buttons, or
                // combos, or other pre-built ui elements. For now I am mostly
                // going to copy the style of the original textual ui elements.
                for( int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++ ) {
                    draw_menu_row( i, entry_height, style );
                }
            }
            ImGui::EndTable();
        }
        ImGui::EndChild();
    };
    // An invisible table with three columns. Used to create a sidebar effect.
    // Ideally we would use a layout engine for this, but ImGui does not natively support any.
    // TODO: Investigate using Stack Layout (https://github.com/thedmd/imgui/tree/feature/layout-external)
    // Center column is for the menu, left and right are usually invisible. Caller may use
    // left/right column to add additional content to the
    // window. There should only ever be one row.
    if( ImGui::BeginTable( "table", 3,
                           ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoPadInnerX | ImGuiTableFlags_NoPadOuterX |
                           ImGuiTableFlags_Hideable ) ) {
        ImGui::TableSetupColumn( "left", ImGuiTableColumnFlags_WidthFixed, parent.extra_space_left );
        ImGui::TableSetupColumn( "menu", ImGuiTableColumnFlags_WidthFixed, menu_size.x );
        ImGui::TableSetupColumn( "right", ImGuiTableColumnFlags_WidthFixed, parent.extra_space_right );

        ImGui::TableSetColumnEnabled( 0, parent.extra_space_left < 1.0f ? false : true );
        ImGui::TableSetColumnEnabled( 2, parent.extra_space_right < 1.0f ? false : true );

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex( 1 );

        {
            // The available region here already excludes the header and cell top padding.
            // Leave room below the child for the outer table and the description footer.
            const ImVec2 available = ImGui::GetContentRegionAvail();
            const float footer_height = uilist_description_size( parent, available.x ).y;
            const float footer_spacing = footer_height > 0.0F ? ImGui::GetStyle().ItemSpacing.y : 0.0F;
            const float remaining = std::max( 1.0F, available.y - footer_height -
                                              ImGui::GetStyle().CellPadding.y - footer_spacing );
            list_size.y = parent.force_desired_bounds ? remaining : std::min( list_size.y, remaining );
        }

        draw_entries();

        if( parent.callback != nullptr ) {
            parent.callback->refresh( &parent );
        }
        ImGui::EndTable();
    }

}

void uilist_impl::draw_menu_row( const int index, const float entry_height, ImGuiStyle &style )
{
    auto entry = parent.entries[parent.fentries[index]];
    bool is_selected = index == parent.fselected;
    ImGui::PushID( index );
    ImGui::TableNextRow( ImGuiTableRowFlags_None, entry_height );
    ImGui::TableSetColumnIndex( 0 );

    if( is_selected && parent.need_to_scroll ) {
        // this is the selected row, and the user just changed the selection; scroll it into view
        ImGui::SetScrollHereY();
        parent.need_to_scroll = false;
    }
    ImGuiSelectableFlags flags = ImGuiSelectableFlags_SpanAllColumns |
                                 ImGuiSelectableFlags_AllowOverlap;
    if( !entry.enabled ) {
        flags |= ImGuiSelectableFlags_Disabled;
    }
    if( ImGui::Selectable( "##s", is_selected, flags ) ) {
        parent.fselected = index;
        parent.selected = parent.previewing = parent.fentries[parent.fselected];
        // We are going to return now that the user clicked on something, so scrolling seems
        // unnecessary. However, the debug spawn item function reuses the same menu to let the
        // user spawn multiple items and it’s weird if the correct item isn’t scrolled into view
        // the next time around.
        parent.need_to_scroll = true;
        is_selected = parent.clicked = true;
    }
    bool is_hovered = ImGui::IsItemHovered( ImGuiHoveredFlags_NoNavOverride |
                                            ( parent.hilight_disabled ? ImGuiHoveredFlags_AllowWhenDisabled : ImGuiHoveredFlags_None ) );
    bool mouse_moved = ImGui::GetCurrentContext()->HoveredId !=
                       ImGui::GetCurrentContext()->HoveredIdPreviousFrame;
    if( is_hovered && mouse_moved ) {
        // this row is hovered and the hover state just changed, show context for it
        parent.previewing = parent.fentries[index];
    }

    // Force the spacing to be set to the padding value.
    ImGui::SameLine( 0, style.CellPadding.x );
    if( entry.hotkey.has_value() ) {
        cataimgui::draw_colored_text( entry.hotkey.value().short_description(),
                                      is_selected ? parent.hilight_color : parent.hotkey_color );
    }

    std::string &str1 = entry.txt;
    std::string &str2 = entry.ctxt;
    nc_color color = entry.enabled || entry.force_color ? entry.text_color : parent.disabled_color;
    if( is_selected || is_hovered ) {
        str1 = entry._txt_nocolor();
        str2 = entry._ctxt_nocolor();
        color = parent.hilight_color;
    }

    ImGui::TableSetColumnIndex( 1 );
    cataimgui::draw_colored_text( str1, color );

    ImGui::TableSetColumnIndex( 2 );
    // Right-align text.
    ImVec2 curPos = ImGui::GetCursorScreenPos();
    // Remove the edge padding so that the last pixel just touches the border.
    ImGui::SetCursorScreenPos( ImVec2( ImMax( 0.0f, curPos.x + style.CellPadding.x ), curPos.y ) );
    cataimgui::draw_colored_text( str2, color );

    ImGui::PopID();
}
