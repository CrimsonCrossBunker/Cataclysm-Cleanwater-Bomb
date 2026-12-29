#include "domains/systems/output_text.h"

#include <cctype>
// IWYU pragma: no_include <sys/errno.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <stack>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/items/item_types.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/unicode.h"
#include "domains/systems/wcwidth.h"



namespace
{

void update_open_color_tags( const std::string &rawwline, std::vector<std::string> &tags )
{
    for( const size_t tag_pos : get_tag_positions( rawwline ) ) {
        if( tag_pos + 1 < rawwline.size() && rawwline[tag_pos + 1] == '/' ) {
            if( !tags.empty() ) {
                tags.pop_back();
            }
            continue;
        }
        const size_t tag_end = rawwline.find( '>', tag_pos );
        if( tag_end != std::string::npos ) {
            tags.emplace_back( rawwline.substr( tag_pos, tag_end + 1 - tag_pos ) );
        }
    }
}

std::string balance_line_color_tags( std::string wline, std::vector<std::string> &tags )
{
    const std::string rawwline = wline;
    if( !tags.empty() ) {
        std::string swline;
        for( const std::string &tag : tags ) {
            swline += tag;
        }
        swline += wline;
        wline = std::move( swline );
    }
    update_open_color_tags( rawwline, tags );
    for( auto it = tags.rbegin(); it != tags.rend(); ++it ) {
        // currently the only closing tag is </color>
        wline += "</color>";
    }
    return wline;
}

bool is_semantic_color_tag_name( const std::string_view name ) noexcept
{
    static constexpr std::array<std::string_view, 8> semantic_names = {
        "info", "stat", "header", "bold", "dark", "good", "bad", "neutral"
    };
    for( const std::string_view candidate : semantic_names ) {
        if( name == candidate ) {
            return true;
        }
    }
    return false;
}

bool is_removable_color_tag( const std::string_view inner ) noexcept
{
    if( inner.empty() || inner.find( '<' ) != std::string_view::npos ) {
        return false;
    }
    if( inner == "/color" || ( inner.size() >= 6 && inner.substr( 0, 6 ) == "color_" ) ) {
        return true;
    }
    return is_semantic_color_tag_name( inner.front() == '/' ? inner.substr( 1 ) : inner );
}

} // namespace

std::vector<std::string> foldstring( const std::string &str, int width, const char split )
{
    std::vector<std::string> lines;
    const bool should_wrap = width >= 1;
    std::stringstream sstr( str );
    std::string strline;
    std::vector<std::string> tags;
    while( std::getline( sstr, strline, '\n' ) ) {
        if( strline.empty() ) {
            // Special case empty lines as std::getline() sets failbit immediately
            // if the line is empty.
            lines.emplace_back();
            continue;
        }
        const std::string wrapped = should_wrap ? word_rewrap( strline, width, split ) : strline;
        std::stringstream swrapped( wrapped );
        std::string wline;
        while( std::getline( swrapped, wline, '\n' ) ) {
            // The resulting line can be printed independently and have the correct color
            lines.emplace_back( balance_line_color_tags( std::move( wline ), tags ) );
        }
    }
    return lines;
}

std::vector<std::string> split_by_color( std::string_view s )
{
    std::vector<std::string> ret;
    std::vector<size_t> tag_positions = get_tag_positions( s );
    size_t last_pos = 0;
    for( size_t tag_position : tag_positions ) {
        ret.emplace_back( s.substr( last_pos, tag_position - last_pos ) );
        last_pos = tag_position;
    }
    // and the last (or only) one
    ret.emplace_back( s.substr( last_pos, std::string::npos ) );
    return ret;
}

