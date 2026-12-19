#include "legacy_frontends/menus/uilist.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/output_text.h"
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include "legacy_frontends/input/input_context.h"

namespace
{

ImVec2 calc_size( std::string_view line )
{
    return ImGui::CalcTextSize( remove_color_tags( line ).c_str() );
}

ImVec2 calc_wrapped_size( std::string_view text, const float max_width )
{
    const std::string cleaned = remove_color_tags( text );
    const ImVec2 raw = ImGui::CalcTextSize( cleaned.c_str() );
    if( max_width <= 0.0F || raw.x <= max_width ) {
        return raw;
    }
    const int chars_per_line = uilist_wrap_chars_per_line(
                                   max_width, ImGui::CalcTextSize( " " ).x );
    const std::vector<std::string> lines = foldstring( cleaned, chars_per_line );
    if( lines.empty() ) {
        return ImVec2( 0.0F, 0.0F );
    }
    float max_line_width = 0.0F;
    for( const std::string &line : lines ) {
        max_line_width = std::max( max_line_width, ImGui::CalcTextSize( line.c_str() ).x );
    }
    return ImVec2( std::min( max_line_width, max_width ),
                   lines.size() * ImGui::GetTextLineHeight() );
}

ImVec2 calc_section_size( std::string_view text, const float max_width,
                          const float item_spacing_y, const float item_double_spacing_y )
{
    if( text.empty() ) {
        return ImVec2();
    }
    ImVec2 size = calc_wrapped_size( text, max_width );
    const float line_height = ImGui::GetTextLineHeight();
    const float expected_num_lines = line_height > 0.0F ? size.y / line_height : 0.0F;
    size.y += ( item_spacing_y * expected_num_lines ) + item_double_spacing_y;
    return size;
}

float effective_content_max_width( const std::optional<cataimgui::bounds> &desired_bounds,
                                   const float extra_space_left, const float extra_space_right,
                                   const float window_padding_x, const float window_border )
{
    float max_width = uilist_max_content_width(
                          ImGui::GetMainViewport()->Size.x,
                          extra_space_left, extra_space_right,
                          window_padding_x, window_border );
    if( desired_bounds.has_value() && desired_bounds->w > 0.0F ) {
        const float desired_width = std::max(
                                        0.0F, desired_bounds->w - extra_space_left -
                                        extra_space_right - window_padding_x - window_border );
        max_width = max_width > 0.0F ? std::min( max_width, desired_width ) : desired_width;
    }
    return max_width;
}

void assign_entry_hotkeys( std::vector<uilist_entry> &entries,
                           std::map<input_event, int, std::function<bool( const input_event &, const input_event & )>>
                           &keymap,
                           const nc_color text_color,
                           input_context &ctxt )
{
    std::vector<int> autoassign;
    for( size_t i = 0; i < entries.size(); i++ ) {
        uilist_entry &entry = entries[i];
        if( entry.enabled ) {
            if( !entry.hotkey.has_value() ) {
                autoassign.emplace_back( static_cast<int>( i ) );
            } else if( entry.hotkey.value() != input_event() ) {
                keymap[entry.hotkey.value()] = i;
            }
            if( entry.retval == -1 ) {
                entry.retval = i;
            }
        }
        if( entry.text_color == c_red_red ) {
            entry.text_color = text_color;
        }
    }
    const hotkey_queue &hotkeys = hotkey_queue::alpha_digits();
    input_event hotkey = ctxt.first_unassigned_hotkey( hotkeys );
    for( auto it = autoassign.begin(); it != autoassign.end() &&
         hotkey != input_event(); ++it ) {
        bool assigned = false;
        do {
            if( keymap.count( hotkey ) == 0 ) {
                entries[*it].hotkey = hotkey;
                keymap[hotkey] = *it;
                assigned = true;
            }
            hotkey = ctxt.next_unassigned_hotkey( hotkeys, hotkey );
        } while( !assigned && hotkey != input_event() );
    }
}

ImVec2 calc_desc_section_size( uilist &menu, const float max_width,
                               const float item_spacing_y, const float item_double_spacing_y )
{
    if( !menu.desc_enabled ) {
        return ImVec2();
    }
    ImVec2 desc_size = calc_wrapped_size( menu.footer_text, max_width );
    for( const uilist_entry &ent : menu.entries ) {
        if( !ent.desc.empty() ) {
            const ImVec2 entry_size = calc_wrapped_size( ent.desc, max_width );
            desc_size.x = std::max( desc_size.x, entry_size.x );
            desc_size.y = std::max( desc_size.y, entry_size.y );
        }
    }
    if( desc_size.y <= 0.0F ) {
        menu.desc_enabled = false;
    }
    const float line_height = ImGui::GetTextLineHeight();
    const float expected_num_lines = line_height > 0.0F ? desc_size.y / line_height : 0.0F;
    desc_size.y += ( item_spacing_y * expected_num_lines ) + item_double_spacing_y;
    return desc_size;
}

} // namespace

