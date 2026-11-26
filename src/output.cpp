#include "output.h"

#include <cctype>
// IWYU pragma: no_include <sys/errno.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <map>
#include <sstream>
#include <stack>
#include <stdexcept>
#include <string>
#include <vector>

#include "cached_options.h" // IWYU pragma: keep
#include "cata_imgui.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "color.h"
#include "core/ui_prompt_hook.h"
#include "cursesport.h" // IWYU pragma: keep
#include "cursesdef.h"
#include "game_constants.h"
#include "imgui/imgui.h"
#include "input.h"
#include "input_context.h"
#include "item.h"
#include "line.h"
#include "game.h"
#include "options.h"
#include "point.h"
#include "popup.h"
#include "rng.h"
#include "sdltiles.h" // IWYU pragma: keep
#include "string_formatter.h"
#include "string_input_popup.h"
#include "uilist.h"
#include "ui_manager.h"
#include "unicode.h"
#include "units_utility.h"
#include "wcwidth.h"

#if defined(__ANDROID__)
    #include <jni.h>
    #include "legacy_frontends/sdl/sdl_wrappers.h" // for GetAndroidJNIEnv(), GetAndroidActivity()
#endif


// Display data
int TERMX;
int TERMY;
int POSX;
int POSY;
int TERRAIN_WINDOW_WIDTH;
int TERRAIN_WINDOW_HEIGHT;
int TERRAIN_WINDOW_TERM_WIDTH;
int TERRAIN_WINDOW_TERM_HEIGHT;
int FULL_SCREEN_WIDTH;
int FULL_SCREEN_HEIGHT;

int OVERMAP_WINDOW_HEIGHT;
int OVERMAP_WINDOW_WIDTH;
int OVERMAP_WINDOW_TERM_WIDTH;
int OVERMAP_WINDOW_TERM_HEIGHT;

int OVERMAP_LEGEND_WIDTH;

bool query_yn( const std::string &text )
{
#if defined(__ANDROID__)
    if( get_option<bool>( "ANDROID_NATIVE_UI" ) ) {
        JNIEnv *env = ( JNIEnv * )GetAndroidJNIEnv();
        jobject activity = ( jobject )GetAndroidActivity();
        jclass clazz( env->GetObjectClass( activity ) );
        jmethodID get_nativeui_method_id = env->GetMethodID( clazz, "getNativeUI",
            "()Lcom/crimsoncrossbunker/cataclysmcb/NativeUI;" );
        jobject native_ui_obj = env->CallObjectMethod( activity, get_nativeui_method_id );
        jclass native_ui_cls( env->GetObjectClass( native_ui_obj ) );
        jmethodID queryYN_method_id = env->GetMethodID( native_ui_cls, "queryYN", "(Ljava/lang/String;)Z" );
        jstring jstr = env->NewStringUTF( text.c_str() );
        bool result = env->CallBooleanMethod( native_ui_obj, queryYN_method_id, jstr );
        env->DeleteLocalRef( jstr );
        env->DeleteLocalRef( native_ui_cls );
        env->DeleteLocalRef( native_ui_obj );
        env->DeleteLocalRef( clazz );
        env->DeleteLocalRef( activity );
        return result;
    }
#endif // defined(__ANDROID__)
    if( const std::optional<bool> headless =
            ccb::core::try_headless_confirm_yn( "output::query_yn", text ) ) {
        return *headless;
    }
    const bool force_uc = get_option<bool>( "FORCE_CAPITAL_YN" );
    const auto &allow_key = force_uc ? input_context::disallow_lower_case_or_non_modified_letters
                            : input_context::allow_all_keys;

    return query_popup()
           .preferred_keyboard_mode( keyboard_mode::keycode )
           .context( "YESNO" )
           .message( force_uc && !is_keycode_mode_supported() ?
                     pgettext( "query_yn", "%s (Case Sensitive)" ) :
                     pgettext( "query_yn", "%s" ), text )
           .option( "YES", allow_key )
           .option( "NO", allow_key )
           .cursor( 1 )
           .default_color( c_light_red )
           .query()
           .action == "YES";
}

