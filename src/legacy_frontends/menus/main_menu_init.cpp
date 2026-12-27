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
    #include "session/multiplayer/mp_client_conn.h"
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

nc_color main_menu_detail::submenu_option_color( const nc_color base, const bool selected )
{
    if( android_ui_mode::is_new_ui_build() ) {
        return selected ? c_yellow : base;
    }
    return selected ? hilite( base ) : base;
}

static std::string aligned_submenu_shortcut_text( const nc_color shortcut_color,
        const std::string &text )
{
#if !defined(__ANDROID__)
    return shortcut_text( shortcut_color, text );
#else
    if( android_ui_mode::is_new_ui_build() ) {
        return shortcut_text( shortcut_color, text );
    }

    const size_t shortcut_begin = text.find( '<' );
    const size_t shortcut_end = text.find( '>', shortcut_begin );
    if( shortcut_begin == std::string::npos || shortcut_end == std::string::npos ) {
        return text;
    }

    const size_t separator = std::min( text.find( '|', shortcut_begin ), shortcut_end );
    const std::string shortcut = text.substr( shortcut_begin + 1,
                                 separator - shortcut_begin - 1 );
    if( shortcut.empty() ) {
        return text;
    }

    const std::string prefix = text.substr( 0, shortcut_begin );
    const std::string suffix = text.substr( shortcut_end + 1 );
    const bool shortcut_starts_word = shortcut_begin == 0 && !suffix.empty() &&
                                      ( ( suffix.front() >= 'A' && suffix.front() <= 'Z' ) ||
                                        ( suffix.front() >= 'a' && suffix.front() <= 'z' ) );
    const std::string label = trim( shortcut_begin == 0 && !shortcut_starts_word ?
                                    suffix : prefix + shortcut + suffix );
    return colorize( shortcut, shortcut_color ) + "  " + label;
#endif
}

bool main_menu_detail::build_submenu_entries( main_menu &m, const int sel,
        std::vector<std::string> &sub_opts, int &xlen )
{
    const main_menu_opts sel_o = static_cast<main_menu_opts>( sel );
    switch( sel_o ) {
        case main_menu_opts::SETTINGS:
            for( int i = 0; static_cast<size_t>( i ) < m.vSettingsSubItems.size(); ++i ) {
                const nc_color clr = main_menu_detail::submenu_option_color( c_yellow, i == m.sel2 );
                sub_opts.push_back( shortcut_text( clr, m.vSettingsSubItems[i] ) );
                xlen = std::max( xlen, utf8_width( sub_opts.back(), true ) );
            }
            return true;
        case main_menu_opts::OTHER:
            for( int i = 0; static_cast<size_t>( i ) < m.vOtherSubItems.size(); ++i ) {
                const nc_color clr = main_menu_detail::submenu_option_color( c_yellow, i == m.sel2 );
                sub_opts.push_back( shortcut_text( clr, m.vOtherSubItems[i] ) );
                xlen = std::max( xlen, utf8_width( sub_opts.back(), true ) );
            }
            return true;
        case main_menu_opts::NEWCHAR:
            for( int i = 0; static_cast<size_t>( i ) < m.vNewGameSubItems.size(); ++i ) {
                const nc_color clr = main_menu_detail::submenu_option_color( c_yellow, i == m.sel2 );
                sub_opts.push_back( aligned_submenu_shortcut_text( clr, m.vNewGameSubItems[i] ) );
                xlen = std::max( xlen, utf8_width( sub_opts.back(), true ) );
            }
            return true;
#ifdef MP_ENABLED
        case main_menu_opts::COOP:
            for( int i = 0; static_cast<size_t>( i ) < m.vCoopSubItems.size(); ++i ) {
                const nc_color clr = main_menu_detail::submenu_option_color( c_light_green, i == m.sel2 );
                std::string label = shortcut_text( clr, m.vCoopSubItems[i] );
                if( i == 0 && cata_mp::is_host_mode() ) {
                    label += colorize( _( " [armed]" ), c_yellow );
                } else if( i == 1 && cata_mp::is_client_mode() ) {
                    label += colorize( _( " [connected]" ), c_light_cyan );
                }
                sub_opts.push_back( std::move( label ) );
                xlen = std::max( xlen, utf8_width( sub_opts.back(), true ) );
            }
            return true;
#endif
        case main_menu_opts::LOADCHAR:
        case main_menu_opts::WORLD: {
            const bool extra_opt = sel == getopt( main_menu_opts::WORLD );
            if( extra_opt ) {
                sub_opts.emplace_back( colorize( _( "Create World" ),
                                                 main_menu_detail::submenu_option_color( c_yellow, m.sel2 == 0 ) ) );
                xlen = utf8_width( sub_opts.back(), true );
            }
            int i = 0;
            for( const auto &[name, world] : world_generator->get_all_worlds() ) {
                const int savegames_count = world->world_saves.size();
                const nc_color clr = ( name == "TUTORIAL" || name == "DEFENSE" ) ? c_light_cyan : c_white;
                sub_opts.push_back( colorize( string_format( "%s (%d)", name, savegames_count ),
                                              main_menu_detail::submenu_option_color( clr,
                                                      m.sel2 == i + ( extra_opt ? 1 : 0 ) ) )
#ifdef MP_ENABLED
                                    + colorize( cata_mp::mp_world_marker_badge( name ), c_light_green )
#endif
                                  );
                xlen = std::max( xlen, utf8_width( sub_opts.back(), true ) );
                i++;
            }
            return true;
        }
        case main_menu_opts::QUIT:
        default:
            return false;
    }
}