std::string remove_color_tags( std::string_view s )
{
    size_t pos = s.find( '<' );
    if( pos == std::string_view::npos ) {
        return std::string( s );
    }

    std::string ret;
    ret.reserve( s.size() );
    size_t copied = 0;
    while( pos != std::string_view::npos ) {
        const size_t close = s.find( '>', pos + 1 );
        if( close == std::string_view::npos ) {
            break;
        }
        const std::string_view inner = s.substr( pos + 1, close - pos - 1 );
        if( is_removable_color_tag( inner ) ) {
            ret.append( s.substr( copied, pos - copied ) );
            copied = close + 1;
            pos = s.find( '<', copied );
        } else {
            pos = s.find( '<', pos + 1 );
        }
    }
    ret.append( s.substr( copied ) );
    return ret;
}

color_tag_parse_result::tag_type update_color_stack(
    std::stack<nc_color> &color_stack, std::string_view seg,
    const report_color_error color_error )
{
    color_tag_parse_result tag = get_color_from_tag( seg, color_error );
    switch( tag.type ) {
        case color_tag_parse_result::open_color_tag:
            color_stack.push( tag.color );
            break;
        case color_tag_parse_result::close_color_tag:
            if( !color_stack.empty() ) {
                color_stack.pop();
            }
            break;
        case color_tag_parse_result::non_color_tag:
            // Do nothing
            break;
    }
    return tag.type;
}

std::string trim_by_length( const std::string &text, int width )
{
    if( width <= 0 ) {
        debugmsg( "Unable to trim string '%s' to width %d.  Returning empty string.", text, width );
        return "";
    }
    std::string sText;
    sText.reserve( width );
    if( utf8_width( remove_color_tags( text ) ) > width ) {

        int iLength = 0;
        std::string sTempText;
        sTempText.reserve( width );
        std::string sColor;
        std::string sColorClose;
        std::string sEllipsis = "\u2026";

        const std::vector<std::string> color_segments = split_by_color( text );
        for( size_t i = 0; i < color_segments.size() ; ++i ) {
            const std::string &seg = color_segments[i];
            if( seg.empty() ) {
                // TODO: Check is required right now because, for a fully-color-tagged string, split_by_color
                // returns an empty string first
                continue;
            }
            sColor.clear();
            sColorClose.clear();

            if( !seg.empty() && ( seg.substr( 0, 7 ) == "<color_" || seg.substr( 0, 7 ) == "</color" ) ) {
                sTempText = rm_prefix( seg );

                if( seg.substr( 0, 7 ) == "<color_" ) {
                    sColor = seg.substr( 0, seg.find( '>' ) + 1 );
                    sColorClose = "</color>";
                }
            } else {
                sTempText = seg;
            }

            const int iTempLen = utf8_width( sTempText );
            iLength += iTempLen;
            int next_char_width = 0;
            if( i + 1 < color_segments.size() ) {
                next_char_width = mk_wcwidth( UTF8_getch( remove_color_tags( color_segments[i + 1] ) ) );
            }

            int pos = 0;
            bool trimmed = false;
            if( iLength > width || ( iLength == width && i + 1 < color_segments.size() ) ) {
                // This segment won't fit OR
                // This segment just fits and there's another segment coming
                cursorx_to_position( sTempText.c_str(), iTempLen - ( iLength - width ) - 1, &pos, -1 );
                sTempText = sColor.append( sTempText.substr( 0, pos ) ).append( sEllipsis ).append( sColorClose );
                trimmed = true;
            } else if( iLength + next_char_width >= width ) {
                // This segments fits, but the next segment starts with a wide character
                sTempText = sColor.append( sTempText ).append( sColorClose ).append( sEllipsis );
                trimmed = true;
            }

            if( trimmed ) {
                sText += sTempText; // Color tags were handled when the segment was trimmed
                break;
            } else { // This segment fits, and the next one has room to start
                sText += sColor.append( sTempText ).append( sColorClose );
            }
        }
    } else {
        sText = text;
    }
    return sText;
}

