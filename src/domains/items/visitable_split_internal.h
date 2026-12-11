#pragma once
#ifndef CATA_SRC_VISITABLE_SPLIT_INTERNAL_H
#define CATA_SRC_VISITABLE_SPLIT_INTERNAL_H

#include <climits> // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

template <typename T>
inline T visitable_sum_no_wrap( T a, T b )
{
    if( a > std::numeric_limits<T>::max() - b ||
        b > std::numeric_limits<T>::max() - a ) {
        return std::numeric_limits<T>::max();
    }
    return a + b;
}

#endif // CATA_SRC_VISITABLE_SPLIT_INTERNAL_H
