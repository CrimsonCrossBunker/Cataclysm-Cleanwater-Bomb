#pragma once
#ifndef CATA_SRC_CHARACTER_BODY_SPLIT_INTERNAL_H
#define CATA_SRC_CHARACTER_BODY_SPLIT_INTERNAL_H

#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export

namespace character_body_detail
{
// Returns the number of multiples of tick_length we would "pass" on our way `from` to `to`
// For example, if `tick_length` is 1 hour, then going from 0:59 to 1:01 should return 1
inline int ticks_between( const time_point &from, const time_point &to,
                          const time_duration &tick_length )
{
    return ( to_turn<int>( to ) / to_turns<int>( tick_length ) ) - ( to_turn<int>
            ( from ) / to_turns<int>( tick_length ) );
}
} // namespace character_body_detail

#endif // CATA_SRC_CHARACTER_BODY_SPLIT_INTERNAL_H
