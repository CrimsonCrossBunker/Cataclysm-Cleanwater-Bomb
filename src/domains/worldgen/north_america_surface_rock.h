#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_SURFACE_ROCK_H
#define CATA_SRC_DOMAINS_WORLDGEN_NORTH_AMERICA_SURFACE_ROCK_H

#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"

class submap;
namespace ccb::sim
{
class WorldRuntime;
}

namespace north_america
{
bool natural_rock_surface( ter_id terrain );
void repair_legacy_surface_rocks( const ccb::sim::WorldRuntime *world, submap &sm,
                                  const tripoint_abs_sm &position );

namespace detail
{
struct rock_surface {
    ter_id terrain;
    int elevation_cm;
};
rock_surface shore_rock_surface( const ccb::sim::WorldRuntime *world,
                                 const point_abs_ms &position, ter_id rock );
}
}
#endif
