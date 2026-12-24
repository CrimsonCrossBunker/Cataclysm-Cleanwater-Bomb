#include "legacy_frontends/menus/uilist.h"

#include <algorithm>
#include <iterator>
#include <numeric>
#include <set>
#include <string>
#include <vector>

#include "domains/systems/catacharset.h"
#include "domains/systems/output_text.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/output.h"

catacurses::window new_centered_win( int nlines, int ncols )
{
    int height = std::min( nlines, TERMY );
    int width = std::min( ncols, TERMX );
    point pos( ( TERMX - width ) / 2, ( TERMY - height ) / 2 );
    return catacurses::newwin( height, width, pos );
}

/**
* \defgroup UI "The UI Menu."
* @{
*/

static std::optional<input_event> hotkey_from_char( const int ch )
{
    if( ch == MENU_AUTOASSIGN ) {
        return std::nullopt;
    } else if( ch <= 0 || ch == ' ' ) {
        return input_event();
    }
    switch( input_manager::actual_keyboard_mode( keyboard_mode::keycode ) ) {
        case keyboard_mode::keycode:
            if( ch >= 'A' && ch <= 'Z' ) {
                return input_event( std::set<keymod_t>( { keymod_t::shift } ),
                                    ch - 'A' + 'a', input_event_t::keyboard_code );
            } else {
                return input_event( ch, input_event_t::keyboard_code );
            }
        case keyboard_mode::keychar:
            return input_event( ch, input_event_t::keyboard_char );
    }
    return input_event();
}

uilist_entry::uilist_entry( const std::string &txt )
    : retval( -1 ), enabled( true ), hotkey( std::nullopt ), txt( txt ),
      text_color( c_red_red )
{

}

uilist_entry::uilist_entry( const std::string &txt, const std::string &desc )
    : retval( -1 ), enabled( true ), hotkey( std::nullopt ), txt( txt ),
      desc( desc ), text_color( c_red_red )
{

}

uilist_entry::uilist_entry( const std::string &txt, const int key )
    : retval( -1 ), enabled( true ), hotkey( hotkey_from_char( key ) ), txt( txt ),
      text_color( c_red_red )
{

}

uilist_entry::uilist_entry( const std::string &txt, const std::optional<input_event> &key )
    : retval( -1 ), enabled( true ), hotkey( key ), txt( txt ),
      text_color( c_red_red )
{

}

uilist_entry::uilist_entry( const int retval, const bool enabled, const int key,
                            const std::string &txt )
    : retval( retval ), enabled( enabled ), hotkey( hotkey_from_char( key ) ), txt( txt ),
      text_color( c_red_red )
{

}

uilist_entry::uilist_entry( const int retval, const bool enabled,
                            const std::optional<input_event> &key,
                            const std::string &txt )
    : retval( retval ), enabled( enabled ), hotkey( key ), txt( txt ),
      text_color( c_red_red )
{

}

uilist_entry::uilist_entry( const int retval, const bool enabled, const int key,
                            const std::string &txt, const std::string &desc )
    : retval( retval ), enabled( enabled ), hotkey( hotkey_from_char( key ) ), txt( txt ),
      desc( desc ), text_color( c_red_red )
{

}

uilist_entry::uilist_entry( const int retval, const bool enabled,
                            const std::optional<input_event> &key, const std::string &txt, const std::string &desc )
    : retval( retval ), enabled( enabled ), hotkey( key ), txt( txt ),
      desc( desc ), text_color( c_red_red )
{

}

uilist_entry::uilist_entry( const int retval, const bool enabled, const int key,
                            const std::string &txt, const std::string &desc,
                            const std::string &column )
    : retval( retval ), enabled( enabled ), hotkey( hotkey_from_char( key ) ), txt( txt ),
      desc( desc ), ctxt( column ), text_color( c_red_red )
{

}

uilist_entry::uilist_entry( const int retval, const bool enabled,
                            const std::optional<input_event> &key,
                            const std::string &txt, const std::string &desc,
                            const std::string &column )
    : retval( retval ), enabled( enabled ), hotkey( key ), txt( txt ),
      desc( desc ), ctxt( column ), text_color( c_red_red )
{

}

uilist_entry::uilist_entry( const int retval, const bool enabled, const int key,
                            const std::string &txt,
                            const nc_color &keycolor, const nc_color &txtcolor )
    : retval( retval ), enabled( enabled ), hotkey( hotkey_from_char( key ) ), txt( txt ),
      hotkey_color( keycolor ), text_color( txtcolor )
{

}

