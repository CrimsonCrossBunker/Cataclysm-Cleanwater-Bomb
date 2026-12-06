#pragma once
#ifndef CATA_SRC_SIM_MAP_MAP_WORLD_ACCESS_H
#define CATA_SRC_SIM_MAP_MAP_WORLD_ACCESS_H

#include "core/map_fwd.h"

namespace ccb::sim
{
class WorldRuntime;

WorldRuntime *map_world( const map &m ) noexcept;
} // namespace ccb::sim

#endif // CATA_SRC_SIM_MAP_MAP_WORLD_ACCESS_H
