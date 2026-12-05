#pragma once
#ifndef CATA_SRC_SIM_WORLD_WORLD_COMMAND_CONTEXT_H
#define CATA_SRC_SIM_WORLD_WORLD_COMMAND_CONTEXT_H

#include <functional>
#include <string>

#include "sim/world/world_runtime.h"

class Character;

namespace cata_mp
{
enum class firearm_outcome : int;
struct firearm_state;
struct inventory_activity_host_state;
struct peek_authorization;
struct pickup_host_state;
} // namespace cata_mp

namespace ccb::sim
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
    cata_mp::firearm_outcome firearm_result = static_cast<cata_mp::firearm_outcome>( 0 );
    bool partner_transferred = false;
    bool partner_moved = false;
};

inline WorldCommandExecContext *active_world_command_exec_context( WorldRuntime &rt ) noexcept
{
    return static_cast<WorldCommandExecContext *>( rt.command_exec_ctx() );
}

class ScopedWorldCommandExecContext
{
    public:
        explicit ScopedWorldCommandExecContext( WorldRuntime &rt,
                                                WorldCommandExecContext *const ctx ) noexcept :
            rt_( &rt ),
            prev_( active_world_command_exec_context( rt ) ) {
            rt_->set_command_exec_ctx( ctx );
        }
        ~ScopedWorldCommandExecContext() noexcept {
            if( rt_ != nullptr ) {
                rt_->set_command_exec_ctx( prev_ );
            }
        }

        ScopedWorldCommandExecContext( const ScopedWorldCommandExecContext & ) = delete;
        ScopedWorldCommandExecContext &operator=( const ScopedWorldCommandExecContext & ) = delete;

    private:
        WorldRuntime *rt_ = nullptr;
        WorldCommandExecContext *prev_ = nullptr;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_WORLD_COMMAND_CONTEXT_H
