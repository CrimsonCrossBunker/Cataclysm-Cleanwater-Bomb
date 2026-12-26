#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/camps/camps_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::camps_service_detail
{

tripoint_abs_omt require_omt( const script_tripoint_coord &value,
                              const std::string &api_name )
{
    if( value.native_origin() != coords::origin::abs ||
        value.native_scale() != coords::scale::overmap_terrain ) {
        throw std::invalid_argument( api_name +
                                     " requires an absolute overmap-terrain Tripoint" );
    }
    const tripoint_abs_omt result( value.to_native() );
    if( result.z() < -OVERMAP_DEPTH || result.z() > OVERMAP_HEIGHT ) {
        throw std::invalid_argument( api_name + " z-level is outside the overmap bounds" );
    }
    return result;
}

game_handle make_camp_handle( basecamp &camp,
                              const game_handle_runtime &runtime,
                              const std::size_t world_generation )
{
    return game_handle::from_camp( camp, {}, runtime, world_generation );
}

basecamp *resolve_camp( const game_handle &handle,
                        const game_handle_runtime &runtime,
                        const std::size_t world_generation,
                        std::optional<game_handle_error> &error )
{
    const native_handle_result<basecamp> resolved = handle.resolve_camp(
                runtime, world_generation );
    if( !resolved ) {
        error = resolved.error;
        return nullptr;
    }
    error.reset();
    return resolved.value;
}

Character *resolve_manager( basecamp &camp, const game_handle &handle,
                            const game_handle_runtime &runtime,
                            const std::size_t world_generation,
                            std::optional<game_handle_error> &error )
{
    Character *manager = resolve_exact_character(
                             handle, runtime, world_generation, error );
    if( manager == nullptr ) {
        return nullptr;
    }
    if( !manager->can_manage_basecamp() ) {
        error = game_handle_error{
            "wrong_subtype", "The camp manager must be an avatar or NPC Character"
        };
        return nullptr;
    }
    const ccb::sim::WorldRuntime *const world =
        manager->world() != nullptr ? manager->world() :
        ( camp.world() != nullptr ? camp.world() : runtime.world_runtime() );
    if( world == nullptr || world->factions() == nullptr ||
        camp.get_owner().is_null() ||
        world->factions()->get( camp.get_owner(), false ) == nullptr ) {
        error = game_handle_error{
            "invalid_owner", "The camp has no live owner faction"
        };
        return nullptr;
    }
    if( manager->get_faction() == nullptr || !camp.allowed_access_by( *manager ) ) {
        error = game_handle_error{
            "not_authorized", "The exact manager does not have access to this camp"
        };
        return nullptr;
    }
    return manager;
}

npc_ptr resolve_worker( basecamp &camp, const game_handle &handle,
                        const game_handle_runtime &runtime,
                        const std::size_t world_generation,
                        std::optional<game_handle_error> &error )
{
    npc *worker = resolve_exact_npc( handle, runtime, world_generation, error );
    if( worker == nullptr ) {
        return nullptr;
    }
    if( camp.get_owner().is_null() || worker->get_faction() == nullptr ||
        worker->get_faction()->id != camp.get_owner() ) {
        error = game_handle_error{
            "wrong_owner", "The exact NPC worker does not belong to the camp owner"
        };
        return nullptr;
    }
    const ccb::sim::WorldRuntime *const world =
        worker->world() != nullptr ? worker->world() :
        ( camp.world() != nullptr ? camp.world() : runtime.world_runtime() );
    if( world == nullptr || world->overmaps() == nullptr ) {
        error = game_handle_error{
            "unavailable", "No overmap buffer is available"
        };
        return nullptr;
    }
    overmapbuffer &omb = *world->overmaps();
    npc_ptr exact = omb.find_npc( worker->getID() );
    if( !exact || exact.get() != worker ) {
        error = game_handle_error{
            "stale_identity", "The exact NPC worker is not the live overmap instance"
        };
        return nullptr;
    }
    return exact;
}

std::uint64_t persistent_character_identity_generation( const Character &value )
{
    return value.platform_identity_gen();
}

camp_page_options read_camp_page_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name, const int default_limit_value,
    const int maximum_limit_value )
{
    camp_page_options result;
    result.limit = default_limit_value;
    if( requested ) {
        const lua_Integer offset = requested->get_or( "offset", lua_Integer( 0 ) );
        const lua_Integer limit = requested->get_or(
                                      "limit", lua_Integer( default_limit_value ) );
        if( offset < 0 || static_cast<std::uint64_t>( offset ) > 1000000U ) {
            throw std::invalid_argument( api_name + " offset must be within 0..1000000" );
        }
        if( limit < 0 || limit > maximum_limit_value ) {
            throw std::invalid_argument( api_name + " limit is outside its bound" );
        }
        result.offset = static_cast<std::size_t>( offset );
        result.limit = static_cast<int>( limit );
    }
    return result;
}

} // namespace cata::lua_platform::camps_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
