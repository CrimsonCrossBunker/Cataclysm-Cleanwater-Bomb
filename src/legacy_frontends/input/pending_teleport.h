#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_INPUT_PENDING_TELEPORT_H
#define CATA_SRC_LEGACY_FRONTENDS_INPUT_PENDING_TELEPORT_H

#include <optional>

#include "domains/systems/coordinates.h"

class game;

namespace ccb::legacy_frontends
{

struct PendingOvermapTeleport {
    tripoint_abs_omt dest;
    bool force = true;
    bool auto_safe = true;
};

void queue_pending_overmap_teleport( const PendingOvermapTeleport &req );

std::optional<PendingOvermapTeleport> consume_pending_overmap_teleport();

void clear_pending_overmap_teleport();

void execute_or_queue_overmap_teleport(
    game &g_ref, const tripoint_abs_omt &dest, bool force, bool auto_safe );

} // namespace ccb::legacy_frontends

#endif // CATA_SRC_LEGACY_FRONTENDS_INPUT_PENDING_TELEPORT_H
