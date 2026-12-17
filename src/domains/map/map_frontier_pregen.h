#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_FRONTIER_PREGEN_H
#define CATA_SRC_DOMAINS_MAP_MAP_FRONTIER_PREGEN_H

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::maps
{

// Pre-generates up to `max_omts` (capped by `budget_ms`) ungenerated OMTs in
// the 1-OMT halo ring retained by mapbuffer::trim() around the primary reality
// bubble. Main-thread only; skips non-reality-bubble maps, MP region sessions,
// and ungenerated parent overmaps. Returns number of OMTs generated (0 if the
// requested frontier is already complete).
int pregenerate_frontier_omts( ccb::sim::WorldRuntime &wr, int hint_dx, int hint_dy,
                               bool leading_edge_only, int max_omts = 1,
                               double budget_ms = 22.0 );

} // namespace ccb::domains::maps

#endif // CATA_SRC_DOMAINS_MAP_MAP_FRONTIER_PREGEN_H
