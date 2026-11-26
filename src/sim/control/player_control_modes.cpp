#include "sim/control/player_control_modes.h"

#include <algorithm>
#include <optional>
#include <type_traits>
#include <variant>

namespace ccb::sim
{

namespace
{

int clamp_observer_radius( const int radius ) noexcept
{
    return std::clamp( radius, 1, 120 );
}

} // namespace

void player_control_modes::bind_primary_actor( const protocol::actor_handle primary )
{
    primary_actor_ = primary;
    if( primary.is_valid() &&
        mode_ == protocol::controller_mode::attached_actor &&
        !attached_actor_.is_valid() ) {
        apply_impl( {
            0,
            protocol::command_authority::player,
            protocol::possess_actor_cmd{ primary }
        }, nullptr );
    }
}

core::status player_control_modes::apply( const protocol::control_command_envelope &cmd )
{
    return apply_impl( cmd, nullptr );
}

core::status player_control_modes::apply( const protocol::control_command_envelope &cmd,
        const sim_world_iface &world )
{
    return apply_impl( cmd, &world );
}

core::status player_control_modes::apply_impl( const protocol::control_command_envelope &cmd,
        const sim_world_iface *world )
{
    if( cmd.sequence != 0 && cmd.sequence <= last_sequence_ ) {
        return core::status::failure( core::status_code::precondition_failed,
                                      "Out-of-order control command sequence" );
    }

    const core::status outcome = std::visit( [&]( const auto & payload ) -> core::status {
        using payload_t = std::decay_t<decltype( payload )>;
        if constexpr( std::is_same_v<payload_t, protocol::possess_actor_cmd> )
        {
            if( !payload.target.is_valid() ) {
                return core::status::failure( core::status_code::invalid_argument,
                                              "possess_actor_cmd requires a valid actor_handle" );
            }
            const bool switching_actors =
                attached_actor_.is_valid() && attached_actor_ != payload.target;
            const bool from_observer = mode_ == protocol::controller_mode::zeus_observer;
            if( ( from_observer || switching_actors ) && !has_zeus_privilege( cmd.authority ) ) {
                return core::status::failure( core::status_code::unauthorized,
                                              "Switching or re-possessing actors requires Zeus authority" );
            }
            if( world != nullptr && !world->actor_exists( payload.target ) ) {
                return core::status::failure( core::status_code::not_found,
                                              "Target actor does not exist in world" );
            }
            mode_ = protocol::controller_mode::attached_actor;
            attached_actor_ = payload.target;
            return core::status::success();
        } else if constexpr( std::is_same_v<payload_t, protocol::release_actor_cmd> )
        {
            if( !has_zeus_privilege( cmd.authority ) ) {
                return core::status::failure(
                           core::status_code::unauthorized,
                           "Releasing an actor into Zeus observer mode requires Zeus authority" );
            }
            protocol::world_coord origin = payload.observer_origin;
            if( world != nullptr &&
                origin == protocol::world_coord{} &&
                mode_ == protocol::controller_mode::attached_actor &&
                attached_actor_.is_valid() ) {
                if( const std::optional<protocol::world_coord> actor_pos =
                        world->actor_position( attached_actor_ ) ) {
                    origin = *actor_pos;
                }
            }
            mode_ = protocol::controller_mode::zeus_observer;
            attached_actor_ = protocol::actor_handle{};
            observer_pos_ = origin;
            observer_radius_ = clamp_observer_radius( payload.view_radius );
            return core::status::success();
        } else if constexpr( std::is_same_v<payload_t, protocol::move_observer_cmd> )
        {
            if( mode_ != protocol::controller_mode::zeus_observer ) {
                return core::status::failure( core::status_code::precondition_failed,
                                              "move_observer_cmd requires zeus_observer mode" );
            }
            if( !has_zeus_privilege( cmd.authority ) ) {
                return core::status::failure( core::status_code::unauthorized,
                                              "Moving Zeus observer requires Zeus authority" );
            }
            observer_pos_ = payload.destination;
            observer_radius_ = clamp_observer_radius( payload.view_radius );
            return core::status::success();
        } else
        {
            return core::status::failure( core::status_code::unsupported,
                                          "Unsupported control command" );
        }
    }, cmd.payload );

    if( outcome.ok() && cmd.sequence != 0 ) {
        last_sequence_ = cmd.sequence;
    }
    return outcome;
}

core::status player_control_modes::restore_primary( const std::uint64_t seq,
        const protocol::command_authority auth,
        const sim_world_iface &world )
{
    if( !primary_actor_.is_valid() ) {
        return core::status::failure( core::status_code::precondition_failed,
                                      "No primary actor bound" );
    }
    return apply( { seq, auth, protocol::possess_actor_cmd{ primary_actor_ } }, world );
}

protocol::world_coord player_control_modes::effective_view_center(
    const sim_world_iface &world ) const
{
    if( mode_ == protocol::controller_mode::attached_actor &&
        attached_actor_.is_valid() ) {
        if( const std::optional<protocol::world_coord> pos =
                world.actor_position( attached_actor_ ) ) {
            return *pos;
        }
    }
    return observer_pos_;
}

void player_control_modes::reset()
{
    *this = player_control_modes{};
}

} // namespace ccb::sim