void add_folded_name_and_value( std::vector<std::string> &current_vector, const std::string &name,
                                const std::string &value, const int field_width )
{
    const int name_width = utf8_width( name );
    const int value_width = utf8_width( value );
    if( name_width + value_width + 1 >= field_width ) {
        if( value_width >= field_width ) {
            debugmsg( "Unable to fit name (%s) and value (%s) in available space (%i)", name, value,
                      field_width );
        } else {
            std::vector<std::string> new_lines;
            new_lines = foldstring( name, field_width - value_width );
            const int spacing = field_width - utf8_width( new_lines.back() ) - value_width;
            new_lines.back() = new_lines.back() + std::string( spacing, ' ' ) + value;
            current_vector.insert( current_vector.end(), new_lines.begin(), new_lines.end() );
        }
    } else {
        const int spacing = field_width - name_width - value_width;
        current_vector.emplace_back( name + std::string( spacing, ' ' ) + value );
    }
}

void add_folded_name_and_value( std::vector<std::string> &current_vector, const std::string &name,
                                const int value, const int field_width )
{
    add_folded_name_and_value( current_vector, name, string_format( "%d", value ), field_width );
}

// returns single string with left aligned name and right aligned value
std::string trimmed_name_and_value( const std::string &name, const std::string &value,
                                    const int field_width )
{
    const int text_width = utf8_width( name ) + utf8_width( value );
    if( text_width >= field_width ) {
        //Since it's easier to abbreviate a string than a number, try to preserve the value
        std::string trimmed_name = trim_by_length( name, field_width - utf8_width( value ) - 1 );
        return trimmed_name + " " + value;
    } else {
        const int spacing = field_width - text_width;
        return name + std::string( spacing, ' ' ) + value;
    }
}

std::string trimmed_name_and_value( const std::string &name, int const value,
                                    const int field_width )
{
    return trimmed_name_and_value( name, string_format( "%d", value ), field_width );
}

std::vector<std::string> get_hotkeys( std::string_view s )
{
    std::vector<std::string> hotkeys;
    size_t start = s.find_first_of( '<' );
    size_t end = s.find_first_of( '>' );
    if( start != std::string::npos && end != std::string::npos ) {
        // hotkeys separated by '|' inside '<' and '>', for example "<e|E|?>"
        size_t lastsep = start;
        size_t sep = s.find_first_of( '|', start );
        while( sep < end ) {
            hotkeys.emplace_back( s.substr( lastsep + 1, sep - lastsep - 1 ) );
            lastsep = sep;
            sep = s.find_first_of( '|', sep + 1 );
        }
        hotkeys.emplace_back( s.substr( lastsep + 1, end - lastsep - 1 ) );
    }
    return hotkeys;
}

PopupFlags popup_flag_from_string( const std::string &str )
{
    if( str == "PF_GET_KEY" ) {
        return PF_GET_KEY;
    } else if( str == "PF_ON_TOP" ) {
        return PF_ON_TOP;
    } else if( str == "PF_FULLSCREEN" ) {
        return PF_FULLSCREEN;
    }
    return PF_NONE;
}

std::string string_replace( std::string text, const std::string &before, const std::string &after )
{
    // Check if there's something to replace (mandatory) and it's necessary (optional)
    // Second condition assumes that text is much longer than both &before and &after.
    if( before.empty() || before == after ) {
        return text;
    }

    const size_t before_len = before.length();
    const size_t after_len = after.length();
    size_t pos = 0;

    while( ( pos = text.find( before, pos ) ) != std::string::npos ) {
        text.replace( pos, before_len, after );
        pos += after_len;
    }

    return text;
}

std::string replace_colors( std::string text )
{
    static const std::vector<std::pair<std::string, std::string>> info_colors = {
        {"info", get_all_colors().get_name( c_info ) },
        {"stat", get_all_colors().get_name( c_stat ) },
        {"header", get_all_colors().get_name( c_header ) },
        {"bold", get_all_colors().get_name( c_bold ) },
        {"dark", get_all_colors().get_name( c_dark ) },
        {"good", get_all_colors().get_name( c_good ) },
        {"bad", get_all_colors().get_name( c_bad ) },
        {"neutral", get_all_colors().get_name( c_neutral ) },
    };

    for( const auto &elem : info_colors ) {
        text = string_replace( text, "<" + elem.first + ">", "<color_" + elem.second + ">" );
        text = string_replace( text, "</" + elem.first + ">", "</color>" );
    }

    return text;
}

