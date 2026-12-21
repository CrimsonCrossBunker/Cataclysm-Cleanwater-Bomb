#include "scripting/lua_platform/npcs/npcs_internal.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::npcs_detail
{

namespace
{

struct definition_options {
    int offset = 0;
    int limit = default_definition_limit;
    std::string query;
};

definition_options read_definition_options(
    const sol::optional<sol::table> &requested )
{
    definition_options result;
    if( requested ) {
        result.offset = requested->get_or(
                            "offset", result.offset );
        result.limit = requested->get_or(
                           "limit", result.limit );
        result.query = requested->get_or(
                           "query", result.query );
    }
    if( result.offset < 0 ||
        result.offset > maximum_definition_offset ) {
        throw std::invalid_argument(
            "services.npcs.classes offset must be within 0..1000000" );
    }
    if( result.limit < 0 ) {
        throw std::invalid_argument(
            "services.npcs.classes limit cannot be negative" );
    }
    result.limit = std::min(
                       result.limit, maximum_definition_limit );
    if( result.query.size() > maximum_query_bytes ) {
        throw std::invalid_argument(
            "services.npcs.classes query exceeds 128 bytes" );
    }
    return result;
}

template<typename Map>
sol::table leveled_id_page(
    sol::state_view lua, const std::string_view kind,
    const Map &ids )
{
    const std::size_t returned = std::min(
                                     ids.size(),
                                     maximum_nested_ids );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    std::size_t index = 0;
    for( const auto &entry : ids ) {
        if( index >= returned ) {
            break;
        }
        sol::table value = lua.create_table();
        value["id"] = script_game_id(
                          std::string( kind ),
                          entry.first.str() );
        value["level"] = entry.second;
        items[index + 1] = std::move( value );
        ++index;
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = ids.size();
    result["returned"] = returned;
    result["truncated"] = returned < ids.size();
    return result;
}

template<typename Container>
sol::table plain_id_page(
    sol::state_view lua, const std::string_view kind,
    const Container &ids )
{
    const std::size_t returned = std::min(
                                     ids.size(),
                                     maximum_nested_ids );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    std::size_t index = 0;
    for( const auto &id : ids ) {
        if( index >= returned ) {
            break;
        }
        items[index + 1] = script_game_id(
                               std::string( kind ),
                               id.str() );
        ++index;
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = ids.size();
    result["returned"] = returned;
    result["truncated"] = returned < ids.size();
    return result;
}

sol::table snapshot_class(
    sol::state_view lua, const npc_class &definition )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "npc_class", definition.id.str() );
    result["name"] = definition.get_name();
    result["job_description"] =
        definition.get_job_description();
    result["common"] = definition.is_common();
    result["sells_belongings"] =
        definition.sells_belongings;
    result["restock_interval"] =
        script_time_duration::from_native(
            definition.get_shop_restock_interval() );
    const std::pair<int, int> work_hours =
        definition.get_work_hours();
    sol::table work = lua.create_table();
    work["start_hour"] = work_hours.first;
    work["end_hour"] = work_hours.second;
    result["work_hours"] = std::move( work );
    result["shop_item_group_count"] =
        definition.get_shopkeeper_items().size();
    result["starting_spells"] =
        leveled_id_page(
            lua, "spell",
            definition._starting_spells );
    result["starting_bionics"] =
        leveled_id_page(
            lua, "bionic",
            definition.bionic_list );
    result["starting_proficiencies"] =
        plain_id_page(
            lua, "proficiency",
            definition._starting_proficiencies );
    return result;
}

std::vector<const npc_class *> matching_classes(
    const std::string &requested_query )
{
    const std::string query = lowercase_ascii( requested_query );
    const std::vector<npc_class> &all =
        npc_class::get_all();
    std::vector<const npc_class *> result;
    result.reserve( all.size() );
    for( const npc_class &definition : all ) {
        if( query.empty() ||
            lowercase_ascii(
                definition.id.str() ).find( query ) !=
            std::string::npos ||
            lowercase_ascii(
                definition.get_name() ).find( query ) !=
            std::string::npos ) {
            result.push_back( &definition );
        }
    }
    std::sort(
        result.begin(), result.end(),
    []( const npc_class * lhs, const npc_class * rhs ) {
        // IDs retain byte order independently of the UI locale.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return lhs->id.str() < rhs->id.str();
    } );
    return result;
}

sol::table list_classes(
    sol::this_state lua,
    const sol::optional<sol::table> &requested )
{
    const definition_options options =
        read_definition_options( requested );
    const std::vector<const npc_class *> definitions =
        matching_classes( options.query );
    const std::size_t first = std::min<std::size_t>(
                                  options.offset, definitions.size() );
    const std::size_t last = std::min<std::size_t>(
                                 first + options.limit,
                                 definitions.size() );
    sol::state_view state( lua );
    sol::table items = state.create_table(
                           static_cast<int>( last - first ), 0 );
    for( std::size_t index = first; index < last; ++index ) {
        items[index - first + 1] =
            snapshot_class(
                state, *definitions[index] );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["offset"] = options.offset;
    result["limit"] = options.limit;
    result["total"] = definitions.size();
    result["returned"] = last - first;
    result["has_more"] = last < definitions.size();
    return result;
}

sol::table get_class(
    sol::this_state lua, const script_game_id &id )
{
    require_npc_class_id(
        id, "services.npcs.class" );
    return snapshot_class(
               sol::state_view( lua ),
               npc_class_id( id.value() ).obj() );
}

struct state_options {
    int offset = 0;
    int limit = default_state_limit;
    std::string query;
};

state_options read_state_options(
    const sol::optional<sol::table> &requested )
{
    state_options result;
    if( requested ) {
        result.offset = requested->get_or(
                            "offset", result.offset );
        result.limit = requested->get_or(
                           "limit", result.limit );
        result.query = requested->get_or(
                           "query", result.query );
    }
    if( result.offset < 0 ||
        result.offset > maximum_state_offset ) {
        throw std::invalid_argument(
            "services.npcs.list offset must be within 0..1000000" );
    }
    if( result.limit < 0 ) {
        throw std::invalid_argument(
            "services.npcs.list limit cannot be negative" );
    }
    result.limit = std::min(
                       result.limit, maximum_state_limit );
    if( result.query.size() > maximum_query_bytes ) {
        throw std::invalid_argument(
            "services.npcs.list query exceeds 128 bytes" );
    }
    return result;
}

std::vector<npc *> matching_npcs(
    const ccb::sim::WorldRuntime *world,
    const std::string &requested_query )
{
    std::vector<npc *> result;
    if( world == nullptr || world->creatures() == nullptr ) {
        return result;
    }
    const std::string query =
        lowercase_ascii( requested_query );
    for( npc &entry : world->creatures()->all_npcs() ) {
        if( query.empty() ||
            lowercase_ascii(
                entry.get_name() ).find( query ) !=
            std::string::npos ||
            lowercase_ascii(
                entry.get_unique_id() ).find( query ) !=
            std::string::npos ||
            lowercase_ascii(
                entry.myclass.str() ).find( query ) !=
            std::string::npos ) {
            result.push_back( &entry );
        }
    }
    std::sort(
        result.begin(), result.end(),
    []( const npc * lhs, const npc * rhs ) {
        return lhs->getID().get_value() <
               rhs->getID().get_value();
    } );
    return result;
}

// Keep scene order rather than the ID-sorted persistent follower roster.
// Capture the whole selection before a caller starts moving its NPCs.
sol::table scene_npcs(
    sol::this_state lua,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const bool visible_allies )
{
    sol::state_view state( lua );
    const ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr || world->creatures() == nullptr ||
        world->active_map_context() == nullptr ) {
        return make_game_error_result(
                   state, { "unavailable", "No active game is available" } );
    }
    std::vector<npc_snapshot_data> snapshots;
    {
        const map &here = world->current_map();
        for( npc &entry : world->creatures()->all_npcs() ) {
            const ccb::sim::WorldRuntime *const entry_world =
                entry.world() != nullptr ? entry.world() : world;
            const viewer *const player_view = entry_world->player_view();
            if( !visible_allies || ( entry.is_player_ally() && player_view != nullptr &&
                                     player_view->sees( here, entry ) ) ) {
                snapshots.push_back( capture_npc_snapshot(
                                         entry, runtime_generation, world_generation ) );
            }
        }
    }
    sol::table items = state.create_table();
    for( std::size_t index = 0; index < snapshots.size(); ++index ) {
        items[index + 1] = snapshot_npc(
                               state, snapshots[index], runtime_generation,
                               world_generation );
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( items ) ) );
}

sol::table list_npcs(
    sol::this_state lua,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const state_options options =
        read_state_options( requested );
    sol::state_view state( lua );
    const ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr ) {
        return make_game_error_result(
        state, {
            "unavailable", "No active game is available"
        } );
    }
    std::size_t total = 0;
    std::size_t first = 0;
    std::size_t last = 0;
    std::vector<npc_snapshot_data> snapshots;
    {
        const std::vector<npc *> entries = matching_npcs( world, options.query );
        total = entries.size();
        first = std::min<std::size_t>( options.offset, total );
        last = std::min<std::size_t>(
                   first + options.limit, total );
        snapshots.reserve( last - first );
        for( std::size_t index = first; index < last; ++index ) {
            snapshots.push_back( capture_npc_snapshot(
                                     *entries[index], runtime_generation,
                                     world_generation ) );
        }
    }
    sol::table items = state.create_table(
                           static_cast<int>( last - first ), 0 );
    for( std::size_t index = 0; index < snapshots.size(); ++index ) {
        items[index + 1] = snapshot_npc(
                               state, snapshots[index], runtime_generation,
                               world_generation );
    }
    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["offset"] = options.offset;
    value["limit"] = options.limit;
    value["total"] = total;
    value["returned"] = last - first;
    value["has_more"] = last < total;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table get_npc(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const npc_snapshot_data snapshot = capture_npc_snapshot(
                                           *entry, runtime_generation, world_generation );
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_npc(
                       state, snapshot, runtime_generation, world_generation ) ) );
}