void uilist::calc_data()
{
    const ImGuiStyle s = ImGui::GetStyle();
    const float frame_padding_y = s.FramePadding.y * 2.0F;
    const float window_border = s.WindowBorderSize * 2.0F;
    const float window_padding_x = s.WindowPadding.x * 2.0F;
    const float main_view_max_y = 0.9F * ImGui::GetMainViewport()->Size.y;
    const float item_double_spacing_y = s.ItemSpacing.y * 2.0F;

    input_context ctxt = create_main_input_context();
    assign_entry_hotkeys( entries, keymap, text_color, ctxt );
    vmax = entries.size();

    extra_space_left = callback != nullptr ? callback->desired_extra_space_left() + s.FramePadding.x :
                       0.0F;
    extra_space_right = callback != nullptr ? callback->desired_extra_space_right() + s.FramePadding.x :
                        0.0F;
    const float max_content_width = effective_content_max_width(
                                        desired_bounds, extra_space_left, extra_space_right,
                                        window_padding_x, window_border );

    const ImVec2 title_size = calc_section_size( title, max_content_width, s.ItemSpacing.y,
                              item_double_spacing_y );
    const ImVec2 text_size = calc_section_size( text, max_content_width, s.ItemSpacing.y,
                             item_double_spacing_y );
    const ImVec2 tabs_size( 0.0F, categories.empty() ? 0.0F :
                            ImGui::GetTextLineHeightWithSpacing() + frame_padding_y );
    const ImVec2 desc_size = calc_desc_section_size( *this, max_content_width, s.ItemSpacing.y,
                             item_double_spacing_y );
    const float additional_height = title_size.y + text_size.y + desc_size.y + tabs_size.y +
                                    window_border + frame_padding_y;

    if( vmax * ImGui::GetTextLineHeightWithSpacing() + additional_height > main_view_max_y ) {
        vmax = std::max( 0, static_cast<int>(
                             std::floor( ( main_view_max_y - additional_height + frame_padding_y ) /
                                         ImGui::GetTextLineHeightWithSpacing() ) ) );
    }

    const float padding = 2.0F * s.CellPadding.x;
    calculated_hotkey_width = 0.0F;
    calculated_label_width = 0.0F;
    calculated_secondary_width = 0.0F;
    for( const uilist_entry &entry : entries ) {
        if( entry.hotkey.has_value() ) {
            calculated_hotkey_width = std::max( calculated_hotkey_width,
                                                calc_size( entry.hotkey.value().short_description() ).x );
        }
        calculated_label_width = std::max( calculated_label_width, calc_size( entry.txt ).x );
        calculated_secondary_width = std::max( calculated_secondary_width, calc_size( entry.ctxt ).x );
    }
    calculated_menu_size = {
        calculated_hotkey_width + calculated_label_width + calculated_secondary_width + 3.0F * padding,
        0.0F
    };
    if( !categories.empty() && size_to_all_categories ) {
        float category_total_width = s.ItemInnerSpacing.x * ( categories.size() - 1 );
        for( const std::pair<std::string, std::string> &category_text : categories ) {
            category_total_width += ImGui::TabItemCalcSize( category_text.second.c_str(), false ).x;
        }
        calculated_menu_size.x = std::max( calculated_menu_size.x, category_total_width );
    }

    float max_avail_height = main_view_max_y;
    if( desired_bounds.has_value() && desired_bounds->h != -1 ) {
        max_avail_height = std::min( max_avail_height, desired_bounds->h );
    }
    calculated_menu_size.y = std::min(
                                 max_avail_height - additional_height,
                                 vmax * ImGui::GetTextLineHeightWithSpacing() ) + frame_padding_y;

    float longest_line_width = std::max( { title_size.x, text_size.x,
                                           calculated_menu_size.x, desc_size.x } );
    if( max_content_width > 0.0F ) {
        longest_line_width = std::min( longest_line_width, max_content_width );
    }
    calculated_bounds.w = extra_space_left + extra_space_right + longest_line_width +
                          window_padding_x + window_border;
    calculated_bounds.h = calculated_menu_size.y + additional_height;

    if( desired_bounds.has_value() ) {
        const bool h_neg = desired_bounds->h < 0.0F;
        const bool w_neg = desired_bounds->w < 0.0F;
        if( !( h_neg && w_neg ) ) {
            if( h_neg ) {
                desired_bounds->h = calculated_bounds.h;
            }
            if( w_neg ) {
                desired_bounds->w = calculated_bounds.w;
            }
        }
    }

    if( longest_line_width != calculated_menu_size.x ) {
        calculated_menu_size.x = longest_line_width;
        calculated_label_width = std::max(
                                     0.0F, calculated_menu_size.x - calculated_hotkey_width -
                                     calculated_secondary_width - 3.0F * padding );
    }
}