static const std::array<translation, 3> item_filter_rule_intros {
    to_translation( "Type part of an item's name to filter it." ),
    to_translation( "Type part of an item's name to move nearby items to the bottom." ),
    to_translation( "Type part of an item's name to move nearby items to the top." )
};

namespace
{
struct ItemFilterPrefix {
    char key;
    translation example;
    translation description;
};
} // namespace

static const std::vector<ItemFilterPrefix> item_filter_prefixes = {
    { 'c', to_translation( "food" ), to_translation( "<color_cyan>category</color> of item" ) },
    { 'm', to_translation( "iron" ), to_translation( "<color_cyan>material</color> item is made of" ) },
    { 'q', to_translation( "hammering" ), to_translation( "<color_cyan>quality</color> provided by tool" ) },
    { 'n', to_translation( "toolshelf" ), to_translation( "<color_cyan>notes</color> written on item" ) },
    { 'f', to_translation( "freezerburn" ), to_translation( "<color_cyan>hidden flags</color> of an item" ) },
    { 's', to_translation( "devices" ), to_translation( "<color_cyan>skill</color> taught by books" ) },
    { 'd', to_translation( "pipe" ), to_translation( "<color_cyan>disassembled</color> components" ) },
    { 'L', to_translation( "122 cm" ), to_translation( "can contain item of <color_cyan>length</color>" ) },
    { 'V', to_translation( "450 ml" ), to_translation( "can contain item of <color_cyan>volume</color>" ) },
    { 'M', to_translation( "250 kg" ), to_translation( "can contain item of <color_cyan>mass</color>" ) },
    { 'v', to_translation( "hand" ), to_translation( "covers <color_cyan>body part</color>" ) },
    { 'e', to_translation( "close to skin" ), to_translation( "covers <color_cyan>layer</color>" ) },
    { 'b', to_translation( "mre;sealed" ), to_translation( "items satisfying <color_cyan>both</color> conditions" ) }
};

static const translation item_filter_help_1 = to_translation(
            "The default is to search item names.  Some single-character prefixes "
            "can be used with a colon <color_red>:</color> to search in other ways.  Additional filters "
            "are separated by commas <color_red>,</color>.\n"
            "Example: back,flash,aid, ,band\n\n" // NOLINT(cata-text-style): literal comma
        );
static const translation item_filter_help_2 = to_translation(
            "\nPlace [<color_red>--</color>] in front to include only matching items.\n"
            // An example of how to exclude items with - when filtering items.
            "Example: steel,-chunk,--c:spare parts"
        );

std::string item_filter_rule_string( const item_filter_type type )
{
    std::string description;
    const int tab_idx = static_cast<int>( type ) - static_cast<int>( item_filter_type::FIRST );
    description = item_filter_rule_intros[tab_idx] + "\n" + item_filter_help_1.translated();

    int max_example_length = 0;
    for( const auto &prefix : item_filter_prefixes ) {
        max_example_length = std::max( max_example_length, utf8_width( prefix.example.translated() ) );
    }
    std::string spaces( max_example_length, ' ' );
    {
        std::string example_name = _( "shirt" );
        int padding = max_example_length - utf8_width( example_name );
        description += string_format(
                           _( "  <color_white>%s</color>%.*s    %s\n" ),
                           example_name, padding, spaces,
                           _( "<color_cyan>name</color> of item" ) );

        std::string example_exclude = _( "rotten" );
        padding = max_example_length - utf8_width( example_exclude );
        description += string_format(
                           _( "  <color_yellow>-</color><color_white>%s</color>%.*s   %s\n" ),
                           example_exclude, padding, spaces,
                           _( "<color_cyan>names</color> to exclude" ) );
    }

    for( const auto &prefix : item_filter_prefixes ) {
        int padding = max_example_length - utf8_width( prefix.example.translated() );
        description += string_format(
                           _( "  <color_yellow>%c</color><color_white>:%s</color>%.*s  %s\n" ),
                           prefix.key, prefix.example, padding, spaces, prefix.description );
    }

    description += item_filter_help_2.translated();
    return description;
}

