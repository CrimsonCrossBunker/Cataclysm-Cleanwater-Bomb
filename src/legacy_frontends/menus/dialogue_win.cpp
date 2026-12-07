#include "legacy_frontends/menus/dialogue_win.h"

#include <array>
#include <string>
#include <vector>

#include <algorithm>
#include <iterator>

#include "domains/systems/catacharset.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "game.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output_ui.h"
#include "domains/missions/mission_dialogue.h"
#include "legacy_frontends/output.h"
#include "domains/map/point.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"

// Height of the response section
static const int RESPONSES_LINES = 15;

multiline_list_entry talk_data::get_entry() const
{
    multiline_list_entry entry;
    entry.entry_text = colorize( text, color );
    entry.prefix = formatted_hotkey( hotkey_desc, color );
    return entry;
}

dialogue_window::dialogue_window()
{
    responses_list = std::make_unique<multiline_list>( resp_win );
    history_view = std::make_unique<scrolling_text_view>( history_win );
}

void dialogue_window::resize( ui_adaptor &ui )
{
    const int win_beginy = TERMY > FULL_SCREEN_HEIGHT ? ( TERMY - FULL_SCREEN_HEIGHT ) / 4 : 0;
    const int win_beginx = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - FULL_SCREEN_WIDTH ) / 4 : 0;
    const int maxy = win_beginy ? TERMY - 2 * win_beginy : FULL_SCREEN_HEIGHT;
    const int maxx = win_beginx ? TERMX - 2 * win_beginx : FULL_SCREEN_WIDTH;
    d_win = catacurses::newwin( maxy, maxx, point( win_beginx, win_beginy ) );
    ui.position_from_window( d_win );
    history_win = catacurses::newwin( maxy - 1 - RESPONSES_LINES - 2 - 1, maxx - 1, point( win_beginx,
        win_beginy + 2 ) );
    resp_win = catacurses::newwin( RESPONSES_LINES - 1, maxx / 2, point( win_beginx,
        win_beginy + maxy - RESPONSES_LINES ) );

    // Reset size-dependant state
    update_history_view = true;
    responses_list->fold_entries();
}

void dialogue_window::draw( const std::string &npc_name )
{
    werase( d_win );

    print_header( npc_name );
    int ycurrent = getmaxy( d_win ) - 1 - RESPONSES_LINES + 1;
    const int xmid = getmaxx( d_win ) / 2;
    // Actions go on the right column; they're unaffected by scrolling.
    const int actions_xoffset = xmid + 2;
    nc_color cur_color = c_magenta;
    input_context ctxt( "DIALOGUE_CHOOSE_RESPONSE" );
    if( debug_mode ) {
        for( const std::string &line : responses_debug ) {
            ycurrent += fold_and_print( d_win, point( actions_xoffset, ycurrent - 1 ), xmid - 4, c_yellow,
                                        line );
        }
    } else {
        if( !is_computer && !is_not_conversation && !is_remote ) {
            std::string formatted_text = formatted_hotkey( ctxt.get_desc( "LOOK_AT", 1 ),
                cur_color ).append( _( "Look at" ) );
            print_colored_text( d_win, point( actions_xoffset, ycurrent ), cur_color, c_magenta,
                                formatted_text );
            ++ycurrent;
            formatted_text = formatted_hotkey( ctxt.get_desc( "SIZE_UP_STATS", 1 ),
                                               cur_color ).append( _( "Size up stats" ) );
            print_colored_text( d_win, point( actions_xoffset, ycurrent ), cur_color, c_magenta,
                                formatted_text );
            ++ycurrent;
            formatted_text = formatted_hotkey( ctxt.get_desc( "ASSESS_PERSONALITY", 1 ),
                                               cur_color ).append( _( "Assess personality" ) );
            print_colored_text( d_win, point( actions_xoffset, ycurrent ), cur_color, c_magenta,
                                formatted_text );
            ++ycurrent;
            formatted_text = formatted_hotkey( ctxt.get_desc( "YELL", 1 ), cur_color ).append( _( "Yell" ) );
            print_colored_text( d_win, point( actions_xoffset, ycurrent ), cur_color, c_magenta,
                                formatted_text );
            ++ycurrent;
            formatted_text = formatted_hotkey( ctxt.get_desc( "CHECK_OPINION", 1 ),
                                               cur_color ).append( _( "Check opinion" ) );
            print_colored_text( d_win, point( actions_xoffset, ycurrent ), cur_color, c_magenta,
                                formatted_text );
        }
    }

    wnoutrefresh( d_win );

    responses_list->print_entries();

    if( update_history_view ) {
        update_history_view = false;
        const int newindex = history.size() - num_lines_highlighted;
        std::string assembled;
        for( int i = 0; i < static_cast<int>( history.size() ); ++i ) {
            nc_color col = ( i >= newindex ) ? history[i].color : c_light_gray;
            assembled += colorize( history[i].text, col ).append( "\n" );
        }

        history_view->set_text( assembled, false );
    }
    history_view->draw( c_light_gray );
}

