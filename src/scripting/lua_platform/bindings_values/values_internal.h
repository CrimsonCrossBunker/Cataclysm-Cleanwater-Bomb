#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_BINDINGS_VALUES_VALUES_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_BINDINGS_VALUES_VALUES_INTERNAL_H

#include <cstdint> // IWYU pragma: export
#include <string_view> // IWYU pragma: export

namespace cata::lua_platform::values_detail
{
#if CATA_ENABLE_LUA_PLATFORM
    std::int64_t checked_turn_count( long double turns, std::string_view operation );
#endif
} // namespace cata::lua_platform::values_detail

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_BINDINGS_VALUES_VALUES_INTERNAL_H
