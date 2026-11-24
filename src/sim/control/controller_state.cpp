#include "sim/control/controller_state.h"

#include <algorithm>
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

core::status controller_state::apply( const protocol::control_command_envelope &cmd )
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
            mode_ = protocol::controller_mode::attached_actor;
            attached_actor_ = payload.target;
            return core::status::success();
        } else if constexpr( std::is_same_v<payload_t, protocol::release_actor_cmd> )
        {
            if( !has_zeus_privilege( cmd.authority ) ) {
                return core::status::failure( core::status_code::unauthorized,
                                              "Releasing an actor into Zeus observer mode requires Zeus authority" );
            }
            mode_ = protocol::controller_mode::zeus_observer;
            attached_actor_ = protocol::actor_handle{};
            observer_pos_ = payload.observer_origin;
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

} // namespace ccb::sim
