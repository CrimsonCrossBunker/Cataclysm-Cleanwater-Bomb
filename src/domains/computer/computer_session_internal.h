#pragma once
#ifndef CATA_SRC_DOMAINS_COMPUTER_COMPUTER_SESSION_INTERNAL_H
#define CATA_SRC_DOMAINS_COMPUTER_COMPUTER_SESSION_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/color.h" // IWYU pragma: export
#include "domains/computer/computer_session.h" // IWYU pragma: export
#include "domains/systems/output_text.h" // IWYU pragma: export
#include "sim/prompts/gameplay_prompt_port.h" // IWYU pragma: export
#include "sim/session/viewport_presentation_port.h" // IWYU pragma: export
#include "domains/systems/string_formatter.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export

template<typename ...Args>
bool computer_session::query_bool( const std::string &text, Args &&... args )
{
    return prompt_ynq( text, std::forward<Args>( args )... ) == ynq::yes;
}

template<typename ...Args>
bool computer_session::query_any( const std::string &text, Args &&... args )
{
    const std::string msg = string_format( text, std::forward<Args>( args )... );
    print_indented_line( 0, width, "%s", msg );
    return ccb::sim::prompts::wait_terminal_any_key(
    "computer_session::query_any", msg, []() {
        ccb::sim::session::redraw_viewport();
    } );
}


template<typename ...Args>
computer_session::ynq computer_session::prompt_ynq( const std::string &text, Args &&... args )
{
    const std::string formatted_text = string_format( text, std::forward<Args>( args )... );
    const int res = ccb::sim::prompts::prompt_terminal_ynq(
                        "computer_session::prompt_ynq", formatted_text,
    [this]( const std::string & line ) {
        print_indented_line( 0, width, "%s", line );
    },
    []() {
        ccb::sim::session::redraw_viewport();
    } );
    if( res == 0 ) {
        return ynq::yes;
    }
    if( res == 1 ) {
        return ynq::no;
    }
    return ynq::quit;
}

template<typename ...Args>
void computer_session::print_indented_line( const int indent, const int text_width,
        const std::string &text, Args &&... args )
{
    if( text_width <= 0 || height <= 0 ) {
        return;
    }
    const size_t uheight = static_cast<size_t>( height );
    const std::string formatted_text = string_format( text, std::forward<Args>( args )... );
    std::vector<std::string> folded = foldstring( formatted_text, text_width );
    if( folded.size() >= uheight ) {
        lines.clear();
    } else if( lines.size() + folded.size() > uheight ) {
        lines.erase( lines.begin(), lines.begin() + ( lines.size() + folded.size() - uheight ) );
    }
    lines.reserve( uheight );
    for( auto it = folded.size() >= uheight ? folded.end() - uheight : folded.begin();
         it < folded.end(); ++it ) {
        lines.emplace_back( indent, *it );
    }
}

template<typename ...Args>
void computer_session::print_line( const std::string &text, Args &&... args )
{
    print_indented_line( 0, width, text, std::forward<Args>( args )... );
}

template<typename ...Args>
void computer_session::print_error( const std::string &text, Args &&... args )
{
    const std::string formatted_text = string_format( text, std::forward<Args>( args )... );
    print_indented_line( 0, width, "%s", colorize( formatted_text, c_red ) );
}

template<typename ...Args>
void computer_session::print_text( const std::string &text, Args &&... args )
{
    print_indented_line( 1, width - 2, text, std::forward<Args>( args )... );
    print_newline();
}

#endif // CATA_SRC_DOMAINS_COMPUTER_COMPUTER_SESSION_INTERNAL_H
