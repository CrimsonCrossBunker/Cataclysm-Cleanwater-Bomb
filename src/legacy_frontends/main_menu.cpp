#include "legacy_frontends/menus/main_menu.h"
#include "legacy_frontends/menus/main_menu_internal.h"

#include "domains/map/cuboid_rectangle.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/input_enums.h"
#include "domains/map/point.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque> // IWYU pragma: keep
#include <exception>
#include <functional>
#include <initializer_list>
#include <istream>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#if defined(EMSCRIPTEN)
    #include <emscripten.h>
#endif

#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/adaptive_imgui_dialog.h"
    #include "legacy_frontends/imgui/cata_imgui.h"
    #include "imgui/imgui.h"
#endif

#define MP_ENABLED

#include "core/android_ui_mode.h"
#include "domains/items/auto_pickup.h"
#include "avatar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/filesystem.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/game/gamemode.h"
#include "domains/systems/get_version.h"
#include "domains/systems/help.h"
#include "legacy_frontends/imgui/imgui_demo.h"
#include "domains/systems/localized_comparator.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapsharing.h"
#include "domains/systems/messages.h"
#ifdef MP_ENABLED
    #include "session/multiplayer/mp_gamestate.h"
#endif
#include "legacy_frontends/audio/music.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/systems/rng.h"
#include "domains/systems/safemode_ui.h"
#include "domains/savegame/save_snapshot.h"
#include "domains/systems/scenario.h"
#include "legacy_frontends/audio/sdlsound.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/ui_profile.h" // IWYU pragma: keep
#include "legacy_frontends/menus/ui_style_picker.h"
#include "legacy_frontends/menus/uilist.h"
#include "domains/systems/wcwidth.h"
#include "domains/game/worldfactory.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/worldfactory_ui.h"
#include "domains/character/char_progression_social_ops.h"

static const mod_id MOD_INFORMATION_ccb( "ccb" );
static const mod_id MOD_INFORMATION_dda_tutorial( "dda_tutorial" );


#if defined(__ANDROID__)
namespace
{
class document_viewer : public cataimgui::window
{
    public:
        document_viewer( std::string title, std::string body ) :
            cataimgui::window( "Document viewer",
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                               ImGuiWindowFlags_NoSavedSettings ),
            title( std::move( title ) ), body( std::move( body ) ) {
            touch_scrollable = true;
        }

        bool take_close_request() {
            const bool result = close_requested;
            close_requested = false;
            return result;
        }

    protected:
        cataimgui::bounds get_bounds() override {
            const cata::ui::profile profile = cata::ui::current_profile();
            return profile.is_touch() ? cataimgui::bounds{ 0.0F, 0.0F, 1.0F, 1.0F } :
                   cataimgui::bounds{ -1.0F, -1.0F, profile.page_width, profile.page_height };
        }

