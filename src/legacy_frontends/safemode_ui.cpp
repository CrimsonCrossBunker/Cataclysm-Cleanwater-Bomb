#include "domains/systems/safemode_ui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#if defined(__ANDROID__)
    #include "legacy_frontends/menus/android_native_ui.h"
    #include "core/android_ui_mode.h"
#endif
#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/cata_imgui.h"
    #include "imgui/imgui.h"
#endif

#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/game/sim_world.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/systems/path_info.h"
#include "domains/map/point.h"
#include "domains/systems/string_formatter.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/menus/ui_profile.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "domains/game/worldfactory.h"

#if defined(__ANDROID__)
namespace
{
struct adaptive_safemode_row {
    int index = 0;
    std::string rule;
    std::string attitude;
    std::string proximity;
    std::string list;
    std::string category;
    std::string movement;
    bool active = true;
};

struct adaptive_safemode_snapshot {
    std::string title;
    std::array<std::string, 2> tabs;
    std::vector<adaptive_safemode_row> rows;
    int selected_tab = 0;
    int selected_row = 0;
    bool character_available = false;
    bool can_swap = false;
};

enum class adaptive_safemode_action_type : int {
    select_tab,
    select_row,
    edit_rule,
    toggle_attitude,
    edit_proximity,
    toggle_list,
    toggle_category,
    toggle_movement,
    toggle_active,
    add_default,
    add,
    remove,
    copy,
    move_up,
    move_down,
    swap_tab,
    close,
};

struct adaptive_safemode_action {
    adaptive_safemode_action_type type;
    int index = 0;
};

class adaptive_safemode_ui : public cataimgui::window
{
    public:
        adaptive_safemode_ui() : cataimgui::window(
                "Adaptive safe mode",
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings ) {}

        void set_snapshot( adaptive_safemode_snapshot next ) {
            snapshot = std::move( next );
        }

        std::optional<adaptive_safemode_action> take_action() {
            if( actions.empty() ) {
                return std::nullopt;
            }
            adaptive_safemode_action result = actions.front();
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
            const float footer_height = profile.row_wide;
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

            ImGui::TextUnformatted( snapshot.title.c_str() );
            ImGui::SameLine();
            draw_tabs();
            ImGui::Separator();
            draw_rows( footer_height );
            ImGui::Separator();
            draw_toolbar();

            ImGui::PopStyleColor( 6 );
            ImGui::PopStyleVar( 4 );
            if( scaled_font ) {
                cataimgui::PopGuiFontScaled();
            }
        }

    private:
        adaptive_safemode_snapshot snapshot;
        std::deque<adaptive_safemode_action> actions;
        bool dragging = false;
        ImVec2 drag_start;