char rand_char()
{
    switch( rng_visual( 0, 9 ) ) {
        case 0:
            return '|';
        case 1:
            return '-';
        case 2:
            return '#';
        case 3:
            return '?';
        case 4:
            return '&';
        case 5:
            return '.';
        case 6:
            return '%';
        case 7:
            return '{';
        case 8:
            return '*';
        case 9:
            return '^';
    }
    return '?';
}

template<typename Predicate>
static std::string trim( std::string_view s, Predicate pred )
{
    auto wsfront = std::find_if_not( s.begin(), s.end(), pred );
    std::string_view::const_reverse_iterator wsfront_reverse( wsfront );
    auto wsend = std::find_if_not( s.crbegin(), wsfront_reverse, pred );
    return std::string( wsfront, wsend.base() );
}

std::string trim( std::string_view s )
{
    return trim( s, []( int c ) {
        return isspace( c );
    } );
}

template<typename Predicate>
static std::string rtrim( std::string_view s, Predicate pred )
{
    auto wsend = std::find_if_not( s.crbegin(), s.crend(), pred );
    return std::string( s.begin(), wsend.base() );
}

std::string rtrim( std::string_view s )
{
    return rtrim( s, []( int c ) {
        return isspace( c );
    } );
}

std::string trim_trailing_punctuations( std::string_view s )
{
    std::u32string u32s = utf8_to_utf32( s );
    auto it = std::find_if_not( u32s.rbegin(), u32s.rend(), []( char32_t ch ) {
        // '<' and '>' are used for tags and should not be removed
        return u32_ispunct( ch ) && ch != U'<' && ch != U'>';
    } );
    u32s.erase( it.base(), u32s.end() );
    return utf32_to_utf8( u32s );
}

std::string remove_punctuations( const std::string_view s )
{
    std::u32string u32s = utf8_to_utf32( s );
    std::u32string result;
    std::remove_copy_if( u32s.begin(), u32s.end(), std::back_inserter( result ),
    []( const char32_t ch ) {
        return u32_ispunct( ch ) && ch != '_';
    } );
    return utf32_to_utf8( result );
}

std::string to_upper_case( const std::string_view s )
{
    std::u32string u32s = utf8_to_utf32( s );
    std::transform( u32s.begin(), u32s.end(), u32s.begin(), u32_to_uppercase );
    return utf32_to_utf8( u32s );
}

std::string to_lower_case( const std::string_view s )
{
    std::u32string u32s = utf8_to_utf32( s );
    std::transform( u32s.begin(), u32s.end(), u32s.begin(), u32_to_lowercase );
    return utf32_to_utf8( u32s );
}

// find the position of each non-printing tag in a string
std::vector<size_t> get_tag_positions( std::string_view s )
{
    std::vector<size_t> ret;
    size_t pos = s.find( "<color_", 0, 7 );
    while( pos != std::string::npos ) {
        ret.push_back( pos );
        pos = s.find( "<color_", pos + 1, 7 );
    }
    pos = s.find( "</color>", 0, 8 );
    while( pos != std::string::npos ) {
        ret.push_back( pos );
        pos = s.find( "</color>", pos + 1, 8 );
    }
    std::sort( ret.begin(), ret.end() );
    return ret;
}

