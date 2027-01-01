#include "legacy_frontends/input/input_context_internal.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#if defined(__ANDROID__)
    #include "legacy_frontends/menus/android_native_ui.h"
#endif
#include "core/android_ui_mode.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "imgui/imgui.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/menus/ui_profile.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

using namespace ccb::legacy_frontends::input_detail;

keybindings_ui::keybindings_ui( bool permit_execute_action,
                                input_context *parent ) : cataimgui::window( _( "KEYBINDINGS" ),
#if defined(__ANDROID__)
                                            android_ui_mode::is_new_ui_build() ?
                                            ( ImGuiWindowFlags_NoTitleBar |
                                                    ImGuiWindowFlags_NoCollapse |
                                                    ImGuiWindowFlags_NoResize |
                                                    ImGuiWindowFlags_NoMove |
                                                    ImGuiWindowFlags_NoSavedSettings |
                                                    ImGuiWindowFlags_NoNav ) :
#endif
                                            ImGuiWindowFlags_NoNav
                                                                               )
{
    this->ctxt = parent;

    if( parent->category == "DEFAULTMODE" ) {
        legend.emplace_back( _( "Currently showing keys for the main game." ) );
    } else {
        legend.push_back( string_format( _( "Currently showing keys ONLY for the last opened window: %s!" ),
                                         parent->category ) );
    }

    legend.push_back( colorize( _( "Unbound keys are colored like this." ), unbound_key ) );
    legend.push_back( colorize( _( "Keybinding active only on this screen are colored like this." ),
                                local_key ) );
    legend.push_back( colorize( _( "Keybinding active globally are colored like this." ),
                                global_key ) );
    legend.push_back( colorize( _( "* User customized" ), global_key ) );
    legend.emplace_back(
        _( "Modifier combos such as Ctrl+, Alt+, and Ctrl+Shift+ can be bound directly." ) );
    if( permit_execute_action ) {
        legend.push_back( string_format(
                              _( "Press %c to execute action\n" ),
                              fallback_keys.at( fallback_action::execute ) ) );
    }
    buttons.assign( {
        { "REMOVE", string_format( _( "[<color_yellow>%c</color>] Remove keybinding" ), fallback_keys.at( fallback_action::remove ) ) },
        { "ADD_LOCAL", string_format( _( "[<color_yellow>%c</color>] Add local keybinding" ), fallback_keys.at( fallback_action::add_local ) ) },
        { "ADD_GLOBAL", string_format( _( "[<color_yellow>%c</color>] Add global keybinding" ), fallback_keys.at( fallback_action::add_global ) ) },
        { "RESET", string_format( _( "[<color_yellow>%c</color>] Reset keybinding" ), fallback_keys.at( fallback_action::reset ) ) },
    } );
}

#if defined(__ANDROID__)
std::optional<keybindings_action> keybindings_ui::take_imgui_action()
{
    if( imgui_actions.empty() ) {
        return std::nullopt;
    }
    keybindings_action result = imgui_actions.front();
    imgui_actions.pop_front();
    return result;
}
#endif

cataimgui::bounds keybindings_ui::get_bounds()
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        const cata::ui::profile profile = cata::ui::current_profile();
        return profile.is_touch() ? cataimgui::bounds{ 0.0F, 0.0F, 1.0F, 1.0F } :
               cataimgui::bounds{ -1.0F, -1.0F, profile.page_width, profile.page_height };
    }
#endif
    return { -1.f, -1.f, float( str_width_to_pixels( width ) ),
             float( str_height_to_pixels( TERMY ) )
           };
}