query_ynq_result query_ynq( const std::string &text )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        ccb::core::ui_prompt_call call;
        call.kind = ccb::core::ui_prompt_kind::confirm_ynq;
        call.source = "output::query_ynq";
        call.message = text;
        call.allow_cancel = true;
        call.options = {
            { 0, "YES", "YES", true },
            { 1, "NO", "NO", true },
            { 2, "QUIT", "QUIT", true }
        };
        const ccb::core::ui_prompt_decision dec = ccb::core::dispatch_ui_prompt( call );
        if( dec.cancelled || dec.selected_id == "QUIT" ||
            ( dec.selected_retval == 2 && dec.selected_id.empty() ) ) {
            return query_ynq_result::quit;
        }
        if( dec.selected_id == "NO" || ( dec.selected_retval == 1 && dec.selected_id.empty() ) ) {
            return query_ynq_result::no;
        }
        if( dec.selected_id == "YES" || dec.accepted ) {
            return query_ynq_result::yes;
        }
        return query_ynq_result::quit;
    }
    // TODO: android native UI
    const bool force_uc = get_option<bool>( "FORCE_CAPITAL_YN" );
    const auto &allow_key = force_uc ? input_context::disallow_lower_case_or_non_modified_letters
                            : input_context::allow_all_keys;

    const std::string action =
        query_popup()
        .context( "YESNOQUIT" )
        .message( force_uc && !is_keycode_mode_supported()
                  ? pgettext( "query_yn", "%s (Case Sensitive)" )
                  : pgettext( "query_yn", "%s" ), text )
        .option( "YES", allow_key )
        .option( "NO", allow_key )
        .option( "QUIT", allow_key )
        .allow_cancel( true )
        .cursor( 2 )
        .default_color( c_light_red )
        .query()
        .action;
    if( action == "NO" ) {
        return query_ynq_result::no;
    } else if( action == "YES" ) {
        return query_ynq_result::yes;
    }
    return query_ynq_result::quit;
}

bool query_int( int &result, bool show_default, const std::string &text )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::optional<double> val = ccb::core::try_headless_number_input(
                                              "output::query_int", text, static_cast<double>( result ) );
        if( !val.has_value() ) {
            return false;
        }
        result = static_cast<int>( *val );
        return true;
    }
    string_input_popup popup;
    popup.title( text );
    popup.text( show_default ? std::to_string( result ) : "" ).only_digits( true );
    std::optional<int> temp = popup.query_int();
    if( popup.canceled() || !temp ) {
        return false;
    }
    result = *temp;
    return true;
}

int popup( const std::string &text, PopupFlags flags )
{
#if defined(__ANDROID__)
    if( get_option<bool>( "ANDROID_NATIVE_UI" ) && flags == PF_NONE ) {
        JNIEnv *env = ( JNIEnv * )GetAndroidJNIEnv();
        jobject activity = ( jobject )GetAndroidActivity();
        jclass clazz( env->GetObjectClass( activity ) );
        jmethodID get_nativeui_method_id = env->GetMethodID( clazz, "getNativeUI",
            "()Lcom/crimsoncrossbunker/cataclysmcb/NativeUI;" );
        jobject native_ui_obj = env->CallObjectMethod( activity, get_nativeui_method_id );
        jclass native_ui_cls( env->GetObjectClass( native_ui_obj ) );
        jmethodID queryYN_method_id = env->GetMethodID( native_ui_cls, "popup", "(Ljava/lang/String;)V" );
        jstring jstr = env->NewStringUTF( remove_color_tags( text ).c_str() );
        env->CallVoidMethod( native_ui_obj, queryYN_method_id, jstr );
        env->DeleteLocalRef( jstr );
        env->DeleteLocalRef( native_ui_cls );
        env->DeleteLocalRef( native_ui_obj );
        env->DeleteLocalRef( clazz );
        env->DeleteLocalRef( activity );
        return UNKNOWN_UNICODE;
    }
#endif
    if( ccb::core::try_headless_notify_popup( "output::popup", text ) ) {
        return UNKNOWN_UNICODE;
    }
    query_popup pop;
    pop.preferred_keyboard_mode( keyboard_mode::keychar );
    pop.message( "%s", text );
    if( flags & PF_GET_KEY ) {
        pop.allow_anykey( true );
    } else {
        pop.allow_cancel( true );
    }

    if( flags & PF_FULLSCREEN ) {
        pop.full_screen( true );
    } else if( flags & PF_ON_TOP ) {
        pop.on_top( true );
    }

    pop.context( "POPUP_WAIT" );
    const query_popup::result &res = pop.query();
    if( res.evt.type == input_event_t::keyboard_char ) {
        return res.evt.get_first_input();
    } else {
        return UNKNOWN_UNICODE;
    }
}

