#pragma once
#ifndef CATA_SRC_NPC_AUTONOMY_INVENTORY_SPLIT_INTERNAL_H
#define CATA_SRC_NPC_AUTONOMY_INVENTORY_SPLIT_INTERNAL_H

#include "item_location.h"
#include "map.h" // IWYU pragma: export
#include "npc.h" // IWYU pragma: export

class item;
class npc;

namespace ccb::internal::npc_autonomy_inventory_split
{

bool accessible_source( npc &who, item_location loc );
int spare_quantity( npc &who, const item &it, bool sharing = false );
int team_transfer_quantity( npc &donor, npc &recipient, const item &it );

} // namespace ccb::internal::npc_autonomy_inventory_split

#endif // CATA_SRC_NPC_AUTONOMY_INVENTORY_SPLIT_INTERNAL_H
