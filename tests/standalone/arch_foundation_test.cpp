#include <cassert>

#include "core/arch_layer.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "sim/control/player_control_modes.h"

int main()
{
    ccb::sim::player_control_modes ctrl;
    assert( ctrl.mode() == ccb::protocol::controller_mode::attached_actor );
    assert( !ctrl.attached_actor().is_valid() );

    const ccb::core::status invalid_possess = ctrl.apply( {
        1,
        ccb::protocol::command_authority::player,
        ccb::protocol::possess_actor_cmd{ ccb::protocol::actor_handle{ -1 } }
    } );
    assert( !invalid_possess.ok() );
    assert( invalid_possess.code == ccb::core::status_code::invalid_argument );

    const ccb::core::status initial_possess = ctrl.apply( {
        1,
        ccb::protocol::command_authority::player,
        ccb::protocol::possess_actor_cmd{ ccb::protocol::actor_handle{ 101 } }
    } );
    assert( initial_possess.ok() );
    assert( ctrl.attached_actor() == ( ccb::protocol::actor_handle{ 101 } ) );
    assert( ctrl.last_sequence() == 1 );

    const ccb::core::status player_release_denied = ctrl.apply( {
        2,
        ccb::protocol::command_authority::player,
        ccb::protocol::release_actor_cmd{ ccb::protocol::world_coord{ 10, 20, 0 }, 30 }
    } );
    assert( !player_release_denied.ok() );
    assert( player_release_denied.code == ccb::core::status_code::unauthorized );

    const ccb::core::status zeus_release = ctrl.apply( {
        2,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::release_actor_cmd{ ccb::protocol::world_coord{ 10, 20, 0 }, 500 }
    } );
    assert( zeus_release.ok() );
    assert( ctrl.mode() == ccb::protocol::controller_mode::zeus_observer );
    assert( !ctrl.attached_actor().is_valid() );
    assert( ctrl.observer_position() == ( ccb::protocol::world_coord{ 10, 20, 0 } ) );
    assert( ctrl.observer_radius() == 120 );

    const ccb::core::status move_obs = ctrl.apply( {
        3,
        ccb::protocol::command_authority::dev_mcp,
        ccb::protocol::move_observer_cmd{ ccb::protocol::world_coord{ 15, 25, -1 }, 0 }
    } );
    assert( move_obs.ok() );
    assert( ctrl.observer_position() == ( ccb::protocol::world_coord{ 15, 25, -1 } ) );
    assert( ctrl.observer_radius() == 1 );

    const ccb::core::status stale_seq = ctrl.apply( {
        3,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::possess_actor_cmd{ ccb::protocol::actor_handle{ 202 } }
    } );
    assert( !stale_seq.ok() );
    assert( stale_seq.code == ccb::core::status_code::precondition_failed );

    const ccb::core::status possess_npc = ctrl.apply( {
        4,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::possess_actor_cmd{ ccb::protocol::actor_handle{ 202 } }
    } );
    assert( possess_npc.ok() );
    assert( ctrl.mode() == ccb::protocol::controller_mode::attached_actor );
    assert( ctrl.attached_actor() == ( ccb::protocol::actor_handle{ 202 } ) );

    return 0;
}
