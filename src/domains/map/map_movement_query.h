#pragma once
#ifndef CATA_SRC_MAP_MOVEMENT_QUERY_H
#define CATA_SRC_MAP_MOVEMENT_QUERY_H

#include <optional>

#include "domains/map/field.h"
#include "core/map_fwd.h"
#include "domains/map/mapdata.h"
#include "domains/map/maptile_fwd.h"
#include "domains/map/submap.h"
#include "domains/vehicles/vpart_position.h"

/**
 * Borrowed tile facts for one synchronous owner-thread movement query.
 * This is not a snapshot: do not retain it across map/vehicle changes or send it
 * to workers. Lazy lookups preserve terrain/furniture short-circuiting.
 */
class map_movement_query
{
    public:
        map_movement_query( const map &world, const tripoint_bub_ms &position );
        map_movement_query( const map_movement_query & ) = delete;
        map_movement_query &operator=( const map_movement_query & ) = delete;

        const field &fields() const;
        bool has_flag( ter_furn_flag flag ) const;
        bool has_terrain_flag( ter_furn_flag flag ) const;
        bool passable_skip_fields() const;
        bool has_vehicle_floor() const;

    private:
        bool available() const;
        const ter_t &terrain() const;
        const furn_t &furniture() const;
        const optional_vpart_position &vehicle_position() const;

        const map &world_;
        const tripoint_bub_ms position_;
        const bool in_bounds_;
        const const_maptile tile_;
        mutable const ter_t *terrain_ = nullptr;
        mutable const furn_t *furniture_ = nullptr;
        mutable optional_vpart_position vehicle_;
        mutable bool vehicle_loaded_ = false;
};

#endif // CATA_SRC_MAP_MOVEMENT_QUERY_H
