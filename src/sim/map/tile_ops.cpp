#include "sim/map/tile_ops.h"

#include <type_traits>
#include <utility>
#include <variant>

namespace ccb::sim::map_ops
{

tile_op_result execute_map_command( const protocol::play_command_envelope &cmd,
                                    map_world_iface &world )
{
    if( !cmd.actor.is_valid() ) {
        return tile_op_result{
            core::status::failure( core::status_code::invalid_argument,
            "Map command requires a valid actor_handle" ),
            {}
        };
    }

    return std::visit( [&]( const auto & payload ) -> tile_op_result {
        using payload_t = std::decay_t<decltype( payload )>;
        if constexpr( std::is_same_v<payload_t, protocol::move_rel_cmd> )
        {
            const std::optional<protocol::world_coord> from_pos = world.actor_pos( cmd.actor );
            if( !from_pos.has_value() ) {
                return tile_op_result{
                    core::status::failure( core::status_code::not_found,
                    "Actor not found in map world" ),
                    {}
                };
            }

            protocol::world_coord new_pos;
            std::string error;
            if( !world.move_actor_rel( cmd.actor, payload.dx, payload.dy, payload.dz,
                                       new_pos, error ) ) {
                return tile_op_result{
                    core::status::failure( core::status_code::precondition_failed,
                    error.empty() ? std::string( "Failed to move actor" ) : std::move( error ) ),
                    {}
                };
            }

            protocol::world_event ev;
            ev.seq = cmd.sequence;
            ev.kind = protocol::world_event_kind::entity_moved;
            ev.actor = protocol::world_target{ cmd.actor };
            ev.from_pos = *from_pos;
            ev.to_pos = new_pos;
            ev.tag = "move_rel";
            return tile_op_result{ core::status::success(), { std::move( ev ) } };
        } else if constexpr( std::is_same_v<payload_t, protocol::interact_tile_cmd> )
        {
            const std::optional<protocol::world_coord> actor_position = world.actor_pos( cmd.actor );
            if( !actor_position.has_value() ) {
                return tile_op_result{
                    core::status::failure( core::status_code::not_found,
                    "Actor not found in map world" ),
                    {}
                };
            }

            std::string desc;
            std::string error;
            if( !world.interact_tile( cmd.actor, payload.target, desc, error ) ) {
                return tile_op_result{
                    core::status::failure( core::status_code::precondition_failed,
                    error.empty() ? std::string( "Failed to interact with tile" ) : std::move( error ) ),
                    {}
                };
            }

            protocol::world_event ev;
            ev.seq = cmd.sequence;
            ev.kind = protocol::world_event_kind::tile_changed;
            ev.actor = protocol::world_target{ cmd.actor };
            ev.target = protocol::world_target{ payload.target };
            ev.from_pos = *actor_position;
            ev.to_pos = payload.target;
            ev.tag = "interact_tile";
            ev.text = std::move( desc );
            return tile_op_result{ core::status::success(), { std::move( ev ) } };
        } else
        {
            return tile_op_result{
                core::status::failure( core::status_code::unsupported,
                "Unsupported command payload for map_ops" ),
                {}
            };
        }
    }, cmd.payload );
}

} // namespace ccb::sim::map_ops