const std::string &uilist_entry::_txt_nocolor()
{
    if( _txt_nocolor_cached.empty() && !txt.empty() ) {
        _txt_nocolor_cached = remove_color_tags( txt );
    }
    return _txt_nocolor_cached;
}

const std::string &uilist_entry::_ctxt_nocolor()
{
    if( _ctxt_nocolor_cached.empty() && !ctxt.empty() ) {
        _ctxt_nocolor_cached = remove_color_tags( ctxt );
    }
    return _ctxt_nocolor_cached;
}

void uilist::reset()
{
    init();
}

void uilist::addentry( const std::string &txt )
{
    entries.emplace_back( txt );
}

void uilist::addentry( const uilist_entry &entry )
{
    entries.emplace_back( entry );
}

void uilist::addentry( int retval, bool enabled, int key, const std::string &txt )
{
    entries.emplace_back( retval, enabled, key, txt );
}

void uilist::addentry( const int retval, const bool enabled,
                       const std::optional<input_event> &key,
                       const std::string &txt )
{
    entries.emplace_back( retval, enabled, key, txt );
}

void uilist::addentry_desc( const std::string &txt, const std::string &desc )
{
    entries.emplace_back( txt, desc );
}

void uilist::addentry_desc( int retval, bool enabled, int key, const std::string &txt,
                            const std::string &desc )
{
    entries.emplace_back( retval, enabled, key, txt, desc );
}

void uilist::addentry_desc( int retval, bool enabled, const std::optional<input_event> &key,
                            const std::string &txt, const std::string &desc )
{
    entries.emplace_back( retval, enabled, key, txt, desc );
}

void uilist::addentry_col( int retval, bool enabled, int key, const std::string &txt,
                           const std::string &column,
                           const std::string &desc )
{
    entries.emplace_back( retval, enabled, key, txt, desc, column );
}

void uilist::addentry_col( const int retval, const bool enabled,
                           const std::optional<input_event> &key,
                           const std::string &txt, const std::string &column,
                           const std::string &desc )
{
    entries.emplace_back( retval, enabled, key, txt, desc, column );
}

void uilist::settext( const std::string &str )
{
    text = str;
}

void uilist::set_selected( int index )
{
    selected = previewing = std::clamp( index, 0, static_cast<int>( entries.size() - 1 ) );
}

void uilist::add_category( const std::string &key, const std::string &name )
{
    categories.emplace_back( key, name );
}

void uilist::set_category( const std::string &key )
{
    const auto it = std::find_if( categories.begin(),
    categories.end(), [key]( std::pair<std::string, std::string> &pair ) {
        return pair.first == key;
    } );
    current_category = std::distance( categories.begin(), it );
}

void uilist::set_category_filter( const
                                  std::function<bool( const uilist_entry &, const std::string & )> &fun )
{
    category_filter = fun;
}

void uimenu::addentry( int retval, bool enabled, const std::vector<std::string> &col_content )
{
    cata_assert( static_cast<int>( col_content.size() ) == col_count );
    cols.emplace_back( retval, enabled, col_content );
}

void uimenu::finalize_addentries()
{
    menu.entries.clear();
    std::vector<int> maxes( col_count, 0 );
    // get max width of each column
    for( col &c : cols ) {
        int i = 0;
        for( const std::string &entry : c.col_content ) {
            maxes[i] = std::max( maxes[i], utf8_width( entry, true ) );
            ++i;
        }
    }
    // adding spacing between columns
    int free_width = suggest_width - std::reduce( maxes.begin(), maxes.end() );
    int spacing = std::min( 3, col_count > 1 ? free_width / ( col_count - 1 ) : 0 );
    if( spacing > 0 ) {
        for( int i = 0; i < col_count - 1; ++i ) {
            maxes[i] += spacing;
        }
    }

    for( col &c : cols ) {
        std::string row;
        int i = 0;
        for( const std::string &entry : c.col_content ) {
            // Pad with spaces
            // Add length of tags to number of spaces to pad with
            // That is length(entry_with_tags) - length(entry_without_tags)
            // Otherwise the entry padding will be shorter by number of chars in tags
            int entry_len_plus_tags = maxes[i] + utf8_width( entry, false ) - utf8_width( entry, true );
            row += string_format( "%-*s", entry_len_plus_tags, entry );
            ++i;
        }
        menu.addentry( c.retval, c.enabled, -1, row );
    }
}

void uimenu::set_selected( int index )
{
    menu.selected = menu.previewing = index;
}

void uimenu::set_title( const std::string &title )
{
    menu.title = title;
}

int uimenu::query()
{
    finalize_addentries();
    menu.query();
    return menu.ret;
}
