#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_DIALOGUE_DIALOGUE_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_DIALOGUE_DIALOGUE_INTERNAL_H

#include <memory> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_dialogue.h" // IWYU pragma: export

struct dialogue;

namespace cata::lua_platform::dialogue
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
struct dialogue_context_lifetime {
    ::dialogue *native = nullptr;
    bool active = true;

    ::dialogue *dialogue_ptr() const noexcept {
        return active ? native : nullptr;
    }

    void retire() noexcept {
        active = false;
        native = nullptr;
    }
};

struct dialogue_lifetime {
    const ::dialogue *native_dialogue = nullptr;
    bool active = true;
    std::vector<std::weak_ptr<dialogue_session>> sessions;
    std::vector<std::weak_ptr<dialogue_context_lifetime>> contexts;

    void retire() noexcept;
};

namespace dialogue_detail
{
std::shared_ptr<dialogue_lifetime> active_lifetime_for( const ::dialogue &d );
void retire_lifetime( const std::shared_ptr<dialogue_lifetime> &lifetime ) noexcept;
void clear_session_response_callbacks( const dialogue_session &session ) noexcept;
} // namespace dialogue_detail
#endif
} // namespace cata::lua_platform::dialogue

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_DIALOGUE_DIALOGUE_INTERNAL_H