// utf-8 version
std::string word_rewrap( const std::string &in, int width, const uint32_t split )
{
    std::string o;

    // find non-printing tags
    std::vector<size_t> tag_positions = get_tag_positions( in );

    int lastwb  = 0; //last word break
    int lastout = 0;
    const char *instr = in.c_str();
    bool skipping_tag = false;
    bool just_wrapped = false;

    for( int j = 0, x = 0; j < static_cast<int>( in.size() ); ) {
        const char *ins = instr + j;
        int len = ANY_LENGTH;
        uint32_t uc = UTF8_getch( &ins, &len );

        if( uc == '<' ) { // maybe skip non-printing tag
            std::vector<size_t>::iterator it;
            for( it = tag_positions.begin(); it != tag_positions.end(); ++it ) {
                if( static_cast<int>( *it ) == j ) {
                    skipping_tag = true;
                    break;
                }
            }
        }

        const int old_j = j;
        j += ANY_LENGTH - len;

        if( skipping_tag ) {
            if( uc == '>' ) {
                skipping_tag = false;
            }
            continue;
        }

        if( just_wrapped && uc == ' ' ) { // ignore spaces after wrapping
            lastwb = lastout = j;
            continue;
        }

        x += mk_wcwidth( uc );

        if( uc == split || is_cjk_or_emoji( uc ) ) {
            if( x <= width ) {
                lastwb = j; // break after character
            } else {
                lastwb = old_j; // break before character
            }
        }

        if( x > width ) {
            if( lastwb == lastout ) {
                lastwb = old_j;
            }
            // old_j may equal to lastout, this checks it and ensures there's at least one character in the line.
            if( lastwb == lastout ) {
                lastwb = j;
            }
            for( int k = lastout; k < lastwb; k++ ) {
                o += in[k];
            }
            o += '\n';
            x = 0;
            lastout = j = lastwb;
            just_wrapped = true;
        } else {
            just_wrapped = false;
        }
    }
    for( int k = lastout; k < static_cast<int>( in.size() ); k++ ) {
        o += in[k];
    }

    return o;
}

item_info_data::item_info_data() = default;

item_info_data::item_info_data( const std::string &sItemName, const std::string &sTypeName,
                                const std::vector<iteminfo> &vItemDisplay,
                                const std::vector<iteminfo> &vItemCompare )
    : sItemName( sItemName ), sTypeName( sTypeName ),
      vItemDisplay( vItemDisplay ), vItemCompare( vItemCompare ) {}

item_info_data::item_info_data( const std::string &sItemName, const std::string &sTypeName,
                                const std::vector<iteminfo> &vItemDisplay,
                                const std::vector<iteminfo> &vItemCompare,
                                int &ptr_selected )
    : sItemName( sItemName ), sTypeName( sTypeName ),
      vItemDisplay( vItemDisplay ), vItemCompare( vItemCompare ),
      ptr_selected( &ptr_selected ) {}

item_info_data::item_info_data( const item_info_data & ) = default;
item_info_data::item_info_data( item_info_data && ) noexcept = default;
item_info_data &item_info_data::operator=( const item_info_data & ) = default;
item_info_data &item_info_data::operator=( item_info_data && ) noexcept = default;
item_info_data::~item_info_data() = default;

std::string string_from_int( const int ch )
{
    int charcode = ch;
    // LINE_NESW  - X for on, O for off
    switch( ch ) {
        case LINE_XOXO:
            charcode = LINE_XOXO_C;
            break;
        case LINE_OXOX:
            charcode = LINE_OXOX_C;
            break;
        case LINE_XXOO:
            charcode = LINE_XXOO_C;
            break;
        case LINE_OXXO:
            charcode = LINE_OXXO_C;
            break;
        case LINE_OOXX:
            charcode = LINE_OOXX_C;
            break;
        case LINE_XOOX:
            charcode = LINE_XOOX_C;
            break;
        case LINE_XXOX:
            charcode = LINE_XXOX_C;
            break;
        case LINE_XXXO:
            charcode = LINE_XXXO_C;
            break;
        case LINE_XOXX:
            charcode = LINE_XOXX_C;
            break;
        case LINE_OXXX:
            charcode = LINE_OXXX_C;
            break;
        case LINE_XXXX:
            charcode = LINE_XXXX_C;
            break;
        default:
            break;
    }
    // NOLINTNEXTLINE(modernize-avoid-c-arrays)
    char buffer[2] = { static_cast<char>( charcode ), '\0' };
    return buffer;
}

