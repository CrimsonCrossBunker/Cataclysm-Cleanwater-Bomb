#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "lua_platform_npcs.h"

#include "scripting/lua_platform/npcs/npcs_internal.h"

namespace cata::lua_platform
{

sol::table detail::make_npc_dialogue_result(
    sol::state_view state, const avatar_talk_to_result result )
{
    sol::table value = state.create_table();
    switch( result ) {
        case avatar_talk_to_result::completed:
            value["status"] = "completed";
            value["started"] = true;
            value["completed"] = true;
            break;
        case avatar_talk_to_result::rejected:
            value["status"] = "rejected";
            value["started"] = false;
            value["completed"] = false;
            break;
        case avatar_talk_to_result::not_started:
            value["status"] = "not_started";
            value["started"] = false;
            value["completed"] = false;
            break;
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

void install_npc_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<void()> &invalidate_handles )
{
    sol::state_view lua( services.lua_state() );
    sol::table npcs = lua.create_table();
    npcs_detail::register_npc_query_services(
        npcs, current_runtime_generation, current_world_generation, require_read );
    npcs_detail::register_npc_identity_services(
        npcs, current_runtime_generation, current_world_generation, require_write );
    npcs_detail::register_npc_ai_rule_services(
        npcs, current_runtime_generation, current_world_generation,
        require_read, require_write );
    npcs_detail::register_npc_relationship_services(
        npcs, current_runtime_generation, current_world_generation, require_write );
    npcs_detail::register_npc_travel_companion_services(
        npcs, current_runtime_generation, current_world_generation,
        require_read, require_write );
    npcs_detail::register_npc_dialogue_ui_services(
        npcs, current_runtime_generation, current_world_generation,
        require_read, require_write, invalidate_handles );
    install_npc_domain_services(
        npcs, current_runtime_generation,
        current_world_generation,
        require_read, require_write );
    services["npcs"] = std::move( npcs );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