void main_menu::display_sub_menu( int sel, const point &bottom_left, int sel_line )
{
    ( void )sel_line;
    main_menu_sub_button_map.clear();
    std::vector<std::string> sub_opts;
    int xlen = 0;
    if( !main_menu_detail::build_submenu_entries( *this, sel, sub_opts, xlen ) || sub_opts.empty() ) {
        return;
    }
    sel2 = std::clamp( sel2, 0, static_cast<int>( sub_opts.size() ) - 1 );

    const int maximum_visible_items = std::max( 1, bottom_left.y - 1 );
    const int height = std::min<int>( sub_opts.size(), maximum_visible_items );
    const int window_height = height + 2;
    const int window_width = xlen + 4;
    const point top_left( std::clamp( bottom_left.x - window_width / 2, 0,
                                      std::max( 0, TERMX - window_width ) ),
                          std::max( 0, bottom_left.y - ( window_height - 1 ) ) );

    if( static_cast<size_t>( height ) != sub_opts.size() ) {
        if( sel2 < sub_opt_off ) {
            sub_opt_off = sel2;
        } else if( sel2 >= sub_opt_off + height ) {
            sub_opt_off = sel2 - height + 1;
        }
        sub_opt_off = std::clamp( sub_opt_off, 0,
                                  static_cast<int>( sub_opts.size() ) - height );
    } else {
        sub_opt_off = 0;
    }

    catacurses::window w_sub = catacurses::newwin( window_height, window_width, top_left );
    werase( w_sub );
    draw_border( w_sub, c_white );

    for( int y = 0; y < height; y++ ) {
        const int opt_index = sub_opt_off + y;
        const int row = y + 1;
        const bool is_selection = sel2 == opt_index;
        std::string opt = ( is_selection ? "» " : "  " ) + sub_opts[opt_index];
        const int padding = ( xlen + 2 ) - utf8_width( opt, true );
        opt.append( padding, ' ' );
        const nc_color clr = main_menu_detail::submenu_option_color( c_white, is_selection );
        trim_and_print( w_sub, point( 1, row ), xlen + 2, clr, opt );
        inclusive_rectangle<point> rec( top_left + point( 1, row ),
                                        top_left + point( xlen + 2, row ) );
        main_menu_sub_button_map.emplace_back( rec, std::pair<int, int> { sel, opt_index } );
    }
    if( static_cast<size_t>( height ) != sub_opts.size() ) {
        draw_scrollbar( w_sub, sel2, height, sub_opts.size(), point::south, c_white, false );
    }
    wnoutrefresh( w_sub );
}

void main_menu_detail::init_primary_and_newgame_strings( main_menu &m )
{
    m.vMenuItems.clear();
    m.vMenuItems.emplace_back( pgettext( "Main Menu", "<N|n>ew Game" ) );
#ifdef MP_ENABLED
    m.vMenuItems.emplace_back( pgettext( "Main Menu", "Co-<O|o>p" ) );
#endif
    m.vMenuItems.emplace_back( pgettext( "Main Menu", "Lo<a|A>d" ) );
    m.vMenuItems.emplace_back( pgettext( "Main Menu", "<W|w>orld" ) );
    m.vMenuItems.emplace_back( pgettext( "Main Menu", "Se<t|T>tings" ) );
    m.vMenuItems.emplace_back( pgettext( "Main Menu", "Oth<e|E>r" ) );
#if !defined(EMSCRIPTEN)
    m.vMenuItems.emplace_back( pgettext( "Main Menu", "<Q|q>uit" ) );
#endif

    m.vNewGameSubItems.clear();
    m.vNewGameHints.clear();
    m.vNewGameSubItems.emplace_back( pgettext( "Main Menu|New Game", "C<u|U>stom Character" ) );
    m.vNewGameHints.emplace_back(
        _( "Allows you to fully customize scenario, character's profession, stats, traits, skills and other parameters." ) );
    m.vNewGameSubItems.emplace_back( pgettext( "Main Menu|New Game", "<P|p>reset Character" ) );
    m.vNewGameHints.emplace_back( _( "Select from one of previously created character templates." ) );
    m.vNewGameSubItems.emplace_back( pgettext( "Main Menu|New Game", "<R|r>andom Character" ) );
    m.vNewGameHints.emplace_back(
        _( "Creates random character, but lets you preview the generated character and the scenario and change character and/or scenario if needed." ) );
    if( !MAP_SHARING::isSharing() ) {
        m.vNewGameSubItems.emplace_back( pgettext( "Main Menu|New Game",
                                         "Play Now!  (<D|d>efault Scenario)" ) );
        m.vNewGameHints.emplace_back(
            _( "Puts you right in the game, randomly choosing character's traits, profession, skills and other parameters.  Scenario is fixed to Evacuee." ) );
        m.vNewGameSubItems.emplace_back( pgettext( "Main Menu|New Game", "Play N<o|O>w!" ) );
        m.vNewGameHints.emplace_back(
            _( "Puts you right in the game, randomly choosing scenario and character's traits, profession, skills and other parameters." ) );
    }
    m.vNewGameSubItems.emplace_back( pgettext( "Main Menu", "<T|t>utorial" ) );
    m.vNewGameHints.emplace_back(
        _( "Learn the basic controls and survival systems in a guided game." ) );
    m.vNewGameHotkeys.clear();
    m.vNewGameHotkeys.reserve( m.vNewGameSubItems.size() );
    for( const std::string &item : m.vNewGameSubItems ) {
        m.vNewGameHotkeys.push_back( get_hotkeys( item ) );
    }
}