        void draw_controls() override {
            const cata::ui::profile profile = cata::ui::current_profile();
            const ImVec2 window_pos = ImGui::GetWindowPos();
            const ImVec2 window_size = ImGui::GetWindowSize();
            const float edge_padding = std::max( profile.frame_padding_x * 2.0F,
                                                 profile.item_spacing_x * 2.0F );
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
                ImGuiStyleVar_WindowPadding,
                ImVec2( edge_padding, profile.frame_padding_y * 2.0F ) );
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ImVec4( 0.035F, 0.050F, 0.062F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 0.22F, 0.36F, 0.40F, 0.78F ) );
            ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.07F, 0.13F, 0.16F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.10F, 0.31F, 0.34F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_ButtonActive, ImVec4( 0.14F, 0.43F, 0.46F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.90F, 0.94F, 0.95F, 1.0F ) );

            ImGui::TextUnformatted( title.c_str() );
            ImGui::Separator();
            if( ImGui::BeginChild( "##adaptive_document_body", ImVec2( 0.0F, -footer_height ),
                                   ImGuiChildFlags_Borders,
                                   ImGuiWindowFlags_AlwaysVerticalScrollbar ) ) {
                handle_vertical_drag();
                const float wrap_width = std::max(
                                             1.0F, ImGui::GetContentRegionAvail().x -
                                             profile.item_spacing_x );
                cataimgui::draw_colored_text( body, c_light_gray, wrap_width );
            }
            ImGui::EndChild();
            ImGui::Separator();
            const float button_width = std::clamp(
                                           window_size.x * 0.22F,
                                           profile.width_normal, profile.width_wide );
            ImGui::SetCursorPosX( std::max( edge_padding,
                                            window_size.x - edge_padding - button_width ) );
            if( ImGui::Button( _( "Back" ),
                               ImVec2( button_width, profile.row_normal ) ) ) {
                close_requested = true;
            }

            ImGui::PopStyleColor( 6 );
            ImGui::PopStyleVar( 3 );
            if( scaled_font ) {
                cataimgui::PopGuiFontScaled();
            }
        }

    private:
        std::string title;
        std::string body;
        bool close_requested = false;
        bool dragging = false;
        ImVec2 drag_start;

        void handle_vertical_drag() {
            if( !cata::ui::current_profile().allow_swipe ) {
                return;
            }
            ImGuiIO &io = ImGui::GetIO();
            if( ImGui::IsWindowHovered( ImGuiHoveredFlags_AllowWhenBlockedByActiveItem ) &&
                ImGui::IsMouseClicked( ImGuiMouseButton_Left ) ) {
                dragging = true;
                drag_start = io.MousePos;
            }
            if( dragging && ImGui::IsMouseDown( ImGuiMouseButton_Left ) ) {
                const ImVec2 distance( io.MousePos.x - drag_start.x, io.MousePos.y - drag_start.y );
                if( std::abs( distance.y ) > std::abs( distance.x ) ) {
                    ImGui::SetScrollY( ImGui::GetScrollY() - io.MouseDelta.y );
                }
            }
            if( dragging && ImGui::IsMouseReleased( ImGuiMouseButton_Left ) ) {
                dragging = false;
            }
        }
};

} // namespace
#endif

std::string main_menu::queued_world_to_load;
std::string main_menu::queued_save_id_to_load;
std::string main_menu::clipboard_personal_zones;


void main_menu::on_move() const
{
    sfx::play_variant_sound( "menu_move", "default", 100 );
}

void main_menu::on_error()
{
    sfx::play_variant_sound( "menu_error", "default", 100 );
}

//CJK characters have a width of 2, etc
static int utf8_width_notags( const char *s )
{
    int len = strlen( s );
    const char *ptr = s;
    int w = 0;
    bool inside_tag = false;
    while( len > 0 ) {
        uint32_t ch = UTF8_getch( &ptr, &len );
        if( ch == UNKNOWN_UNICODE ) {
            continue;
        }
        if( ch == '<' ) {
            inside_tag = true;
        } else if( ch == '>' ) {
            inside_tag = false;
            continue;
        }
        if( inside_tag ) {
            continue;
        }
        w += mk_wcwidth( ch );
    }
    return w;
}

