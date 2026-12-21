#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/camps/camps_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::camps_service_detail
{

namespace
{

overmapbuffer *camps_overmaps_ptr( const basecamp *camp = nullptr,
                                     const Character *who = nullptr,
                                     const ccb::sim::WorldRuntime *world = nullptr )
{
    if( camp != nullptr && camp->world() != nullptr && camp->world()->overmaps() != nullptr ) {
        return camp->world()->overmaps();
    }
    if( who != nullptr && who->world() != nullptr && who->world()->overmaps() != nullptr ) {
        return who->world()->overmaps();
    }
    return world != nullptr ? world->overmaps() : nullptr;
}

overmapbuffer &camps_overmaps( const basecamp *camp = nullptr,
                               const Character *who = nullptr,
                               const ccb::sim::WorldRuntime *world = nullptr )
{
    if( overmapbuffer *const omb = camps_overmaps_ptr( camp, who, world ) ) {
        return *omb;
    }
    throw std::runtime_error( "services.camps requires an active overmap buffer" );
}

struct camp_query_options {
    int radius_omt = default_radius_omt;
    int limit = default_limit;
};

struct camp_create_options {
    std::string type;
};

} // namespace

static tripoint_abs_ms require_map_square( const script_tripoint_coord &value,
        const std::string &api_name )
{
    if( value.native_origin() != coords::origin::abs ||
        value.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument( api_name +
                                     " requires an absolute map-square Tripoint" );
    }
    return tripoint_abs_ms( value.to_native() );
}

static sol::table snapshot_camp( sol::state_view lua, basecamp &camp,
                                 const game_handle &handle )
{
    sol::table value = lua.create_table();
    value["handle"] = handle;
    value["stable_id"] = camp.platform_id();
    value["identity_generation"] = handle.identity_generation();
    value["name"] = camp.camp_name();
    value["board_name"] = camp.board_name();
    value["valid"] = camp.is_valid();
    value["position"] = script_tripoint_coord::from_native(
                            coords::origin::abs,
                            coords::scale::overmap_terrain,
                            camp.camp_omt_pos().raw() );
    value["board_position"] = script_tripoint_coord::from_native(
                                  coords::origin::abs,
                                  coords::scale::map_square,
                                  camp.get_bb_pos_abs().raw() );
    value["assigned_worker_count"] = camp.exact_worker_count();
    const faction_id owner = camp.get_owner();
    if( owner.is_null() ) {
        value["owner"] = sol::nil;
    } else {
        value["owner"] = script_game_id( "faction", owner.str() );
    }
    return value;
}

static camp_query_options read_options( const sol::optional<sol::table> &requested )
{
    camp_query_options result;
    if( requested ) {
        result.radius_omt = requested->get_or( "radius_omt", result.radius_omt );
        result.limit = requested->get_or( "limit", result.limit );
    }
    if( result.radius_omt < 0 || result.radius_omt > maximum_radius_omt ) {
        throw std::invalid_argument( "services.camps.list radius_omt must be within 0..360" );
    }
    if( result.limit < 0 || result.limit > maximum_limit ) {
        throw std::invalid_argument( "services.camps.list limit must be within 0..256" );
    }
    return result;
}

static sol::table list_camps( sol::this_state lua,
                              const script_tripoint_coord &center,
                              const sol::optional<sol::table> &requested,
                              const game_handle_runtime &runtime,
                              const std::size_t world_generation )
{
    const tripoint_abs_omt native_center = require_omt( center, "services.camps.list" );
    const camp_query_options options = read_options( requested );
    overmapbuffer *const omb = camps_overmaps_ptr( nullptr, nullptr, runtime.world_runtime() );
    if( omb == nullptr ) {
        sol::state_view state( lua );
        return make_game_error_result(
                   state, { "unavailable", "No overmap buffer is available" } );
    }
    const std::vector<camp_reference> references = omb->get_camps_near(
            project_to<coords::sm>( native_center ), options.radius_omt * 2 );
    sol::state_view state( lua );
    sol::table items = state.create_table();
    int returned = 0;
    for( const camp_reference &reference : references ) {
        if( returned >= options.limit || reference.camp == nullptr ||
            !reference.camp->is_valid() ) {
            continue;
        }
        basecamp &camp = *reference.camp;
        const game_handle handle = make_camp_handle( camp, runtime, world_generation );
        items[++returned] = snapshot_camp( state, camp, handle );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["center"] = script_tripoint_coord::from_native(
                           coords::origin::abs,
                           coords::scale::overmap_terrain,
                           native_center.raw() );
    result["radius_omt"] = options.radius_omt;
    result["returned"] = returned;
    result["limit"] = options.limit;
    result["complete"] = returned < options.limit;
    return make_game_value_result( state, sol::make_object( state, std::move( result ) ) );
}

static bool player_has_owned_camp( const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr || world->primary_character() == nullptr ) {
        return false;
    }
    Character &player = world->player();
    const faction *player_faction = player.get_faction();
    if( player_faction == nullptr ) {
        return false;
    }
    overmapbuffer &omb = camps_overmaps( nullptr, &player, world );
    for( const tripoint_abs_omt &camp_position : player.identity().camps ) {
        const std::optional<basecamp *> camp =
            omb.find_camp( camp_position.xy() );
        if( camp && ( *camp )->get_owner() == player_faction->id ) {
            return true;
        }
    }
    return false;
}

static void validate_name( const std::string_view name )
{
    if( name.empty() || name.size() > maximum_name_bytes ) {
        throw std::invalid_argument( "services.camps.rename name must contain 1..25 bytes" );
    }
    if( std::any_of( name.begin(), name.end(), []( const unsigned char ch ) {
    return ch < 0x20U || ch == 0x7fU;
} ) ) {
        throw std::invalid_argument( "services.camps.rename name contains a control character" );
    }
}

static std::optional<basecamp *> find_exact_loaded_camp( const tripoint_abs_omt &position,
        overmapbuffer *omb = nullptr )
{
    overmapbuffer &resolved = omb != nullptr ? *omb : camps_overmaps();
    const overmap_with_local_coords located =
        resolved.get_existing_om_global( position );
    if( located.om == nullptr ) {
        return std::nullopt;
    }
    return located.om->find_camp( position.xy() );
}

static camp_create_options read_camp_create_options(
    const sol::optional<sol::table> &requested )
{
    if( !requested ) {
        throw std::invalid_argument(
            "services.camps.create requires options.type" );
    }
    camp_create_options result;
    for( const auto &entry : *requested ) {
        if( !entry.first.is<std::string>() ) {
            throw std::invalid_argument(
                "services.camps.create options keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "type" ) {
            throw std::invalid_argument(
                "services.camps.create options contains an unknown field '" + key + "'" );
        }
    }
    const sol::object raw_type = ( *requested )["type"];
    if( !raw_type.is<std::string>() ) {
        throw std::invalid_argument(
            "services.camps.create options.type must be a string" );
    }
    result.type = raw_type.as<std::string>();
    if( result.type.size() < base_camps::prefix_len ||
        result.type.rfind( base_camps::prefix, 0 ) != 0 ||
        ( !oter_str_id( result.type ).is_valid() &&
          !oter_type_str_id( result.type ).is_valid() &&
          !detail::overmap_terrain_type_is_pending( result.type ) &&
          !recipe_id( result.type ).is_valid() ) ) {
        throw std::invalid_argument(
            "services.camps.create options.type must be a valid Platform camp type" );
    }
    return result;
}

static Character *resolve_create_manager( const game_handle &handle,
        const game_handle_runtime &runtime,
        const std::size_t world_generation,
        const faction_id &owner,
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
    if( manager->is_dead_state() || manager->get_faction() == nullptr ) {
        error = game_handle_error{
            "stale_identity", "The camp manager is not a live Character"
        };
        return nullptr;
    }
    if( manager->get_faction()->id != owner ) {
        error = game_handle_error{
            "wrong_owner", "The exact manager does not belong to the requested camp owner"
        };
        return nullptr;
    }
    return manager;
}

static bool validate_camp_create_terrain( overmapbuffer &omb,
        const tripoint_abs_omt &position,
        std::string &error )
{
    if( position == tripoint_abs_omt() ||
        position.z() < -OVERMAP_DEPTH || position.z() > OVERMAP_HEIGHT ) {
        error = "camp position is outside the world overmap bounds";
        return false;
    }
    const oter_id &terrain = omb.ter( position );
    if( !terrain.id().is_valid() ) {
        error = "camp position has no valid overmap terrain";
        return false;
    }
    return true;
}

static sol::table create_camp( sol::this_state lua,
                               const script_game_id &owner_value,
                               const game_handle &manager_handle,
                               const script_tripoint_coord &position_value,
                               const std::string &name,
                               const sol::optional<sol::table> &options,
                               const game_handle_runtime &runtime,
                               const std::size_t world_generation )
{
    sol::state_view state( lua );
    if( owner_value.kind() != "faction" || !owner_value.is_valid() ) {
        throw std::invalid_argument(
            "services.camps.create owner_faction must be GameId<faction>" );
    }
    validate_name( name );
    const tripoint_abs_omt position = require_omt(
                                          position_value, "services.camps.create" );
    const camp_create_options create_options = read_camp_create_options( options );
    const faction_id owner( owner_value.value() );
    std::optional<game_handle_error> error;
    Character *manager = resolve_create_manager(
                             manager_handle, runtime, world_generation, owner, error );
    if( manager == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const ccb::sim::WorldRuntime *const world =
        manager->world() != nullptr ? manager->world() : runtime.world_runtime();
    if( world == nullptr || world->factions() == nullptr ||
        world->factions()->get( owner, false ) == nullptr ) {
        return make_game_error_result( state, {
            "owner_not_found", "The requested camp owner faction is not live"
        } );
    }
    overmapbuffer &omb = camps_overmaps( nullptr, manager, world );
    std::string rejection;
    if( !validate_camp_create_terrain( omb, position, rejection ) ) {
        return make_game_error_result( state, {
            "invalid_terrain", rejection
        } );
    }
    if( const std::optional<basecamp *> existing = find_exact_loaded_camp( position, &omb );
        existing && *existing != nullptr ) {
        return make_game_error_result( state, {
            "camp_conflict", "A camp already occupies the explicit OMT position"
        } );
    }

    // Construct and fully initialize the detached candidate before publishing
    // it to the overmap.  No caller-visible camp identity exists until the
    // final add, so an exception or failed postcondition leaves no partial
    // Platform camp record behind.
    basecamp candidate( name, position, runtime.world_runtime() );
    candidate.set_owner( owner );
    candidate.define_camp( position, create_options.type, false );
    const std::uint64_t candidate_id = candidate.platform_id();
    try {
        omb.add_camp( candidate );
    } catch( const std::exception &exception ) {
        if( const std::optional<basecamp *> published =
                find_exact_loaded_camp( position, &omb );
            published && *published != nullptr &&
            ( *published )->platform_id() == candidate_id ) {
            // `add_camp` is normally all-or-nothing.  Keep the postcondition
            // defensive in case a lower layer published before throwing.
            omb.remove_camp( position.xy() );
        }
        return make_game_error_result( state, {
            "create_failed", std::string( "Camp creation was rolled back: " ) +
            exception.what()
        } );
    } catch( ... ) {
        if( const std::optional<basecamp *> published =
                find_exact_loaded_camp( position, &omb );
            published && *published != nullptr &&
            ( *published )->platform_id() == candidate_id ) {
            omb.remove_camp( position.xy() );
        }
        return make_game_error_result( state, {
            "create_failed", "Camp creation was rolled back after an unknown failure"
        } );
    }
    const std::optional<basecamp *> created = find_exact_loaded_camp( position, &omb );
    if( !created || *created == nullptr || ( *created )->platform_id() != candidate_id ) {
        return make_game_error_result( state, {
            "create_failed", "The camp publish postcondition failed"
        } );
    }
    basecamp &camp = **created;
    const game_handle camp_handle = make_camp_handle( camp, runtime, world_generation );
    sol::table value = snapshot_camp( state, camp, camp_handle );
    value["created"] = true;
    value["manager"] = manager_handle;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

static sol::table remove_camp( sol::this_state lua, const game_handle &camp_handle,
                               const game_handle &manager_handle,
                               const game_handle_runtime &runtime,
                               const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *manager = resolve_manager( *camp, manager_handle, runtime, world_generation, error );
    if( manager == nullptr ) {
        return make_game_error_result( state, *error );
    }
    std::string rejection;
    if( !camp->platform_can_remove( rejection ) ) {
        return make_game_error_result( state, {
            "removal_rejected", rejection
        } );
    }
    const tripoint_abs_omt position = camp->camp_omt_pos();
    const std::uint64_t stable_id = camp->platform_id();
    const std::size_t old_generation = camp_handle.identity_generation();
    overmapbuffer &omb = camps_overmaps( camp, manager );
    omb.remove_camp( position.xy() );
    if( const std::optional<basecamp *> still_present =
            find_exact_loaded_camp( position, &omb ); still_present ) {
        return make_game_error_result( state, {
            "remove_failed", "The camp removal postcondition failed"
        } );
    }
    sol::table value = state.create_table();
    value["removed"] = true;
    value["stable_id"] = stable_id;
    value["identity_generation"] = old_generation;
    value["camp"] = camp_handle;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

static sol::table camp_result( sol::state_view lua, basecamp &camp,
                               const game_handle_runtime &runtime,
                               const std::size_t world_generation,
                               const std::optional<game_handle> &worker,
                               const bool assigned )
{
    const game_handle camp_handle = make_camp_handle( camp, runtime, world_generation );
    sol::table value = lua.create_table();
    value["camp"] = camp_handle;
    value["assigned"] = assigned;
    value["assigned_worker_count"] = camp.exact_worker_count();
    if( worker ) {
        value["worker"] = *worker;
    } else {
        value["worker"] = sol::nil;
    }
    return make_game_value_result( lua, sol::make_object( lua, std::move( value ) ) );
}

static sol::table get_camp( sol::this_state lua, const game_handle &camp_handle,
                            const game_handle &manager_handle,
                            const game_handle_runtime &runtime,
                            const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( resolve_manager( *camp, manager_handle, runtime, world_generation, error ) == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const game_handle current = make_camp_handle( *camp, runtime, world_generation );
    return make_game_value_result( state,
                                   sol::make_object( state, snapshot_camp( state, *camp, current ) ) );
}

static sol::table rename_camp( sol::this_state lua, const game_handle &camp_handle,
                               const game_handle &manager_handle, const std::string &name,
                               const game_handle_runtime &runtime,
                               const std::size_t world_generation )
{
    validate_name( name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( resolve_manager( *camp, manager_handle, runtime, world_generation, error ) == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::string before = camp->camp_name();
    camp->set_name( name );
    sol::table value = state.create_table();
    value["camp"] = make_camp_handle( *camp, runtime, world_generation );
    value["before"] = before;
    value["after"] = camp->camp_name();
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

static sol::table set_owner( sol::this_state lua, const game_handle &camp_handle,
                             const game_handle &manager_handle, const script_game_id &owner,
                             const game_handle_runtime &runtime,
                             const std::size_t world_generation )
{
    if( owner.kind() != "faction" || !owner.is_valid() ) {
        throw std::invalid_argument( "services.camps.set_owner requires GameId<faction>" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( resolve_manager( *camp, manager_handle, runtime, world_generation, error ) == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const ccb::sim::WorldRuntime *const world =
        camp->world() != nullptr ? camp->world() : runtime.world_runtime();
    if( world == nullptr || world->factions() == nullptr ||
        world->factions()->get( faction_id( owner.value() ), false ) == nullptr ) {
        return make_game_error_result( state, {
            "owner_not_found", "The requested owner faction does not exist"
        } );
    }
    const faction_id before = camp->get_owner();
    camp->set_owner( faction_id( owner.value() ) );
    sol::table value = state.create_table();
    value["camp"] = make_camp_handle( *camp, runtime, world_generation );
    if( before.is_null() ) {
        value["before"] = sol::nil;
    } else {
        value["before"] = script_game_id( "faction", before.str() );
    }
    value["after"] = script_game_id( "faction", camp->get_owner().str() );
    value["changed"] = before != camp->get_owner();
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

static sol::table set_board_position( sol::this_state lua, const game_handle &camp_handle,
                                      const game_handle &manager_handle,
                                      const script_tripoint_coord &position,
                                      const game_handle_runtime &runtime,
                                      const std::size_t world_generation )
{
    const tripoint_abs_ms board = require_map_square(
                                      position, "services.camps.set_board_position" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( resolve_manager( *camp, manager_handle, runtime, world_generation, error ) == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( project_to<coords::omt>( board ) != camp->camp_omt_pos() ) {
        return make_game_error_result( state, {
            "invalid_position", "The board must remain inside the camp overmap tile"
        } );
    }
    const tripoint_abs_ms before = camp->get_bb_pos_abs();
    camp->set_bb_pos( board );
    sol::table value = state.create_table();
    value["camp"] = make_camp_handle( *camp, runtime, world_generation );
    value["before"] = script_tripoint_coord::from_native(
                          coords::origin::abs, coords::scale::map_square, before.raw() );
    value["after"] = script_tripoint_coord::from_native(
                         coords::origin::abs, coords::scale::map_square,
                         camp->get_bb_pos_abs().raw() );
    value["changed"] = before != camp->get_bb_pos_abs();
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

static sol::table mutate_worker( sol::this_state lua, const game_handle &camp_handle,
                                 const game_handle &manager_handle,
                                 const game_handle &worker_handle, const bool assign,
                                 const game_handle_runtime &runtime,
                                 const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( resolve_manager( *camp, manager_handle, runtime, world_generation, error ) == nullptr ) {
        return make_game_error_result( state, *error );
    }
    npc_ptr worker = resolve_worker( *camp, worker_handle, runtime, world_generation, error );
    if( !worker ) {
        return make_game_error_result( state, *error );
    }
    if( assign ) {
        if( camp->has_exact_worker( *worker ) || worker->assigned_camp ) {
            return make_game_error_result( state, {
                "already_assigned", "The exact NPC worker is already assigned"
            } );
        }
        if( !camp->assign_exact_worker( worker ) ) {
            return make_game_error_result( state, {
                "assignment_rejected", "The camp rejected the exact worker assignment"
            } );
        }
    } else {
        if( !camp->has_exact_worker( *worker ) || !camp->recall_exact_worker( worker ) ) {
            return make_game_error_result( state, {
                "recall_rejected", "The exact NPC worker is not assigned to this camp"
            } );
        }
    }
    return camp_result( state, *camp, runtime, world_generation, worker_handle, assign );
}

void register_camp_core_services(
    sol::table &camps,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    camps.set_function( "create",
                        [current_runtime_generation, current_world_generation, require_write](
                            sol::this_state state, const script_game_id & owner,
                            const game_handle & manager, const script_tripoint_coord & position,
    const std::string & name, const sol::optional<sol::table> &options ) {
        require_write();
        return create_camp( state, owner, manager, position, name, options,
                            current_runtime_generation(), current_world_generation() );
    } );
    camps.set_function( "remove",
                        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state state, const game_handle & camp, const game_handle & manager ) {
        require_write();
        return remove_camp( state, camp, manager, current_runtime_generation(),
                            current_world_generation() );
    } );
    camps.set_function( "list",
                        [current_runtime_generation, current_world_generation, require_read](
                            sol::this_state state, const script_tripoint_coord & center,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_camps( state, center, options, current_runtime_generation(),
                           current_world_generation() );
    } );
    camps.set_function( "has_player_owned_camp",
    [current_runtime_generation, require_read]( sol::this_state state ) {
        require_read();
        sol::state_view lua( state );
        return make_game_value_result( lua, sol::make_object(
                                           lua, player_has_owned_camp(
                                               current_runtime_generation().world_runtime() ) ) );
    } );
    camps.set_function( "get",
                        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state state, const game_handle & camp, const game_handle & manager ) {
        require_read();
        return get_camp( state, camp, manager, current_runtime_generation(),
                         current_world_generation() );
    } );
    camps.set_function( "rename",
                        [current_runtime_generation, current_world_generation, require_write](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
    const std::string & name ) {
        require_write();
        return rename_camp( state, camp, manager, name, current_runtime_generation(),
                            current_world_generation() );
    } );
    camps.set_function( "set_owner",
                        [current_runtime_generation, current_world_generation, require_write](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
    const script_game_id & owner ) {
        require_write();
        return set_owner( state, camp, manager, owner, current_runtime_generation(),
                          current_world_generation() );
    } );
    camps.set_function( "set_board_position",
                        [current_runtime_generation, current_world_generation, require_write](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
    const script_tripoint_coord & position ) {
        require_write();
        return set_board_position( state, camp, manager, position,
                                   current_runtime_generation(), current_world_generation() );
    } );
    camps.set_function( "assign_worker",
                        [current_runtime_generation, current_world_generation, require_write](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
    const game_handle & worker ) {
        require_write();
        return mutate_worker( state, camp, manager, worker, true,
                              current_runtime_generation(), current_world_generation() );
    } );
    camps.set_function( "recall_worker",
                        [current_runtime_generation, current_world_generation, require_write](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
    const game_handle & worker ) {
        require_write();
        return mutate_worker( state, camp, manager, worker, false,
                              current_runtime_generation(), current_world_generation() );
    } );
}

} // namespace cata::lua_platform::camps_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
