#include "domains/systems/color.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <deque>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#if defined(__ANDROID__)
    #include "core/android_ui_mode.h"
#endif
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/filesystem.h"
#include "imgui/imgui.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/systems/path_info.h"
#include "domains/map/point.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/menus/ui_helpers.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/ui_profile.h"
#include "legacy_frontends/menus/uilist.h"
#include "sim/session/frontend_hooks.h"

nc_color::operator ImVec4() const
{
    return cataimgui::imvec4_from_color( *this );
}

namespace ccb::legacy_frontends::menus
{

bool supports_256_colors_bridge()
{
    return catacurses::supports_256_colors();
}

void init_curses_color_pairs_bridge()
{
    using namespace catacurses;
    init_pair( 1, white,      black );
    init_pair( 2, red,        black );
    init_pair( 3, green,      black );
    init_pair( 4, blue,       black );
    init_pair( 5, cyan,       black );
    init_pair( 6, magenta,    black );
    init_pair( 7, yellow,     black );

    // Inverted Colors
    init_pair( 8, black,      white );
    init_pair( 9, black,      red );
    init_pair( 10, black,      green );
    init_pair( 11, black,      blue );
    init_pair( 12, black,      cyan );
    init_pair( 13, black,      magenta );
    init_pair( 14, black,      yellow );

    // Highlighted - blue background
    init_pair( 15, white,      blue );
    init_pair( 16, red,        blue );
    init_pair( 17, green,      blue );
    init_pair( 18, blue,       blue );
    init_pair( 19, cyan,       blue );
    init_pair( 20, black,      blue );
    init_pair( 21, magenta,    blue );
    init_pair( 22, yellow,     blue );

    // Red background - for monsters on fire
    init_pair( 23, white,      red );
    init_pair( 24, red,        red );
    init_pair( 25, green,      red );
    init_pair( 26, blue,       red );
    init_pair( 27, cyan,       red );
    init_pair( 28, magenta,    red );
    init_pair( 29, yellow,     red );

    init_pair( 30, black,      black );
    init_pair( 31, white,      black );

    init_pair( 32, black,      white );
    init_pair( 33, white,      white );
    init_pair( 34, red,        white );
    init_pair( 35, green,      white );
    init_pair( 36, yellow,     white );
    init_pair( 37, blue,       white );
    init_pair( 38, magenta,    white );
    init_pair( 39, cyan,       white );

    init_pair( 40, black,      green );
    init_pair( 41, white,      green );
    init_pair( 42, red,        green );
    init_pair( 43, green,      green );
    init_pair( 44, yellow,     green );
    init_pair( 45, blue,       green );
    init_pair( 46, magenta,    green );
    init_pair( 47, cyan,       green );

    init_pair( 48, black,      yellow );
    init_pair( 49, white,      yellow );
    init_pair( 50, red,        yellow );
    init_pair( 51, green,      yellow );
    init_pair( 52, yellow,     yellow );
    init_pair( 53, blue,       yellow );
    init_pair( 54, magenta,    yellow );
    init_pair( 55, cyan,       yellow );

    init_pair( 56, black,      magenta );
    init_pair( 57, white,      magenta );
    init_pair( 58, red,        magenta );
    init_pair( 59, green,      magenta );
    init_pair( 60, yellow,     magenta );
    init_pair( 61, blue,       magenta );
    init_pair( 62, magenta,    magenta );
    init_pair( 63, cyan,       magenta );

    init_pair( 64, black,      cyan );
    init_pair( 65, white,      cyan );
    init_pair( 66, red,        cyan );
    init_pair( 67, green,      cyan );
    init_pair( 68, yellow,     cyan );
    init_pair( 69, blue,       cyan );
    init_pair( 70, magenta,    cyan );
    init_pair( 71, cyan,       cyan );

    init_pair( 72, dark_gray,  black );
    init_pair( 73, dark_gray,  red );
    init_pair( 74, dark_gray,  green );
    init_pair( 75, dark_gray,  blue );
    init_pair( 76, dark_gray,  cyan );
    init_pair( 77, dark_gray,  magenta );
    init_pair( 78, dark_gray,  yellow );
    init_pair( 79, dark_gray,  white );
    init_pair( 80, black,      dark_gray );
    init_pair( 81, red,        dark_gray );
    init_pair( 82, green,      dark_gray );
    init_pair( 83, blue,       dark_gray );
    init_pair( 84, cyan,       dark_gray );
    init_pair( 85, magenta,    dark_gray );
    init_pair( 86, yellow,     dark_gray );
    init_pair( 87, white,      dark_gray );
}

} // namespace ccb::legacy_frontends::menus

