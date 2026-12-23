#include "legacy_frontends/input/pending_teleport.h"

#include <mutex>

#include "game.h"
#include "sim/session/sim_ui_marshal_port.h"

namespace ccb::legacy_frontends
{

namespace
{

std::mutex g_pending_teleport_mtx;
std::optional<PendingOvermapTeleport> g_pending_teleport;

} // namespace

void queue_pending_overmap_teleport( const PendingOvermapTeleport &req )
{
    std::lock_guard<std::mutex> lock( g_pending_teleport_mtx );
    g_pending_teleport = req;
}

std::optional<PendingOvermapTeleport> consume_pending_overmap_teleport()
{
    std::lock_guard<std::mutex> lock( g_pending_teleport_mtx );
    std::optional<PendingOvermapTeleport> out = g_pending_teleport;
    g_pending_teleport.reset();
    return out;
}

void clear_pending_overmap_teleport()
{
    std::lock_guard<std::mutex> lock( g_pending_teleport_mtx );
    g_pending_teleport.reset();
}

void execute_or_queue_overmap_teleport(
    game &g_ref, const tripoint_abs_omt &dest, const bool force, const bool auto_safe )
{
    if( ccb::sim::session::is_in_sim_ui_sync_call() ) {
        queue_pending_overmap_teleport( PendingOvermapTeleport{ dest, force, auto_safe } );
        return;
    }
    g_ref.place_player_overmap( dest, force, auto_safe );
}

} // namespace ccb::legacy_frontends