std::vector<int> main_menu::print_menu_items( const catacurses::window &w_in,
        const std::vector<std::string> &vItems,
        size_t iSel, point offset, int spacing, bool main )
{
    const point win_offset( getbegx( w_in ), getbegy( w_in ) );
    std::vector<int> ret;
    std::string text;
    for( size_t i = 0; i < vItems.size(); ++i ) {
        if( i > 0 ) {
            text += std::string( spacing, ' ' );
        }
        ret.push_back( utf8_width_notags( text.c_str() ) );

        std::string temp = shortcut_text( iSel == i ? hilite( c_yellow ) : c_yellow, vItems[i] );
#ifdef MP_ENABLED
        const bool is_coop = main && i == static_cast<size_t>( getopt( main_menu_opts::COOP ) );
        const nc_color color = iSel == i ? hilite( c_white )
                               : ( is_coop ? c_light_green : c_white );
        text += main ? string_format( "[ %s ]", colorize( temp, color ) ) :
                string_format( "[%s]", colorize( temp, color ) );
#else
        text += main ? string_format( "[ %s ]",
                                      colorize( temp, iSel == i ? hilite( c_white ) : c_white ) ) :
                string_format( "[%s]", colorize( temp,
                               iSel == i ? hilite( c_white ) : c_white ) );
#endif
    }

    int text_width = utf8_width_notags( text.c_str() );
    if( text_width > getmaxx( w_in ) ) {
        offset.y -= std::ceil( text_width / getmaxx( w_in ) );
    }

    std::vector<std::string> menu_txt = foldstring( text, getmaxx( w_in ), ']' );

    int y_off = 0;
    int sel_opt = 0;
    for( const std::string &txt : menu_txt ) {
        trim_and_print( w_in, offset + point( 0, y_off ), getmaxx( w_in ), c_white, txt );
        if( !main ) {
            y_off++;
            continue;
        }
        std::vector<std::string> tmp_chars = utf8_display_split( remove_color_tags( txt ) );
        int display_x = 0;
        for( size_t x = 0; x < tmp_chars.size(); x++ ) {
            if( tmp_chars[x] == "[" ) {
                int button_width = 0;
                for( size_t x2 = x; x2 < tmp_chars.size(); x2++ ) {
                    button_width += utf8_width( tmp_chars[x2] );
                    if( tmp_chars[x2] == "]" ) {
                        const int horizontal_padding = std::max( 0, ( spacing - 1 ) / 2 );
                        const point window_min = win_offset;
                        const point window_max = win_offset + point( getmaxx( w_in ) - 1,
                                                 getmaxy( w_in ) - 1 );
                        const point button_min(
                            std::max( window_min.x,
                                      win_offset.x + offset.x + display_x - horizontal_padding ),
                            std::max( window_min.y, win_offset.y + offset.y + y_off - 1 ) );
                        const point button_max(
                            std::min( window_max.x, win_offset.x + offset.x + display_x +
                                      button_width - 1 + horizontal_padding ),
                            std::min( window_max.y, win_offset.y + offset.y + y_off + 1 ) );
                        inclusive_rectangle<point> rec( button_min, button_max );
                        main_menu_button_map.emplace_back( rec, sel_opt++ );
                        break;
                    }
                }
            }
            display_x += utf8_width( tmp_chars[x] );
        }
        y_off++;
    }

    return ret;
}