void main_menu_detail::init_submenu_strings( main_menu &m )
{
#ifdef MP_ENABLED
    m.vCoopSubItems.clear();
    m.vCoopSubItems.emplace_back( pgettext( "Main Menu|Co-op", "<H|h>ost a session" ) );
    m.vCoopSubItems.emplace_back( pgettext( "Main Menu|Co-op", "<J|j>oin a session" ) );
    m.vCoopHotkeys.clear();
    m.vCoopHotkeys.reserve( m.vCoopSubItems.size() );
    for( const std::string &item : m.vCoopSubItems ) {
        m.vCoopHotkeys.push_back( get_hotkeys( item ) );
    }
#endif
    m.vMenuHotkeys.clear();
    for( const std::string &item : m.vMenuItems ) {
        m.vMenuHotkeys.push_back( get_hotkeys( item ) );
    }

    m.vWorldSubItems.clear();
    m.vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "Sh<o|O>w World Mods" ) );
    m.vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "Copy World Sett<i|I>ngs" ) );
    m.vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "Character to Tem<p|P>late" ) );
    m.vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "Toggle World <C|c>ompression" ) );
    m.vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "S<n|N>apshots" ) );
    m.vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "<D|d>elete World" ) );
    m.vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "<R|r>eset World" ) );
    m.vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "Cop<y|Y> Personal Zones" ) );
    m.vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "Past<e|E> Personal Zones" ) );
    m.vWorldHotkeys.clear();
    for( const std::string &item : m.vWorldSubItems ) {
        m.vWorldHotkeys.push_back( get_hotkeys( item ) );
    }

    m.vSettingsSubItems.clear();
    m.vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "<O|o>ptions" ) );
    m.vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "Ke<y|Y>bindings" ) );
    m.vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "A<u|U>topickup" ) );
    m.vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "Sa<f|F>emode" ) );
    m.vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "Colo<r|R>s" ) );
    m.vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "ImGui <S|s>tyles" ) );
    m.vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "<I|i>mGui Demo Screen" ) );
    m.vSettingsHotkeys.clear();
    for( const std::string &item : m.vSettingsSubItems ) {
        m.vSettingsHotkeys.push_back( get_hotkeys( item ) );
    }

    m.vOtherSubItems.clear();
    m.vOtherSubItems.emplace_back( pgettext( "Main Menu", "<M|m>OTD" ) );
    m.vOtherSubItems.emplace_back( pgettext( "Main Menu", "H<e|E|?>lp" ) );
    m.vOtherSubItems.emplace_back( pgettext( "Main Menu", "<C|c>redits" ) );
    m.vOtherHotkeys.clear();
    for( const std::string &item : m.vOtherSubItems ) {
        m.vOtherHotkeys.push_back( get_hotkeys( item ) );
    }
}

void main_menu::init_strings()
{
    mmenu_title = load_file( PATH_INFO::title( current_holiday ), _( "Cataclysm: Cleanwater Bomb" ) );
    auto motd = load_file( PATH_INFO::motd(), _( "No message today." ) );
    mmenu_motd.clear();
    for( const std::string &line : motd ) {
        mmenu_motd += ( line.empty() ? " " : line ) + "\n";
    }
    mmenu_motd = colorize( mmenu_motd, c_light_red );

    mmenu_credits.clear();
    read_from_file_optional( PATH_INFO::credits(), [&]( std::istream & stream ) {
        std::string line;
        while( std::getline( stream, line ) ) {
            if( line[0] != '#' ) {
                mmenu_credits += ( line.empty() ? " " : line ) + "\n";
            }
        }
    } );
    if( mmenu_credits.empty() ) {
        mmenu_credits = _( "No credits information found." );
    }

    main_menu_detail::init_primary_and_newgame_strings( *this );
    main_menu_detail::init_submenu_strings( *this );

    try {
        g->load_core_data();
    } catch( const std::exception &err ) {
        debugmsg( err.what() );
        std::exit( 1 );
    }
    vdaytip = SNIPPET.random_from_category( "tip" ).value_or( translation() ).translated();
}