void keybindings_ui::draw_table_row( const std::string &action_id, int i )
{
    ImGui::TableNextRow();
    ImGui::PushID( action_id.c_str() );

    bool overwrite_default = false;
    const action_attributes &attributes = inp_mngr.get_action_attributes(
            action_id, ctxt->category, &overwrite_default );
    bool basic_overwrite_default = false;
    const action_attributes &basic_attributes = inp_mngr.get_action_attributes(
                action_id, ctxt->category, &basic_overwrite_default, true );
    const bool customized_keybinding = overwrite_default != basic_overwrite_default
                                       || attributes.input_events != basic_attributes.input_events;

    ImGui::TableSetColumnIndex( 1 );
    if( customized_keybinding ) {
        ImGui::TextUnformatted( "*" );
    }

    ImGui::TableSetColumnIndex( 2 );
    nc_color col;
    if( attributes.input_events.empty() ) {
        col = i == highlight_row_index ? h_unbound_key : unbound_key;
    } else if( overwrite_default ) {
        col = i == highlight_row_index ? h_local_key : local_key;
    } else {
        col = i == highlight_row_index ? h_global_key : global_key;
    }
    bool is_selected = false;
    bool is_hovered = false;
    cataimgui::draw_colored_text( ctxt->get_action_name( action_id ), col, 0.0f,
                                  status == kb_menu_status::show ? nullptr : &is_selected,
                                  nullptr, &is_hovered );

    ImGui::TableSetColumnIndex( 3 );
    ImGui::Text( "%s", ctxt->get_desc( action_id ).c_str() );

    // Handle column 0 last because ImGui::IsItemVisible() reflects the most recent item.
    ImGui::TableSetColumnIndex( 0 );
    char invlet = ' ';
    if( ImGui::IsItemVisible() ) {
        if( scroll_offset == INT_MAX ) {
            scroll_offset = i;
        }
        if( i >= scroll_offset && size_t( i - scroll_offset ) < hotkeys.size() ) {
            invlet = hotkeys[i - scroll_offset];
        }
    }
    if( ( status == kb_menu_status::add_global && overwrite_default ) ||
        ( status == kb_menu_status::reset && !customized_keybinding ) ) {
        ImGui::TextColored( c_dark_gray, "%c", invlet );
    } else if( status == kb_menu_status::add || status == kb_menu_status::add_global ||
               status == kb_menu_status::remove || status == kb_menu_status::reset ) {
        ImGui::TextColored( c_light_blue, "%c", invlet );
    } else if( status == kb_menu_status::execute ) {
        ImGui::TextColored( c_white, "%c", invlet );
    }
    if( ( is_selected || is_hovered ) && invlet != ' ' ) {
        highlight_row_index = i;
    }
    ImGui::PopID();
}

void keybindings_ui::draw_controls()
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        draw_controls_adaptive();
        return;
    }
#endif
    scroll_offset = INT_MAX;
    size_t legend_idx = 0;
    for( ; legend_idx < 4; legend_idx++ ) {
        cataimgui::draw_colored_text( legend[legend_idx], c_white );
        ImGui::SameLine();
        const std::string button_text_no_color = remove_color_tags( buttons[legend_idx].second );
        ImGui::SetCursorPosX( str_width_to_pixels( width ) - ( get_text_width( button_text_no_color ) +
                              ( ImGui::GetStyle().FramePadding.x * 2 ) + ImGui::GetStyle().ItemSpacing.x ) );
        ImGui::BeginDisabled( status == kb_menu_status::filter );
        action_button( buttons[legend_idx].first, button_text_no_color );
        ImGui::EndDisabled();
    }
    for( ; legend_idx < legend.size(); legend_idx++ ) {
        cataimgui::draw_colored_text( legend[legend_idx], c_white );
    }
    draw_filter( *ctxt, status == kb_menu_status::filter );
    if( last_status != status && status == kb_menu_status::filter ) {
        ImGui::SetKeyboardFocusHere( -1 );
    }
    ImGui::Separator();

    if( last_status != status && status == kb_menu_status::show ) {
        defocus_filter();
        ImGui::SetNextWindowFocus();
    }
    if( ImGui::BeginTable( "KB_KEYS", 4, ImGuiTableFlags_ScrollY ) ) {
        const float one_char_width = ImGui::CalcTextSize( "M" ).x;
        ImGui::TableSetupColumn( "##invlet",
                                 ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoSort,
                                 one_char_width );
        ImGui::TableSetupColumn( "##modified",
                                 ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoSort,
                                 one_char_width );
        ImGui::TableSetupColumn( "Action Name",
                                 ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_NoSort );
        const float keys_col_width = str_width_to_pixels( width ) - str_width_to_pixels(
                                         TERMX >= 100 ? 62 : 52 );
        ImGui::TableSetupColumn( "Assigned Key(s)",
                                 ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoSort,
                                 keys_col_width );
        const float row_height = ImGui::GetTextLineHeightWithSpacing();
        cataimgui::set_scroll( keybinds_scroll );
        ImGuiListClipper clipper;
        clipper.Begin( filtered_registered_actions.size(), row_height );
        while( clipper.Step() ) {
            for( int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++ ) {
                draw_table_row( filtered_registered_actions[i], i );
            }
        }
        ImGui::EndTable();
    }
    last_status = status;
}

