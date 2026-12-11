#include "sim/items/item_ops.h"

#include <cstddef>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#include "protocol/ui_model.h"

namespace ccb::sim::items
{
namespace
{

constexpr std::string_view ambiguous_prefix = "ambiguous:";

bool is_ambiguous_item_query( const std::string_view item_id ) noexcept
{
    return item_id == "?" ||
           ( item_id.size() >= ambiguous_prefix.size() &&
             item_id.compare( 0, ambiguous_prefix.size(), ambiguous_prefix ) == 0 );
}

std::string_view trim_ascii( std::string_view text ) noexcept
{
    while( !text.empty() && ( text.front() == ' ' || text.front() == '\t' ) ) {
        text.remove_prefix( 1 );
    }
    while( !text.empty() && ( text.back() == ' ' || text.back() == '\t' ) ) {
        text.remove_suffix( 1 );
    }
    return text;
}

std::vector<protocol::prompt_option> parse_ambiguous_options( const std::string_view item_id )
{
    std::vector<protocol::prompt_option> options;
    if( item_id.size() <= ambiguous_prefix.size() ||
        item_id.compare( 0, ambiguous_prefix.size(), ambiguous_prefix ) != 0 ) {
        return options;
    }

    std::string_view tail = item_id.substr( ambiguous_prefix.size() );
    if( tail.find( ',' ) == std::string_view::npos ) {
        return options;
    }

    while( !tail.empty() ) {
        const std::size_t comma = tail.find( ',' );
        const std::string_view raw_tok =
            comma == std::string_view::npos ? tail : tail.substr( 0, comma );
        const std::string_view tok = trim_ascii( raw_tok );
        if( !tok.empty() ) {
            std::string opt_id( tok );
            options.push_back( protocol::prompt_option{ opt_id, opt_id, true } );
        }
        if( comma == std::string_view::npos ) {
            break;
        }
        tail.remove_prefix( comma + 1 );
    }
    return options;
}

item_op_result fail_result( const core::status_code code, std::string message )
{
    return item_op_result{
        core::status::failure( code, std::move( message ) ),
        {},
        0
    };
}

item_op_result fail_world( std::string error, const char *fallback )
{
    if( error.empty() ) {
        error = fallback;
    }
    return fail_result( core::status_code::precondition_failed, std::move( error ) );
}

item_op_result enqueue_item_prompt( const protocol::play_command_envelope &cmd,
                                    const protocol::world_coord &actor_pos,
                                    const protocol::world_target &target,
                                    const protocol::world_coord &to_pos,
                                    const std::string_view action,
                                    const std::string_view item_id,
                                    prompt_queue &prompts )
{
    protocol::prompt_request req;
    req.kind = protocol::prompt_kind::choose_option;
    req.title = "Choose item for " + std::string( action );
    req.message = "Select an item to " + std::string( action ) + " (" +
                  std::string( item_id ) + ")";
    req.options = parse_ambiguous_options( item_id );

    const std::uint64_t prompt_id = prompts.enqueue( std::move( req ) );

    protocol::world_event ev;
    ev.seq = cmd.sequence;
    ev.kind = protocol::world_event_kind::prompt_opened;
    ev.actor = cmd.actor;
    ev.target = target;
    ev.from_pos = actor_pos;
    ev.to_pos = to_pos;
    ev.magnitude = static_cast<int>( prompt_id );
    ev.tag = std::string( action );
    ev.text = std::string( item_id );

    return item_op_result{
        core::status::success(),
        { std::move( ev ) },
        prompt_id
    };
}

protocol::world_event make_tile_changed_event( const std::uint64_t seq,
        const protocol::actor_handle actor,
        const protocol::world_coord &from_pos,
        const protocol::world_coord &to_pos,
        const int count,
        const std::string_view tag,
        const std::string &item_id )
{
    return protocol::world_event{
        seq,
        protocol::world_event_kind::tile_changed,
        actor,
        to_pos,
        from_pos,
        to_pos,
        count,
        std::string( tag ),
        item_id
    };
}

std::optional<item_op_result> prepare_item_op( const protocol::play_command_envelope &cmd,
        const std::string &item_id,
        const int count,
        const bool validate_count,
        const std::optional<protocol::world_target> &explicit_target,
        const std::optional<protocol::world_coord> &explicit_to_pos,
        const std::string_view action,
        const item_world_iface &world,
        prompt_queue &prompts,
        protocol::world_coord &out_actor_pos )
{
    if( !cmd.actor.is_valid() ) {
        return fail_result( core::status_code::invalid_argument,
                            "Item command requires a valid actor_handle" );
    }
    if( item_id.empty() ) {
        return fail_result( core::status_code::invalid_argument,
                            "Item command requires a non-empty item_id" );
    }
    if( validate_count && count <= 0 ) {
        return fail_result( core::status_code::invalid_argument,
                            "Item command requires count > 0" );
    }
    const std::optional<protocol::world_coord> pos = world.actor_pos( cmd.actor );
    if( !pos.has_value() ) {
        return fail_result( core::status_code::not_found, "Actor not found in world" );
    }
    out_actor_pos = *pos;
    if( is_ambiguous_item_query( item_id ) ) {
        const protocol::world_target target = explicit_target.value_or( protocol::world_target{ *pos } );
        const protocol::world_coord to_pos = explicit_to_pos.value_or( *pos );
        return enqueue_item_prompt( cmd, *pos, target, to_pos, action, item_id, prompts );
    }
    return std::nullopt;
}

} // namespace

item_op_result execute_item_command( const protocol::play_command_envelope &cmd,
                                     item_world_iface &world,
                                     prompt_queue &prompts )
{
    return std::visit( [&]( const auto & payload ) -> item_op_result {
        using payload_t = std::decay_t<decltype( payload )>;
        protocol::world_coord pos;
        std::string world_error;

        if constexpr( std::is_same_v<payload_t, protocol::pickup_items_cmd> )
        {
            if( const auto early = prepare_item_op( cmd, payload.item_id, payload.count, true,
            protocol::world_target{ payload.source },
        payload.source, "pickup", world, prompts,
        pos ) ) {
                return *early;
            }
            if( !world.pickup_item( cmd.actor, payload.source, payload.item_id,
                                    payload.count, world_error ) ) {
                return fail_world( std::move( world_error ), "Failed to pick up item" );
            }
            return item_op_result{
                core::status::success(),
                {
                    make_tile_changed_event( cmd.sequence, cmd.actor, pos, payload.source,
                                             payload.count, "pickup", payload.item_id )
                },
                0
            };
        } else if constexpr( std::is_same_v<payload_t, protocol::drop_item_cmd> )
        {
            if( const auto early = prepare_item_op( cmd, payload.item_id, payload.count, true,
                                                    std::nullopt, std::nullopt, "drop", world,
                                                    prompts, pos ) ) {
                return *early;
            }
            if( !world.drop_item( cmd.actor, payload.item_id, payload.count, world_error ) ) {
                return fail_world( std::move( world_error ), "Failed to drop item" );
            }
            return item_op_result{
                core::status::success(),
                {
                    make_tile_changed_event( cmd.sequence, cmd.actor, pos, pos,
                                             payload.count, "drop", payload.item_id )
                },
                0
            };
        } else if constexpr( std::is_same_v<payload_t, protocol::wear_item_cmd> )
        {
            if( const auto early = prepare_item_op( cmd, payload.item_id, 1, false,
                                                    protocol::world_target{ std::monostate{} },
                                                    std::nullopt,
                                                    payload.wear ? "wear" : "take_off",
                                                    world, prompts, pos ) ) {
                return *early;
            }
            if( !world.wear_item( cmd.actor, payload.item_id, payload.wear, world_error ) ) {
                return fail_world( std::move( world_error ), "Failed to wear or remove item" );
            }
            return item_op_result{ core::status::success(), {}, 0 };
        } else if constexpr( std::is_same_v<payload_t, protocol::wield_item_cmd> )
        {
            if( const auto early = prepare_item_op( cmd, payload.item_id, 1, false,
                                                    protocol::world_target{ std::monostate{} },
                                                    std::nullopt, "wield", world, prompts, pos ) ) {
                return *early;
            }
            if( !world.wield_item( cmd.actor, payload.item_id, world_error ) ) {
                return fail_world( std::move( world_error ), "Failed to wield item" );
            }
            return item_op_result{ core::status::success(), {}, 0 };
        } else if constexpr( std::is_same_v<payload_t, protocol::use_item_cmd> )
        {
            if( const auto early = prepare_item_op( cmd, payload.item_id, 1, false,
                                                    payload.target, std::nullopt, "use", world,
                                                    prompts, pos ) ) {
                return *early;
            }
            if( !world.use_item( cmd.actor, payload.item_id, payload.target, world_error ) ) {
                return fail_world( std::move( world_error ), "Failed to use item" );
            }
            return item_op_result{ core::status::success(), {}, 0 };
        } else
        {
            return fail_result( core::status_code::unsupported,
                                "Unsupported play command for item_ops" );
        }
    }, cmd.payload );
}

} // namespace ccb::sim::items
