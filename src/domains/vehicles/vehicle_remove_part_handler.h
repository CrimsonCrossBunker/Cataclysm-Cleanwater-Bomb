#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_REMOVE_PART_HANDLER_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_REMOVE_PART_HANDLER_H

// Extracted RemovePartHandler hierarchy from vehicle.h.
// Out-of-line implementations live in src/domains/vehicles/vehicle_construct_parts.cpp.

#include "domains/systems/coordinates.h"

class item;
class map;
class vehicle;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

// For reference what each function is supposed to do, see their implementation in
// @ref DefaultRemovePartHandler. Add compatible code for it into @ref MapgenRemovePartHandler,
// if needed.
class RemovePartHandler
{
    public:
        virtual ~RemovePartHandler() = default;

        virtual void unboard( map *here, const tripoint_bub_ms &loc ) = 0;
        virtual void add_item_or_charges( map *here, const tripoint_bub_ms &loc, item it,
                                          bool permit_oob ) = 0;
        virtual void set_transparency_cache_dirty( int z ) = 0;
        virtual void set_floor_cache_dirty( int z ) = 0;
        virtual void removed( map *here, vehicle &veh, int part ) = 0;
        virtual void spawn_animal_from_part( item &base, map *here, const tripoint_bub_ms &loc ) = 0;
        virtual map &get_map_ref() = 0;
};

class DefaultRemovePartHandler : public RemovePartHandler
{
    private:
        ccb::sim::WorldRuntime *world_ = nullptr;
        map *here_ = nullptr;

    public:
        explicit DefaultRemovePartHandler( ccb::sim::WorldRuntime *world = nullptr,
                                           map *here = nullptr )
            : world_( world ), here_( here ) { }
        explicit DefaultRemovePartHandler( map &here );
        ~DefaultRemovePartHandler() override = default;

        void unboard( map *here, const tripoint_bub_ms &loc ) override;
        void add_item_or_charges( map *here, const tripoint_bub_ms &loc, item it,
                                  bool permit_oob ) override;
        void set_transparency_cache_dirty( int z ) override;
        void set_floor_cache_dirty( int z ) override;
        void removed( map *here, vehicle &veh, int part ) override;
        void spawn_animal_from_part( item &base, map *here, const tripoint_bub_ms &loc ) override;
        map &get_map_ref() override;
};

class MapgenRemovePartHandler : public RemovePartHandler
{
    private:
        map &m;

    public:
        explicit MapgenRemovePartHandler( map &m ) : m( m ) { }

        ~MapgenRemovePartHandler() override = default;

        void unboard( map *here, const tripoint_bub_ms &loc ) override;
        void add_item_or_charges( map *here, const tripoint_bub_ms &loc, item it,
                                  bool permit_oob ) override;
        void set_transparency_cache_dirty( int z ) override;
        void set_floor_cache_dirty( int z ) override;
        void removed( map *here, vehicle &veh, int part ) override;
        void spawn_animal_from_part( item &base, map *here, const tripoint_bub_ms &loc ) override;
        map &get_map_ref() override;
};

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_REMOVE_PART_HANDLER_H