#if defined(__ANDROID__)
bool keybindings_ui::handle_imgui_drag( const cata::ui::profile &profile )
{
    if( !profile.allow_swipe ) {
        return false;
    }
    ImGuiIO &io = ImGui::GetIO();
    if( ImGui::IsWindowHovered( ImGuiHoveredFlags_AllowWhenBlockedByActiveItem ) &&
        ImGui::IsMouseClicked( ImGuiMouseButton_Left ) ) {
        imgui_dragging = true;
        imgui_drag_start = io.MousePos;
        imgui_drag_last = io.MousePos;
    }
    if( !imgui_dragging ) {
        return false;
    }
    const ImVec2 distance( io.MousePos.x - imgui_drag_start.x,
                           io.MousePos.y - imgui_drag_start.y );
    const bool moved = std::hypot( distance.x, distance.y ) > profile.frame_padding_x;
    if( ImGui::IsMouseDown( ImGuiMouseButton_Left ) &&
        std::abs( distance.y ) > std::abs( distance.x ) ) {
        const float delta_y = io.MousePos.y - imgui_drag_last.y;
        ImGui::SetScrollY( ImGui::GetScrollY() - delta_y );
    }
    imgui_drag_last = io.MousePos;
    if( ImGui::IsMouseReleased( ImGuiMouseButton_Left ) ) {
        imgui_dragging = false;
    }
    return moved;
}

namespace
{

void draw_adaptive_kb_search_header(
    const cata::ui::profile &profile, const std::string &legend_front,
    const std::string &filter_text, std::deque<keybindings_action> &imgui_actions )
{
    ImGui::TextUnformatted( _( "Keybindings" ) );
    ImGui::SameLine();
    ImGui::TextDisabled( "%s", legend_front.c_str() );
    ImGui::SameLine();
    const std::string search_label = filter_text.empty() ? _( "Search" ) :
                                     string_format( _( "Search: %s" ), filter_text );
    const float clear_width = profile.width_compact;
    const float search_width = std::max(
                                   1.0F,
                                   std::min( profile.width_wide,
                                           ImGui::GetContentRegionAvail().x - clear_width - profile.item_spacing_x ) );
    if( ImGui::Button( search_label.c_str(), ImVec2( search_width, profile.row_compact ) ) ) {
        imgui_actions.push_back( { keybindings_action_type::search } );
    }
    ImGui::SameLine();
    if( filter_text.empty() ) {
        ImGui::BeginDisabled();
    }
    if( ImGui::Button( _( "Clear" ), ImVec2( clear_width, profile.row_compact ) ) ) {
        imgui_actions.push_back( { keybindings_action_type::clear_search } );
    }
    if( filter_text.empty() ) {
        ImGui::EndDisabled();
    }
    ImGui::Separator();
}

void draw_adaptive_kb_footer(
    const cata::ui::profile &profile, bool empty,
    std::deque<keybindings_action> &imgui_actions )
{
    const std::array<std::pair<keybindings_action_type, const char *>, 5> edit_buttons = {{
            { keybindings_action_type::remove, _( "Remove" ) },
            { keybindings_action_type::add_local, _( "Add local" ) },
            { keybindings_action_type::add_global, _( "Add global" ) },
            { keybindings_action_type::reset, _( "Reset" ) },
            { keybindings_action_type::close, _( "Back" ) },
        }
    };
    const float button_width = std::max(
                                   1.0F,
                                   ( ImGui::GetContentRegionAvail().x -
                                     profile.item_spacing_x * ( edit_buttons.size() - 1 ) ) /
                                   edit_buttons.size() );
    for( size_t index = 0; index < edit_buttons.size(); ++index ) {
        if( index > 0 ) {
            ImGui::SameLine();
        }
        const bool disabled = empty && edit_buttons[index].first != keybindings_action_type::close;
        if( disabled ) {
            ImGui::BeginDisabled();
        }
        if( ImGui::Button( edit_buttons[index].second, ImVec2( button_width, profile.row_normal ) ) ) {
            imgui_actions.push_back( { edit_buttons[index].first } );
        }
        if( disabled ) {
            ImGui::EndDisabled();
        }
    }
}

} // namespace