static void draw_header( const catacurses::window &w )
{
    int tmpx = 0;
    tmpx += shortcut_print( w, point( tmpx, 0 ), c_white, c_light_green,
                            _( "<R>emove custom color" ) ) + 2;
    tmpx += shortcut_print( w, point( tmpx, 0 ), c_white, c_light_green,
                            _( "<Arrow Keys> To navigate" ) ) + 2;
    shortcut_print( w, point( tmpx, 0 ), c_white, c_light_green, _( "<Enter>-Edit" ) );
    tmpx = 0;
    tmpx += shortcut_print( w, point( tmpx, 1 ), c_white, c_light_green,
                            _( "Load a <C>olor theme" ) ) + 2;
    shortcut_print( w, point( tmpx, 1 ), c_white, c_light_green, _( "Load <T>emplate" ) );

    mvwprintz( w, point( 0, 2 ), c_white, _( "Some color changes may require a restart." ) );

    wattron( w, BORDER_COLOR );
    mvwhline( w, point( 0, 3 ), LINE_OXOX, getmaxx( w ) ); // Draw line under header
    mvwaddch( w, point( 48, 3 ), LINE_OXXX ); //^|^
    wattroff( w, BORDER_COLOR );

    mvwprintz( w, point( 3, 4 ), c_white, _( "Colorname" ) );
    mvwprintz( w, point( 21, 4 ), c_white, _( "Normal" ) );
    mvwprintz( w, point( 52, 4 ), c_white, _( "Invert" ) );

    wnoutrefresh( w );
}

#if defined(__ANDROID__)
namespace
{
struct adaptive_color_row {
    int index = 0;
    std::string name;
    std::string normal_label;
    std::string invert_label;
    ImVec4 normal_color;
    ImVec4 invert_color;
};

struct adaptive_color_choice {
    std::string label;
    ImVec4 color;
    bool has_color = false;
};

struct adaptive_color_snapshot {
    std::vector<adaptive_color_row> rows;
    std::vector<adaptive_color_choice> choices;
    std::string picker_title;
    int selected_row = 0;
    int selected_choice = -1;
    bool picker_open = false;
};

enum class adaptive_color_action_type : int {
    select_row,
    edit_normal,
    edit_invert,
    remove_normal,
    remove_invert,
    load_template,
    load_theme,
    choose,
    cancel_picker,
    close,
};

struct adaptive_color_action {
    adaptive_color_action_type type;
    int index = 0;
};

class adaptive_color_ui : public cataimgui::window
{
    public:
        adaptive_color_ui() : cataimgui::window(
                "Adaptive color manager",
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings ) {}

        void set_snapshot( adaptive_color_snapshot next ) {
            snapshot = std::move( next );
        }

        std::optional<adaptive_color_action> take_action() {
            if( actions.empty() ) {
                return std::nullopt;
            }
            adaptive_color_action result = actions.front();
            actions.pop_front();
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
            ImGui::GetWindowDrawList()->AddRectFilled(
                window_pos, ImVec2( window_pos.x + window_size.x, window_pos.y + window_size.y ),
                IM_COL32( 6, 9, 12, 255 ) );
            const bool scaled_font = profile.text_scale != 1.0F;
            if( scaled_font ) {
                cataimgui::PushGuiFontScaled( profile.text_scale );
            }
            ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, profile.corner_radius );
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

            if( snapshot.picker_open ) {
                draw_picker();
            } else {
                draw_manager();
            }

            ImGui::PopStyleColor( 6 );
            ImGui::PopStyleVar( 4 );
            if( scaled_font ) {
                cataimgui::PopGuiFontScaled();
            }
        }

