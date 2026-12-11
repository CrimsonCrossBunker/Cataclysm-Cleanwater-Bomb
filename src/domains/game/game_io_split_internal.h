#pragma once
#ifndef CATA_SRC_GAME_IO_SPLIT_INTERNAL_H
#define CATA_SRC_GAME_IO_SPLIT_INTERNAL_H

#include "domains/systems/cata_path.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::game_io_split
{
cata_path world_base_save_path( const ccb::sim::WorldRuntime *wr );
cata_path player_base_save_path( const ccb::sim::WorldRuntime &wr );
cata_path current_dimension_save_path( const ccb::sim::WorldRuntime &wr );
} // namespace ccb::internal::game_io_split

#endif // CATA_SRC_GAME_IO_SPLIT_INTERNAL_H
