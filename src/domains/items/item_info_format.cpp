#include "domains/items/item_types.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "domains/items/iteminfo_query.h"
#include "domains/systems/color.h"
#include "domains/systems/output_text.h"

static std::string format_table( std::string_view s )
{
    std::string table;

    std::vector<std::string> rows = string_split( s, '\n' );

    if( rows.empty() ) {
        return table;
    }

    std::vector<std::string> header = string_split( rows[0], ';' );
    table += header[0] + ":";
    for( size_t col = 1; col < header.size(); col++ ) {
        table += ( col == 1 ? " " : ", " ) + header[col];
    }
    if( rows.size() > 1 ) {
        table += '\n';
    }

    for( size_t row = 1; row < rows.size(); row++ ) {
        if( rows[row].empty() ) {
            continue;
        }
        std::vector<std::string> cols = string_split( rows[row], ';' );
        table += "  " + cols[0] + ":";
        for( size_t i = 1; i < cols.size(); i++ ) {
            table += ( i == 1 ? " " : ", " ) + cols[i];
        }
        if( row + 1 < rows.size() && !rows[row + 1].empty() ) {
            table += '\n';
        }
    }

    return table;
}

namespace
{

nc_color compare_item_info_color( const iteminfo &i, const std::vector<iteminfo> &vItemCompare )
{
    for( const iteminfo &k : vItemCompare ) {
        if( k.sValue == "-999" || i.sName != k.sName || i.sType != k.sType ) {
            continue;
        }
        double iVal = i.dValue;
        double kVal = k.dValue;
        if( i.sFmt != k.sFmt ) {
            iVal = i.dUnitAdjustedVal;
            kVal = k.dUnitAdjustedVal;
        }
        if( iVal > kVal - .01 && iVal < kVal + .01 ) {
            return c_light_gray;
        }
        if( iVal > kVal ) {
            return i.bLowerIsBetter ? c_light_red : c_light_green;
        }
        if( iVal < kVal ) {
            return i.bLowerIsBetter ? c_light_green : c_light_red;
        }
        return c_yellow;
    }
    return c_yellow;
}

void append_item_info_entry( std::string &buffer, const iteminfo &i,
                             const std::vector<iteminfo> &vItemCompare, const bool is_new_line )
{
    if( i.isTable ) {
        buffer += format_table( i.sName );
        return;
    }
    if( i.sType == "DESCRIPTION" ) {
        if( !is_new_line ) {
            buffer += "\n";
        }
        if( i.bDrawName ) {
            buffer += i.sName;
        }
        return;
    }
    if( i.bDrawName ) {
        buffer += i.sName;
    }
    const size_t pos = i.sFmt.find( "<num>" );
    std::string post;
    if( pos != std::string::npos ) {
        buffer += i.sFmt.substr( 0, pos );
        post = i.sFmt.substr( pos + 5 );
    } else {
        buffer += i.sFmt;
    }
    if( i.sValue != "-999" ) {
        buffer += colorize( i.sValue, compare_item_info_color( i, vItemCompare ) );
    }
    buffer += post;
}

} // namespace

std::string format_item_info( const std::vector<iteminfo> &vItemDisplay,
                              const std::vector<iteminfo> &vItemCompare )
{
    std::string buffer;
    bool bIsNewLine = true;

    for( const iteminfo &i : vItemDisplay ) {
        append_item_info_entry( buffer, i, vItemCompare, bIsNewLine );
        bIsNewLine = i.bNewLine;
        if( bIsNewLine ) {
            buffer += "\n";
        }
    }

    return buffer;
}