void dialogue_window::handle_scrolling( std::string &action, input_context &ctxt )
{
    if( responses_list->handle_navigation( action, ctxt ) ||
        history_view->handle_navigation( action, ctxt ) ) {
        // No further action required
    }
    sel_response = responses_list->get_entry_pos();
}

void dialogue_window::set_up_scrolling( input_context &ctxt ) const
{
    if( !is_computer && !is_not_conversation ) {
        ctxt.register_action( "LOOK_AT" );
        ctxt.register_action( "SIZE_UP_STATS" );
        ctxt.register_action( "ASSESS_PERSONALITY" );
        ctxt.register_action( "YELL" );
        ctxt.register_action( "CHECK_OPINION" );
    }
    history_view->set_up_navigation( ctxt, scrolling_key_scheme::angle_bracket_scroll );
    responses_list->set_up_navigation( ctxt );
}

void dialogue_window::add_to_history( const std::string &text, const std::string &speaker_name,
                                      nc_color speaker_color )
{
    add_to_history( speaker_name, speaker_color );
    add_to_history( text );
}

void dialogue_window::add_to_history( const std::string &text )
{
    add_to_history( text, default_color() );
}

void dialogue_window::add_to_history( const std::string &text, nc_color color )
{
    history.emplace_back( color, text );
    ++num_lines_highlighted;
    update_history_view = true;
}

void dialogue_window::add_history_separator()
{
    add_to_history( "", default_color() );
}

void dialogue_window::clear_history_highlights()
{
    num_lines_highlighted = 0;
}

nc_color dialogue_window::default_color() const
{
    return is_computer ? c_green : c_white;
}

void dialogue_window::print_header( const std::string &name ) const
{
    draw_border( d_win );
    if( is_computer ) {
        mvwprintz( d_win, point( 2, 1 ), default_color(), _( "Interaction: %s" ), name );
    } else if( !is_not_conversation ) {
        mvwprintz( d_win, point( 2, 1 ), default_color(), _( "Dialogue: %s" ), name );
    }
    const int xmax = getmaxx( d_win );
    int x_debug = 15 + utf8_width( name );
    const int ymax = getmaxy( d_win );
    const int ybar = ymax - 1 - RESPONSES_LINES - 1;
    const int flag_count = 5;
    std::array<bool, flag_count> debug_flags = { show_dynamic_line_conditionals, show_response_conditionals, show_dynamic_line_effects, show_response_effects, show_all_responses };
    std::array<std::string, flag_count> debug_show_toggle = { "DL_COND", "RESP_COND", "DL_EFF", "RESP_EFF", "ALL_RESP" };
    if( debug_mode ) {
        for( int i = 0; i < flag_count; i++ ) {
            mvwprintz( d_win, point( x_debug, 1 ), debug_flags[i] ? c_yellow : c_brown, debug_show_toggle[i] );
            x_debug += utf8_width( debug_show_toggle[i] ) + 1;
        }
        x_debug += 2;
        mvwprintz( d_win, point( x_debug, 1 ), default_color(), "talk_topic: " + debug_topic_name );
    }

    // Horizontal bar dividing history and responses
    wattron( d_win, BORDER_COLOR );
    mvwaddch( d_win, point( 0, ybar ), LINE_XXXO );
    mvwhline( d_win, point( 1, ybar ), LINE_OXOX, xmax - 1 );
    mvwaddch( d_win, point( xmax - 1, ybar ), LINE_XOXX );
    wattroff( d_win, BORDER_COLOR );
    if( is_computer ) {
        mvwprintz( d_win, point( 2, ybar + 1 ), default_color(), _( "Your input:" ) );
    } else if( is_not_conversation ) {
        mvwprintz( d_win, point( 2, ybar + 1 ), default_color(), _( "What do you do?" ) );
    } else {
        mvwprintz( d_win, point( 2, ybar + 1 ), default_color(), _( "Your response:" ) );
    }
}

void dialogue_window::set_responses( const std::vector<talk_data> &responses )
{
    responses_list->create_entries( responses );
}

void dialogue_window::set_responses_debug( const std::vector<std::string> &responses )
{
    responses_debug = responses;
}

namespace ccb::internal::dialogue_split
{
const talk_topic &special_talk( const std::string &action );
} // namespace ccb::internal::dialogue_split

