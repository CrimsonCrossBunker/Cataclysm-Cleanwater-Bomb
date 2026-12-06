#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_MISSIONS_H
#define CATA_SRC_LUA_PLATFORM_MISSIONS_H

#include <cstddef>
#include <functional>
#include <optional>
#include <string>

#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_sol.h"

class mission;

namespace cata::lua_platform
{

class mission_token
{
    public:
        mission_token(
            int uid, std::size_t identity_generation,
            const game_handle_runtime &runtime,
            std::size_t world_generation );

        int uid() const noexcept;
        std::size_t identity_generation() const noexcept;
        std::size_t runtime_generation() const noexcept;
        std::size_t world_generation() const noexcept;
        bool belongs_to( const game_handle_runtime &runtime ) const noexcept;
        std::string to_string() const;

        friend bool operator==(
            const mission_token &lhs, const mission_token &rhs ) {
            return lhs.uid_ == rhs.uid_ &&
                   lhs.identity_generation_ == rhs.identity_generation_ &&
                   lhs.runtime_.same_identity( rhs.runtime_ ) &&
                   lhs.world_generation_ ==
                   rhs.world_generation_;
        }

    private:
        int uid_ = 0;
        std::size_t identity_generation_ = 0;
        game_handle_runtime runtime_;
        std::size_t world_generation_ = 0;
};

// Resolve a runtime-bound token immediately before a native operation.
mission *resolve_mission( const mission_token &token,
                          const game_handle_runtime &runtime_generation,
                          std::size_t world_generation,
                          std::optional<game_handle_error> &error );

// Install detached mission definitions plus runtime-owner- and generation-bound
// mission tokens.
// Mission pointers and mutable mission_type objects never cross into Lua.
void install_mission_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write );

} // namespace cata::lua_platform

#endif // CATA_SRC_LUA_PLATFORM_MISSIONS_H
