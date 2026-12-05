#pragma once
#ifndef CATA_SRC_DOMAINS_GAME_WORLD_COMMAND_HANDLERS_H
#define CATA_SRC_DOMAINS_GAME_WORLD_COMMAND_HANDLERS_H

#include "sim/world/world_command_context.h"

namespace ccb::sim
{
class CommandDispatcher;
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::game
{

using ccb::sim::WorldCommandExecContext;
using ccb::sim::ScopedWorldCommandExecContext;
using ccb::sim::active_world_command_exec_context;

/**
 * Register all authoritative gameplay domain command handlers onto a
 * CommandDispatcher (typically WorldRuntime::commands()).
 */
void register_default_world_commands( ccb::sim::CommandDispatcher &dispatcher );

/** Register item/inventory/crafting handlers onto a CommandDispatcher. */
void register_item_world_commands( ccb::sim::CommandDispatcher &dispatcher );

/** Convenience wrapper registering handlers onto runtime.commands(). */
void register_default_world_commands( ccb::sim::WorldRuntime &runtime );

} // namespace ccb::domains::game

#endif // CATA_SRC_DOMAINS_GAME_WORLD_COMMAND_HANDLERS_H