//note that passing in iteminfo instances with sType == "DESCRIPTION" does special things
//all this should probably be cleaned up at some point, rather than using a function for things it wasn't meant for
// well frack, half the game uses it so: optional (int)selected argument causes entry highlight, and enter to return entry's key. Also it now returns int
//@param without_getch don't wait getch, return = (int)' ';
input_event draw_item_info( const int iLeft, const int iWidth, const int iTop, const int iHeight,
                            item_info_data &data )
{
    catacurses::window win =
        catacurses::newwin( iHeight, iWidth,
                            point( iLeft, iTop ) );

#if defined(TILES)
    clear_window_area( win );
#endif // TILES
    wclear( win );
    wnoutrefresh( win );

    return draw_item_info( win, data );
}

void draw_item_filter_rules( const catacurses::window &win, const int starty, const int height,
                             const item_filter_type type )
{
    // Clear every row, but the leftmost/rightmost pixels intact.
    const int len = getmaxx( win ) - 2;
    mvwrectf( win, point( 1, starty ), c_black, ' ', len, height );

    fold_and_print( win, point( 1, starty ), len, c_white, "%s", item_filter_rule_string( type ) );

    wnoutrefresh( win );
}

static nc_color get_comparison_color( const iteminfo &i,
                                      const std::vector<iteminfo> &vItemCompare )
{
    nc_color thisColor = c_yellow;
    for( const iteminfo &k : vItemCompare ) {
        if( k.sValue != "-999" ) {
            if( i.sName == k.sName && i.sType == k.sType ) {
                double iVal = i.dValue;
                double kVal = k.dValue;
                if( i.sFmt != k.sFmt ) {
                    // Different units, compare unit adjusted vals
                    iVal = i.dUnitAdjustedVal;
                    kVal = k.dUnitAdjustedVal;
                }
                if( iVal > kVal - .01 &&
                    iVal < kVal + .01 ) {
                    thisColor = c_light_gray;
                } else if( iVal > kVal ) {
                    if( i.bLowerIsBetter ) {
                        thisColor = c_light_red;
                    } else {
                        thisColor = c_light_green;
                    }
                } else if( iVal < kVal ) {
                    if( i.bLowerIsBetter ) {
                        thisColor = c_light_green;
                    } else {
                        thisColor = c_light_red;
                    }
                }
                break;
            }
        }
    }
    return thisColor;
}

static int get_num_cols( std::vector<std::string> &rows )
{
    int cols = 0;

    for( const std::string &row : rows ) {
        cols = std::max( cols, static_cast<int>( string_split( row, ';' ).size() ) );
    }

    return cols;
}