        void draw_tabs() {
            const cata::ui::profile profile = cata::ui::current_profile();
            for( int index = 0; index < 2; ++index ) {
                if( index > 0 ) {
                    ImGui::SameLine();
                }
                const bool selected = index == snapshot.selected_tab;
                if( selected ) {
                    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.08F, 0.30F, 0.34F, 1.0F ) );
                }
                if( index == 1 && !snapshot.character_available ) {
                    ImGui::BeginDisabled();
                }
                const std::string label = remove_color_tags( snapshot.tabs[index] ) +
                                          "###adaptive_safe_tab_" + std::to_string( index );
                if( ImGui::Button(
                        label.c_str(),
                        ImVec2( profile.width_normal, profile.row_compact ) ) && !selected ) {
                    actions.push_back( { adaptive_safemode_action_type::select_tab, index } );
                }
                if( index == 1 && !snapshot.character_available ) {
                    ImGui::EndDisabled();
                }
                if( selected ) {
                    ImGui::PopStyleColor();
                }
            }
        }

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

        bool field_button( const char *label, adaptive_safemode_action_type type,
                           int row, bool suppress_click ) {
            const cata::ui::profile profile = cata::ui::current_profile();
            ImGui::PushID( static_cast<int>( type ) );
            const bool clicked = ImGui::Button(
                                     label, ImVec2( -1.0F, profile.row_compact ) );
            ImGui::PopID();
            if( clicked && !suppress_click ) {
                actions.push_back( { type, row } );
                return true;
            }
            return false;
        }

        void draw_rows( float footer_height ) {
            const cata::ui::profile profile = cata::ui::current_profile();
            if( ImGui::BeginChild( "##adaptive_safe_rows", ImVec2( 0.0F, -footer_height ),
                                   ImGuiChildFlags_Borders,
                                   ImGuiWindowFlags_AlwaysVerticalScrollbar ) ) {
                const bool suppress_click = handle_drag();
                if( ImGui::BeginTable( "##adaptive_safe_table", 8,
                                       ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                       ImGuiTableFlags_SizingStretchProp ) ) {
                    ImGui::TableSetupColumn( "#", ImGuiTableColumnFlags_WidthFixed,
                                             profile.minimum_target );
                    ImGui::TableSetupColumn( _( "Rules" ), ImGuiTableColumnFlags_WidthStretch, 0.30F );
                    ImGui::TableSetupColumn( _( "Attitude" ), ImGuiTableColumnFlags_WidthStretch, 0.13F );
                    ImGui::TableSetupColumn( _( "Dist" ), ImGuiTableColumnFlags_WidthStretch, 0.08F );
                    ImGui::TableSetupColumn( _( "B/W" ), ImGuiTableColumnFlags_WidthStretch, 0.12F );
                    ImGui::TableSetupColumn( _( "Category" ), ImGuiTableColumnFlags_WidthStretch, 0.12F );
                    ImGui::TableSetupColumn( _( "Mode" ), ImGuiTableColumnFlags_WidthStretch, 0.12F );
                    ImGui::TableSetupColumn( _( "Active" ), ImGuiTableColumnFlags_WidthStretch, 0.13F );
                    ImGui::TableHeadersRow();
                    for( const adaptive_safemode_row &row : snapshot.rows ) {
                        ImGui::PushID( row.index );
                        ImGui::TableNextRow( ImGuiTableRowFlags_None, profile.row_normal );
                        ImGui::TableSetColumnIndex( 0 );
                        ImGui::Text( "%d", row.index + 1 );
                        ImGui::TableSetColumnIndex( 1 );
                        const bool selected = row.index == snapshot.selected_row;
                        const std::string rule_label = ( row.rule.empty() ? _( "<empty rule>" ) : row.rule ) +
                                                       "###adaptive_safe_rule";
                        if( ImGui::Selectable( rule_label.c_str(), selected,
                                               ImGuiSelectableFlags_None,
                                               ImVec2( 0.0F, profile.row_compact ) ) &&
                            !suppress_click ) {
                            actions.push_back( { adaptive_safemode_action_type::select_row, row.index } );
                        }
                        ImGui::TableSetColumnIndex( 2 );
                        field_button( row.attitude.c_str(), adaptive_safemode_action_type::toggle_attitude,
                                      row.index, suppress_click );
                        ImGui::TableSetColumnIndex( 3 );
                        field_button( row.proximity.c_str(), adaptive_safemode_action_type::edit_proximity,
                                      row.index, suppress_click );
                        ImGui::TableSetColumnIndex( 4 );
                        field_button( row.list.c_str(), adaptive_safemode_action_type::toggle_list,
                                      row.index, suppress_click );
                        ImGui::TableSetColumnIndex( 5 );
                        field_button( row.category.c_str(), adaptive_safemode_action_type::toggle_category,
                                      row.index, suppress_click );
                        ImGui::TableSetColumnIndex( 6 );
                        field_button( row.movement.c_str(), adaptive_safemode_action_type::toggle_movement,
                                      row.index, suppress_click );
                        ImGui::TableSetColumnIndex( 7 );
                        field_button( row.active ? _( "Enabled" ) : _( "Disabled" ),
                                      adaptive_safemode_action_type::toggle_active,
                                      row.index, suppress_click );
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
            }
            ImGui::EndChild();
        }

        void draw_toolbar() {
            const cata::ui::profile profile = cata::ui::current_profile();
            const std::array<std::pair<adaptive_safemode_action_type, const char *>, 9> buttons = {{
                    { adaptive_safemode_action_type::add_default, _( "Defaults" ) },
                    { adaptive_safemode_action_type::add, _( "Add" ) },
                    { adaptive_safemode_action_type::edit_rule, _( "Edit" ) },
                    { adaptive_safemode_action_type::remove, _( "Remove" ) },
                    { adaptive_safemode_action_type::copy, _( "Copy" ) },
                    { adaptive_safemode_action_type::move_up, _( "Up" ) },
                    { adaptive_safemode_action_type::move_down, _( "Down" ) },
                    { adaptive_safemode_action_type::swap_tab, _( "Move" ) },
                    { adaptive_safemode_action_type::close, _( "Back" ) },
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
                const bool needs_row = buttons[index].first != adaptive_safemode_action_type::add_default &&
                                       buttons[index].first != adaptive_safemode_action_type::add &&
                                       buttons[index].first != adaptive_safemode_action_type::close;
                const bool disabled = ( needs_row && snapshot.rows.empty() ) ||
                                      ( buttons[index].first == adaptive_safemode_action_type::swap_tab &&
                                        !snapshot.can_swap );
                if( disabled ) {
                    ImGui::BeginDisabled();
                }
                if( ImGui::Button( buttons[index].second,
                                   ImVec2( width, profile.row_normal ) ) ) {
                    actions.push_back( { buttons[index].first, snapshot.selected_row } );
                }
                if( disabled ) {
                    ImGui::EndDisabled();
                }
            }
        }
};
} // namespace
#endif

namespace
{
constexpr int safemode_header_height = 5;
constexpr int safemode_num_columns = 6;

enum safemode_column : int {
    COLUMN_RULE,
    COLUMN_ATTITUDE,
    COLUMN_PROXIMITY,
    COLUMN_WHITE_BLACKLIST,
    COLUMN_CATEGORY,
    COLUMN_MOVEMENT_MODE
};

struct safemode_curses_state {
    std::string custom_name;
    int content_height = 0;
    catacurses::window w_border;
    catacurses::window w_header;
    catacurses::window w;
    ui_adaptor ui;
    int tab = 0;
    int line = 0;
    int column = 0;
    int start_pos = 0;
    bool changes_made = false;
    Character &player_character;

    safemode_curses_state( std::string name_in, Character &pc_in ) :
        custom_name( std::move( name_in ) ), player_character( pc_in ) {}
};
} // namespace

struct safemode_ui_access {
    static void init_curses_windows( safemode_curses_state &st, ui_adaptor &ui ) {
        st.content_height = TERMY - 2 - safemode_header_height;
        const int min_screen_width = std::max( FULL_SCREEN_WIDTH, TERMX / 2 );
        const int offset = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - min_screen_width ) / 2 : 0;

        st.w_border = catacurses::newwin( TERMY, min_screen_width, point( offset, 0 ) );
        st.w_header = catacurses::newwin( 10, min_screen_width - 2, point( 1 + offset, 1 ) );
        st.w = catacurses::newwin( st.content_height, min_screen_width - 2,
                                   point( 1 + offset, safemode_header_height + 1 ) );

        ui.position_from_window( st.w_border );
    }

    static void draw_curses_chrome(
        const safemode_curses_state &st, std::map<int, int> &column_pos,
        std::map<int, int> &column_width ) {
        const int free_space = ( getmaxx( st.w_border ) - FULL_SCREEN_WIDTH ) / 5;
        column_width[COLUMN_RULE] = std::min( 30, 27 + free_space );
        column_width[COLUMN_ATTITUDE] = std::min( 15, 11 + free_space );
        column_width[COLUMN_PROXIMITY] = 6;
        column_width[COLUMN_WHITE_BLACKLIST] = std::min( 16, 11 + free_space );
        column_width[COLUMN_CATEGORY] = std::min( 15, 11 + free_space );

        column_pos[COLUMN_RULE] = 4;
        column_pos[COLUMN_ATTITUDE] = column_pos[COLUMN_RULE] + column_width[COLUMN_RULE];
        column_pos[COLUMN_PROXIMITY] = column_pos[COLUMN_ATTITUDE] + column_width[COLUMN_ATTITUDE];
        column_pos[COLUMN_WHITE_BLACKLIST] = column_pos[COLUMN_PROXIMITY] + column_width[COLUMN_PROXIMITY];
        column_pos[COLUMN_CATEGORY] = column_pos[COLUMN_WHITE_BLACKLIST] +
                                      column_width[COLUMN_WHITE_BLACKLIST];
        column_pos[COLUMN_MOVEMENT_MODE] = column_pos[COLUMN_CATEGORY] + column_width[COLUMN_CATEGORY];
        column_width[COLUMN_MOVEMENT_MODE] = getmaxx( st.w_border ) - column_pos[COLUMN_MOVEMENT_MODE] - 2;

        draw_border( st.w_border, BORDER_COLOR, st.custom_name );
        wattron( st.w_border, c_light_gray );
        mvwaddch( st.w_border, point( 0, 4 ), LINE_XXXO ); // |-
        mvwaddch( st.w_border, point( getmaxx( st.w_border ) - 1, 4 ), LINE_XOXX ); // -|
        for( auto &col : column_pos ) {
            mvwaddch( st.w_border, point( col.second + 1, TERMY - 1 ), LINE_XXOX ); // _|_
        }
        wattroff( st.w_border, c_light_gray );
        wnoutrefresh( st.w_border );

        static const std::vector<std::string> hotkeys = {{
                translate_marker( "<A>dd" ), translate_marker( "<R>emove" ),
                translate_marker( "<C>opy" ), translate_marker( "<M>ove" ),
                translate_marker( "<E>nable" ), translate_marker( "<D>isable" ),
                translate_marker( "<T>est" )
            }
        };
        int tmpx = 0;
        for( const std::string &hotkey : hotkeys ) {
            tmpx += shortcut_print( st.w_header, point( tmpx, 0 ), c_white, c_light_green, _( hotkey ) ) + 2;
        }
        tmpx = 0;
        tmpx += shortcut_print( st.w_header, point( tmpx, 1 ), c_white, c_light_green,
                                _( "<+-> Move up/down" ) ) + 2;
        tmpx += shortcut_print( st.w_header, point( tmpx, 1 ), c_white, c_light_green,
                                _( "<Enter>-Edit" ) ) + 2;
        shortcut_print( st.w_header, point( tmpx, 1 ), c_white, c_light_green, _( "<Tab>-Switch Page" ) );
        mvwhline( st.w_header, point( 0, 3 ), c_light_gray, LINE_OXOX,
                  getmaxx( st.w_header ) ); // Draw line under header

        int locx = 0;
        const std::string safe_mode_enabled_text = _( "Safe mode enabled:" );
        mvwprintz( st.w_header, point( locx, 2 ), c_white, safe_mode_enabled_text );
        locx += utf8_width( safe_mode_enabled_text );
        shortcut_print( st.w_header, point( locx + 1, 2 ),
                        ( g->sim_world().safe_mode == SAFE_MODE_ON ? c_light_green : c_light_red ), c_white,
                        ( g->sim_world().safe_mode == SAFE_MODE_ON ? _( "True" ) : _( "False" ) ) );

        wattron( st.w_header, c_light_gray );
        for( auto &pos : column_pos ) {
            mvwaddch( st.w_header, point( pos.second, 3 ), LINE_OXXX ); // ^|^
            mvwaddch( st.w_header, point( pos.second, 4 ), LINE_XOXO ); // |
        }
        wattroff( st.w_header, c_light_gray );

        locx = getmaxx( st.w_header ) / 2 - 15;
        locx += shortcut_print( st.w_header, point( locx, 3 ), c_white,
                                ( st.tab == safemode::GLOBAL_TAB ) ? hilite( c_white ) : c_white,
                                _( "[<Global>]" ) ) + 1;
        shortcut_print( st.w_header, point( locx, 3 ), c_white,
                        ( st.tab == safemode::CHARACTER_TAB ) ? hilite( c_white ) : c_white,
                        _( "[<Character>]" ) );

        mvwprintz( st.w_header, point( 1, 4 ), c_white, " #" );
        mvwprintz( st.w_header, point( column_pos[COLUMN_RULE] + 4, 4 ), c_white, _( "Rules" ) );
        mvwprintz( st.w_header, point( column_pos[COLUMN_ATTITUDE] + 2, 4 ), c_white, _( "Attitude" ) );
        mvwprintz( st.w_header, point( column_pos[COLUMN_PROXIMITY] + 2, 4 ), c_white, _( "Dist" ) );
        mvwprintz( st.w_header, point( column_pos[COLUMN_WHITE_BLACKLIST] + 2, 4 ), c_white, _( "B/W" ) );
        mvwprintz( st.w_header, point( column_pos[COLUMN_CATEGORY] + 2, 4 ), c_white, _( "Category" ) );
        mvwprintz( st.w_header, point( column_pos[COLUMN_MOVEMENT_MODE] + 2, 4 ), c_white, _( "Mode" ) );
        wnoutrefresh( st.w_header );
    }

    static void draw_curses_rows( safemode &self, safemode_curses_state &st ) {
        std::map<int, int> column_width;
        std::map<int, int> column_pos;
        draw_curses_chrome( st, column_pos, column_width );

        // Clear the lines
        mvwrectf( st.w, point::zero, c_black, ' ', getmaxx( st.w ) - 1, st.content_height );
        for( auto &pos : column_pos ) {
            mvwvline( st.w, point( pos.second, 0 ), c_light_gray, LINE_XOXO, st.content_height ); // |
        }

        auto &current_tab = st.tab == safemode::GLOBAL_TAB ? self.global_rules : self.character_rules;

        if( st.tab == safemode::CHARACTER_TAB && st.player_character.identity().name.empty() ) {
            self.character_rules.clear();
            mvwprintz( st.w, point( 15, 8 ), c_white, _( "Please load a character first to use this page!" ) );
        } else if( self.empty() ) {
            mvwprintz( st.w, point( 15, 8 ), c_white, _( "Safe mode manager is currently inactive." ) );
            mvwprintz( st.w, point( 15, 9 ), c_white, _( "Default rules are used.  Add a rule to activate." ) );
            mvwprintz( st.w, point( 15, 10 ), c_white,
                       _( "Press ~ to add a default ruleset to get started." ) );
        }

        draw_scrollbar( st.w_border, st.line, st.content_height, current_tab.size(), point( 0, 6 ) );
        wnoutrefresh( st.w_border );

        calcStartPos( st.start_pos, st.line, st.content_height, current_tab.size() );

        const int end_i = std::min( static_cast<int>( current_tab.size() ),
                                    st.start_pos + std::min( st.content_height, static_cast<int>( current_tab.size() ) ) );
        for( int i = st.start_pos; i < end_i; i++ ) {
            const safemode::rules_class &rule = current_tab[i];
            const nc_color line_color = rule.active ? c_white : c_light_gray;
            mvwprintz( st.w, point( 0, i - st.start_pos ), line_color, "%3d", i + 1 );
            mvwprintz( st.w, point( 5, i - st.start_pos ), c_yellow, st.line == i ? ">> " : "   " );

            auto draw_column = [&]( safemode_column column_in, const std::string & text_in ) {
                trim_and_print( st.w, point( column_pos[column_in] + 2, i - st.start_pos ),
                                column_width[column_in] - 2,
                                ( st.line == i && st.column == column_in ) ? hilite( line_color ) : line_color,
                                text_in );
            };

            draw_column( COLUMN_RULE, rule.rule.empty() ? _( "<empty rule>" ) : rule.rule );
            draw_column( COLUMN_ATTITUDE, ( rule.category == safemode::Categories::HOSTILE_SPOTTED ) ?
                         Creature::get_attitude_ui_data( rule.attitude ).first.translated() : "---" );
            draw_column( COLUMN_PROXIMITY, ( ( rule.category == safemode::Categories::SOUND ) ||
                                             !rule.whitelist ) ? std::to_string( rule.proximity ) : "---" );
            draw_column( COLUMN_WHITE_BLACKLIST, rule.whitelist ? _( "Whitelist" ) : _( "Blacklist" ) );
            draw_column( COLUMN_CATEGORY, ( rule.category == safemode::Categories::SOUND ) ? _( "Sound" ) :
                         _( "Hostile" ) );
            draw_column( COLUMN_MOVEMENT_MODE,
                         ( rule.movement_mode == safemode::MovementModes::WALKING ) ? _( "Walking" ) :
                         ( ( rule.movement_mode == safemode::MovementModes::DRIVING ) ? _( "Driving" ) : _( "Both" ) ) );
        }
        wnoutrefresh( st.w );
    }

    static std::string prompt_curses_rule_string( safemode::rules_class &target ) {
        catacurses::window w_help;
        ui_adaptor help_ui;
        const auto init_help_window = [&]( ui_adaptor & h_ui ) {
            const point offset( TERMX > FULL_SCREEN_WIDTH ? ( TERMX - FULL_SCREEN_WIDTH ) / 2 : 0,
                                TERMY > FULL_SCREEN_HEIGHT ? ( TERMY - FULL_SCREEN_HEIGHT ) / 2 : 0 );
            w_help = catacurses::newwin( FULL_SCREEN_HEIGHT / 2 - 2, FULL_SCREEN_WIDTH * 3 / 4,
                                         offset + point( 19 / 2, 7 + FULL_SCREEN_HEIGHT / 2 / 2 ) );
            h_ui.position_from_window( w_help );
        };
        init_help_window( help_ui );
        help_ui.on_screen_resize( init_help_window );

        help_ui.on_redraw( [&]( const ui_adaptor & ) {
            if( target.category == safemode::Categories::HOSTILE_SPOTTED ) {
                // NOLINTNEXTLINE(cata-use-named-point-constants)
                fold_and_print( w_help, point( 1, 1 ), 999, c_white,
                                _( "* is used as a Wildcard.  A few Examples:\n"
                                   "\n"
                                   "human          matches every NPC\n"
                                   "zombie         matches the monster name exactly\n"
                                   "acidic zo*     matches monsters beginning with 'acidic zo'\n"
                                   "*mbie          matches monsters ending with 'mbie'\n"
                                   "*cid*zo*ie     multiple * are allowed\n"
                                   "AcI*zO*iE      case insensitive search" ) );
            } else if( target.category == safemode::Categories::SOUND ) {
                // NOLINTNEXTLINE(cata-use-named-point-constants)
                fold_and_print( w_help, point( 1, 1 ), 999, c_white,
                                _( "* is used as a Wildcard.  A few Examples:\n"
                                   "\n"
                                   "footsteps      matches the sound name exactly\n"
                                   "a loud ba*     matches sounds beginning with 'a loud ba'\n"
                                   "*losion!       matches sounds ending with 'losion!'\n"
                                   "a *oud*ba*     multiple * are allowed\n"
                                   "*LoU*bA*       case insensitive search" ) );
            }
            draw_border( w_help );
            wnoutrefresh( w_help );
        } );

        return wildcard_trim_rule( string_input_popup()
                                   .title( _( "Safe Mode Rule:" ) )
                                   .width( 30 )
                                   .text( target.rule )
                                   .query_string() );
    }

    static Creature::Attitude cycle_attitude( const Creature::Attitude attitude ) {
        switch( attitude ) {
            case Creature::Attitude::HOSTILE:
                return Creature::Attitude::NEUTRAL;
            case Creature::Attitude::NEUTRAL:
                return Creature::Attitude::FRIENDLY;
            case Creature::Attitude::FRIENDLY:
                return Creature::Attitude::ANY;
            case Creature::Attitude::ANY:
                return Creature::Attitude::HOSTILE;
        }
        return Creature::Attitude::HOSTILE;
    }

    static safemode::MovementModes cycle_movement( const safemode::MovementModes mode ) {
        switch( mode ) {
            case safemode::MovementModes::WALKING:
                return safemode::MovementModes::DRIVING;
            case safemode::MovementModes::DRIVING:
                return safemode::MovementModes::BOTH;
            case safemode::MovementModes::BOTH:
                return safemode::MovementModes::WALKING;
        }
        return safemode::MovementModes::WALKING;
    }

    static void confirm_curses_cell(
        safemode_curses_state &st, std::vector<safemode::rules_class> &current_tab ) {
        st.changes_made = true;
        safemode::rules_class &entry = current_tab[st.line];
        if( st.column == COLUMN_RULE ) {
            entry.rule = prompt_curses_rule_string( entry );
        } else if( st.column == COLUMN_WHITE_BLACKLIST ) {
            entry.whitelist = !entry.whitelist;
        } else if( st.column == COLUMN_CATEGORY ) {
            entry.category = entry.category == safemode::Categories::HOSTILE_SPOTTED ?
                             safemode::Categories::SOUND : safemode::Categories::HOSTILE_SPOTTED;
        } else if( st.column == COLUMN_ATTITUDE ) {
            entry.attitude = cycle_attitude( entry.attitude );
        } else if( st.column == COLUMN_PROXIMITY && ( entry.category == safemode::Categories::SOUND ||
                   !entry.whitelist ) ) {
            const std::string text = string_input_popup()
                                     .title( _( "Proximity Distance (0=max view distance)" ) )
                                     .width( 4 )
                                     .text( std::to_string( entry.proximity ) )
                                     .description( _( "Option: " ) + std::to_string( get_option<int>( "SAFEMODEPROXIMITY" ) ) +
                                                   " " + get_options().get_option( "SAFEMODEPROXIMITY" ).getDefaultText() )
                                     .max_length( 3 )
                                     .only_digits( true )
                                     .query_string();
            if( text.empty() ) {
                entry.proximity = get_option<int>( "SAFEMODEPROXIMITY" );
            } else {
                //Let the options class handle the validity of the new value
                options_manager::cOpt temp_option = get_options().get_option( "SAFEMODEPROXIMITY" );
                temp_option.setValue( text );
                entry.proximity = temp_option.value_as<int>();
            }
        } else if( st.column == COLUMN_MOVEMENT_MODE ) {
            entry.movement_mode = cycle_movement( entry.movement_mode );
        }
    }

    static bool handle_curses_action(
        safemode &self, safemode_curses_state &st, const std::string &action ) {
        auto &current_tab = st.tab == safemode::GLOBAL_TAB ? self.global_rules : self.character_rules;
        const int recmax = static_cast<int>( current_tab.size() );
        const int scroll_rate = recmax > 20 ? 10 : 3;

        if( action == "NEXT_TAB" ) {
            st.tab = ( st.tab + 1 ) % safemode::MAX_TAB;
            st.line = 0;
        } else if( action == "PREV_TAB" ) {
            st.tab = st.tab > 0 ? st.tab - 1 : safemode::MAX_TAB - 1;
            st.line = 0;
        } else if( action == "QUIT" ) {
            return true;
        } else if( ( st.tab == safemode::CHARACTER_TAB && st.player_character.identity().name.empty() )
                   || navigate_ui_list( action, st.line, scroll_rate, recmax, true ) ) {
            // NO FURTHER ACTION REQUIRED
        } else if( action == "ADD_DEFAULT_RULESET" ) {
            st.changes_made = true;
            current_tab.emplace_back( "*", true, false, Creature::Attitude::HOSTILE,
                                      get_option<int>( "SAFEMODEPROXIMITY" ),
                                      safemode::Categories::HOSTILE_SPOTTED, safemode::MovementModes::BOTH );
            current_tab.emplace_back( "*", true, true, Creature::Attitude::HOSTILE, 5,
                                      safemode::Categories::SOUND, safemode::MovementModes::BOTH );
            st.line = current_tab.size() - 1;
        } else if( action == "ADD_RULE" ) {
            st.changes_made = true;
            current_tab.emplace_back( "", true, false, Creature::Attitude::HOSTILE,
                                      get_option<int>( "SAFEMODEPROXIMITY" ),
                                      safemode::Categories::HOSTILE_SPOTTED, safemode::MovementModes::BOTH );
            st.line = current_tab.size() - 1;
        } else if( action == "REMOVE_RULE" && !current_tab.empty() ) {
            st.changes_made = true;
            current_tab.erase( current_tab.begin() + st.line );
            st.line = std::max( 0, std::min( st.line, static_cast<int>( current_tab.size() ) - 1 ) );
        } else if( action == "COPY_RULE" && !current_tab.empty() ) {
            st.changes_made = true;
            current_tab.push_back( current_tab[st.line] );
            st.line = current_tab.size() - 1;
        } else if( action == "SWAP_RULE_GLOBAL_CHAR" && !current_tab.empty() ) {
            if( ( st.tab == safemode::GLOBAL_TAB && !st.player_character.identity().name.empty() ) ||
                st.tab == safemode::CHARACTER_TAB ) {
                st.changes_made = true;
                auto &to_rules = st.tab == safemode::GLOBAL_TAB ? self.character_rules : self.global_rules;
                to_rules.push_back( current_tab[st.line] );
                current_tab.erase( current_tab.begin() + st.line );
                st.line = to_rules.size() - 1;
                st.tab = st.tab == safemode::GLOBAL_TAB ? safemode::CHARACTER_TAB : safemode::GLOBAL_TAB;
            }
        } else if( action == "CONFIRM" && !current_tab.empty() ) {
            confirm_curses_cell( st, current_tab );
        } else if( action == "ENABLE_RULE" && !current_tab.empty() ) {
            st.changes_made = true;
            current_tab[st.line].active = true;
        } else if( action == "DISABLE_RULE" && !current_tab.empty() ) {
            st.changes_made = true;
            current_tab[st.line].active = false;
        } else if( action == "LEFT" || action == "RIGHT" ) {
            st.column = inc_clamp_wrap( st.column, action == "RIGHT", safemode_num_columns );
        } else if( action == "MOVE_RULE_UP" && !current_tab.empty() ) {
            st.changes_made = true;
            if( st.line + 1 < static_cast<int>( current_tab.size() ) ) {
                std::swap( current_tab[st.line], current_tab[st.line + 1] );
                st.line++;
                st.column = 0;
            }
        } else if( action == "MOVE_RULE_DOWN" && !current_tab.empty() ) {
            st.changes_made = true;
            if( st.line > 0 ) {
                std::swap( current_tab[st.line], current_tab[st.line - 1] );
                st.line--;
                st.column = 0;
            }
        } else if( action == "TEST_RULE" && !current_tab.empty() ) {
            self.test_pattern( st.tab, st.line );
        }
        return false;
    }

    static void commit_changes(
        safemode &self, const bool is_safemode_in, const bool character_available,
        const std::vector<safemode::rules_class> &global_rules_old,
        const std::vector<safemode::rules_class> &character_rules_old ) {
        if( query_yn( _( "Save changes?" ) ) ) {
            if( is_safemode_in ) {
                self.save_global();
                if( character_available ) {
                    self.save_character( g != nullptr ? &g->runtime() : nullptr );
                }
            } else {
                self.create_rules();
            }
        } else {
            self.global_rules = global_rules_old;
            self.character_rules = character_rules_old;
        }
    }

#if defined(__ANDROID__)
    struct adaptive_state {
        int selected_tab = safemode::GLOBAL_TAB;
        int selected_row = 0;
        bool changes_made = false;
        bool done = false;
        bool character_available = false;
        bool is_safemode = true;
    };

    static adaptive_safemode_snapshot build_adaptive_snapshot(
        const safemode &self, const adaptive_state &st, const std::string &custom_name ) {
        const auto &current_rules = st.selected_tab == safemode::GLOBAL_TAB ?
                                    self.global_rules : self.character_rules;
        adaptive_safemode_snapshot snapshot;
        snapshot.title = custom_name;
        snapshot.tabs = { _( "Global" ), _( "Character" ) };
        snapshot.selected_tab = st.selected_tab;
        snapshot.selected_row = st.selected_row;
        snapshot.character_available = st.character_available;
        snapshot.can_swap = st.is_safemode && st.character_available && !current_rules.empty();
        for( size_t index = 0; index < current_rules.size(); ++index ) {
            const safemode::rules_class &entry = current_rules[index];
            const bool hostile = entry.category == safemode::Categories::HOSTILE_SPOTTED;
            snapshot.rows.push_back( {
                static_cast<int>( index ),
                entry.rule,
                hostile ? Creature::get_attitude_ui_data( entry.attitude ).first.translated() : "---",
                ( entry.category == safemode::Categories::SOUND || !entry.whitelist ) ?
                std::to_string( entry.proximity ) : "---",
                entry.whitelist ? _( "Whitelist" ) : _( "Blacklist" ),
                entry.category == safemode::Categories::SOUND ? _( "Sound" ) : _( "Hostile" ),
                entry.movement_mode == safemode::MovementModes::WALKING ? _( "Walking" ) :
                entry.movement_mode == safemode::MovementModes::DRIVING ? _( "Driving" ) : _( "Both" ),
                entry.active
            } );
        }
        return snapshot;
    }

    static bool edit_adaptive_rule( safemode::rules_class &target, bool &changes_made ) {
#if defined(__ANDROID__)
        const std::optional<std::string> value = android_native_ui::text_input(
                    _( "Safe Mode Rule:" ), target.rule, 120 );
#else
        string_input_popup popup;
        popup.title( _( "Safe Mode Rule:" ) ).text( target.rule ).max_length( 120 );
        const std::string edited = popup.query_string();
        const std::optional<std::string> value = popup.canceled() ? std::nullopt :
                std::optional<std::string>( edited );
#endif
        if( value ) {
            const std::string new_rule = wildcard_trim_rule( *value );
            if( new_rule != target.rule ) {
                target.rule = new_rule;
                changes_made = true;
            }
        }
        return value.has_value();
    }

    static void edit_adaptive_proximity( safemode::rules_class &entry, bool &changes_made ) {
        if( entry.category != safemode::Categories::SOUND && entry.whitelist ) {
            return;
        }
#if defined(__ANDROID__)
        const std::optional<std::string> value = android_native_ui::text_input(
                    _( "Proximity Distance (0=max view distance)" ),
                    std::to_string( entry.proximity ), 3 );
#else
        string_input_popup popup;
        popup.title( _( "Proximity Distance (0=max view distance)" ) )
        .text( std::to_string( entry.proximity ) ).max_length( 3 ).only_digits( true );
        const std::string edited = popup.query_string();
        const std::optional<std::string> value = popup.canceled() ? std::nullopt :
                std::optional<std::string>( edited );
#endif
        if( !value ) {
            return;
        }
        options_manager::cOpt option = get_options().get_option( "SAFEMODEPROXIMITY" );
        option.setValue( value->empty() ?
                         std::to_string( get_option<int>( "SAFEMODEPROXIMITY" ) ) : *value );
        const int proximity = option.value_as<int>();
        if( proximity != entry.proximity ) {
            entry.proximity = proximity;
            changes_made = true;
        }
    }

    static void apply_adaptive_rule_field_action(
        std::vector<safemode::rules_class> &current_rules, adaptive_state &st,
        const adaptive_safemode_action_type type ) {
        safemode::rules_class &entry = current_rules[st.selected_row];
        switch( type ) {
            case adaptive_safemode_action_type::edit_rule:
                edit_adaptive_rule( entry, st.changes_made );
                break;
            case adaptive_safemode_action_type::toggle_active:
                entry.active = !entry.active;
                st.changes_made = true;
                break;
            case adaptive_safemode_action_type::toggle_list:
                entry.whitelist = !entry.whitelist;
                st.changes_made = true;
                break;
            case adaptive_safemode_action_type::toggle_category:
                entry.category = entry.category == safemode::Categories::HOSTILE_SPOTTED ?
                                 safemode::Categories::SOUND : safemode::Categories::HOSTILE_SPOTTED;
                st.changes_made = true;
                break;
            case adaptive_safemode_action_type::toggle_attitude:
                if( entry.category == safemode::Categories::HOSTILE_SPOTTED ) {
                    entry.attitude = cycle_attitude( entry.attitude );
                    st.changes_made = true;
                }
                break;
            case adaptive_safemode_action_type::edit_proximity:
                edit_adaptive_proximity( entry, st.changes_made );
                break;
            case adaptive_safemode_action_type::toggle_movement:
                entry.movement_mode = cycle_movement( entry.movement_mode );
                st.changes_made = true;
                break;
            default:
                break;
        }
    }

    static void apply_adaptive_action(
        safemode &self, adaptive_state &st, const adaptive_safemode_action &ui_action ) {
        auto &current_rules = st.selected_tab == safemode::GLOBAL_TAB ?
                              self.global_rules : self.character_rules;
        const bool can_swap = st.is_safemode && st.character_available && !current_rules.empty();
        switch( ui_action.type ) {
            case adaptive_safemode_action_type::select_tab:
                if( ui_action.index == safemode::GLOBAL_TAB || st.character_available ) {
                    st.selected_tab = std::clamp( ui_action.index,
                                                  static_cast<int>( safemode::GLOBAL_TAB ),
                                                  static_cast<int>( safemode::CHARACTER_TAB ) );
                    st.selected_row = 0;
                }
                break;
            case adaptive_safemode_action_type::select_row:
                st.selected_row = ui_action.index;
                break;
            case adaptive_safemode_action_type::add_default:
                current_rules.emplace_back( "*", true, false, Creature::Attitude::HOSTILE,
                                            get_option<int>( "SAFEMODEPROXIMITY" ),
                                            safemode::Categories::HOSTILE_SPOTTED, safemode::MovementModes::BOTH );
                current_rules.emplace_back( "*", true, true, Creature::Attitude::HOSTILE, 5,
                                            safemode::Categories::SOUND, safemode::MovementModes::BOTH );
                st.selected_row = static_cast<int>( current_rules.size() ) - 1;
                st.changes_made = true;
                break;
            case adaptive_safemode_action_type::add: {
                safemode::rules_class new_rule( "", true, false, Creature::Attitude::HOSTILE,
                                                get_option<int>( "SAFEMODEPROXIMITY" ),
                                                safemode::Categories::HOSTILE_SPOTTED, safemode::MovementModes::BOTH );
                if( edit_adaptive_rule( new_rule, st.changes_made ) && !new_rule.rule.empty() ) {
                    current_rules.push_back( std::move( new_rule ) );
                    st.selected_row = static_cast<int>( current_rules.size() ) - 1;
                    st.changes_made = true;
                }
                break;
            }
            case adaptive_safemode_action_type::remove:
                if( !current_rules.empty() ) {
                    current_rules.erase( current_rules.begin() + st.selected_row );
                    st.selected_row = std::max( 0, st.selected_row - 1 );
                    st.changes_made = true;
                }
                break;
            case adaptive_safemode_action_type::copy:
                if( !current_rules.empty() ) {
                    current_rules.push_back( current_rules[st.selected_row] );
                    st.selected_row = static_cast<int>( current_rules.size() ) - 1;
                    st.changes_made = true;
                }
                break;
            case adaptive_safemode_action_type::move_up:
                if( st.selected_row > 0 ) {
                    std::swap( current_rules[st.selected_row], current_rules[st.selected_row - 1] );
                    --st.selected_row;
                    st.changes_made = true;
                }
                break;
            case adaptive_safemode_action_type::move_down:
                if( st.selected_row + 1 < static_cast<int>( current_rules.size() ) ) {
                    std::swap( current_rules[st.selected_row], current_rules[st.selected_row + 1] );
                    ++st.selected_row;
                    st.changes_made = true;
                }
                break;
            case adaptive_safemode_action_type::swap_tab:
                if( can_swap ) {
                    const int destination = st.selected_tab == safemode::GLOBAL_TAB ?
                                            safemode::CHARACTER_TAB : safemode::GLOBAL_TAB;
                    auto &destination_rules = destination == safemode::GLOBAL_TAB ?
                                              self.global_rules : self.character_rules;
                    destination_rules.push_back( current_rules[st.selected_row] );
                    current_rules.erase( current_rules.begin() + st.selected_row );
                    st.selected_tab = destination;
                    st.selected_row = static_cast<int>( destination_rules.size() ) - 1;
                    st.changes_made = true;
                }
                break;
            case adaptive_safemode_action_type::close:
                st.done = true;
                break;
            default:
                if( !current_rules.empty() ) {
                    apply_adaptive_rule_field_action( current_rules, st, ui_action.type );
                }
                break;
        }
    }
#endif
};

