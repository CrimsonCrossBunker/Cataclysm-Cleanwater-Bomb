#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_PATHFINDING_INTERNAL_H
#define CATA_SRC_DOMAINS_MAP_PATHFINDING_INTERNAL_H

#include <array> // IWYU pragma: export
#include <bitset> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <queue> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/cata_utility.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "domains/map/pathfinding.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

class map;
enum class ter_furn_flag : int;

inline constexpr int PF_IMPASSABLE = -1;
inline constexpr int PF_IMPASSABLE_FROM_HERE = -2;
inline constexpr std::array<int, 8> pf_x_offset{ { -1, 1, 0, 0, 1, -1, -1, 1 } };
inline constexpr std::array<int, 8> pf_y_offset{ { 0, 0, -1, 1, -1, 1, -1, 1 } };

constexpr int pathfinding_flat_index( const point_bub_ms &p )
{
    return ( p.x() * MAPSIZE_Y ) + p.y();
}

// Flattened 2D array representing a single z-level worth of pathfinding data
struct path_data_layer {
    // Closed/open is accessed way more often than all other values here
    std::bitset< MAPSIZE_X *MAPSIZE_Y > closed;
    std::bitset< MAPSIZE_X *MAPSIZE_Y > open;
    std::array< int, MAPSIZE_X *MAPSIZE_Y > score;
    std::array< int, MAPSIZE_X *MAPSIZE_Y > gscore;
    std::array< tripoint_bub_ms, MAPSIZE_X *MAPSIZE_Y > parent;

    void reset() {
        closed.reset();
        open.reset();
    }
};

template<typename T, typename Compare>
struct reusable_queue : std::priority_queue<T, std::vector<T>, Compare> {
    void clear() {
        this->c.clear();
    }
};


struct pathfinder {
    using queue_type = reusable_queue<std::pair<int, tripoint_bub_ms>, pair_greater_cmp_first>;
    queue_type open;
    int z_origin_ = 0;
    std::array< std::unique_ptr< path_data_layer >, OVERMAP_LAYERS > path_data;

    path_data_layer &get_layer( const int z ) {
        std::unique_ptr< path_data_layer > &ptr = path_data[z - z_origin_ + OVERMAP_DEPTH];
        if( ptr != nullptr ) {
            return *ptr;
        }
        ptr = std::make_unique<path_data_layer>();
        return *ptr;
    }

    void reset( int minz, int maxz, int z_origin = 0 ) {
        z_origin_ = z_origin;
        for( int i = minz; i <= maxz; ++i ) {
            std::unique_ptr< path_data_layer > &ptr = path_data[i - z_origin_ + OVERMAP_DEPTH];
            if( ptr != nullptr ) {
                // NOLINTNEXTLINE(readability-ambiguous-smartptr-reset-call) calls path_data_layer::reset
                ptr->reset();
            }
        }
        open.clear();
    }

    bool empty() const {
        return open.empty();
    }

    tripoint_bub_ms get_next() {
        const auto pt = open.top();
        open.pop();
        return pt.second;
    }

    void add_point( const int gscore, const tripoint_bub_ms &target, const tripoint_bub_ms &from,
                    const tripoint_bub_ms &to ) {
        path_data_layer &layer = get_layer( to.z() );
        const int index = pathfinding_flat_index( to.xy() );
        if( layer.closed[index] ) {
            return;
        }
        if( layer.open[index] && gscore >= layer.gscore[index] ) {
            return;
        }

        const int score = gscore + ( layer.open[index] ?
                                     layer.score[index] - layer.gscore[index] :
                                     2 * rl_dist( to, target ) );
        layer.open[index] = true;
        layer.gscore[index] = gscore;
        layer.parent[index] = from;
        layer.score [index] = score;
        open.emplace( score, to );
    }

    void close_point( const tripoint_bub_ms &p ) {
        path_data_layer &layer = get_layer( p.z() );
        const int index = pathfinding_flat_index( p.xy() );
        layer.closed[index] = true;
    }

    void unclose_point( const tripoint_bub_ms &p ) {
        path_data_layer &layer = get_layer( p.z() );
        const int index = pathfinding_flat_index( p.xy() );
        layer.closed[index] = false;
    }
};

struct pathfinding_workspace::state {
    pathfinder ordinary;
    std::vector<bool> grab_closed;
    std::vector<bool> grab_open;
    std::vector<int> grab_gscore;
    std::vector<int> grab_parent;
    reusable_queue<std::pair<int, int>, std::greater< >> grab_queue;
    bool active = false;
};


bool pathfinding_vertical_move_destination( const map &m, ter_furn_flag flag, tripoint_bub_ms &t );

#endif // CATA_SRC_DOMAINS_MAP_PATHFINDING_INTERNAL_H
