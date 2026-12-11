#include "scripting/lua_platform/camps/camps_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::camps_service_detail
{

static sol::table snapshot_camp_expansion(
    sol::state_view lua, basecamp &camp,
    const basecamp_platform_expansion &expansion,
    const game_handle &camp_handle, const game_handle_runtime &runtime,
    const std::size_t world_generation )
{
    sol::table value = lua.create_table();
    value["token"] = make_camp_expansion_token(
                         expansion, camp, camp_handle, runtime, world_generation );
    value["expansion_id"] = expansion.expansion_id;
    value["identity_generation"] = expansion.identity_generation;
    value["camp"] = camp_handle;
    value["camp_stable_id"] = expansion.camp_id;
    sol::table direction = lua.create_table();
    direction["x"] = expansion.direction.x();
    direction["y"] = expansion.direction.y();
    value["direction"] = std::move( direction );
    value["position"] = script_tripoint_coord::from_native(
                            coords::origin::abs,
                            coords::scale::overmap_terrain,
                            expansion.position.raw() );
    value["type"] = expansion.type;
    value["name"] = expansion.name;
    value["work_in_progress"] = expansion.work_in_progress;
    const faction_id owner = camp.get_owner();
    if( owner.is_null() ) {
        value["owner"] = sol::nil;
    } else {
        value["owner"] = script_game_id( "faction", owner.str() );
    }
    return value;
}

static std::optional<game_handle_error> resolve_camp_expansion(
    const camp_expansion_token &token, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle_runtime &runtime,
    const std::size_t world_generation, basecamp *&camp,
    basecamp_platform_expansion &expansion )
{
    if( !token.belongs_to( runtime ) ) {
        return game_handle_error{
            "stale_runtime", "CampExpansionToken belongs to a different or inactive runtime"
        };
    }
    if( token.world_generation() != world_generation ) {
        return game_handle_error{
            "stale_world", "CampExpansionToken belongs to a different world generation"
        };
    }
    if( !token.matches_context( camp_handle ) ) {
        return game_handle_error{
            "stale_expansion", "CampExpansionToken is bound to a different camp handle"
        };
    }
    std::optional<game_handle_error> error;
    camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return error;
    }
    if( resolve_manager( *camp, manager_handle, runtime, world_generation, error ) == nullptr ) {
        return error;
    }
    if( token.owner_faction() != camp->get_owner().str() ) {
        return game_handle_error{
            "stale_owner", "CampExpansionToken belongs to a retired camp owner"
        };
    }
    std::string rejection;
    if( !camp->platform_get_expansion(
            token.expansion_id(), token.identity_generation(), expansion, rejection ) ) {
        return game_handle_error{
            rejection.find( "retired" ) != std::string::npos ?
                     "stale_expansion" : "not_found", rejection
        };
    }
    if( expansion.camp_id != camp->platform_id() ) {
        return game_handle_error{
            "stale_expansion", "The expansion belongs to a different camp identity"
        };
    }
    return std::nullopt;
}

static void validate_expansion_name( const std::string_view name )
{
    if( name.empty() || name.size() > 64 ||
    std::any_of( name.begin(), name.end(), []( const unsigned char ch ) {
    return ch < 0x20U || ch == 0x7fU;
} ) ) {
        throw std::invalid_argument(
            "services.camps.expansions.create name must contain 1..64 printable bytes" );
    }
}