void safemode::show()
{
    show( _( "Safe mode manager" ), true );
}

void safemode::show( const std::string &custom_name_in, bool is_safemode_in )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        show_imgui( custom_name_in, is_safemode_in );
        return;
    }
#endif
    const auto global_rules_old = global_rules;
    const auto character_rules_old = character_rules;
    safemode_curses_state st( custom_name_in, get_player_character() );
    st.tab = GLOBAL_TAB;

    safemode_ui_access::init_curses_windows( st, st.ui );
    st.ui.on_screen_resize( [&st]( ui_adaptor & ui ) {
        safemode_ui_access::init_curses_windows( st, ui );
    } );

    input_context ctxt( "SAFEMODE" );
    ctxt.register_navigate_ui_list();
    ctxt.register_leftright();
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "NEXT_TAB" );
    ctxt.register_action( "PREV_TAB" );
    ctxt.register_action( "ADD_DEFAULT_RULESET" );
    ctxt.register_action( "ADD_RULE" );
    ctxt.register_action( "REMOVE_RULE" );
    ctxt.register_action( "COPY_RULE" );
    ctxt.register_action( "ENABLE_RULE" );
    ctxt.register_action( "DISABLE_RULE" );
    ctxt.register_action( "MOVE_RULE_UP" );
    ctxt.register_action( "MOVE_RULE_DOWN" );
    ctxt.register_action( "TEST_RULE" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    if( is_safemode_in ) {
        ctxt.register_action( "SWAP_RULE_GLOBAL_CHAR" );
    }

    st.ui.on_redraw( [this, &st]( const ui_adaptor & ) {
        safemode_ui_access::draw_curses_rows( *this, st );
    } );

    while( true ) {
        ui_manager::redraw();
        if( safemode_ui_access::handle_curses_action( *this, st, ctxt.handle_input() ) ) {
            break;
        }
    }

    if( st.changes_made ) {
        safemode_ui_access::commit_changes(
            *this, is_safemode_in, !st.player_character.identity().name.empty(),
            global_rules_old, character_rules_old );
    }
}

