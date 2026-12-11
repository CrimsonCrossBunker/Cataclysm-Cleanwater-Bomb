#include "scripting/lua_platform/lua_platform_camps.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/camps/camps_internal.h"

namespace cata::lua_platform
{

void install_camp_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    lua.new_usertype<camp_task_token>(
        "CampTaskToken", sol::no_constructor,
        "task_id", sol::property( &camp_task_token::task_id ),
        "identity_generation", sol::property( &camp_task_token::identity_generation ),
        "runtime_generation", sol::property( &camp_task_token::runtime_generation ),
        "world_generation", sol::property( &camp_task_token::world_generation ),
        "camp_stable_id", sol::property( &camp_task_token::camp_stable_id ),
        "camp_identity_generation",
        sol::property( &camp_task_token::camp_identity_generation ),
        "manager_stable_id", sol::property( &camp_task_token::manager_stable_id ),
        "worker_stable_id", sol::property( &camp_task_token::worker_stable_id ),
        "manager_identity_generation",
        sol::property( &camp_task_token::manager_identity_generation ),
        "worker_identity_generation",
        sol::property( &camp_task_token::worker_identity_generation ),
        "is_valid",
        [current_runtime_generation, current_world_generation, require_read](
    const camp_task_token & token ) {
        require_read();
        camps_service_detail::resolved_platform_task resolved;
        return !camps_service_detail::resolve_platform_task(
                   token, token.camp_handle(), token.manager_handle(),
                   token.worker_handle(), current_runtime_generation(),
                   current_world_generation(), resolved );
    },
    sol::meta_function::to_string,
    &camp_task_token::to_string,
    sol::meta_function::equal_to,
    []( const camp_task_token & lhs, const camp_task_token & rhs ) {
        return lhs == rhs;
    } );
    lua.new_usertype<camp_expansion_token>(
        "CampExpansionToken", sol::no_constructor,
        "expansion_id", sol::property( &camp_expansion_token::expansion_id ),
        "identity_generation",
        sol::property( &camp_expansion_token::identity_generation ),
        "runtime_generation",
        sol::property( &camp_expansion_token::runtime_generation ),
        "world_generation",
        sol::property( &camp_expansion_token::world_generation ),
        "camp_stable_id",
        sol::property( &camp_expansion_token::camp_stable_id ),
        "camp_identity_generation",
        sol::property( &camp_expansion_token::camp_identity_generation ),
        "owner_faction",
        sol::property( &camp_expansion_token::owner_faction ),
        "is_valid",
        [current_runtime_generation, current_world_generation, require_read](
    const camp_expansion_token & token ) {
        require_read();
        std::optional<game_handle_error> error;
        if( !token.belongs_to( current_runtime_generation() ) ||
            token.world_generation() != current_world_generation() ) {
            return false;
        }
        basecamp *camp = camps_service_detail::resolve_camp(
                             token.camp_handle(),
                             current_runtime_generation(),
                             current_world_generation(), error );
        if( camp == nullptr || token.owner_faction() != camp->get_owner().str() ) {
            return false;
        }
        basecamp_platform_expansion expansion;
        std::string rejection;
        return camp->platform_get_expansion(
                   token.expansion_id(), token.identity_generation(), expansion, rejection );
    },
    sol::meta_function::to_string,
    &camp_expansion_token::to_string,
    sol::meta_function::equal_to,
    []( const camp_expansion_token & lhs, const camp_expansion_token & rhs ) {
        return lhs == rhs;
    } );

    sol::table camps = lua.create_table();
    camps_service_detail::register_camp_core_services(
        camps, current_runtime_generation, current_world_generation,
        require_read, require_write );
    camps_service_detail::register_camp_expansion_services(
        lua, camps, current_runtime_generation, current_world_generation,
        require_read, require_write );
    camps_service_detail::register_camp_task_services(
        lua, camps, current_runtime_generation, current_world_generation,
        require_read, require_write );
    camps_service_detail::register_camp_resource_services(
        lua, camps, current_runtime_generation, current_world_generation,
        require_read, require_write );
    services["camps"] = std::move( camps );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