    private:
        adaptive_color_snapshot snapshot;
        std::deque<adaptive_color_action> actions;
        bool dragging = false;
        ImVec2 drag_start;

        bool handle_drag() {
            const cata::ui::profile profile = cata::ui::current_profile();
            if( !profile.allow_swipe ) {
                return false;
            }
            ImGuiIO &io = ImGui::GetIO();
            if( ImGui::IsWindowHovered( ImGuiHoveredFlags_AllowWhenBlockedByActiveItem ) &&
                ImGui::IsMouseClicked( ImGuiMouseButton_Left ) ) {
                dragging = true;
                drag_start = io.MousePos;
            }
            if( !dragging ) {
                return false;
            }
            const ImVec2 distance( io.MousePos.x - drag_start.x, io.MousePos.y - drag_start.y );
            const bool moved = std::hypot( distance.x, distance.y ) >
                               profile.frame_padding_x;
            if( ImGui::IsMouseDown( ImGuiMouseButton_Left ) &&
                std::abs( distance.y ) > std::abs( distance.x ) ) {
                ImGui::SetScrollY( ImGui::GetScrollY() - io.MouseDelta.y );
            }
            if( ImGui::IsMouseReleased( ImGuiMouseButton_Left ) ) {
                dragging = false;
            }
            return moved;
        }

        bool color_field( const char *id, const std::string &label, const ImVec4 &color,
                          adaptive_color_action_type action, int row, bool suppress_click ) {
            const cata::ui::profile profile = cata::ui::current_profile();
            bool clicked = ImGui::ColorButton( id, color,
                                               ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop,
                                               ImVec2( profile.row_compact,
                                                   profile.row_compact ) );
            ImGui::SameLine();
            clicked = ImGui::Button( label.c_str(),
                                     ImVec2( -1.0F, profile.row_compact ) ) || clicked;
            if( clicked && !suppress_click ) {
                actions.push_back( { action, row } );
                return true;
            }
            return false;
        }

