#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_INVENTORY_SYSTEM_H
#define CATA_SRC_DOMAINS_ITEMS_INVENTORY_SYSTEM_H

#include "protocol/command.h"

class Character;
class map;

namespace Pickup
{
struct selection;
} // namespace Pickup

namespace ccb::sim
{
class WorldMutationLog;
} // namespace ccb::sim

namespace ccb::domains::items
{

class InventorySystem
{
    public:
        protocol::CommandResult execute( const protocol::WorldCommand &cmd, Character &actor,
                                         map &here,
                                         ccb::sim::WorldMutationLog *log = nullptr ) const;

        protocol::CommandResult execute_pickup_selection( Character &actor, map &here,
                const Pickup::selection &selection,
                ccb::sim::WorldMutationLog *log = nullptr ) const;
};

const InventorySystem &default_inventory_system();

} // namespace ccb::domains::items

#endif // CATA_SRC_DOMAINS_ITEMS_INVENTORY_SYSTEM_H
