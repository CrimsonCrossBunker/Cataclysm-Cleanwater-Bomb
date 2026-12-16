#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_HOOK_CLI_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_HOOK_CLI_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstddef>
#include <iosfwd>
#include <string>
#include <vector>

namespace cata::lua_platform
{

bool execute_list_hooks_cli(
    const std::vector<std::string> &filter_mods,
    bool json_output, std::ostream &out, std::string &error );

std::size_t write_active_hooks_text( std::ostream &out );

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_HOOK_CLI_H