        void draw_manager() {
            const cata::ui::profile profile = cata::ui::current_profile();
            const float footer_height = profile.row_wide;
            ImGui::TextUnformatted( _( "Color manager" ) );
            ImGui::SameLine();
            ImGui::TextDisabled( "%s", _( "Some color changes may require a restart." ) );
            ImGui::Separator();
            if( ImGui::BeginChild( "##adaptive_color_rows", ImVec2( 0.0F, -footer_height ),
                                   ImGuiChildFlags_Borders,
                                   ImGuiWindowFlags_AlwaysVerticalScrollbar ) ) {
                const bool suppress_click = handle_drag();
                if( ImGui::BeginTable( "##adaptive_color_table", 3,
                                       ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                       ImGuiTableFlags_SizingStretchProp ) ) {
                    ImGui::TableSetupColumn( _( "Colorname" ), ImGuiTableColumnFlags_WidthStretch, 0.28F );
                    ImGui::TableSetupColumn( _( "Normal" ), ImGuiTableColumnFlags_WidthStretch, 0.36F );
                    ImGui::TableSetupColumn( _( "Invert" ), ImGuiTableColumnFlags_WidthStretch, 0.36F );
                    ImGui::TableHeadersRow();
                    for( const adaptive_color_row &row : snapshot.rows ) {
                        ImGui::PushID( row.index );
                        ImGui::TableNextRow( ImGuiTableRowFlags_None, profile.row_normal );
                        ImGui::TableSetColumnIndex( 0 );
                        if( ImGui::Selectable( row.name.c_str(), row.index == snapshot.selected_row,
                                               ImGuiSelectableFlags_None,
                                               ImVec2( 0.0F, profile.row_compact ) ) &&
                            !suppress_click ) {
                            actions.push_back( { adaptive_color_action_type::select_row, row.index } );
                        }
                        ImGui::TableSetColumnIndex( 1 );
                        color_field( "##normal_preview", row.normal_label, row.normal_color,
                                     adaptive_color_action_type::edit_normal, row.index, suppress_click );
                        ImGui::TableSetColumnIndex( 2 );
                        color_field( "##invert_preview", row.invert_label, row.invert_color,
                                     adaptive_color_action_type::edit_invert, row.index, suppress_click );
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
            }
            ImGui::EndChild();
            ImGui::Separator();

            const std::array<std::pair<adaptive_color_action_type, const char *>, 7> buttons = {{
                    { adaptive_color_action_type::edit_normal, _( "Set normal" ) },
                    { adaptive_color_action_type::edit_invert, _( "Set invert" ) },
                    { adaptive_color_action_type::remove_normal, _( "Clear normal" ) },
                    { adaptive_color_action_type::remove_invert, _( "Clear invert" ) },
                    { adaptive_color_action_type::load_template, _( "Template" ) },
                    { adaptive_color_action_type::load_theme, _( "Theme" ) },
                    { adaptive_color_action_type::close, _( "Back" ) },
                }
            };
            const float width = std::max(
                                    1.0F,
                                    ( ImGui::GetContentRegionAvail().x -
                                      profile.item_spacing_x * ( buttons.size() - 1 ) ) /
                                    buttons.size() );
            for( size_t index = 0; index < buttons.size(); ++index ) {
                if( index > 0 ) {
                    ImGui::SameLine();
                }
                if( ImGui::Button( buttons[index].second,
                                   ImVec2( width, profile.row_normal ) ) ) {
                    actions.push_back( { buttons[index].first, snapshot.selected_row } );
                }
            }
        }

        void draw_picker() {
            const cata::ui::profile profile = cata::ui::current_profile();
            ImGui::TextUnformatted( snapshot.picker_title.c_str() );
            ImGui::SameLine();
            if( ImGui::Button( _( "Back" ),
                               ImVec2( profile.width_compact, profile.row_compact ) ) ) {
                actions.push_back( { adaptive_color_action_type::cancel_picker, 0 } );
            }
            ImGui::Separator();
            if( ImGui::BeginChild( "##adaptive_color_choices", ImVec2( 0.0F, 0.0F ),
                                   ImGuiChildFlags_Borders,
                                   ImGuiWindowFlags_AlwaysVerticalScrollbar ) ) {
                const bool suppress_click = handle_drag();
                const cata::ui::layout_breakpoint breakpoint =
                    profile.breakpoint_for_width( ImGui::GetContentRegionAvail().x );
                const int columns = breakpoint == cata::ui::layout_breakpoint::narrow ? 2 :
                                    breakpoint == cata::ui::layout_breakpoint::wide ? 4 : 3;
                const float button_width = std::max(
                                               1.0F,
                                               ( ImGui::GetContentRegionAvail().x -
                                                 profile.item_spacing_x * ( columns - 1 ) ) /
                                               columns );
                for( size_t index = 0; index < snapshot.choices.size(); ++index ) {
                    if( index % columns != 0 ) {
                        ImGui::SameLine();
                    }
                    const adaptive_color_choice &choice = snapshot.choices[index];
                    ImGui::PushID( static_cast<int>( index ) );
                    if( choice.has_color ) {
                        ImGui::ColorButton( "##choice_preview", choice.color,
                                            ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop,
                                            ImVec2( profile.row_compact,
                                                    profile.row_compact ) );
                        ImGui::SameLine();
                    }
                    const float label_width = choice.has_color ?
                                              std::max( 1.0F, button_width -
                                                        profile.row_compact -
                                                        profile.item_spacing_x ) :
                                              button_width;
                    if( ImGui::Button(
                            choice.label.c_str(),
                            ImVec2( label_width, profile.row_compact ) ) &&
                        !suppress_click ) {
                        actions.push_back( { adaptive_color_action_type::choose,
                                             static_cast<int>( index ) } );
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();
        }
};
} // namespace
#endif

void color_manager::show_gui()
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        show_gui_imgui();
        return;
    }
#endif
    const int iHeaderHeight = 4;
    int iContentHeight = 0;

    std::vector<int> vLines;
    vLines.reserve( 2 );
    vLines.push_back( -1 );
    vLines.push_back( 48 );

    const int iTotalCols = vLines.size();

    catacurses::window w_colors_border;
    catacurses::window w_colors_header;
    catacurses::window w_colors;

    ui_adaptor ui;
    const auto init_windows = [&]( ui_adaptor & ui ) {
        ui_helpers::full_screen_window( ui, &w_colors, &w_colors_border, &w_colors_header, nullptr,
                                        &iContentHeight, 1, iHeaderHeight, 0 );
    };
    init_windows( ui );
    ui.on_screen_resize( init_windows );

    int iCurrentLine = 0;
    int iCurrentCol = 1;
    int iStartPos = 0;
    const int iMaxColors = color_array.size();
    bool bStuffChanged = false;
    input_context ctxt( "COLORS" );
    ctxt.register_navigate_ui_list();
    ctxt.register_leftright();
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "REMOVE_CUSTOM" );
    ctxt.register_action( "LOAD_TEMPLATE" );
    ctxt.register_action( "LOAD_BASE_COLORS" );
    ctxt.register_action( "HELP_KEYBINDINGS" );

    std::map<std::string, color_struct> name_color_map;

    for( const auto &pr : name_map ) {
        name_color_map[pr.first] = color_array[pr.second];
    }

    ui.on_redraw( [&]( const ui_adaptor & ) {
        draw_border( w_colors_border, BORDER_COLOR, _( "Color manager" ) );
        wattron( w_colors_border, BORDER_COLOR );
        mvwaddch( w_colors_border, point( 0, 4 ), LINE_XXXO ); // |-
        mvwaddch( w_colors_border, point( getmaxx( w_colors_border ) - 1, 4 ), LINE_XOXX ); // -|

        for( const int &iCol : vLines ) {
            if( iCol > -1 ) {
                mvwaddch( w_colors_border, point( iCol + 1, FULL_SCREEN_HEIGHT - 1 ), LINE_XXOX ); // _|_
                mvwaddch( w_colors_header, point( iCol, 4 ), LINE_XOXO );
            }
        }
        wattroff( w_colors_border, BORDER_COLOR );
        wnoutrefresh( w_colors_border );

        draw_header( w_colors_header );

        // Clear all lines
        mvwrectf( w_colors, point::zero, c_black, ' ', 79, iContentHeight );
        for( int &iCol : vLines ) {
            mvwvline( w_colors, point( iCol, 0 ), BORDER_COLOR, LINE_XOXO, iContentHeight );
        }

        calcStartPos( iStartPos, iCurrentLine, iContentHeight, iMaxColors );

        draw_scrollbar( w_colors_border, iCurrentLine, iContentHeight, iMaxColors, point( 0, 5 ) );
        wnoutrefresh( w_colors_border );

        auto iter = name_color_map.begin();
        std::advance( iter, iStartPos );

        // display color manager
        for( int i = iStartPos; iter != name_color_map.end(); ++iter, ++i ) {
            if( i >= iStartPos &&
                i < iStartPos + std::min( iContentHeight, iMaxColors ) ) {
                color_manager::color_struct &entry = iter->second;

                if( iCurrentLine == i ) {
                    mvwprintz( w_colors, point( vLines[iCurrentCol - 1] + 2, i - iStartPos ), c_yellow, ">" );
                }

                mvwprintz( w_colors, point( 3, i - iStartPos ), c_white, iter->first ); //color name
                mvwprintz( w_colors, point( 21, i - iStartPos ), entry.color, _( "default" ) ); //default color

                if( !entry.name_custom.empty() ) {
                    mvwprintz( w_colors, point( 30, i - iStartPos ), name_color_map[entry.name_custom].color,
                               entry.name_custom ); //custom color
                }

                mvwprintz( w_colors, point( 52, i - iStartPos ), entry.invert,
                           _( "default" ) ); //invert default color

                if( !entry.name_invert_custom.empty() ) {
                    mvwprintz( w_colors, point( 61, i - iStartPos ), name_color_map[entry.name_invert_custom].color,
                               entry.name_invert_custom ); //invert custom color
                }
            }
        }

        wnoutrefresh( w_colors );
    } );

    while( true ) {
        ui_manager::redraw();

        const std::string action = ctxt.handle_input();
        const int recmax = iMaxColors;
        const int scroll_rate = recmax > 20 ? 10 : 3;
        if( action == "QUIT" ) {
            break;
        } else if( navigate_ui_list( action, iCurrentLine, scroll_rate, recmax, true ) ) {
        } else if( action == "LEFT" || action == "RIGHT" ) {
            iCurrentCol = inc_clamp_wrap( iCurrentCol, 1, iTotalCols );
        } else if( action == "REMOVE_CUSTOM" ) {
            color_manager::color_struct &entry = std::next( name_color_map.begin(), iCurrentLine )->second;

            if( iCurrentCol == 1 && !entry.name_custom.empty() ) {
                bStuffChanged = true;
                entry.name_custom.clear();

            } else if( iCurrentCol == 2 && !entry.name_invert_custom.empty() ) {
                bStuffChanged = true;
                entry.name_invert_custom.clear();

            }

            finalize(); // Need to recalculate caches

        } else if( action == "LOAD_TEMPLATE" ) {
            auto vFiles = get_files_from_path( ".json", PATH_INFO::color_templates(), false, true );

            if( !vFiles.empty() ) {
                uilist ui_templates;
                ui_templates.text = _( "Color templates:" );

                for( const cata_path &file : vFiles ) {
                    ui_templates.addentry( file.get_relative_path().filename().generic_u8string() );
                }

                ui_templates.query();

                if( ui_templates.ret >= 0 && static_cast<size_t>( ui_templates.ret ) < vFiles.size() ) {
                    bStuffChanged = true;

                    clear();

                    load_default();
                    load_custom( vFiles[ui_templates.ret] );

                    name_color_map.clear();
                    for( const auto &pr : name_map ) {
                        name_color_map[pr.first] = color_array[pr.second];
                    }
                }
            }

            finalize(); // Need to recalculate caches

        } else if( action == "LOAD_BASE_COLORS" ) {
            auto vFiles = get_files_from_path( ".json", PATH_INFO::color_themes(), false, true );

            if( !vFiles.empty() ) {
                uilist ui_templates;
                ui_templates.text = _( "Color themes:" );

                for( const cata_path &filename : vFiles ) {
                    ui_templates.addentry( filename.get_relative_path().filename().generic_u8string() );
                }

                ui_templates.query();

                if( ui_templates.ret >= 0 && static_cast<size_t>( ui_templates.ret ) < vFiles.size() ) {
                    copy_file( vFiles[ui_templates.ret], PATH_INFO::base_colors() );
                }
            }
        } else if( action == "CONFIRM" ) {
            uilist ui_colors;

            const color_manager::color_struct &entry = std::next( name_color_map.begin(),
                iCurrentLine )->second;

            std::string sColorType = _( "Normal" );
            std::string sSelected = entry.name_custom;

            if( iCurrentCol == 2 ) {
                sColorType = _( "Invert" );
                sSelected = entry.name_invert_custom;

            }

            ui_colors.text = string_format( _( "Custom %s color:" ), sColorType );

            int i = 0;
            for( auto &iter : name_color_map ) {
                std::string sColor = iter.first;
                std::string sType = _( "default" );

                std::string name_custom;

                if( sSelected == sColor ) {
                    ui_colors.selected = i;
                }

                if( !iter.second.name_custom.empty() ) {
                    name_custom = " <color_" + iter.second.name_custom + ">" + iter.second.name_custom + "</color>";
                }

                ui_colors.addentry( string_format( "%-17s <color_%s>%s</color>%s", iter.first,
                                                   sColor, sType, name_custom ) );

                i++;
            }

            ui_colors.query();

            if( ui_colors.ret >= 0 && static_cast<size_t>( ui_colors.ret ) < name_color_map.size() ) {
                bStuffChanged = true;

                auto iter = name_color_map.begin();
                std::advance( iter, ui_colors.ret );

                color_manager::color_struct &entry = std::next( name_color_map.begin(), iCurrentLine )->second;

                if( iCurrentCol == 1 ) {
                    entry.name_custom = iter->first;

                } else if( iCurrentCol == 2 ) {
                    entry.name_invert_custom = iter->first;

                }
            }

            finalize(); // Need to recalculate caches
        }
    }

    if( bStuffChanged && query_yn( _( "Save changes?" ) ) ) {
        for( const auto &pr : name_color_map ) {
            color_id id = name_to_id( pr.first );
            color_array[id].name_custom = pr.second.name_custom;
            color_array[id].name_invert_custom = pr.second.name_invert_custom;
        }

        finalize();
        save_custom();

        clear();
        load_default();
        load_custom( {} );
    }
}

#if defined(__ANDROID__)
void color_manager::show_gui_imgui()
{
    enum class picker_kind : int {
        none,
        normal,
        invert,
        color_template,
        base_theme,
    };

    const auto original_color_array = color_array;
    const auto original_name_map = name_map;
    const auto original_inverted_map = inverted_map;
    std::map<std::string, color_struct> colors_by_name;
    const auto rebuild_color_map = [&]() {
        colors_by_name.clear();
        for( const auto &entry : name_map ) {
            colors_by_name[entry.first] = color_array[entry.second];
        }
    };
    rebuild_color_map();

    std::vector<cata_path> picker_files;
    picker_kind picker = picker_kind::none;
    int selected_row = 0;
    bool changed = false;
    bool done = false;
    adaptive_color_ui viewer;
    input_context ctxt( "COLORS" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );

    while( !done ) {
        if( colors_by_name.empty() ) {
            selected_row = 0;
        } else {
            selected_row = std::clamp( selected_row, 0,
                                       static_cast<int>( colors_by_name.size() ) - 1 );
        }

        adaptive_color_snapshot snapshot;
        snapshot.selected_row = selected_row;
        int row_index = 0;
        for( const auto &named_color : colors_by_name ) {
            const color_struct &entry = named_color.second;
            ImVec4 normal_color = entry.color;
            if( !entry.name_custom.empty() ) {
                const auto custom = colors_by_name.find( entry.name_custom );
                if( custom != colors_by_name.end() ) {
                    normal_color = custom->second.color;
                }
            }
            ImVec4 invert_color = entry.invert;
            if( !entry.name_invert_custom.empty() ) {
                const auto custom = colors_by_name.find( entry.name_invert_custom );
                if( custom != colors_by_name.end() ) {
                    invert_color = custom->second.color;
                }
            }
            snapshot.rows.push_back( {
                row_index++, named_color.first,
                entry.name_custom.empty() ? _( "default" ) : entry.name_custom,
                entry.name_invert_custom.empty() ? _( "default" ) : entry.name_invert_custom,
                normal_color, invert_color
            } );
        }

        snapshot.picker_open = picker != picker_kind::none;
        if( picker == picker_kind::normal || picker == picker_kind::invert ) {
            snapshot.picker_title = picker == picker_kind::normal ?
                                    _( "Choose custom normal color" ) : _( "Choose custom invert color" );
            for( const auto &choice : colors_by_name ) {
                snapshot.choices.push_back( { choice.first, choice.second.color, true } );
            }
        } else if( picker == picker_kind::color_template || picker == picker_kind::base_theme ) {
            snapshot.picker_title = picker == picker_kind::color_template ?
                                    _( "Color templates" ) : _( "Color themes" );
            for( const cata_path &file : picker_files ) {
                snapshot.choices.push_back( {
                    file.get_relative_path().filename().generic_u8string(), ImVec4(), false
                } );
            }
        }

        viewer.set_snapshot( std::move( snapshot ) );
        ui_manager::redraw();
        const std::optional<adaptive_color_action> ui_action = viewer.take_action();
        if( !ui_action ) {
            if( ctxt.handle_input() == "QUIT" ) {
                if( picker != picker_kind::none ) {
                    picker = picker_kind::none;
                    picker_files.clear();
                } else {
                    done = true;
                }
            }
            continue;
        }

        if( ui_action->type == adaptive_color_action_type::cancel_picker ) {
            picker = picker_kind::none;
            picker_files.clear();
            continue;
        }
        if( ui_action->type == adaptive_color_action_type::choose ) {
            if( picker == picker_kind::normal || picker == picker_kind::invert ) {
                if( ui_action->index >= 0 &&
                    ui_action->index < static_cast<int>( colors_by_name.size() ) &&
                    !colors_by_name.empty() ) {
                    auto selected = std::next( colors_by_name.begin(), selected_row );
                    auto chosen = std::next( colors_by_name.begin(), ui_action->index );
                    std::string &custom_name = picker == picker_kind::normal ?
                                               selected->second.name_custom :
                                               selected->second.name_invert_custom;
                    if( custom_name != chosen->first ) {
                        custom_name = chosen->first;
                        changed = true;
                    }
                }
            } else if( ui_action->index >= 0 &&
                       ui_action->index < static_cast<int>( picker_files.size() ) ) {
                if( picker == picker_kind::color_template ) {
                    clear();
                    load_default();
                    load_custom( picker_files[ui_action->index] );
                    rebuild_color_map();
                    changed = true;
                } else if( picker == picker_kind::base_theme ) {
                    copy_file( picker_files[ui_action->index], PATH_INFO::base_colors() );
                }
            }
            picker = picker_kind::none;
            picker_files.clear();
            continue;
        }

        switch( ui_action->type ) {
            case adaptive_color_action_type::select_row:
                selected_row = ui_action->index;
                break;
            case adaptive_color_action_type::edit_normal:
            case adaptive_color_action_type::edit_invert:
                selected_row = ui_action->index;
                picker = ui_action->type == adaptive_color_action_type::edit_normal ?
                         picker_kind::normal : picker_kind::invert;
                break;
            case adaptive_color_action_type::remove_normal:
            case adaptive_color_action_type::remove_invert:
                if( !colors_by_name.empty() ) {
                    auto selected = std::next( colors_by_name.begin(), selected_row );
                    std::string &custom_name =
                        ui_action->type == adaptive_color_action_type::remove_normal ?
                        selected->second.name_custom : selected->second.name_invert_custom;
                    if( !custom_name.empty() ) {
                        custom_name.clear();
                        changed = true;
                    }
                }
                break;
            case adaptive_color_action_type::load_template:
                picker_files = get_files_from_path( ".json", PATH_INFO::color_templates(), false, true );
                if( !picker_files.empty() ) {
                    picker = picker_kind::color_template;
                }
                break;
            case adaptive_color_action_type::load_theme:
                picker_files = get_files_from_path( ".json", PATH_INFO::color_themes(), false, true );
                if( !picker_files.empty() ) {
                    picker = picker_kind::base_theme;
                }
                break;
            case adaptive_color_action_type::close:
                done = true;
                break;
            case adaptive_color_action_type::choose:
            case adaptive_color_action_type::cancel_picker:
                break;
        }
    }

    if( !changed ) {
        return;
    }
    if( query_yn( _( "Save changes?" ) ) ) {
        for( const auto &entry : colors_by_name ) {
            const color_id id = name_to_id( entry.first );
            color_array[id].name_custom = entry.second.name_custom;
            color_array[id].name_invert_custom = entry.second.name_invert_custom;
        }
        finalize();
        save_custom();
        clear();
        load_default();
        load_custom( {} );
    } else {
        color_array = original_color_array;
        name_map = original_name_map;
        inverted_map = original_inverted_map;
        finalize();
    }
}
#endif

namespace ccb::legacy_frontends::menus
{

void set_imgui_alloced_pair_count_bridge( const int count )
{
#if !(defined(TILES) || defined(WIN32))
    imclient->set_alloced_pair_count( count );
#else
    ( void )count;
#endif
}

} // namespace ccb::legacy_frontends::menus

void init_colors()
{
    ccb::legacy_frontends::menus::init_curses_color_pairs_bridge();
    const bool has_256 = ccb::legacy_frontends::menus::supports_256_colors_bridge();
    ccb::sim::session::set_sim_color_256_support( has_256 );
    ccb::legacy_frontends::menus::set_imgui_alloced_pair_count_bridge( has_256 ? 79 : 71 );
    ccb::sim::session::init_sim_color_tables();
}