void keybindings_ui::draw_adaptive_table(
    const cata::ui::profile &profile, bool suppress_click )
{
    if( !ImGui::BeginTable( "##adaptive_keybinding_table", 3,
                            ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                            ImGuiTableFlags_SizingStretchProp ) ) {
        return;
    }
    ImGui::TableSetupColumn( "*", ImGuiTableColumnFlags_WidthFixed, profile.minimum_target );
    ImGui::TableSetupColumn( _( "Action Name" ), ImGuiTableColumnFlags_WidthStretch, 0.56F );
    ImGui::TableSetupColumn( _( "Assigned Key(s)" ), ImGuiTableColumnFlags_WidthStretch, 0.44F );
    ImGui::TableHeadersRow();
    cataimgui::set_scroll( keybinds_scroll );
    for( size_t index = 0; index < filtered_registered_actions.size(); ++index ) {
        const std::string &action_id = filtered_registered_actions[index];
        bool overwrite_default = false;
        const action_attributes &attributes = inp_mngr.get_action_attributes(
                action_id, ctxt->category, &overwrite_default );
        bool basic_overwrite_default = false;
        const action_attributes &basic_attributes = inp_mngr.get_action_attributes(
                    action_id, ctxt->category, &basic_overwrite_default, true );
        const bool customized = overwrite_default != basic_overwrite_default ||
                                attributes.input_events != basic_attributes.input_events;
        const bool selected = static_cast<int>( index ) == imgui_selected_row;
        ImGui::PushID( action_id.c_str() );
        ImGui::TableNextRow( ImGuiTableRowFlags_None, profile.row_normal );
        ImGui::TableSetColumnIndex( 0 );
        ImGui::TextUnformatted( customized ? "*" : "" );
        ImGui::TableSetColumnIndex( 1 );
        if( ImGui::Selectable( ctxt->get_action_name( action_id ).c_str(), selected,
                               ImGuiSelectableFlags_None, ImVec2( 0.0F, profile.row_compact ) ) &&
            !suppress_click ) {
            imgui_selected_row = static_cast<int>( index );
        }
        ImGui::TableSetColumnIndex( 2 );
        ImGui::TextWrapped( "%s", ctxt->get_desc( action_id ).c_str() );
        ImGui::PopID();
    }
    ImGui::EndTable();
}

void keybindings_ui::draw_controls_adaptive()
{
    const ImVec2 window_pos = ImGui::GetWindowPos();
    const ImVec2 window_size = ImGui::GetWindowSize();
    const cata::ui::profile profile = cata::ui::current_profile();
    const float edge_padding = std::max( profile.frame_padding_x, profile.item_spacing_x * 1.5F );
    const float footer_height = profile.row_wide;
    ImGui::GetWindowDrawList()->AddRectFilled(
        window_pos, ImVec2( window_pos.x + window_size.x, window_pos.y + window_size.y ),
        IM_COL32( 6, 9, 12, 255 ) );
    const bool scaled_font = profile.text_scale != 1.0F;
    if( scaled_font ) {
        cataimgui::PushGuiFontScaled( profile.text_scale );
    }
    ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, profile.corner_radius );
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( profile.frame_padding_x,
                         profile.frame_padding_y ) );
    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, ImVec2( profile.item_spacing_x,
                         profile.item_spacing_y ) );
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( edge_padding,
                         profile.frame_padding_y * 1.5F ) );
    ImGui::PushStyleColor( ImGuiCol_ChildBg, ImVec4( 0.035F, 0.050F, 0.062F, 1.0F ) );
    ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 0.22F, 0.36F, 0.40F, 0.78F ) );
    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.065F, 0.085F, 0.105F, 1.0F ) );
    ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.10F, 0.28F, 0.31F, 1.0F ) );
    ImGui::PushStyleColor( ImGuiCol_ButtonActive, ImVec4( 0.13F, 0.39F, 0.42F, 1.0F ) );
    ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.90F, 0.94F, 0.95F, 1.0F ) );

    draw_adaptive_kb_search_header( profile, legend.front(), get_filter(), imgui_actions );
    scroll_offset = 0;
    imgui_selected_row = filtered_registered_actions.empty() ? 0 :
                         std::clamp( imgui_selected_row, 0,
                                     static_cast<int>( filtered_registered_actions.size() ) - 1 );
    if( ImGui::BeginChild( "##adaptive_keybinding_rows", ImVec2( 0.0F, -footer_height ),
                           ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar ) ) {
        const bool suppress_click = handle_imgui_drag( profile );
        draw_adaptive_table( profile, suppress_click );
    }
    ImGui::EndChild();
    ImGui::Separator();
    draw_adaptive_kb_footer( profile, filtered_registered_actions.empty(), imgui_actions );

    ImGui::PopStyleColor( 6 );
    ImGui::PopStyleVar( 4 );
    if( scaled_font ) {
        cataimgui::PopGuiFontScaled();
    }
    last_status = status;
}
#endif

void keybindings_ui::init()
{
    width = TERMX >= 100 ? 100 : 80;
}
