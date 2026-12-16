#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_STATE_H
#define CATA_SRC_LUA_PLATFORM_STATE_H

#include "domains/character/script_persistent_state.h"

namespace cata::lua_platform
{

using ccb::sim::scripting::assign_persistent_value;
using ccb::sim::scripting::character_script_state;
using ccb::sim::scripting::persistent_state_max_file_bytes;
using ccb::sim::scripting::persistent_state_max_key_bytes;
using ccb::sim::scripting::persistent_state_max_keys;
using ccb::sim::scripting::persistent_state_max_string_bytes;
using ccb::sim::scripting::persistent_state_max_value_bytes;
using ccb::sim::scripting::read_persistent_state;
using ccb::sim::scripting::script_array_value;
using ccb::sim::scripting::script_map_value;
using ccb::sim::scripting::script_null_value;
using ccb::sim::scripting::script_persistent_array;
using ccb::sim::scripting::script_persistent_map;
using ccb::sim::scripting::script_persistent_state;
using ccb::sim::scripting::script_persistent_tripoint;
using ccb::sim::scripting::script_persistent_value;
using ccb::sim::scripting::script_value_map;
using ccb::sim::scripting::write_persistent_state;

namespace detail
{
using ccb::sim::scripting::detail::bounded_state_output_buffer;
using ccb::sim::scripting::detail::read_persistent_value;
using ccb::sim::scripting::detail::write_persistent_value;
} // namespace detail

} // namespace cata::lua_platform

#endif // CATA_SRC_LUA_PLATFORM_STATE_H
