#include "scripting/lua_platform/lua_platform_items.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/items/items_internal.h"

namespace cata::lua_platform
{

void install_item_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write_fn,
    const std::function<time_point()> &current_time )
{
    sol::state_view lua( services.lua_state() );
    const auto require_item_write = [require_write_fn]() {
        require_write_fn();
    };
    items_service_detail::register_item_services(
        services, lua, current_runtime_generation, current_world_generation,
        require_read, require_item_write, current_time );
    items_service_detail::register_inventory_services(
        services, lua, current_runtime_generation, current_world_generation,
        require_read, require_item_write );
    items_service_detail::register_equipment_services(
        services, lua, current_runtime_generation, current_world_generation,
        require_item_write );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