sol::table find_unique_npc(
    sol::this_state lua,
    const std::string &unique_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.npcs.find_unique";
    if( unique_id.empty() ||
        unique_id.size() > maximum_npc_name_bytes ||
        unique_id.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a unique id containing 1..256 bytes" );
    }
    sol::state_view state( lua );
    const ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr || world->sim_ops() == nullptr ) {
        return make_game_error_result(
        state, {
            "unavailable", "No active game is available"
        } );
    }
    if( !world->sim_ops()->unique_npc_exists( unique_id ) ) {
        return make_game_error_result(
        state, {
            "not_found", "No unique NPC with that id exists"
        } );
    }
    npc *entry =
        world->sim_ops()->find_npc_by_unique_id( unique_id );
    if( entry == nullptr ) {
        return make_game_error_result(
        state, {
            "not_found",
            "The unique NPC registry entry no longer references a living NPC"
        } );
    }
    const npc_snapshot_data snapshot = capture_npc_snapshot(
                                           *entry, runtime_generation, world_generation );
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_npc(
                       state, snapshot, runtime_generation, world_generation ) ) );
}

std::size_t count_npc_allies( const ccb::sim::WorldRuntime *world, const bool global )
{
    if( world == nullptr ) {
        return 0;
    }
    if( !global ) {
        return world->sim_ops() != nullptr ? world->sim_ops()->allies().size() : 0;
    }
    overmapbuffer *const omb = world->overmaps();
    if( omb == nullptr ) {
        return 0;
    }
    const auto all_npcs = omb->get_overmap_npcs();
    return static_cast<std::size_t>( std::count_if(
                                         all_npcs.begin(), all_npcs.end(),
    []( const auto & entry ) {
        return entry && entry->is_player_ally() &&
               !entry->hallucination && !entry->is_dead();
    } ) );
}