static sol::table create_camp_expansion(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const script_tripoint_coord &position_value,
    const std::string &type, const std::string &name,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    sol::state_view state( lua );
    validate_expansion_name( name );
    const tripoint_abs_omt position = require_omt(
                                          position_value, "services.camps.expansions.create" );
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( resolve_manager( *camp, manager_handle, runtime, world_generation, error ) == nullptr ) {
        return make_game_error_result( state, *error );
    }
    basecamp_platform_expansion expansion;
    std::string rejection;
    if( !camp->platform_create_expansion( type, name, position, expansion, rejection ) ) {
        return make_game_error_result( state, {
            "expansion_rejected", rejection
        } );
    }
    const game_handle current_camp = make_camp_handle( *camp, runtime, world_generation );
    sol::table value = snapshot_camp_expansion(
                           state, *camp, expansion, current_camp, runtime, world_generation );
    value["created"] = true;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

static sol::table list_camp_expansions(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    sol::state_view state( lua );
    const camp_page_options options = read_camp_page_options(
                                          requested, "services.camps.expansions.list",
                                          default_limit, maximum_limit );
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( resolve_manager( *camp, manager_handle, runtime, world_generation, error ) == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::vector<basecamp_platform_expansion> expansions =
        camp->platform_expansion_snapshot();
    const std::size_t begin = std::min( options.offset, expansions.size() );
    const std::size_t end = std::min(
                                expansions.size(), begin + static_cast<std::size_t>( options.limit ) );
    const game_handle current_camp = make_camp_handle( *camp, runtime, world_generation );
    sol::table entries = state.create_table();
    int returned = 0;
    for( std::size_t index = begin; index < end; ++index ) {
        entries[++returned] = snapshot_camp_expansion(
                                  state, *camp, expansions[index], current_camp,
                                  runtime, world_generation );
    }
    sol::table value = state.create_table();
    value["camp"] = current_camp;
    value["items"] = std::move( entries );
    value["total"] = static_cast<std::int64_t>( expansions.size() );
    value["offset"] = static_cast<std::int64_t>( options.offset );
    value["limit"] = options.limit;
    value["returned"] = returned;
    value["complete"] = end == expansions.size();
    value["truncated"] = end < expansions.size();
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

static sol::table get_camp_expansion(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const camp_expansion_token &token,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    sol::state_view state( lua );
    basecamp *camp = nullptr;
    basecamp_platform_expansion expansion;
    if( const std::optional<game_handle_error> error = resolve_camp_expansion(
            token, camp_handle, manager_handle, runtime, world_generation, camp, expansion ) ) {
        return make_game_error_result( state, *error );
    }
    const game_handle current_camp = make_camp_handle( *camp, runtime, world_generation );
    return make_game_value_result( state, sol::make_object( state,
            snapshot_camp_expansion( state, *camp, expansion,
                                     current_camp, runtime, world_generation ) ) );
}

static sol::table remove_camp_expansion(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const camp_expansion_token &token,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    sol::state_view state( lua );
    basecamp *camp = nullptr;
    basecamp_platform_expansion expansion;
    if( const std::optional<game_handle_error> error = resolve_camp_expansion(
            token, camp_handle, manager_handle, runtime, world_generation, camp, expansion ) ) {
        return make_game_error_result( state, *error );
    }
    std::string rejection;
    if( !camp->platform_remove_expansion(
            token.expansion_id(), token.identity_generation(), rejection ) ) {
        return make_game_error_result( state, {
            "expansion_rejected", rejection
        } );
    }
    sol::table value = state.create_table();
    value["removed"] = true;
    value["expansion_id"] = expansion.expansion_id;
    value["identity_generation"] = expansion.identity_generation;
    value["camp"] = camp_handle;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

void register_camp_expansion_services(
    sol::state_view lua,
    sol::table &camps,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::table expansions = lua.create_table();
    expansions.set_function( "create",
                             [current_runtime_generation, current_world_generation, require_write](
                                 sol::this_state state, const game_handle & camp, const game_handle & manager,
                                 const script_tripoint_coord & position, const std::string & type,
    const std::string & name ) {
        require_write();
        return create_camp_expansion(
                   state, camp, manager, position, type, name,
                   current_runtime_generation(), current_world_generation() );
    } );
    expansions.set_function( "list",
                             [current_runtime_generation, current_world_generation, require_read](
                                 sol::this_state state, const game_handle & camp, const game_handle & manager,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_camp_expansions(
                   state, camp, manager, options, current_runtime_generation(),
                   current_world_generation() );
    } );
    expansions.set_function( "get",
                             [current_runtime_generation, current_world_generation, require_read](
                                 sol::this_state state, const game_handle & camp, const game_handle & manager,
    const camp_expansion_token & token ) {
        require_read();
        return get_camp_expansion(
                   state, camp, manager, token, current_runtime_generation(),
                   current_world_generation() );
    } );
    expansions.set_function( "remove",
                             [current_runtime_generation, current_world_generation, require_write](
                                 sol::this_state state, const game_handle & camp, const game_handle & manager,
    const camp_expansion_token & token ) {
        require_write();
        return remove_camp_expansion(
                   state, camp, manager, token, current_runtime_generation(),
                   current_world_generation() );
    } );
    camps["expansions"] = std::move( expansions );
}

} // namespace cata::lua_platform::camps_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
