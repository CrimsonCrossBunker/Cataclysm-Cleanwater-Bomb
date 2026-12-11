#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_LOADER_STATIC_DIALOGUE_TYPES_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_LOADER_STATIC_DIALOGUE_TYPES_H

#include "domains/dialogue/dialogue.h"

namespace cata::lua_platform::loader_detail
{

struct static_dialogue_predicate {
    talk_predicate test;
};

struct static_dialogue_action {
    talk_effect_fun_t effect;
};

} // namespace cata::lua_platform::loader_detail

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_LOADER_STATIC_DIALOGUE_TYPES_H