static void draw_table( std::string_view s )
{
    std::vector<std::string> rows = string_split( s, '\n' );
    int num_cols = get_num_cols( rows );

    if( rows.empty() || num_cols == 0 ) {
        return;
    }

    if( ImGui::BeginTable( "##ITEMINFO_TABLE", num_cols,
                           ImGuiTableFlags_BordersH | ImGuiTableFlags_BordersV ) ) {
        const std::vector<std::string> chopped_up = string_split( rows.front(), ';' );
        for( const std::string &cell_text : chopped_up ) {
            // this prefix prevents imgui from drawing the text. We still have color tags, which imgui won't parse, so we don't want those exposed to the user.
            // But we still want proper column IDs. So we put them in, but we *hide them* with this.
            // This results in a column with an ID of e.g.
            // ##<color_white>Protection:</color>
            //
            // Not great for debugging, but better than having a column with default (randomly generated number) ID!
            const std::string invisible_ID_label = "##" + cell_text;
            ImGui::TableSetupColumn( invisible_ID_label.c_str(), ImGuiTableColumnFlags_WidthStretch );
        }
        ImGui::TableHeadersRow();
        // After putting in the invisible labels in the last for-loop, this writes the actual text. Just the same text without the ## marker, and
        // with our native functions doing the drawing. (So we parse color tags)
        for( size_t i = 0; i < chopped_up.size(); i++ ) {
            ImGui::TableSetColumnIndex( i );
            cataimgui::draw_colored_text( chopped_up[i], c_unset );
        }

        for( size_t i = 1; i < rows.size(); i++ ) {
            if( rows[i].empty() ) {
                continue;
            }
            ImGui::TableNextRow();
            const std::vector<std::string> delimited_strings = string_split( rows[i], ';' );
            for( const std::string &text : delimited_strings ) {
                ImGui::TableNextColumn();
                cataimgui::draw_colored_text( text, c_unset );
            }
        }

        ImGui::EndTable();
    }
}

void display_item_info( const std::vector<iteminfo> &vItemDisplay,
                        const std::vector<iteminfo> &vItemCompare )
{
    bool bAlreadyHasNewLine = true;
    for( const iteminfo &i : vItemDisplay ) {
        if( i.bIsArt ) {
            cataimgui::PushMonoFont();
        }
        if( i.isTable ) {
            draw_table( i.sName );
        } else if( i.sType == "DESCRIPTION" ) {
            if( i.bDrawName ) {
                if( i.sName == "--" ) {
                    if( !bAlreadyHasNewLine ) {
                        ImGui::NewLine();
                        bAlreadyHasNewLine = true;
                    }
                    ImGui::Separator();
                } else {
                    if( i.sName.find( '\n' ) != std::string::npos ) {
                        std::vector<std::string> lines = string_split( i.sName, '\n' );
                        for( std::string &line : lines ) {
                            cataimgui::TextColoredParagraph( c_white, line );
                            ImGui::NewLine();
                        }
                        ImGui::SameLine();
                    } else {
                        cataimgui::TextColoredParagraph( c_white, i.sName );
                    }
                    bAlreadyHasNewLine = false;
                }
            }
        } else {
            if( i.bDrawName ) {
                cataimgui::TextColoredParagraph( c_light_gray, i.sName );
                bAlreadyHasNewLine = false;
            }

            if( !i.sFmt.empty() ) {
                std::optional<cataimgui::Segment> value = std::nullopt;
                if( i.sValue != "-999" ) {
                    value = std::make_optional( cataimgui::Segment( i.sValue, get_comparison_color( i,
                        vItemCompare ) ) );
                }
                cataimgui::TextColoredParagraph( c_light_gray, i.sFmt, value );
                bAlreadyHasNewLine = false;
            } else if( i.sValue != "-999" ) {
                cataimgui::TextColoredParagraph( get_comparison_color( i, vItemCompare ),
                                                 i.sValue );
                bAlreadyHasNewLine = false;
            }
        }

        if( i.bIsArt ) {
            ImGui::PopFont();
        }

        if( i.bNewLine && !bAlreadyHasNewLine ) {
            ImGui::NewLine();
            bAlreadyHasNewLine = true;
        }
    }
}

input_event draw_item_info( const catacurses::window &win, item_info_data &data )
{
    return draw_item_info( [&]() -> catacurses::window {
        return win;
    }, data );
}

