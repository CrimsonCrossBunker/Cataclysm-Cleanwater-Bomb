#pragma once
#ifndef CATA_SRC_BUTCHERY_SPLIT_INTERNAL_H
#define CATA_SRC_BUTCHERY_SPLIT_INTERNAL_H

#include <optional> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export

class Character;
struct butchery_data;

struct butchery_product {
    item value;
    tripoint_bub_ms position;
    bool collect_liquid = false;
    bool direct_placement = false;
};

namespace butchery_detail
{
std::optional<bool> collect_butchery_products( const butchery_data &bt, Character &you,
        std::vector<butchery_product> &products );
} // namespace butchery_detail

#endif // CATA_SRC_BUTCHERY_SPLIT_INTERNAL_H
