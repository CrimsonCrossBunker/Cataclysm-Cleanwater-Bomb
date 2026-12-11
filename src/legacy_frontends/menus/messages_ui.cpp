#include "legacy_frontends/frontend_lifecycle.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <ostream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/catacharset.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/messages.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/systems/string_formatter.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/menus/ui_manager.h"

namespace ccb::legacy_frontends::menus
{
namespace
{

class messages_dialog
{
    public:
        messages_dialog(
            const std::vector<gameplay_message_entry> &history_newest_first,
            const std::vector<std::pair<int, const char *>> &msg_types,
            bool log_from_top );
        void run();

    private:
        void init( ui_adaptor &ui );
        void show();
        void input();
        void do_filter( const std::string &filter_str );
        std::vector<std::string> filter_help_text( int width ) const;
        void export_filtered_log() const;
        bool msg_type_from_name( int &type, const std::string &name ) const;

        const std::vector<gameplay_message_entry> &history_newest_first_;
        const std::vector<std::pair<int, const char *>> &msg_types_;
        const bool log_from_top_;

        const nc_color border_color;
        const nc_color filter_color;
        const nc_color time_color;
        const nc_color bracket_color;
        const nc_color filter_help_color;

        static constexpr int border_width = 1;
        static constexpr int padding_width = 1;
        int time_width = 0;
        int msg_width = 0;

        size_t max_lines = 0;

        int w_x = 0;
        int w_y = 0;
        int w_width = 0;
        int w_height = 0;
        catacurses::window w;

        int w_fh_x = 0;
        int w_fh_y = 0;
        int w_fh_width = 0;
        int w_fh_height = 0;
        catacurses::window w_filter_help;

        std::vector<std::string> help_text;

        string_input_popup filter;
        bool filtering = false;
        std::string filter_str;

        input_context ctxt;

        std::vector<std::pair<size_t, std::string>> folded_all;
        std::vector<size_t> folded_filtered;

        size_t offset = 0;

        bool canceled = false;
        bool errored = false;

