#pragma once
#ifndef CATA_SRC_ITEM_GROUP_SPLIT_INTERNAL_H
#define CATA_SRC_ITEM_GROUP_SPLIT_INTERNAL_H

#include <cstddef>
#include <optional>
#include <string>

#include "domains/systems/calendar.h"
#include "domains/items/item_group.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/type_id.h"
#include "item.h" // IWYU pragma: export

class item;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::item_group_split
{

pocket_type guess_pocket_for( const item &container, const item &payload );
void put_into_container( Item_spawn_data::ItemList &items, std::size_t num_items,
                         const std::optional<itype_id> &container_type,
                         const std::optional<std::string> &container_variant,
                         bool sealed, time_point birthday,
                         Item_spawn_data::overflow_behaviour on_overflow,
                         const std::string &context,
                         const ccb::sim::WorldRuntime *world );

} // namespace ccb::internal::item_group_split

#endif // CATA_SRC_ITEM_GROUP_SPLIT_INTERNAL_H