void main_menu::print_menu( const catacurses::window &w_open, int iSel, const point &offset,
                            int sel_line )
{
    main_menu_button_map.clear();

    // w_open is a centered window that may not cover the whole terminal, and
    // the submenu window is destroyed right after display_sub_menu() returns.
    // Clear the entire screen first so stale pixels from a previous submenu
    // (e.g. the tall New Game list) cannot linger outside w_open when the
    // selection switches to another menu.
    catacurses::erase();
    wnoutrefresh( catacurses::stdscr );

    // Clear Lines
    werase( w_open );

    // Define window size
    int window_width = getmaxx( w_open );
    int window_height = getmaxy( w_open );

    // The New UI flavor draws the interactive menu and separator through ImGui.
    if( !android_ui_mode::is_new_ui_build() ) {
        mvwhline( w_open, point( 1, window_height - 4 ), c_white, LINE_OXOX, window_width - 2 );
    }

#ifdef MP_ENABLED
    const std::string mp_status = cata_mp::mp_menu_coop_status_text();
    if( !mp_status.empty() ) {
        center_print( w_open, window_height - 2, c_light_green, mp_status );
    } else if( iSel == getopt( main_menu_opts::NEWCHAR ) ) {
        center_print( w_open, window_height - 2, c_yellow, vNewGameHints[sel2] );
    } else {
        center_print( w_open, window_height - 2, c_red,
                      _( "Bugs?  Suggestions?  Use links in MOTD to report them." ) );
    }
#else
    if( iSel == getopt( main_menu_opts::NEWCHAR ) ) {
        center_print( w_open, window_height - 2, c_yellow, vNewGameHints[sel2] );
    } else {
        center_print( w_open, window_height - 2, c_red,
                      _( "Bugs?  Suggestions?  Use links in MOTD to report them." ) );
    }
#endif

    center_print( w_open, window_height - 1, c_light_cyan, string_format( _( "Tip of the day: %s" ),
                  vdaytip ) );

    // Leave a little breathing room above the title in the touch overlay.
    int iLine = android_ui_mode::is_new_ui_build() ? 2 : 0;
    const int iOffsetX = ( window_width - FULL_SCREEN_WIDTH ) / 2;

    if( get_option<bool>( "SEASONAL_TITLE" ) ) {
        switch( current_holiday ) {
            case holiday::new_year:
            case holiday::easter:
                break;
            case holiday::halloween:
                fold_and_print_from( w_open, point::zero, 30, 0, c_white, halloween_spider() );
                fold_and_print_from( w_open, point( getmaxx( w_open ) - 25, offset.y - 8 ),
                                     25, 0, c_white, halloween_graves() );
                break;
            case holiday::thanksgiving:
            case holiday::christmas:
            case holiday::none:
            case holiday::num_holiday:
            default:
                break;
        }
    }

    if( mmenu_title.size() > 1 ) {
        for( const std::string &i_title : mmenu_title ) {
            nc_color cur_color = c_white;
            nc_color base_color = c_white;
            print_colored_text( w_open, point( iOffsetX, iLine++ ), cur_color, base_color, i_title );
        }
    } else {
        center_print( w_open, iLine++, c_light_cyan, mmenu_title[0] );
    }

    iLine++;
    center_print( w_open, iLine, c_light_blue, string_format( _( "Version: %s" ),
                  getVersionString() ) );

    if( !android_ui_mode::is_new_ui_build() ) {
        int menu_length = 0;
        for( size_t i = 0; i < vMenuItems.size(); ++i ) {
            menu_length += utf8_width_notags( vMenuItems[i].c_str() ) + 4;
            if( !vMenuHotkeys[i].empty() ) {
                menu_length += utf8_width( vMenuHotkeys[i][0] );
            }
        }
        const int free_space = std::max( 0, window_width - menu_length - offset.x );
        const int spacing = free_space / ( static_cast<int>( vMenuItems.size() ) + 1 );
        const int width_of_spacing = spacing * ( vMenuItems.size() + 1 );
        const int adj_offset = std::max( 0, ( free_space - width_of_spacing ) / 2 );
        const int final_offset = offset.x + adj_offset + spacing;

        std::vector<int> offsets =
            print_menu_items( w_open, vMenuItems, iSel, point( final_offset, offset.y ), spacing, true );

        const point p_offset( catacurses::getbegx( w_open ), catacurses::getbegy( w_open ) );

        // Center the submenu window on the selected button so that it stays
        // aligned with the menu regardless of display scale.  Without this the
        // submenu is anchored to the button's left edge and can run off the
        // right side of the screen when the buttons are spread out (1x scale).
        const int menu_count = static_cast<int>( vMenuItems.size() );
        const int btn_left = offsets[iSel];
        const int btn_right = iSel + 1 < menu_count
                              ? offsets[iSel + 1] - spacing
                              : final_offset + menu_length + spacing * ( menu_count - 1 );
        const int btn_center = btn_left + ( btn_right - btn_left ) / 2;

        // Stage the parent before the submenu so the smaller window remains the
        // topmost layer in curses' virtual screen.
        wnoutrefresh( w_open );
        display_sub_menu( iSel, p_offset + point( btn_center, offset.y - 2 ), sel_line );
    } else {
        wnoutrefresh( w_open );
    }
}

