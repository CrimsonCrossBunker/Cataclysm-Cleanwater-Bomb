#include "session/live_world_adapter.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <string>

#include "avatar.h"
#include "calendar.h"
#include "character_id.h"
#include "coordinates.h"
#include "game.h" // STEP3-LEGACY-WRAPPER
#include "npc.h"
#include "overmapbuffer.h"
#include "point.h"
#include "sim/world/world_runtime.h"

namespace ccb::session
{

namespace
{

constexpr int submap_edge_tiles = 12;

ccb::sim::WorldRuntime *live_runtime( ccb::sim::WorldRuntime *bound ) noexcept
{
    return bound != nullptr ? bound : ( g != nullptr ? &g->runtime() : nullptr ); // STEP3-LEGACY-WRAPPER
}

protocol::world_coord to_world_coord( const tripoint_abs_ms &pos ) noexcept
{
    return protocol::world_coord{ pos.x(), pos.y(), pos.z() };
}

int chebyshev_dist( const protocol::world_coord &a, const protocol::world_coord &b ) noexcept
{
    return std::max( {
        std::abs( a.x - b.x ),
        std::abs( a.y - b.y ),
        std::abs( a.z - b.z )
    } );
}

bool to_character_id( const protocol::actor_handle handle, character_id &out ) noexcept
{
    if( !handle.is_valid() || handle.value > std::numeric_limits<int>::max() ) {
        return false;
    }
    const character_id cid( static_cast<int>( handle.value ) );
    if( !cid.is_valid() ) {
        return false;
    }
    out = cid;
    return true;
}

} // namespace

std::int64_t live_world_adapter::current_turn() const
{
    ccb::sim::WorldRuntime *const world = live_runtime( runtime_ );
    return world != nullptr ? to_turn<std::int64_t>( calendar::now( *world ) ) : 0;
}

bool live_world_adapter::actor_exists( const protocol::actor_handle handle ) const
{
    character_id cid;
    ccb::sim::WorldRuntime *const world = live_runtime( runtime_ );
    if( world == nullptr || !to_character_id( handle, cid ) ) {
        return false;
    }
    const avatar &you = world->u();
    if( you.getID() == cid ) {
        return !you.is_dead_state();
    }
    const shared_ptr_fast<npc> guy = world->overmaps()->find_npc( cid );
    return guy != nullptr && !guy->is_dead();
}

std::optional<protocol::world_coord> live_world_adapter::actor_position(
    const protocol::actor_handle handle ) const
{
    character_id cid;
    ccb::sim::WorldRuntime *const world = live_runtime( runtime_ );
    if( world == nullptr || !to_character_id( handle, cid ) ) {
        return std::nullopt;
    }
    const avatar &you = world->u();
    if( you.getID() == cid ) {
        if( you.is_dead_state() ) {
            return std::nullopt;
        }
        return to_world_coord( you.pos_abs() );
    }
    const shared_ptr_fast<npc> guy = world->overmaps()->find_npc( cid );
    if( !guy || guy->is_dead() ) {
        return std::nullopt;
    }
    return to_world_coord( guy->pos_abs() );
}

std::vector<sim::actor_summary> live_world_adapter::list_actors_near(
    const protocol::world_coord origin, const int radius ) const
{
    std::vector<sim::actor_summary> out;
    ccb::sim::WorldRuntime *const world = live_runtime( runtime_ );
    if( world == nullptr ) {
        return out;
    }

    const int clamped_radius = std::max( 0, radius );
    const avatar &you = world->u();
    const character_id avatar_id = you.getID();
    if( avatar_id.is_valid() ) {
        const protocol::world_coord avatar_pos = to_world_coord( you.pos_abs() );
        if( chebyshev_dist( origin, avatar_pos ) <= clamped_radius ) {
            out.push_back( sim::actor_summary{
                protocol::actor_handle{ avatar_id.get_value() },
                you.identity().name,
                avatar_pos,
                true,
                !you.is_dead_state()
            } );
        }
    }

    const tripoint_abs_ms origin_ms( origin.x, origin.y, origin.z );
    const tripoint_abs_sm origin_sm = project_to<coords::sm>( origin_ms );
    const int sm_radius = ( clamped_radius / submap_edge_tiles ) + 2;
    for( const shared_ptr_fast<npc> &guy :
         world->overmaps()->get_npcs_near( origin_sm, sm_radius ) ) {
        if( !guy || !guy->getID().is_valid() || guy->getID() == avatar_id || guy->is_dead() ) {
            continue;
        }
        const protocol::world_coord npc_pos = to_world_coord( guy->pos_abs() );
        if( chebyshev_dist( origin, npc_pos ) > clamped_radius ) {
            continue;
        }
        out.push_back( sim::actor_summary{
            protocol::actor_handle{ guy->getID().get_value() },
            guy->identity().name,
            npc_pos,
            false,
            true
        } );
    }

    return out;
}

sim::player_control_modes &active_controller()
{
    static sim::player_control_modes controller;
    return controller;
}

void reset_active_controller()
{
    active_controller().reset();
}

void sync_active_controller_with_world( sim::WorldRuntime *const world_runtime,
        const live_world_adapter &world )
{
    if( world_runtime == nullptr ) {
        return;
    }
    const avatar &you = world_runtime->u();
    const character_id avatar_id = you.getID();
    if( !avatar_id.is_valid() ) {
        return;
    }
    const protocol::actor_handle avatar_handle{ avatar_id.get_value() };
    sim::player_control_modes &ctrl = active_controller();
    if( ctrl.primary_actor().is_valid() && ctrl.primary_actor() != avatar_handle ) {
        ctrl.reset();
    }
    if( !ctrl.primary_actor().is_valid() ) {
        ctrl.bind_primary_actor( avatar_handle );
    }
    if( ctrl.mode() == protocol::controller_mode::attached_actor &&
        !ctrl.attached_actor().is_valid() ) {
        protocol::control_command_envelope env;
        env.sequence = ctrl.last_sequence() + 1;
        env.authority = protocol::command_authority::dev_mcp;
        env.payload = protocol::possess_actor_cmd{ avatar_handle };
        ctrl.apply( env, world );
    }
}

// STEP3-LEGACY-WRAPPER
void sync_active_controller_with_world( const live_world_adapter &world )
{
    sync_active_controller_with_world( live_runtime( world.bound_runtime() ), world );
}

} // namespace ccb::session
