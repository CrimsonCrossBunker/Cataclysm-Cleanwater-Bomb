#include "scripting/lua_platform/lua_platform_creatures.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/creatures/creatures_internal.h"

namespace cata::lua_platform
{

void install_creature_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    creatures_service_detail::register_creatures_and_monsters_services(
        services, lua, current_runtime_generation, current_world_generation,
        require_read, require_write );
    sol::table characters = lua.create_table();
    creatures_service_detail::register_character_query_services(
        characters, current_runtime_generation, current_world_generation,
        require_read, require_write );
    creatures_service_detail::register_character_combat_state_services(
        characters, current_runtime_generation, current_world_generation,
        require_read, require_write );
    services["characters"] = std::move( characters );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
