#include "domains/game/world_ops.h"

#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::game
{

void vertical_move( ccb::sim::WorldRuntime &wr, const int z, const bool force, const bool peeking )
{
    vertical_move( wr, wr.player(), z, force, peeking, nullptr );
}

bool is_vehicle_guidance( const ccb::sim::WorldRuntime &wr )
{
    return ccb::internal::game_split::sim_world_ref( wr ).vehicle_guidance;
}

void toggle_vehicle_guidance( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    sw.vehicle_guidance = !sw.vehicle_guidance;
}

void set_first_redraw_since_waiting_started( ccb::sim::WorldRuntime &wr, const bool val )
{
    ccb::internal::game_split::sim_world_ref( wr ).first_redraw_since_waiting_started = val;
}

} // namespace ccb::domains::game
