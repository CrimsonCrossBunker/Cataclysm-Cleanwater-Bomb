#include "scripting/lua_platform/world_services/world_services_internal.h"
#include "domains/npc/npc.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_services_detail
{

static sol::table follower_mutation(
    sol::this_state lua, const game_handle &handle,
    const bool add,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr || world->sim_ops() == nullptr ) {
        return make_game_error_result(
        state, {
            "unavailable", "No active game is available"
        } );
    }
    std::optional<game_handle_error> error;
    npc *follower = resolve_exact_npc(
                        handle, runtime_generation,
                        world_generation, error );
    if( follower == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const character_id id = follower->getID();
    const std::vector<int> before =
        world->sim_ops()->follower_ids();
    const bool was_follower =
        std::find( before.begin(), before.end(), id.get_value() ) != before.end();
    if( add ) {
        world->sim_ops()->add_npc_follower( id.get_value() );
    } else {
        world->sim_ops()->remove_npc_follower( id.get_value() );
    }
    const std::vector<int> after =
        world->sim_ops()->follower_ids();
    const bool is_follower =
        std::find( after.begin(), after.end(), id.get_value() ) != after.end();

    sol::table value = state.create_table();
    value["id"] = id.get_value();
    value["name"] = follower->get_name();
    value["before"] = was_follower;
    value["after"] = is_follower;
    value["changed"] = was_follower != is_follower;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

static sol::table follower_list(
    sol::this_state lua,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr || world->sim_ops() == nullptr ) {
        return make_game_error_result(
        state, {
            "unavailable", "No active game is available"
        } );
    }
    const std::vector<int> followers =
        world->sim_ops()->follower_ids();
    const std::size_t returned = std::min(
                                     followers.size(),
                                     maximum_follower_results );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    std::size_t index = 0;
    for( const int raw_id : followers ) {
        if( index >= returned ) {
            break;
        }
        const character_id id( raw_id );
        sol::table entry = state.create_table();
        entry["id"] = id.get_value();
        npc *follower = ( *world->creatures() ).find_npc( id );
        entry["available"] = follower != nullptr;
        if( follower != nullptr ) {
            entry["name"] = follower->get_name();
            entry["handle"] = make_creature_handle(
                                  *follower, runtime_generation,
                                  world_generation );
            entry["position"] = absolute_position( *follower );
        } else {
            entry["name"] = std::string();
        }
        items[++index] = std::move( entry );
    }

    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["total"] = followers.size();
    value["returned"] = returned;
    value["limit"] = maximum_follower_results;
    value["truncated"] = returned < followers.size();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

void register_follower_services(
    sol::state_view state,
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<bool()> &has_active_callback )
{
    sol::table followers = state.create_table();
    followers.set_function(
        "list",
        [current_runtime_generation,
         current_world_generation,
    require_read]( sol::this_state lua ) {
        require_read();
        return follower_list(
                   lua, current_runtime_generation(),
                   current_world_generation() );
    } );
    followers.set_function(
        "add",
        [current_runtime_generation,
         current_world_generation,
         require_write,
         has_active_callback](
            sol::this_state lua,
    const game_handle & handle ) {
        require_write();
        require_active_callback(
            has_active_callback, "services.followers.add" );
        return follower_mutation(
                   lua, handle, true,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    followers.set_function(
        "remove",
        [current_runtime_generation,
         current_world_generation,
         require_write,
         has_active_callback](
            sol::this_state lua,
    const game_handle & handle ) {
        require_write();
        require_active_callback(
            has_active_callback, "services.followers.remove" );
        return follower_mutation(
                   lua, handle, false,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    services["followers"] = std::move( followers );
}

} // namespace cata::lua_platform::world_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