input_event draw_item_info( const std::function<catacurses::window()> &init_window,
                            item_info_data &data )
{
    std::string buffer;
    int line_num = data.use_full_win || data.without_border ? 0 : 1;
    if( !data.get_item_name().empty() ) {
        buffer += data.get_item_name() + "\n";
    }
    // If type name is set, and not already contained in item name, output it too
    if( !data.get_type_name().empty() &&
        data.get_item_name().find( data.get_type_name() ) == std::string::npos ) {
        buffer += data.get_type_name() + "\n";
    }
    for( unsigned int i = 0; i < data.padding; i++ ) {
        buffer += "\n";
    }

    buffer += format_item_info( data.get_item_display(), data.get_item_compare() );

    const int b = data.use_full_win ? 0 : ( data.without_border ? 1 : 2 );

    catacurses::window win;
    int width = 0;
    int height = 0;
    std::vector<std::string> folded;
    scrollbar item_info_bar;

    const auto clamp_ptr_selected_scroll = [&]() {
        if( *data.ptr_selected < 0 || height < 0 ||
            folded.size() < static_cast<size_t>( height ) ) {
            *data.ptr_selected = 0;
        } else if( static_cast<size_t>( *data.ptr_selected ) + height >= folded.size() ) {
            *data.ptr_selected = static_cast<int>( folded.size() ) - height;
        }
    };

    const auto init = [&]() {
        win = init_window();
        width = getmaxx( win ) - ( data.use_full_win ? 1 : b * 2 );
        height = getmaxy( win ) - ( data.use_full_win ? 0 : 2 );
        folded = foldstring( buffer, width - 1 );
        clamp_ptr_selected_scroll();
    };

    const auto redraw = [&]() {
        werase( win );
        for( int line = 0; line < height; ++line ) {
            const int idx = *data.ptr_selected + line;
            if( idx >= 0 && static_cast<size_t>( idx ) < folded.size() ) {
                if( folded[idx] == "--" ) {
                    mvwhline( win, point( b, line_num + line ), c_dark_gray, LINE_OXOX, width );
                } else {
                    trim_and_print( win, point( b, line_num + line ), width - 1, c_light_gray, folded[idx] );
                }
            }
        }
        item_info_bar.offset_x( data.scrollbar_left ? 0 : getmaxx( win ) - 1 )
                     .offset_y( data.without_border && data.use_full_win ? 0 : 1 )
                     .content_size( folded.size() ).viewport_size( height )
                     .viewport_pos( *data.ptr_selected )
                     .scroll_to_last( false )
                     .apply( win );
        if( !data.without_border ) {
            draw_custom_border( win, buffer.empty() );
        }
        wnoutrefresh( win );
    };

    if( data.without_getch ) {
        init();
        redraw();
        return input_event();
    }

    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        init();
        ui.position_from_window( win );
    } );
    ui.mark_resize();
    ui.on_redraw( [&]( const ui_adaptor & ) {
        redraw();
    } );

    input_context ctxt( "default", keyboard_mode::keychar );
    if( data.handle_scrolling ) {
        ctxt.register_action( "PAGE_UP" );
        ctxt.register_action( "PAGE_DOWN" );
        item_info_bar.set_draggable( ctxt );
    }
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    if( data.any_input ) {
        ctxt.register_action( "ANY_INPUT" );
    }

    std::string action;
    while( true ) {
        ui_manager::redraw();
        action = ctxt.handle_input();
        std::optional<point> coord = ctxt.get_coordinates_text( catacurses::stdscr );

        if( data.handle_scrolling && item_info_bar.handle_dragging( action, coord, *data.ptr_selected ) ) {
            // No action required, the scrollbar has handled it
        } else if( data.handle_scrolling && action == "PAGE_UP" ) {
            *data.ptr_selected -= height;
            clamp_ptr_selected_scroll();
        } else if( data.handle_scrolling && action == "PAGE_DOWN" ) {
            *data.ptr_selected += height;
            clamp_ptr_selected_scroll();
        } else if( action == "CONFIRM" || action == "QUIT" ||
                   ( data.any_input && action == "ANY_INPUT" &&
                     !ctxt.get_raw_input().sequence.empty() ) ) {
            break;
        }
    }

    return ctxt.get_raw_input();
}

// In non-SDL mode, width/height is just what's specified in the menu
#if defined( TUI )
// We need to override these for Windows console resizing
#   if !defined(_WIN32)
int get_terminal_width()
{
    int width = get_option<int>( "TERMINAL_X" );
    return width < EVEN_MINIMUM_TERM_WIDTH ? EVEN_MINIMUM_TERM_WIDTH : width;
}

int get_terminal_height()
{
    return get_option<int>( "TERMINAL_Y" );
}
#   endif

bool is_draw_tiles_mode()
{
    return false;
}
#endif