std::vector<std::string> main_menu::load_file( const std::string &path,
        const std::string &alt_text ) const
{
    std::vector<std::string> result;
    read_from_file_optional( path, [&result]( std::istream & fin ) {
        std::string line;
        while( std::getline( fin, line ) ) {
            if( !line.empty() && line[0] == '#' ) {
                continue;
            }
            result.push_back( line );
        }
    } );
    if( result.empty() ) {
        result.push_back( alt_text );
    }
    return result;
}

holiday main_menu::get_holiday_from_time()
{
    return ::get_holiday_from_time( 0, true );
}

void main_menu::init_windows()
{
    if( LAST_TERM == point( TERMX, TERMY ) ) {
        return;
    }

    int total_w;
    int total_h;
    point p0;
    if( android_ui_mode::is_new_ui_build() ) {
        // The touch menu needs every available row for title art and large controls.
        extra_w = std::max( 0, TERMX - FULL_SCREEN_WIDTH );
        total_w = TERMX;
        total_h = TERMY;
        p0 = point::zero;
    } else {
        // Legacy desktop and Android share the original centered menu geometry.
        extra_w = ( ( TERMX - FULL_SCREEN_WIDTH ) / 2 ) - 1;
        int extra_h = ( ( TERMY - FULL_SCREEN_HEIGHT ) / 2 ) - 1;
        extra_w = ( extra_w > 0 ? extra_w : 0 );
        extra_h = ( extra_h > 0 ? extra_h : 0 );
        total_w = FULL_SCREEN_WIDTH + extra_w;
        total_h = FULL_SCREEN_HEIGHT + extra_h;
        p0 = point( ( TERMX - total_w ) / 2, ( TERMY - total_h ) / 2 );
    }

    w_open = catacurses::newwin( total_h, total_w, p0 );

    menu_offset.y = total_h - 3;
    // note: if iMenuOffset is changed,
    // please update MOTD and credits to indicate how long they can be.

    LAST_TERM = point( TERMX, TERMY );
}



void main_menu::display_text( const std::string &text, const std::string &title, int &selected )
{
    const int w_open_height = getmaxy( w_open );
    const int b_height = FULL_SCREEN_HEIGHT - clamp( ( FULL_SCREEN_HEIGHT - w_open_height ) + 4, 0, 4 );
    const int vert_off = clamp( ( w_open_height - FULL_SCREEN_HEIGHT ) / 2, getbegy( w_open ), TERMY );

    catacurses::window w_border = catacurses::newwin( b_height, FULL_SCREEN_WIDTH,
                                  point( clamp( ( TERMX - FULL_SCREEN_WIDTH ) / 2, 0, TERMX ), vert_off ) );

    catacurses::window w_text = catacurses::newwin( b_height - 2, FULL_SCREEN_WIDTH - 2,
                                point( 1 + clamp( ( TERMX - FULL_SCREEN_WIDTH ) / 2, 0, TERMX ), 1 + vert_off ) );

    draw_border( w_border, BORDER_COLOR, title );

    int width = FULL_SCREEN_WIDTH - 2;
    int height = b_height - 2;
    const auto vFolded = foldstring( text, width );
    int iLines = vFolded.size();

    fold_and_print_from( w_text, point::zero, width, selected, c_light_gray, text );

    draw_scrollbar( w_border, selected, height, iLines, point::south, BORDER_COLOR, true );
    wnoutrefresh( w_border );
    wnoutrefresh( w_text );
}

