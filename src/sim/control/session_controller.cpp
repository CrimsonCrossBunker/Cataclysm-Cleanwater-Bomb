#include "sim/control/session_controller.h"

#include <optional>
#include <variant>

namespace ccb::sim
{

void session_controller::bind_primary_actor( const protocol::actor_handle primary )
{
    primary_actor_ = primary;
    if( primary.is_valid() &&
        state_.mode() == protocol::controller_mode::attached_actor &&
        !state_.attached_actor().is_valid() ) {
        state_.apply( {
            0,
            protocol::command_authority::player,
            protocol::possess_actor_cmd{ primary }
        } );
    }
}

core::status session_controller::apply( const protocol::control_command_envelope &cmd,
                                        const sim_world_iface &world )
{
    if( cmd.sequence != 0 && cmd.sequence <= state_.last_sequence() ) {
        return core::status::failure( core::status_code::precondition_failed,
                                      "Out-of-order control command sequence" );
    }

    if( const auto *possess = std::get_if<protocol::possess_actor_cmd>( &cmd.payload ) ) {
        if( !possess->target.is_valid() ) {
            return core::status::failure( core::status_code::invalid_argument,
                                          "possess_actor_cmd requires a valid actor_handle" );
        }
        const bool switching_actors =
            state_.attached_actor().is_valid() && state_.attached_actor() != possess->target;
        const bool from_observer = state_.mode() == protocol::controller_mode::zeus_observer;
        if( ( from_observer || switching_actors ) &&
            !controller_state::has_zeus_privilege( cmd.authority ) ) {
            return core::status::failure( core::status_code::unauthorized,
                                          "Switching or re-possessing actors requires Zeus authority" );
        }
        if( !world.actor_exists( possess->target ) ) {
            return core::status::failure( core::status_code::not_found,
                                          "Target actor does not exist in world" );
        }
        return state_.apply( cmd );
    }

    if( const auto *release = std::get_if<protocol::release_actor_cmd>( &cmd.payload ) ) {
        if( !controller_state::has_zeus_privilege( cmd.authority ) ) {
            return core::status::failure(
                       core::status_code::unauthorized,
                       "Releasing an actor into Zeus observer mode requires Zeus authority" );
        }
        protocol::control_command_envelope effective_cmd = cmd;
        if( release->observer_origin == protocol::world_coord{} &&
            state_.mode() == protocol::controller_mode::attached_actor &&
            state_.attached_actor().is_valid() ) {
            const std::optional<protocol::world_coord> actor_pos =
                world.actor_position( state_.attached_actor() );
            if( actor_pos.has_value() ) {
                auto &effective_release =
                    std::get<protocol::release_actor_cmd>( effective_cmd.payload );
                effective_release.observer_origin = *actor_pos;
            }
        }
        return state_.apply( effective_cmd );
    }

    return state_.apply( cmd );
}

core::status session_controller::restore_primary( const std::uint64_t seq,
        const protocol::command_authority auth,
        const sim_world_iface &world )
{
    if( !primary_actor_.is_valid() ) {
        return core::status::failure( core::status_code::precondition_failed,
                                      "No primary actor bound" );
    }
    return apply( { seq, auth, protocol::possess_actor_cmd{ primary_actor_ } }, world );
}

protocol::world_coord session_controller::effective_view_center(
    const sim_world_iface &world ) const
{
    if( state_.mode() == protocol::controller_mode::attached_actor &&
        state_.attached_actor().is_valid() ) {
        if( const std::optional<protocol::world_coord> pos =
                world.actor_position( state_.attached_actor() ) ) {
            return *pos;
        }
    }
    return state_.observer_position();
}

} // namespace ccb::sim
