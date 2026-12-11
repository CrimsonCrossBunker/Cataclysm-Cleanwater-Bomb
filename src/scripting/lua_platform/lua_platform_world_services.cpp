#include "scripting/lua_platform/lua_platform_world_services.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/world_services/world_services_internal.h"

namespace cata::lua_platform
{

void install_relocation_move_api(
    sol::table &relocation,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write,
    const std::function<void()> &require_dangerous_relocation,
    const std::function<bool()> &has_active_callback )
{
    relocation.set_function(
        "teleport_avatar",
        [current_runtime_generation, current_world_generation,
         require_write, require_dangerous_relocation, has_active_callback](
            sol::this_state lua, const game_handle & handle,
            const script_tripoint_coord & position,
    const sol::optional<sol::table> &options ) {
        require_write();
        require_dangerous_relocation();
        world_services_detail::require_active_callback(
            has_active_callback, "services.relocation.teleport_avatar" );
        return world_services_detail::teleport_creature_to_position(
                   lua, handle, position, options,
                   current_runtime_generation(),
                   current_world_generation(),
                   world_services_detail::creature_teleport_scope::avatar );
    } );
    relocation.set_function(
        "teleport_character",
        [current_runtime_generation, current_world_generation,
         require_write, require_dangerous_relocation, has_active_callback](
            sol::this_state lua, const game_handle & handle,
            const script_tripoint_coord & position,
    const sol::optional<sol::table> &options ) {
        require_write();
        require_dangerous_relocation();
        world_services_detail::require_active_callback(
            has_active_callback, "services.relocation.teleport_character" );
        return world_services_detail::teleport_creature_to_position(
                   lua, handle, position, options,
                   current_runtime_generation(),
                   current_world_generation(),
                   world_services_detail::creature_teleport_scope::character );
    } );
    relocation.set_function(
        "teleport_creature",
        [current_runtime_generation, current_world_generation,
         require_write, require_dangerous_relocation, has_active_callback](
            sol::this_state lua, const game_handle & handle,
            const script_tripoint_coord & position,
    const sol::optional<sol::table> &options ) {
        require_write();
        require_dangerous_relocation();
        world_services_detail::require_active_callback(
            has_active_callback, "services.relocation.teleport_creature" );
        return world_services_detail::teleport_creature_to_position(
                   lua, handle, position, options, current_runtime_generation(),
                   current_world_generation(),
                   world_services_detail::creature_teleport_scope::creature );
    } );
    relocation.set_function(
        "set_position",
        [current_runtime_generation, current_world_generation,
         require_write, require_dangerous_relocation, has_active_callback](
            sol::this_state lua, const game_handle & handle,
    const script_tripoint_coord & position ) {
        require_write();
        require_dangerous_relocation();
        world_services_detail::require_active_callback(
            has_active_callback, "services.relocation.set_position" );
        return world_services_detail::set_creature_position(
                   lua, handle, position, current_runtime_generation(),
                   current_world_generation() );
    } );
    relocation.set_function(
        "move",
        [current_runtime_generation, current_world_generation,
         require_write, require_dangerous_relocation, has_active_callback](
            sol::this_state lua, const game_handle & handle,
            const map_tile_token & target,
    const sol::optional<sol::table> &options ) {
        require_write();
        require_dangerous_relocation();
        world_services_detail::require_active_callback(
            has_active_callback, "services.relocation.move" );
        return world_services_detail::relocate_entity_move(
                   lua, handle, target, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void install_game_world_service_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<void()> &require_dangerous_relocation,
    const std::function<bool()> &has_active_callback,
    const std::function<bool()> &has_avatar_death_callback )
{
    sol::state_view state( services.lua_state() );

    world_services_detail::register_spawn_services(
        state, services, current_runtime_generation, current_world_generation,
        require_read, require_write, has_active_callback );

    world_services_detail::register_follower_services(
        state, services, current_runtime_generation, current_world_generation,
        require_read, require_write, has_active_callback );

    sol::table relocation = state.create_table();
    world_services_detail::register_relocation_world_services(
        relocation, current_runtime_generation, current_world_generation,
        require_write, require_dangerous_relocation, has_active_callback,
        has_avatar_death_callback );
    install_relocation_move_api(
        relocation, current_runtime_generation, current_world_generation,
        require_write, require_dangerous_relocation, has_active_callback );
    services["relocation"] = std::move( relocation );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