#if defined(__ANDROID__)
void safemode::show_imgui( const std::string &custom_name, bool is_safemode )
{
    const auto global_rules_old = global_rules;
    const auto character_rules_old = character_rules;
    safemode_ui_access::adaptive_state st;
    st.selected_tab = GLOBAL_TAB;
    st.character_available = !get_player_character().identity().name.empty();
    st.is_safemode = is_safemode;

    adaptive_safemode_ui viewer;
    input_context ctxt( "SAFEMODE" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );

    while( !st.done ) {
        auto &current_rules = st.selected_tab == GLOBAL_TAB ? global_rules : character_rules;
        st.selected_row = current_rules.empty() ? 0 :
                          std::clamp( st.selected_row, 0, static_cast<int>( current_rules.size() ) - 1 );

        viewer.set_snapshot( safemode_ui_access::build_adaptive_snapshot( *this, st, custom_name ) );
        ui_manager::redraw();

        const std::optional<adaptive_safemode_action> ui_action = viewer.take_action();
        if( !ui_action ) {
            if( ctxt.handle_input() == "QUIT" ) {
                st.done = true;
            }
            continue;
        }
        safemode_ui_access::apply_adaptive_action( *this, st, *ui_action );
    }

    if( st.changes_made ) {
        safemode_ui_access::commit_changes(
            *this, is_safemode, st.character_available,
            global_rules_old, character_rules_old );
    }
}
#endif

