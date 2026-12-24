#pragma once
#ifndef CATA_SRC_ITEM_GROUP_INTERNAL_H
#define CATA_SRC_ITEM_GROUP_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export

#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/items/item_group.h" // IWYU pragma: export
#include "domains/items/pocket_type.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

class item;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::item_group_split
{

pocket_type guess_pocket_for( const item &container, const item &payload );
bool can_bulk_stack_single_item( const Single_item_creator &creator, const itype *it_type );
std::size_t create_single_item_entry( const Single_item_creator &creator,
                                      Item_spawn_data::ItemList &list,
                                      const time_point &birthday,
                                      Item_spawn_data::RecursionList &rec,
                                      spawn_flags flags,
                                      bool allow_bulk_stack,
                                      const ccb::sim::WorldRuntime *world );
void put_into_container( Item_spawn_data::ItemList &items, std::size_t num_items,
                         const std::optional<itype_id> &container_type,
                         const std::optional<std::string> &container_variant,
                         bool sealed, time_point birthday,
                         Item_spawn_data::overflow_behaviour on_overflow,
                         const std::string &context,
                         const ccb::sim::WorldRuntime *world );

} // namespace ccb::internal::item_group_split

#endif // CATA_SRC_ITEM_GROUP_INTERNAL_H
