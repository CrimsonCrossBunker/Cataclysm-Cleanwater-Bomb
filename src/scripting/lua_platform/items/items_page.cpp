#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/items/items_internal.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform
{

using namespace items_service_detail;

namespace
{

std::uint64_t item_query_mutation_epoch = 1;
std::uint64_t next_item_query_cursor_id = 1;
std::unordered_map<std::uint64_t, item_query_cursor_state> item_query_cursors;

std::optional<game_handle_error> consume_item_page_continuation(
    const sol::table &requested_continuation,
    const item_holder_descriptor &descriptor,
    const item_page_options &options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<item_query_cursor_state> &prior )
{
    const sol::object raw_id = requested_continuation.raw_get<sol::object>(
                                   "continuation_id" );
    if( !raw_id.is<lua_Integer>() || raw_id.as<lua_Integer>() <= 0 ) {
        return game_handle_error{
            "stale_continuation",
            "The item page continuation id is invalid"
        };
    }
    const std::uint64_t id = static_cast<std::uint64_t>(
                                 raw_id.as<lua_Integer>() );
    const auto found = item_query_cursors.find( id );
    if( found == item_query_cursors.end() ) {
        return game_handle_error{
            "stale_continuation",
            "The item page continuation is unknown or already consumed"
        };
    }
    prior = std::move( found->second );
    item_query_cursors.erase( found );
    if( !prior->runtime.is_active_match( runtime_generation ) ||
        prior->world_generation != world_generation ||
        prior->mutation_epoch != item_query_mutation_epoch ) {
        return game_handle_error{
            "stale_continuation",
            "The item page continuation belongs to an old runtime, world, or holder mutation"
        };
    }
    if( !same_item_page_options( prior->options, options ) ||
        !same_query_holder_descriptor( prior->holder, descriptor ) ) {
        return game_handle_error{
            "continuation_mismatch",
            "The item page continuation does not match its holder or query options"
        };
    }
    return std::nullopt;
}

std::optional<game_handle_error> resume_item_page_path(
    const std::optional<item_query_cursor_state> &prior,
    const item_query_root &root,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::vector<int> &path,
    std::set<std::int64_t> &seen_item_uids,
    bool &depth_limited )
{
    if( !prior ) {
        if( !root.roots.empty() ) {
            path = { 0 };
        }
        return std::nullopt;
    }
    path = prior->next_path;
    seen_item_uids = prior->seen_item_uids;
    depth_limited = prior->depth_limited;
    if( !prior->next_item || path.empty() ) {
        return game_handle_error{
            "stale_continuation",
            "The item page continuation has no resumable cursor"
        };
    }
    const native_handle_result<item> next_item =
        prior->next_item->resolve_item( runtime_generation, world_generation );
    item_query_entry next_entry;
    bool invalid = false;
    if( !next_item || !resolve_query_path( root, path, next_entry, invalid ) ||
        next_entry.value != next_item.value ) {
        return game_handle_error{
            "stale_continuation",
            invalid ?
            "The item page continuation points into an invalid pocket" :
            "The item page continuation no longer points to the same Item"
        };
    }
    return std::nullopt;
}

struct item_page_scan_result {
    std::vector<item_query_entry> entries;
    std::vector<int> next_path;
    std::string stop_reason;
    bool has_next = false;
    bool fatal = false;
};

item_page_scan_result scan_item_page_entries(
    const item_query_root &root,
    const item_page_options &options,
    std::vector<int> path,
    std::set<std::int64_t> &seen_item_uids,
    bool &depth_limited )
{
    item_page_scan_result result;
    result.entries.reserve( static_cast<std::size_t>( options.page_size ) );
    result.stop_reason = root.roots.empty() ? "empty" : "complete";
    std::size_t scanned = 0;
    while( !path.empty() ) {
        if( scanned >= maximum_item_page_nodes ) {
            result.stop_reason = "node_budget";
            result.next_path = path;
            result.has_next = true;
            break;
        }
        item_query_entry current;
        bool invalid = false;
        if( !resolve_query_path( root, path, current, invalid ) ) {
            result.stop_reason = invalid ? "invalid_pocket" : "stale_cursor";
            result.fatal = true;
            break;
        }
        if( !seen_item_uids.insert( current.value->uid().get_value() ).second ) {
            result.stop_reason = "repeated_item";
            result.fatal = true;
            break;
        }
        ++scanned;
        result.entries.push_back( current );

        std::vector<int> candidate;
        std::string diagnostic;
        if( !next_query_path( root, path, options, candidate,
                              depth_limited, diagnostic ) ) {
            if( diagnostic == "cycle" || diagnostic == "invalid_pocket" ) {
                result.stop_reason = diagnostic;
                result.fatal = true;
            } else if( depth_limited ) {
                result.stop_reason = "max_depth";
            } else {
                result.stop_reason = "complete";
            }
            break;
        }
        if( result.entries.size() >= static_cast<std::size_t>( options.page_size ) ) {
            result.next_path = std::move( candidate );
            result.has_next = true;
            result.stop_reason = "page";
            break;
        }
        path = std::move( candidate );
    }
    return result;
}

std::optional<game_handle_error> attach_item_page_continuation(
    sol::state_view state,
    sol::table &value,
    const item_query_root &root,
    const item_holder_descriptor &descriptor,
    const item_page_options &options,
    const item_page_scan_result &scan,
    std::set<std::int64_t> &seen_item_uids,
    const bool depth_limited,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( !scan.has_next || scan.fatal ) {
        value["continuation"] = sol::nil;
        value["next"] = sol::nil;
        return std::nullopt;
    }
    item_query_entry next_entry;
    bool invalid = false;
    if( !resolve_query_path( root, scan.next_path, next_entry, invalid ) ) {
        value["complete"] = false;
        value["truncated"] = true;
        value["stop_reason"] = invalid ? "invalid_pocket" : "stale_cursor";
        value["continuation"] = sol::nil;
        value["next"] = sol::nil;
        return std::nullopt;
    }
    item_query_cursor_state cursor;
    cursor.holder = descriptor;
    cursor.options = options;
    cursor.runtime = runtime_generation;
    cursor.world_generation = world_generation;
    cursor.mutation_epoch = item_query_mutation_epoch;
    cursor.next_path = scan.next_path;
    cursor.next_item = make_query_item_handle(
                           root, next_entry, runtime_generation, world_generation );
    cursor.seen_item_uids = std::move( seen_item_uids );
    cursor.depth_limited = depth_limited;
    if( item_query_cursors.size() >= maximum_item_page_cursors ) {
        return game_handle_error{
            "cursor_limit",
            "The bounded item-page continuation registry is full"
        };
    }
    const std::uint64_t id = next_item_query_cursor_id++;
    item_query_cursors.emplace( id, std::move( cursor ) );
    sol::table continuation = state.create_table();
    continuation["continuation_id"] = static_cast<lua_Integer>( id );
    continuation["holder"] = item_holder_to_lua( state, descriptor );
    continuation["page_size"] = options.page_size;
    continuation["max_depth"] = options.max_depth;
    continuation["recursive"] = options.recursive;
    continuation["same_runtime_world_holder"] = true;
    continuation["reason"] = scan.stop_reason;
    value["continuation"] = continuation;
    value["next"] = continuation;
    return std::nullopt;
}

} // namespace

namespace items_service_detail
{

sol::table items_on_map(
    sol::this_state lua, const script_tripoint_coord &center,
    const std::int64_t minimum, const std::int64_t maximum,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    if( center.native_origin() != coords::origin::abs ||
        center.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument( "services.items.on_map requires an absolute map-square Tripoint" );
    }
    if( minimum < 0 || maximum < 0 || minimum > std::numeric_limits<int>::max() ||
        maximum > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( "services.items.on_map radii must be nonnegative native integers" );
    }
    sol::state_view state( lua );
    ccb::sim::WorldRuntime *const rt = runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    const tripoint_bub_ms local = here.get_bub( tripoint_abs_ms( center.to_native() ) );
    sol::table handles = state.create_table();
    lua_Integer count = 0;
    for( const tripoint_bub_ms &position : here.points_in_radius( local,
            static_cast<std::size_t>( maximum ) ) ) {
        if( rl_dist( local, position ) < minimum || !here.inbounds( position ) ) {
            continue;
        }
        const map_tile_token tile( here.get_abs( position ), runtime_generation, world_generation );
        for( item &entry : here.i_at( position ) ) {
            game_handle_locator locator = map_item_locator( tile );
            locator.stable_id = entry.uid().get_value();
            handles[++count] = game_handle::from_item( entry, std::move( locator ),
                               runtime_generation, world_generation );
        }
    }
    return make_game_value_result( state, sol::make_object( state, std::move( handles ) ) );
}

sol::table item_page(
    sol::this_state lua, const sol::table &holder_table,
    const sol::optional<sol::table> &requested_options,
    const sol::optional<sol::table> &requested_continuation,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.items.page";
    const item_holder_descriptor descriptor =
        read_item_holder_descriptor( holder_table, api_name );
    const item_page_options options =
        read_item_page_options( requested_options );
    sol::state_view state( lua );

    std::optional<item_query_cursor_state> prior;
    if( requested_continuation ) {
        if( const std::optional<game_handle_error> error = consume_item_page_continuation(
                    *requested_continuation, descriptor, options,
                    runtime_generation, world_generation, prior ) ) {
            return make_game_error_result( state, *error );
        }
    }

    item_query_root root;
    if( const std::optional<game_handle_error> error = build_item_query_root(
                descriptor, runtime_generation, world_generation, root ) ) {
        return make_game_error_result( state, *error );
    }

    std::vector<int> path;
    std::set<std::int64_t> seen_item_uids;
    bool depth_limited = false;
    if( const std::optional<game_handle_error> error = resume_item_page_path(
                prior, root, runtime_generation, world_generation,
                path, seen_item_uids, depth_limited ) ) {
        return make_game_error_result( state, *error );
    }

    const item_page_scan_result scan = scan_item_page_entries(
                                           root, options, std::move( path ),
                                           seen_item_uids, depth_limited );

    sol::table items = state.create_table(
                           static_cast<int>( scan.entries.size() ), 0 );
    for( std::size_t index = 0; index < scan.entries.size(); ++index ) {
        items[index + 1] = item_query_entry_to_lua(
                               state, root, scan.entries[index],
                               runtime_generation, world_generation );
    }

    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["holder"] = item_holder_to_lua( state, descriptor );
    value["page_size"] = options.page_size;
    value["returned"] = scan.entries.size();
    const bool complete = !scan.fatal && !scan.has_next &&
                          ( scan.stop_reason == "complete" ||
                            scan.stop_reason == "empty" );
    value["complete"] = complete;
    value["truncated"] = !complete;
    value["stop_reason"] = scan.stop_reason;
    value["max_depth"] = options.max_depth;
    value["recursive"] = options.recursive;

    if( const std::optional<game_handle_error> error = attach_item_page_continuation(
                state, value, root, descriptor, options, scan, seen_item_uids, depth_limited,
                runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

} // namespace items_service_detail

void bump_item_query_mutation_epoch()
{
    ++item_query_mutation_epoch;
    item_query_cursors.clear();
}

std::uint64_t item_holder_mutation_generation() noexcept
{
    return item_query_mutation_epoch;
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
