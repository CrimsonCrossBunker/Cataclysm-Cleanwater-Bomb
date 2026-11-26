#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CRAFTING_CRAFTING_CATEGORY_BRIDGE_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CRAFTING_CRAFTING_CATEGORY_BRIDGE_H

#include <string>
#include <vector>

#include "type_id.h"

class recipe;
class recipe_subset;

namespace cata::lua_platform
{

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
std::vector<const recipe *> recipes_from_category_bridge(
    const recipe_subset &available_recipes,
    const crafting_category_id &cat,
    const std::string &subcat );
#endif

} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CRAFTING_CRAFTING_CATEGORY_BRIDGE_H
