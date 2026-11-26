#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/crafting/crafting_category_bridge.h"

#include <string>
#include <vector>

#include "crafting_gui.h"
#include "type_id.h"

namespace cata::lua_platform
{

std::vector<const recipe *> recipes_from_category_bridge(
    const recipe_subset &available_recipes,
    const crafting_category_id &cat,
    const std::string &subcat )
{
    return recipes_from_cat( available_recipes, cat, subcat ).first;
}

} // namespace cata::lua_platform

#endif
