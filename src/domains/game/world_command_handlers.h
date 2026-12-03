#pragma once
#ifndef CATA_SRC_DOMAINS_GAME_WORLD_COMMAND_HANDLERS_H
#define CATA_SRC_DOMAINS_GAME_WORLD_COMMAND_HANDLERS_H

#include <functional>
#include <string>

#include "mp_firearm.h"

class Character;
class map;

namespace cata_mp
{
struct inventory_activity_host_state;
struct peek_authorization;
struct pickup_host_state;
} // namespace cata_mp

namespace ccb::sim
{
class CommandDispatcher;
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::game
{

/**
 * Optional per-dispatch execution context bound by multiplayer host callers
 * that carry admission-local session state (firearm aim cursor, pickup
 * revision state, authoritative inventory activity state, partner target).
 * Single-player, MCP, AI, and standalone callers leave this unbound.
 */
struct WorldCommandExecContext {
    Character *actor_override = nullptr;
    cata_mp::firearm_state *firearm_state = nullptr;
    const cata_mp::peek_authorization *peek = nullptr;
    cata_mp::pickup_host_state *pickup_state = nullptr;
    cata_mp::inventory_activity_host_state *inventory_activity_state = nullptr;
    Character *partner_target = nullptr;
    bool authorized = true;
    std::function<bool( Character &, Character & )> swap_partner;
    std::function<void( Character &, Character & )> tap_partner;

    // Optional outputs filled by handlers when bound by a host caller.
    std::string raw_response;
    cata_mp::firearm_outcome firearm_result = cata_mp::firearm_outcome::rejected;
    bool partner_transferred = false;
    bool partner_moved = false;
};

class ScopedWorldCommandExecContext
{
    public:
        explicit ScopedWorldCommandExecContext( ccb::sim::WorldRuntime &rt,
                                                WorldCommandExecContext *ctx ) noexcept;
        ~ScopedWorldCommandExecContext() noexcept;

        ScopedWorldCommandExecContext( const ScopedWorldCommandExecContext & ) = delete;
        ScopedWorldCommandExecContext &operator=( const ScopedWorldCommandExecContext & ) = delete;

    private:
        ccb::sim::WorldRuntime *rt_ = nullptr;
        WorldCommandExecContext *prev_ = nullptr;
};

WorldCommandExecContext *active_world_command_exec_context( ccb::sim::WorldRuntime &rt ) noexcept;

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
