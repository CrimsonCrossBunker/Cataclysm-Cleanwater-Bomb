#pragma once
#ifndef CATA_CLEAR_MAP_HELPER
#define CATA_CLEAR_MAP_HELPER

class map;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

void wipe_map_terrain( map *target );
void wipe_map_terrain();
void clear_creatures( ccb::sim::WorldRuntime &rt );
void clear_creatures();
void clear_npcs( ccb::sim::WorldRuntime &rt );
void clear_npcs();
void clear_items( map &here, int zlevel );
void clear_items( int zlevel );
void clear_zones( ccb::sim::WorldRuntime &rt );
void clear_zones();
void clear_reservations( ccb::sim::WorldRuntime &rt );
// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/player_helpers.cpp
void clear_reservations();
void clear_map( int zmin = -2, int zmax = 0 );
void clear_map_without_vision( int zmin = -2, int zmax = 0 );
void clear_map_with_vision( ccb::sim::WorldRuntime &rt, int zmin = -2, int zmax = 0,
                            bool with_vision = true );
void clear_map_with_vision( int zmin = -2, int zmax = 0, bool with_vision = true );
void clear_radiation( map &here );
void clear_radiation();
void clear_map_and_put_player_underground( ccb::sim::WorldRuntime &rt );
void clear_map_and_put_player_underground();
void clear_vehicles( map *target );
void clear_vehicles();
void clear_overmaps( ccb::sim::WorldRuntime &rt );
void clear_overmaps();

#endif // CATA_CLEAR_MAP_HELPER