void main_menu::show_text( const std::string &text, const std::string &title )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        document_viewer viewer( title, text );
        input_context text_ctxt( "MAIN_MENU_TEXT", keyboard_mode::keychar );
        text_ctxt.register_action( "QUIT" );
        text_ctxt.register_action( "CONFIRM" );
        text_ctxt.register_action( "SELECT" );
        text_ctxt.register_action( "MOUSE_MOVE" );
        while( true ) {
            ui_manager::redraw();
            if( viewer.take_close_request() ) {
                return;
            }
            const std::string action = text_ctxt.handle_input();
            if( action == "QUIT" ) {
                return;
            }
        }
    }
#endif
    int selected = 0;
    input_context text_ctxt( "MAIN_MENU_TEXT", keyboard_mode::keychar );
    text_ctxt.register_action( "UP" );
    text_ctxt.register_action( "DOWN" );
    text_ctxt.register_action( "PAGE_UP" );
    text_ctxt.register_action( "PAGE_DOWN" );
    text_ctxt.register_action( "SCROLL_UP" );
    text_ctxt.register_action( "SCROLL_DOWN" );
    text_ctxt.register_action( "CONFIRM" );
    text_ctxt.register_action( "QUIT" );

    ui_adaptor viewer;
    viewer.on_redraw( [&]( const ui_adaptor & ) {
        display_text( text, title, selected );
    } );
    viewer.on_screen_resize( [this]( ui_adaptor & ui ) {
        init_windows();
        ui.position_from_window( w_open );
    } );
    viewer.mark_resize();

    while( true ) {
        ui_manager::redraw();
        const std::string action = text_ctxt.handle_input();
        if( action == "QUIT" || action == "CONFIRM" ) {
            return;
        }
        const int visible_height = std::max( 1, getmaxy( w_open ) - 2 );
        const int line_count = static_cast<int>( foldstring( text, FULL_SCREEN_WIDTH - 2 ).size() );
        const int maximum = std::max( 0, line_count - visible_height );
        if( action == "UP" || action == "SCROLL_UP" ) {
            selected = std::max( 0, selected - 1 );
        } else if( action == "DOWN" || action == "SCROLL_DOWN" ) {
            selected = std::min( maximum, selected + 1 );
        } else if( action == "PAGE_UP" ) {
            selected = std::max( 0, selected - visible_height );
        } else if( action == "PAGE_DOWN" ) {
            selected = std::min( maximum, selected + visible_height );
        }
    }
}

bool main_menu::start_tutorial()
{
    if( MAP_SHARING::isSharing() ) {
        on_error();
        popup( _( "Tutorial doesn't work with shared maps." ) );
        return false;
    }

    avatar &player_character = get_avatar();
    on_out_of_scope cleanup( [&player_character]() {
        g->sim_world().gamemode.reset();
        player_character = avatar();
        world_generator->set_active_world( nullptr );
    } );
    g->sim_world().gamemode = get_special_game( special_game_type::TUTORIAL );
    WORLD *world = world_generator->make_new_world( special_game_type::TUTORIAL );
    if( world == nullptr ) {
        return false;
    }
    world->active_mod_order.clear();
    world->active_mod_order.emplace_back( MOD_INFORMATION_ccb );
    world->active_mod_order.emplace_back( MOD_INFORMATION_dda_tutorial );
    world_generator->set_active_world( world );
    try {
        g->setup();
    } catch( const std::exception &err ) {
        debugmsg( "Error: %s", err.what() );
        return false;
    }
    if( !g->sim_world().gamemode->init( &g->runtime() ) ) {
        return false;
    }
    cleanup.cancel();
    return g->gametype() == special_game_type::TUTORIAL;
}

void main_menu::load_char_templates()
{
    templates.clear();

    for( std::string path : get_files_from_path( ".template", PATH_INFO::templatedir(), false,
            true ) ) {
        path.erase( path.find( ".template" ), std::string::npos );
        path.erase( 0, path.find_last_of( "\\/" ) + 1 );
        templates.push_back( path );
    }
    std::sort( templates.begin(), templates.end(), localized_compare );
}