sol::table has_npc_role_nearby(
    sol::this_state lua, const game_handle &origin_handle,
    const std::string &role,
    const sol::optional<int> &requested_radius,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.npcs.has_role_nearby";
    if( role.size() > maximum_npc_role_bytes ||
        role.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " role must be a bounded string" );
    }
    const int radius = requested_radius.value_or( 48 );
    if( radius < 0 || radius > maximum_npc_role_radius ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " radius must be within 0..1000" );
    }
    sol::state_view state( lua );
    const native_handle_result<Creature> resolved =
        origin_handle.resolve_creature(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    const Creature &origin = *resolved.value;
    const ccb::sim::WorldRuntime *const world =
        origin.world() != nullptr ? origin.world() : runtime_generation.world_runtime();
    if( world == nullptr || world->creatures() == nullptr ) {
        return make_game_error_result(
                   state, { "unavailable", "No active game is available" } );
    }
    const std::vector<npc *> matches = world->creatures()->get_npcs_if(
    [&]( const npc & candidate ) {
        return candidate.posz() == origin.posz() &&
               candidate.companion_mission_role_id == role &&
               rl_dist( origin.pos_abs(), candidate.pos_abs() ) <= radius;
    } );
    return make_game_value_result(
               state, sol::make_object(
                   state, !matches.empty() ) );
}

