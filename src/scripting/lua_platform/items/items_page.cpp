#include "scripting/lua_platform/items/items_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM



namespace cata::lua_platform
{

using namespace items_service_detail;

namespace
{

std::uint64_t item_query_mutation_epoch = 1;
std::uint64_t next_item_query_cursor_id = 1;
std::unordered_map<std::uint64_t, item_query_cursor_state> item_query_cursors;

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
    map &here = get_map();
    const tripoint_bub_ms local = here.get_bub( tripoint_abs_ms( center.to_native() ) );
    sol::state_view state( lua );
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
        const sol::object raw_id = requested_continuation->raw_get<sol::object>(
                                       "continuation_id" );
        if( !raw_id.is<lua_Integer>() || raw_id.as<lua_Integer>() <= 0 ) {
            return make_game_error_result( state, {
                "stale_continuation",
                "The item page continuation id is invalid"
            } );
        }
        const std::uint64_t id = static_cast<std::uint64_t>(
                                     raw_id.as<lua_Integer>() );
        const auto found = item_query_cursors.find( id );
        if( found == item_query_cursors.end() ) {
            return make_game_error_result( state, {
                "stale_continuation",
                "The item page continuation is unknown or already consumed"
            } );
        }
        prior = std::move( found->second );
        item_query_cursors.erase( found );
        if( !prior->runtime.is_active_match( runtime_generation ) ||
            prior->world_generation != world_generation ||
            prior->mutation_epoch != item_query_mutation_epoch ) {
            return make_game_error_result( state, {
                "stale_continuation",
                "The item page continuation belongs to an old runtime, world, or holder mutation"
            } );
        }
        if( !same_item_page_options( prior->options, options ) ||
            !same_query_holder_descriptor( prior->holder, descriptor ) ) {
            return make_game_error_result( state, {
                "continuation_mismatch",
                "The item page continuation does not match its holder or query options"
            } );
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
    if( prior ) {
        path = prior->next_path;
        seen_item_uids = prior->seen_item_uids;
        depth_limited = prior->depth_limited;
        if( !prior->next_item || path.empty() ) {
            return make_game_error_result( state, {
                "stale_continuation",
                "The item page continuation has no resumable cursor"
            } );
        }
        const native_handle_result<item> next_item =
            prior->next_item->resolve_item(
                runtime_generation, world_generation );
        item_query_entry next_entry;
        bool invalid = false;
        if( !next_item || !resolve_query_path(
                root, path, next_entry, invalid ) ||
            next_entry.value != next_item.value ) {
            return make_game_error_result( state, {
                "stale_continuation",
                invalid ?
                "The item page continuation points into an invalid pocket" :
                "The item page continuation no longer points to the same Item"
            } );
        }
    } else if( !root.roots.empty() ) {
        path = { 0 };
    }

    std::vector<item_query_entry> entries;
    entries.reserve( static_cast<std::size_t>( options.page_size ) );
    std::vector<int> next_path;
    std::string stop_reason = root.roots.empty() ? "empty" : "complete";
    bool has_next = false;
    bool fatal = false;
    std::size_t scanned = 0;
    while( !path.empty() ) {
        if( scanned >= maximum_item_page_nodes ) {
            stop_reason = "node_budget";
            next_path = path;
            has_next = true;
            break;
        }
        item_query_entry current;
        bool invalid = false;
        if( !resolve_query_path( root, path, current, invalid ) ) {
            stop_reason = invalid ? "invalid_pocket" : "stale_cursor";
            fatal = true;
            break;
        }
        if( !seen_item_uids.insert( current.value->uid().get_value() ).second ) {
            stop_reason = "repeated_item";
            fatal = true;
            break;
        }
        ++scanned;
        entries.push_back( current );

        std::vector<int> candidate;
        std::string diagnostic;
        if( !next_query_path( root, path, options, candidate,
                              depth_limited, diagnostic ) ) {
            if( diagnostic == "cycle" || diagnostic == "invalid_pocket" ) {
                stop_reason = diagnostic;
                fatal = true;
            } else if( depth_limited ) {
                stop_reason = "max_depth";
            } else {
                stop_reason = "complete";
            }
            break;
        }
        if( entries.size() >= static_cast<std::size_t>( options.page_size ) ) {
            next_path = std::move( candidate );
            has_next = true;
            stop_reason = "page";
            break;
        }
        path = std::move( candidate );
    }

    sol::table items = state.create_table(
                           static_cast<int>( entries.size() ), 0 );
    for( std::size_t index = 0; index < entries.size(); ++index ) {
        items[index + 1] = item_query_entry_to_lua(
                               state, root, entries[index],
                               runtime_generation, world_generation );
    }

    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["holder"] = item_holder_to_lua( state, descriptor );
    value["page_size"] = options.page_size;
    value["returned"] = entries.size();
    const bool complete = !fatal && !has_next &&
                          ( stop_reason == "complete" ||
                            stop_reason == "empty" );
    value["complete"] = complete;
    value["truncated"] = !complete;
    value["stop_reason"] = stop_reason;
    value["max_depth"] = options.max_depth;
    value["recursive"] = options.recursive;

    if( has_next && !fatal ) {
        item_query_entry next_entry;
        bool invalid = false;
        if( !resolve_query_path( root, next_path, next_entry, invalid ) ) {
            value["complete"] = false;
            value["truncated"] = true;
            value["stop_reason"] = invalid ? "invalid_pocket" : "stale_cursor";
            value["continuation"] = sol::nil;
            value["next"] = sol::nil;
        } else {
            item_query_cursor_state cursor;
            cursor.holder = descriptor;
            cursor.options = options;
            cursor.runtime = runtime_generation;
            cursor.world_generation = world_generation;
            cursor.mutation_epoch = item_query_mutation_epoch;
            cursor.next_path = next_path;
            cursor.next_item = make_query_item_handle(
                                   root, next_entry, runtime_generation,
                                   world_generation );
            cursor.seen_item_uids = std::move( seen_item_uids );
            cursor.depth_limited = depth_limited;
            if( item_query_cursors.size() >= maximum_item_page_cursors ) {
                return make_game_error_result( state, {
                    "cursor_limit",
                    "The bounded item-page continuation registry is full"
                } );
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
            continuation["reason"] = stop_reason;
            value["continuation"] = continuation;
            value["next"] = continuation;
        }
    } else {
        value["continuation"] = sol::nil;
        value["next"] = sol::nil;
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