        bool first_init = true;
};

messages_dialog::messages_dialog(
    const std::vector<gameplay_message_entry> &history_newest_first,
    const std::vector<std::pair<int, const char *>> &msg_types,
    const bool log_from_top )
    : history_newest_first_( history_newest_first ),
      msg_types_( msg_types ),
      log_from_top_( log_from_top ),
      border_color( BORDER_COLOR ),
      filter_color( c_white ),
      time_color( c_light_blue ),
      bracket_color( c_dark_gray ),
      filter_help_color( c_cyan )
{
}

bool messages_dialog::msg_type_from_name( int &type, const std::string &name ) const
{
    for( const auto &p : msg_types_ ) {
        if( name == pgettext( "message type", p.second ) ) {
            type = p.first;
            return true;
        }
    }
    return false;
}

void messages_dialog::init( ui_adaptor &ui )
{
    const int left_panel_width = panel_manager::get_manager().get_width_left();
    const int right_panel_width = panel_manager::get_manager().get_width_right();
    w_height = TERMY;
    w_y = 0;
    w_x = std::max( left_panel_width, right_panel_width );
    w_width = TERMX - 2 * w_x;
    if( w_width < w_height * 3 ) {
        w_x = left_panel_width;
        w_width = TERMX - left_panel_width - right_panel_width;
    }

    w = catacurses::newwin( w_height, w_width, point( w_x, w_y ) );

    if( first_init ) {
        ctxt = input_context( "MESSAGE_LOG" );
        ctxt.register_action( "UP", to_translation( "Scroll up" ) );
        ctxt.register_action( "DOWN", to_translation( "Scroll down" ) );
        ctxt.register_action( "PAGE_UP" );
        ctxt.register_action( "PAGE_DOWN" );
        ctxt.register_action( "FILTER" );
        ctxt.register_action( "RESET_FILTER" );
        ctxt.register_action( "EXPORT", to_translation( "Export filtered log" ) );
        ctxt.register_action( "QUIT" );
        ctxt.register_action( "HELP_KEYBINDINGS" );
        ctxt.register_action( "SCROLL_UP" );
        ctxt.register_action( "SCROLL_DOWN" );

        time_width = utf8_width( to_string_clipped( 1_turns, clipped_align::right ) );
    }

    if( border_width * 2 + time_width + padding_width >= w_width ||
        border_width * 2 >= w_height ) {
        errored = true;
        return;
    }
    msg_width = w_width - border_width * 2 - time_width - padding_width;
    max_lines = static_cast<size_t>( w_height - border_width * 2 );

    w_fh_width = w_width;
    w_fh_x = w_x;
    help_text = filter_help_text( w_fh_width - border_width * 2 );
    w_fh_height = help_text.size() + border_width * 2;
    w_fh_y = w_y + w_height - w_fh_height;
    w_filter_help = catacurses::newwin( w_fh_height, w_fh_width, point( w_fh_x, w_fh_y ) );

    filter.window( w_filter_help, point( border_width + 2, w_fh_height - 1 ),
                   w_fh_width - border_width - 2 );

    folded_all.clear();
    folded_filtered.clear();
    const size_t msg_count = history_newest_first_.size();
    for( size_t ind = 0; ind < msg_count; ++ind ) {
        const size_t msg_ind = log_from_top_ ? ind : msg_count - 1 - ind;
        const gameplay_message_entry &msg = history_newest_first_[msg_ind];
        const auto &folded = foldstring( msg.text_with_count, msg_width );
        for( const auto &it : folded ) {
            folded_filtered.emplace_back( folded_all.size() );
            folded_all.emplace_back( msg_ind, it );
        }
    }

    do_filter( filter_str );

    ui.position_from_window( w );

    first_init = false;
}

void messages_dialog::show()
{
    werase( w );
    draw_border( w, border_color );

    scrollbar()
    .offset_x( 0 )
    .offset_y( border_width )
    .content_size( folded_filtered.size() )
    .viewport_pos( offset )
    .viewport_size( max_lines )
    .apply( w );

    size_t line_from = 0;
    size_t line_to;
    if( offset < folded_filtered.size() ) {
        line_to = std::min( max_lines, folded_filtered.size() - offset );
    } else {
        line_to = 0;
    }

    if( !log_from_top_ ) {
        std::swap( line_from, line_to );
    }
    std::string prev_time_str;
    bool printing_range = false;
    for( size_t line = line_from; line != line_to; ) {
        if( !log_from_top_ ) {
            --line;
        }

        const size_t folded_ind = offset + line;
        const size_t msg_ind = folded_all[folded_filtered[folded_ind]].first;
        const gameplay_message_entry &msg = history_newest_first_[msg_ind];

        nc_color col = msgtype_to_color( static_cast<game_message_type>( msg.type ), false );

        print_colored_text( w, point( border_width + time_width + padding_width, border_width + line ),
                            col, col, folded_all[folded_filtered[folded_ind]].second );

        const std::string &time_str = msg.elapsed_clipped;

        if( time_str != prev_time_str ) {
            prev_time_str = time_str;
            right_print( w, border_width + line, border_width + msg_width + padding_width,
                         time_color, time_str );
            printing_range = false;
        } else {
            if( printing_range ) {
                const size_t last_line = log_from_top_ ? line - 1 : line + 1;
                mvwputch( w, point( border_width + time_width - 1, border_width + last_line ), bracket_color,
                          LINE_XOXO );
            }
            mvwputch( w, point( border_width + time_width - 1, border_width + line ), bracket_color,
                      log_from_top_ ? LINE_XXOO : LINE_OXXO );
            printing_range = true;
        }

        if( log_from_top_ ) {
            ++line;
        }
    }

    if( filtering ) {
        wnoutrefresh( w );
        werase( w_filter_help );
        draw_border( w_filter_help, border_color );
        for( size_t line = 0; line < help_text.size(); ++line ) {
            nc_color col = filter_help_color;
            print_colored_text( w_filter_help, point( border_width, border_width + line ), col, col,
                                help_text[line] );
        }
        mvwprintz( w_filter_help, point( border_width, w_fh_height - 1 ), border_color, "< " );
        mvwprintz( w_filter_help, point( w_fh_width - border_width - 2, w_fh_height - 1 ), border_color,
                   " >" );
        wnoutrefresh( w_filter_help );

        filter.query( false, true );
    } else {
        if( filter_str.empty() ) {
            mvwprintz( w, point( border_width, w_height - 1 ), border_color,
                       _( "< Press %s to filter, %s to export, %s to reset >" ),
                       ctxt.get_desc( "FILTER" ), ctxt.get_desc( "EXPORT" ),
                       ctxt.get_desc( "RESET_FILTER" ) );
        } else {
            mvwprintz( w, point( border_width, w_height - 1 ), border_color, "< %s >", filter_str );
            mvwprintz( w, point( border_width + 2, w_height - 1 ), filter_color, "%s", filter_str );
        }
        wnoutrefresh( w );
    }
}

void messages_dialog::do_filter( const std::string &new_filter_str )
{
    bool has_type_filter = false;
    int filter_type = static_cast<int>( m_neutral );
    std::string filter_text;
    const size_t colon = new_filter_str.find( ':' );
    if( colon != std::string::npos ) {
        has_type_filter = msg_type_from_name( filter_type, new_filter_str.substr( 0, colon ) );
        filter_text = new_filter_str.substr( colon + 1 );
    } else {
        filter_text = new_filter_str;
    }

    folded_filtered.clear();
    for( size_t folded_ind = 0; folded_ind < folded_all.size(); ) {
        const size_t msg_ind = folded_all[folded_ind].first;
        const gameplay_message_entry &msg = history_newest_first_[msg_ind];
        const bool match = ( !has_type_filter || filter_type == msg.type ) &&
                           ci_find_substr( remove_color_tags( msg.text_with_count ), filter_text ) >= 0;

        for( ; folded_ind < folded_all.size() && folded_all[folded_ind].first == msg_ind; ++folded_ind ) {
            if( match ) {
                folded_filtered.emplace_back( folded_ind );
            }
        }
    }

    if( log_from_top_ || max_lines > folded_filtered.size() ) {
        offset = 0;
    } else {
        offset = folded_filtered.size() - max_lines;
    }
}

void messages_dialog::export_filtered_log() const
{
    if( folded_filtered.empty() ) {
        popup( _( "No messages to export." ) );
        return;
    }

    std::unordered_set<size_t> seen;
    for( size_t folded_ind : folded_filtered ) {
        seen.insert( folded_all[folded_ind].first );
    }
    const size_t exported_count = seen.size();

    const bool success = write_to_file( "message_log_export.txt", [this]( std::ostream & fout ) {
        std::unordered_set<size_t> written;
        for( size_t folded_ind : folded_filtered ) {
            const size_t msg_ind = folded_all[folded_ind].first;
            if( !written.insert( msg_ind ).second ) {
                continue;
            }
            const gameplay_message_entry &msg = history_newest_first_[msg_ind];
            fout << "[" << msg.elapsed_clipped << "] " << remove_color_tags( msg.text_with_count ) << "\n";
        }
    }, "message_log_export" );

    if( success ) {
        popup( _( "Exported %zu messages to message_log_export.txt." ), exported_count );
    } else {
        popup( _( "Failed to export message log." ) );
    }
}

void messages_dialog::input()
{
    canceled = false;
    if( filtering ) {
        filter.query( false );
        if( filter.confirmed() || filter.canceled() ) {
            filtering = false;
        }
        if( !filter.canceled() ) {
            const std::string &new_filter_str = filter.text();
            if( new_filter_str != filter_str ) {
                filter_str = new_filter_str;
                do_filter( filter_str );
            }
        } else {
            filter.text( filter_str );
        }
    } else {
        const std::string &action = ctxt.handle_input();
        if( ( action == "DOWN" || action == "SCROLL_DOWN" ) &&
            offset + max_lines < folded_filtered.size() ) {
            ++offset;
        } else if( ( action == "UP" || action == "SCROLL_UP" ) && offset > 0 ) {
            --offset;
        } else if( action == "PAGE_DOWN" ) {
            if( offset + max_lines * 2 <= folded_filtered.size() ) {
                offset += max_lines;
            } else if( max_lines <= folded_filtered.size() ) {
                offset = folded_filtered.size() - max_lines;
            } else {
                offset = 0;
            }
        } else if( action == "PAGE_UP" ) {
            if( offset >= max_lines ) {
                offset -= max_lines;
            } else {
                offset = 0;
            }
        } else if( action == "FILTER" ) {
            filtering = true;
        } else if( action == "RESET_FILTER" ) {
            filter_str.clear();
            filter.text( filter_str );
            do_filter( filter_str );
        } else if( action == "EXPORT" ) {
            export_filtered_log();
        } else if( action == "QUIT" ) {
            canceled = true;
        }
    }
}

void messages_dialog::run()
{
    ui_adaptor ui;
    ui.on_screen_resize( [this]( ui_adaptor & ui ) {
        init( ui );
    } );
    ui.mark_resize();
    ui.on_redraw( [this]( const ui_adaptor & ) {
        show();
    } );

    while( !errored && !canceled ) {
        ui_manager::redraw();
        input();
    }
}

std::vector<std::string> messages_dialog::filter_help_text( const int width ) const
{
    const char *const &help_fmt = _(
                                      "<color_light_gray>The default is to search the entire message log.  "
                                      "Use message-types as prefixes followed by (:) to filter more specific.\n"
                                      "Valid message-type values are:</color> %s\n"
                                      "\n"
                                      "<color_white>Examples:</color>\n"
                                      "  <color_light_green>good</color><color_white>:mutation\n"
                                      "  :you pick up: 1</color>\n"
                                      "  <color_light_red>bad</color><color_white>:</color>\n"
                                      "\n"
                                  );
    std::string type_text;
    for( auto it = msg_types_.begin(); it != msg_types_.end(); ++it ) {
        const game_message_type gmt = static_cast<game_message_type>( it->first );
        if( debug_mode || gmt != m_debug ) {
            const std::string &col_name = get_all_colors().get_name( msgtype_to_color( gmt ) );
            auto next_it = std::next( it );
            if( !debug_mode && next_it != msg_types_.end() &&
                static_cast<game_message_type>( next_it->first ) == m_debug ) {
                next_it = std::next( next_it );
            }
            if( next_it != msg_types_.end() ) {
                type_text += string_format( pgettext( "message log", "<color_%1$s>%2$s</color>, " ),
                                            col_name, pgettext( "message type", it->second ) );
            } else {
                type_text += string_format( pgettext( "message log", "<color_%1$s>%2$s</color>." ),
                                            col_name, pgettext( "message type", it->second ) );
            }
        }
    }
    return foldstring( string_format( help_fmt, type_text ), width );
}

} // namespace

void show_messages_dialog_ui(
    const std::vector<gameplay_message_entry> &history_newest_first,
    const std::vector<std::pair<int, const char *>> &msg_types,
    const bool log_from_top )
{
    messages_dialog dlg( history_newest_first, msg_types, log_from_top );
    dlg.run();
}

void draw_messages_window_ui(
    const catacurses::window &ipk_target, const int left, const int top, const int right,
    const int bottom,
    const std::vector<gameplay_message_entry> &entries_newest_first,
    const bool log_from_top )
{
    if( entries_newest_first.empty() ) {
        return;
    }

    const int maxlength = right - left;
    int line = log_from_top ? top : bottom;

    if( log_from_top ) {
        for( const gameplay_message_entry &m : entries_newest_first ) {
            if( line > bottom ) {
                break;
            }
            std::string message_text = m.text_with_count;
            if( !m.is_recent ) {
                message_text = remove_color_tags( message_text );
            }
            for( const std::string &folded : foldstring( message_text, maxlength ) ) {
                if( line > bottom ) {
                    break;
                }
                wredrawln( ipk_target, line, 1 );
                nc_color col_out = m.color;
                print_colored_text( ipk_target, point( left, line++ ), col_out, m.color, folded );
            }
        }
    } else {
        for( const gameplay_message_entry &m : entries_newest_first ) {
            if( line < top ) {
                break;
            }
            if( m.in_cooldown ) {
                continue;
            }
            std::string message_text = m.text_with_count;
            if( !m.is_recent ) {
                message_text = remove_color_tags( message_text );
            }
            const auto folded_strings = foldstring( message_text, maxlength );
            const auto folded_rend = folded_strings.rend();
            for( auto string_iter = folded_strings.rbegin();
                 string_iter != folded_rend && line >= top; ++string_iter, line-- ) {
                wredrawln( ipk_target, line, 1 );
                nc_color col_out = m.color;
                print_colored_text( ipk_target, point( left, line ), col_out, m.color, *string_iter );
            }
        }
    }
}

void display_messages_in_window(
    const catacurses::window &ipk_target, const int left, const int top,
    const int right, const int bottom )
{
    bool log_from_top = false;
    const std::vector<Messages::display_message_snapshot> raw_entries =
        Messages::take_display_messages_snapshot( log_from_top );
    if( raw_entries.empty() ) {
        return;
    }
    std::vector<gameplay_message_entry> entries;
    entries.reserve( raw_entries.size() );
    for( const Messages::display_message_snapshot &src : raw_entries ) {
        gameplay_message_entry entry;
        entry.text_with_count = src.text_with_count;
        entry.color = src.color;
        entry.is_recent = src.is_recent;
        entry.in_cooldown = src.in_cooldown;
        entries.push_back( std::move( entry ) );
    }
    draw_messages_window_ui(
        ipk_target, left, top, right, bottom, entries, log_from_top );
}

} // namespace ccb::legacy_frontends::menus