void safemode::test_pattern( const int tab_in, const int row_in )
{
    std::vector<std::string> creature_list;

    auto &temp_rules = ( tab_in == GLOBAL_TAB ) ? global_rules : character_rules;

    if( temp_rules[row_in].rule.empty() ) {
        return;
    }

    Character &player_character = get_player_character();
    if( player_character.identity().name.empty() ) {
        popup( _( "No monsters loaded.  Please start a game first." ) );
        return;
    }

    //Loop through all monster mtypes
    for( const mtype &mtype : MonsterGenerator::generator().get_all_mtypes() ) {
        std::string creature_name = mtype.nname();
        if( wildcard_match( creature_name, temp_rules[row_in].rule ) ) {
            creature_list.push_back( creature_name );
        }
    }

    int start_pos = 0;
    int content_height = 0;
    int content_width = 0;

    catacurses::window w_test_rule_border;
    catacurses::window w_test_rule_content;

    ui_adaptor ui;
    const auto init_windows = [&]( ui_adaptor & ui ) {
        const point offset( 15 + ( TERMX > FULL_SCREEN_WIDTH ? ( TERMX - FULL_SCREEN_WIDTH ) / 2 : 0 ),
                            5 + ( TERMY > FULL_SCREEN_HEIGHT ? ( TERMY - FULL_SCREEN_HEIGHT ) / 2 :
                                  0 ) );

        content_height = FULL_SCREEN_HEIGHT - 8;
        content_width = FULL_SCREEN_WIDTH - 30;

        w_test_rule_border = catacurses::newwin( content_height + 2, content_width,
                             offset );
        w_test_rule_content = catacurses::newwin( content_height, content_width - 2,
                              offset + point::south_east );

        ui.position_from_window( w_test_rule_border );
    };
    init_windows( ui );
    ui.on_screen_resize( init_windows );

    int nmatch = creature_list.size();
    const std::string buf = string_format( n_gettext( "%1$d monster matches: %2$s",
                                           "%1$d monsters match: %2$s",
                                           nmatch ), nmatch, temp_rules[row_in].rule.c_str() );

    int line = 0;

    input_context ctxt( "SAFEMODE_TEST" );
    ctxt.register_navigate_ui_list();
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );

    ui.on_redraw( [&]( const ui_adaptor & ) {
        draw_border( w_test_rule_border, BORDER_COLOR, buf, hilite( c_white ) );
        center_print( w_test_rule_border, content_height + 1, red_background( c_white ),
                      _( "Lists monsters regardless of their attitude." ) );

        wnoutrefresh( w_test_rule_border );

        // Clear the lines
        mvwrectf( w_test_rule_content, point::zero, c_black, ' ', 79, content_height );

        calcStartPos( start_pos, line, content_height, creature_list.size() );

        // display safe mode
        for( int i = start_pos; i < static_cast<int>( creature_list.size() ); i++ ) {
            if( i >= start_pos &&
                i < start_pos + std::min( content_height, static_cast<int>( creature_list.size() ) ) ) {
                nc_color line_color = c_white;

                mvwprintz( w_test_rule_content, point( 0, i - start_pos ), line_color, "%d", i + 1 );
                mvwprintz( w_test_rule_content, point( 4, i - start_pos ), line_color, "" );

                wprintz( w_test_rule_content, c_yellow, ( line == i ) ? ">> " : "   " );

                wprintz( w_test_rule_content, ( line == i ) ? hilite( line_color ) : line_color,
                         creature_list[i] );
            }
        }

        wnoutrefresh( w_test_rule_content );
    } );

    while( true ) {
        ui_manager::redraw();

        const int recmax = static_cast<int>( creature_list.size() );
        const int scroll_rate = recmax > 20 ? 10 : 3;
        const std::string action = ctxt.handle_input();
        if( navigate_ui_list( action, line, scroll_rate, recmax, true ) ) {
        } else if( action == "QUIT" ) {
            break;
        }
    }
}
