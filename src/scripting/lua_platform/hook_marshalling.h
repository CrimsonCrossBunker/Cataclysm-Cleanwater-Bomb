#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_HOOK_MARSHALLING_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_HOOK_MARSHALLING_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "domains/character/script_persistent_state.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "scripting/lua_platform/lua_platform_state.h"
#include "scripting/lua_platform/zones/zones_internal.h"

namespace cata::lua_platform
{

struct runtime;

inline constexpr int max_hook_marshal_depth = 16;
inline constexpr std::size_t max_hook_marshal_nodes = 4096;

struct HookTable;

struct HookReboundHandle {
    game_handle handle;
    game_handle_runtime source_runtime;
    std::size_t world_generation = 0;
};

using HookKey = std::variant<std::int64_t, std::string>;
using HookValue = std::variant <
                  std::monostate,
                  bool,
                  std::int64_t,
                  double,
                  std::string,
                  script_null_value,
                  script_point_coord,
                  script_tripoint_coord,
                  script_game_id,
                  script_time_duration,
                  script_time_point,
                  script_unit_value,
                  zones_detail::script_zone_token,
                  HookReboundHandle,
                  std::shared_ptr<const HookTable>
                  >;

struct HookTable {
    std::vector<std::pair<HookKey, HookValue>> entries;
};

HookValue marshal_from_lua( const sol::object &obj, runtime *source_runtime,
                            std::string_view context_label );
sol::object marshal_to_lua( sol::state_view target_lua, const HookValue &value,
                            runtime &target_runtime );
std::vector<HookValue> marshal_variadic_results( const sol::protected_function_result &res,
        runtime *source_runtime,
        std::string_view context_label );
sol::variadic_results unmarshal_variadic_results( sol::state_view target_lua,
        const std::vector<HookValue> &values,
        runtime &target_runtime );
HookValue hook_value_from_persistent( const script_persistent_value &value );

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_HOOK_MARSHALLING_H
