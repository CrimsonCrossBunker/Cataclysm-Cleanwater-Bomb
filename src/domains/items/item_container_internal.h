#pragma once
#ifndef CATA_SRC_ITEM_CONTAINER_INTERNAL_H
#define CATA_SRC_ITEM_CONTAINER_INTERNAL_H

#include "item.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export

namespace ccb::internal::item_container_split
{
inline bool is_stackable_container_stack( const item &it )
{
    return it.count_by_charges() && it.charges > 1 && it.is_container();
}
} // namespace ccb::internal::item_container_split

#endif // CATA_SRC_ITEM_CONTAINER_INTERNAL_H
