#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/menus/uilist_layout.h"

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

struct menu_column_sizes {
    float hotkey = 0.0F;
    float label = 0.0F;
    float secondary = 0.0F;
};

menu_column_sizes calc_column_sizes( const std::vector<uilist_entry> &entries )
{
    menu_column_sizes sizes;
    for( const uilist_entry &entry : entries ) {
        if( entry.hotkey.has_value() ) {
            sizes.hotkey = std::max( sizes.hotkey,
                                     calc_size( entry.hotkey.value().short_description() ).x );
        }
        sizes.label = std::max( sizes.label, calc_size( entry.txt ).x );
        sizes.secondary = std::max( sizes.secondary, calc_size( entry.ctxt ).x );
    }
    return sizes;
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

bool is_normalized_bounds( const cataimgui::bounds &bounds )
{
    return bounds.w > 0.0F && bounds.h > 0.0F && bounds.w <= 1.0F && bounds.h <= 1.0F;
}

ImVec2 resolve_desired_size( const cataimgui::bounds &bounds, const ImVec2 &viewport_size )
{
    if( is_normalized_bounds( bounds ) ) {
        return ImVec2( viewport_size.x * bounds.w, viewport_size.y * bounds.h );
    }
    return ImVec2( bounds.w, bounds.h );
}

float effective_content_max_width( const std::optional<cataimgui::bounds> &desired_bounds,
                                   const ImVec2 &viewport_size,
                                   const float extra_space_left, const float extra_space_right,
                                   const float window_padding_x, const float window_border )
{
    float max_width = uilist_max_content_width(
                          viewport_size.x,
                          extra_space_left, extra_space_right,
                          window_padding_x, window_border );
    if( desired_bounds.has_value() && desired_bounds->w > 0.0F ) {
        const ImVec2 resolved = resolve_desired_size( *desired_bounds, viewport_size );
        const float desired_width = std::max(
                                        0.0F, resolved.x - extra_space_left -
                                        extra_space_right - window_padding_x - window_border );
        if( is_normalized_bounds( *desired_bounds ) ) {
            max_width = desired_width;
        } else {
            max_width = max_width > 0.0F ? std::min( max_width, desired_width ) : desired_width;
        }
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

} // namespace

float uilist_entry_height()
{
    // Table cells use CellPadding, not the spacing between ordinary ImGui items.
    return ImGui::GetTextLineHeight() + 2.0F * ImGui::GetStyle().CellPadding.y;
}

ImVec2 uilist_description_size( const uilist &menu, const float max_width )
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
        return ImVec2();
    }
    const float line_height = ImGui::GetTextLineHeight();
    const float expected_num_lines = line_height > 0.0F ? desc_size.y / line_height : 0.0F;
    desc_size.y += ImGui::GetStyle().ItemSpacing.y * ( expected_num_lines + 2.0F );
    return desc_size;
}

void uilist::calc_data()
{
    const ImGuiStyle s = ImGui::GetStyle();
    const float frame_padding_y = s.FramePadding.y * 2.0F;
    const float window_border = s.WindowBorderSize * 2.0F;
    const float window_padding_x = s.WindowPadding.x * 2.0F;
    const ImVec2 viewport_size = ImGui::GetMainViewport()->Size;
    const float main_view_max_y = 0.9F * viewport_size.y;
    const float item_double_spacing_y = s.ItemSpacing.y * 2.0F;

    input_context ctxt = create_main_input_context();
    assign_entry_hotkeys( entries, keymap, text_color, ctxt );
    vmax = entries.size();

    extra_space_left = callback != nullptr ? callback->desired_extra_space_left() + s.FramePadding.x :
                       0.0F;
    extra_space_right = callback != nullptr ? callback->desired_extra_space_right() + s.FramePadding.x :
                        0.0F;
    const float max_content_width = effective_content_max_width(
                                        desired_bounds, viewport_size, extra_space_left, extra_space_right,
                                        window_padding_x, window_border );

    const ImVec2 title_size = calc_section_size( title, max_content_width, s.ItemSpacing.y,
                              item_double_spacing_y );
    const ImVec2 text_size = calc_section_size( text, max_content_width, s.ItemSpacing.y,
                             item_double_spacing_y );
    const ImVec2 tabs_size( 0.0F, categories.empty() ? 0.0F :
                            ImGui::GetTextLineHeightWithSpacing() + frame_padding_y );
    const ImVec2 desc_size = uilist_description_size( *this, max_content_width );
    if( desc_size.y == 0.0F ) {
        desc_enabled = false;
    }
    // The menu is a child inside an outer table. Both the window padding and the
    // table cell padding occupy space outside that child, including without a title.
    const float additional_height = title_size.y + text_size.y + desc_size.y + tabs_size.y +
                                    window_border + 2.0F * s.WindowPadding.y +
                                    2.0F * s.CellPadding.y + s.ItemSpacing.y;
    const float entry_height = uilist_entry_height();

    float max_avail_height = main_view_max_y;
    if( desired_bounds.has_value() && desired_bounds->h > 0.0F ) {
        const ImVec2 resolved = resolve_desired_size( *desired_bounds, viewport_size );
        max_avail_height = is_normalized_bounds( *desired_bounds )
                           ? resolved.y
                           : std::min( max_avail_height, resolved.y );
    }

    if( vmax * entry_height + additional_height > max_avail_height ) {
        vmax = std::max( 0, static_cast<int>(
                             std::floor( ( max_avail_height - additional_height ) / entry_height ) ) );
    }

    const float padding = 2.0F * s.CellPadding.x;
    const menu_column_sizes columns = calc_column_sizes( entries );
    calculated_hotkey_width = columns.hotkey;
    calculated_label_width = columns.label;
    calculated_secondary_width = columns.secondary;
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

    calculated_menu_size.y = std::max( 1.0F, std::min(
                                           max_avail_height - additional_height,
                                           vmax * entry_height ) );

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