sol::table has_npc_follower_nearby(
    sol::this_state lua, const game_handle &origin_handle,
    const script_game_id &requested_class,
    const sol::optional<int> &requested_radius,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.npcs.has_follower_nearby";
    require_npc_class_id( requested_class, api_name );
    const int radius = requested_radius.value_or( 4 );
    if( radius < 0 || radius > maximum_npc_role_radius ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " radius must be within 0..1000" );
    }
    sol::state_view state( lua );
    const native_handle_result<Creature> resolved =
        origin_handle.resolve_creature(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    const Creature &origin = *resolved.value;
    const ccb::sim::WorldRuntime *const world =
        origin.world() != nullptr ? origin.world() : runtime_generation.world_runtime();
    if( world == nullptr || world->creatures() == nullptr ||
        world->sim_ops() == nullptr || world->active_map_context() == nullptr ) {
        return make_game_error_result(
                   state, { "unavailable", "No active game is available" } );
    }
    const npc_class_id class_id( requested_class.value() );
    const std::vector<int> followers = world->sim_ops()->follower_ids();
    map &here = world->current_map();
    const std::vector<npc *> matches = world->creatures()->get_npcs_if(
    [&]( const npc & candidate ) {
        return candidate.myclass == class_id &&
               std::find( followers.begin(), followers.end(),
                          candidate.getID().get_value() ) != followers.end() &&
               candidate.is_following() &&
               candidate.posz() == origin.posz() &&
               rl_dist( candidate.pos_abs(), origin.pos_abs() ) <= radius &&
               here.clear_path(
                   candidate.pos_bub(), origin.pos_bub(),
                   radius + 1, 0, 100 );
    } );
    return make_game_value_result(
               state, sol::make_object(
                   state, !matches.empty() ) );
}

} // namespace

void register_npc_query_services(
    sol::table &npcs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    npcs.set_function(
        "classes",
        [require_read]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_classes( lua_state, options );
    } );
    npcs.set_function(
        "class",
        [require_read]( sol::this_state lua_state,
    const script_game_id & id ) {
        require_read();
        return get_class( lua_state, id );
    } );
    npcs.set_function(
        "visible_allies",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state ) {
        require_read();
        return scene_npcs(
                   lua_state, current_runtime_generation(), current_world_generation(), true );
    } );
    npcs.set_function(
        "loaded",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state ) {
        require_read();
        return scene_npcs(
                   lua_state, current_runtime_generation(), current_world_generation(), false );
    } );
    npcs.set_function(
        "list",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_npcs(
                   lua_state, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "get",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return get_npc(
                   lua_state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "find_unique",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
    const std::string & unique_id ) {
        require_read();
        return find_unique_npc(
                   lua_state, unique_id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "count_allies",
        [current_runtime_generation, require_read]( const sol::optional<bool> &global ) {
        require_read();
        return count_npc_allies(
                   current_runtime_generation().world_runtime(), global.value_or( false ) );
    } );
    npcs.set_function(
        "has_role_nearby",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & origin,
            const std::string & role,
    const sol::optional<int> &radius ) {
        require_read();
        return has_npc_role_nearby(
                   lua_state, origin, role, radius,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "has_follower_nearby",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state,
            const game_handle & origin,
            const script_game_id & npc_class,
    const sol::optional<int> &radius ) {
        require_read();
        return has_npc_follower_nearby(
                   lua_state, origin, npc_class, radius,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

} // namespace cata::lua_platform::npcs_detail

#endif // CATA_ENABLE_LUA_PLATFORM