talk_topic dialogue::opt( dialogue_window &d_win, const talk_topic &topic )
{
    if( !mission_dialogue::participants_live( *this ) ) {
        return talk_topic( "TALK_DONE" );
    }
    const auto debug_flags = [&d_win]() {
        dialogue_debug_flags flags;
        flags.show_dynamic_line_conditionals = d_win.show_dynamic_line_conditionals;
        flags.show_dynamic_line_effects = d_win.show_dynamic_line_effects;
        flags.show_response_conditionals = d_win.show_response_conditionals;
        flags.show_response_effects = d_win.show_response_effects;
        return flags;
    };
    const auto cur_speaker_name = [&]() {
        return speaker_name( d_win.is_not_conversation, d_win.remote_name );
    };

    d_win.add_history_separator();

    ui_adaptor ui;
    const auto resize_cb = [&]( ui_adaptor & ui ) {
        d_win.resize( ui );
    };
    ui.on_screen_resize( resize_cb );
    resize_cb( ui );

    const bool topic_ready = g != nullptr
                             ? ccb::legacy_frontends::menus::run_with_interactive_choices(
        g->runtime(), [&]() {
            return prepare_topic();
        } )
                             : prepare_topic();
    if( !topic_ready ) {
        return talk_topic( "TALK_DONE" );
    }
    std::string challenge = prepared_challenge();

    // Put quotes around challenge (unless it's an action)
    if( challenge.empty() || ( challenge.front() != '*' && challenge.front() != '&' ) ) {
        challenge = string_format( _( "\"%s\"" ), challenge );
    }

    challenge = uppercase_first_letter( challenge );

    d_win.clear_history_highlights();
    if( !challenge.empty() && challenge.front() == '&' ) {
        // No name prepended!
        challenge = challenge.substr( 1 );
        d_win.add_to_history( challenge );
    } else if( !challenge.empty() && challenge.front() == '*' ) {
        // Prepend name
        challenge = string_format( pgettext( "npc does something", "%s %s" ),
                                   cur_speaker_name(),
                                   challenge.substr( 1 ) );
        d_win.add_to_history( challenge );
    } else {
        d_win.add_to_history( challenge, cur_speaker_name(), speaker_color() );
    }
    if( debug_mode ) {
        std::vector < std::string > dynamic_line_debug = build_debug_info( debug_flags(), topic );
        for( auto &line : dynamic_line_debug ) {
            d_win.add_to_history( line );
        }
    }
    if( !mission_dialogue::participants_live( *this ) ) {
        return talk_topic( "TALK_DONE" );
    }

    if( responses.empty() ) {
        debugmsg( "No dialogue responses" );
        return talk_topic( "TALK_NONE" );
    }

    input_context ctxt( "DIALOGUE_CHOOSE_RESPONSE" );
    d_win.set_up_scrolling( ctxt );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "ANY_INPUT" );
    ctxt.register_action( "DEBUG_DIALOGUE_DL_CONDITIONAL" );
    ctxt.register_action( "DEBUG_DIALOGUE_RESP_CONDITIONAL" );
    ctxt.register_action( "DEBUG_DIALOGUE_DL_EFFECT" );
    ctxt.register_action( "DEBUG_DIALOGUE_RESP_EFFECT" );
    ctxt.register_action( "DEBUG_DIALOGUE_SHOW_ALL_RESPONSE" );
    ctxt.register_action( "QUIT" );
    std::vector < talk_data > response_lines;
    std::vector < input_event > response_hotkeys;
    const auto generate_response_lines = [&]() {
#if defined(__ANDROID__)
        ctxt.get_registered_manual_keys().clear();
#endif
        const hotkey_queue &queue = hotkey_queue::alphabets();
        response_lines.clear();
        response_hotkeys.clear();
        input_event evt = ctxt.first_unassigned_hotkey( queue );
        for( talk_response &response : responses ) {
            const dialogue_option_line line =
                response.create_option_line( *this, evt.short_description(), d_win.is_computer );
            talk_data td{ line.color, line.hotkey_desc, line.text };
            response_lines.emplace_back( td );
            response_hotkeys.emplace_back( evt );
#if defined(__ANDROID__)
            ctxt.register_manual_key( evt.get_first_input(), td.text );
#endif
            evt = ctxt.next_unassigned_hotkey( queue, evt );
        }
        d_win.set_responses( response_lines );
    };
    generate_response_lines();

    ui.on_redraw( [&]( const ui_adaptor & ) {
        d_win.draw( cur_speaker_name() );
    } );

    size_t response_ind = response_hotkeys.size();
    bool okay;
    for( ;; ) {
        do {
            std::string action;
            do {
                if( debug_mode ) {
                    d_win.set_responses_debug(
                        build_debug_info( debug_flags(), topic, d_win.sel_response ) );
                    d_win.debug_topic_name = topic.id;
                }
                ui_manager::redraw();
                input_event evt;
                action = ctxt.handle_input();
                if( !mission_dialogue::participants_live( *this ) ) {
                    return talk_topic( "TALK_DONE" );
                }
                evt = ctxt.get_raw_input();
                if( evt.type == input_event_t::error || evt.type == input_event_t::timeout ) {
                    continue;
                }
                d_win.handle_scrolling( action, ctxt );
                talk_topic st = ccb::internal::dialogue_split::special_talk( action );
                if( st.id != "TALK_NONE" ) {
                    responses_pending_ = false;
                    return st;
                }
                if( action == "HELP_KEYBINDINGS" ) {
                    // Reallocate hotkeys as keybindings may have changed
                    generate_response_lines();
                } else if( action == "CONFIRM" ) {
                    response_ind = d_win.sel_response;
                    //response condition must be reverified since non-selectable responses can be displayed
                    if( response_ind >= responses.size() ||
                        ( response_ind < response_condition_exists.size() &&
                          response_ind < response_condition_eval.size() &&
                          response_condition_exists[response_ind] &&
                          !response_condition_eval[response_ind] && !debug_mode ) ) {
                        action = "NONE";
                    }
                } else if( action == "DEBUG_DIALOGUE_DL_CONDITIONAL" ) {
                    d_win.show_dynamic_line_conditionals = !d_win.show_dynamic_line_conditionals;
                } else if( action == "DEBUG_DIALOGUE_RESP_CONDITIONAL" ) {
                    d_win.show_response_conditionals = !d_win.show_response_conditionals;
                } else if( action == "DEBUG_DIALOGUE_DL_EFFECT" ) {
                    d_win.show_dynamic_line_effects = !d_win.show_dynamic_line_effects;
                } else if( action == "DEBUG_DIALOGUE_RESP_EFFECT" ) {
                    d_win.show_response_effects = !d_win.show_response_effects;
                } else if( action == "DEBUG_DIALOGUE_SHOW_ALL_RESPONSE" ) {
                    d_win.show_all_responses = !d_win.show_all_responses;
                    if( debug_mode ) {
                        this->debug_ignore_conditionals = !this->debug_ignore_conditionals;
                        gen_responses( topic );
                        generate_response_lines();
                    }
                } else if( action == "ANY_INPUT" ) {
                    // Check real hotkeys; equivalent functionally to CONFIRM
                    const auto hotkey_it = std::find( response_hotkeys.begin(),
                                                      response_hotkeys.end(), evt );
                    response_ind = std::distance( response_hotkeys.begin(), hotkey_it );
                    if( response_ind >= responses.size() ||
                        ( response_ind < response_condition_exists.size() &&
                          response_ind < response_condition_eval.size() &&
                          response_condition_exists[response_ind] &&
                          !response_condition_eval[response_ind] && !debug_mode ) ) {
                        action = "NONE";
                    }
                } else if( action == "QUIT" ) {
                    response_ind = get_best_quit_response();
                }
            } while( response_ind >= response_hotkeys.size() ||
                     ( action != "ANY_INPUT" && action != "QUIT" && action != "CONFIRM" ) );
            okay = true;
            std::set < dialogue_consequence > consequences = responses[response_ind].get_consequences( *this );
            if( consequences.count( dialogue_consequence::hostile ) > 0 ) {
                okay = ccb::legacy_frontends::menus::confirm_yn(
                           "npctalk::dialogue_hostile", _( "You may be attacked!  Proceed?" ) );
            } else if( consequences.count( dialogue_consequence::helpless ) > 0 ) {
                okay = ccb::legacy_frontends::menus::confirm_yn(
                           "npctalk::dialogue_helpless", _( "You'll be helpless!  Proceed?" ) );
            }
        } while( !okay );

        const std::optional < talk_topic > selected = g != nullptr
                ? ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                    return select_response( response_ind, response_revision(), debug_mode );
                } )
                : select_response( response_ind, response_revision(), debug_mode );
        if( selected ) {
            d_win.add_history_separator();
            d_win.add_to_history( response_lines[response_ind].text, _( "You" ), c_light_blue );
            return *selected;
        }
        // Another actor may have taken the mission or changed a response condition while
        // the menu was open. Refresh choices without repeating the topic's effects.
        gen_responses( topic );
        if( responses.empty() ) {
            return talk_topic( "TALK_DONE" );
        }
        generate_response_lines();
        response_ind = response_hotkeys.size();
    }
}
