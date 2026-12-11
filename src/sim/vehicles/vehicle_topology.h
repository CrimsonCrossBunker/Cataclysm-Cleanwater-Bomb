#pragma once
#ifndef CATA_SRC_SIM_VEHICLES_VEHICLE_TOPOLOGY_H
#define CATA_SRC_SIM_VEHICLES_VEHICLE_TOPOLOGY_H

#include <array>
#include <cstddef>
#include <map>
#include <queue>
#include <set>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ccb::sim::vehicles
{

struct MountCoord3 {
    int x = 0;
    int y = 0;
    int z = 0;

    constexpr MountCoord3 operator+( const MountCoord3 &rhs ) const noexcept {
        return MountCoord3{ x + rhs.x, y + rhs.y, z + rhs.z };
    }

    constexpr bool operator==( const MountCoord3 &rhs ) const noexcept {
        return x == rhs.x && y == rhs.y && z == rhs.z;
    }

    constexpr bool operator!=( const MountCoord3 &rhs ) const noexcept {
        return !( *this == rhs );
    }

    constexpr bool operator<( const MountCoord3 &rhs ) const noexcept {
        return std::tie( x, y, z ) < std::tie( rhs.x, rhs.y, rhs.z );
    }
};

struct MountBounds2 {
    int min_x = 0;
    int max_x = 0;
    int min_y = 0;
    int max_y = 0;
    bool valid = false;
};

struct PartNode {
    int part_index = -1;
    MountCoord3 mount{};
    bool structural = false;
    bool removed = false;
    bool carried = false;
    bool protrusion = false;
    bool fake = false;
};

/**
 * Pure L1 vehicle structural topology graph over mount coordinates.
 * Encapsulates part coordinate lookup, structural connectivity checks,
 * disconnected split-component discovery, and 2D mount bounds without
 * depending on legacy vehicle/map types.
 */
class VehicleTopologyGraph
{
    public:
        VehicleTopologyGraph() = default;

        void clear() {
            nodes_.clear();
            coord_index_.clear();
            part_to_node_.clear();
        }

        void add_node( const PartNode &node ) {
            const size_t idx = nodes_.size();
            nodes_.push_back( node );
            if( node.part_index >= 0 ) {
                part_to_node_.emplace( node.part_index, idx );
            }
            if( !node.removed && !node.fake ) {
                coord_index_[node.mount].push_back( idx );
            }
        }

        void rebuild( std::vector<PartNode> nodes ) {
            clear();
            nodes_ = std::move( nodes );
            for( size_t idx = 0; idx < nodes_.size(); ++idx ) {
                const PartNode &node = nodes_[idx];
                if( node.part_index >= 0 ) {
                    part_to_node_.emplace( node.part_index, idx );
                }
                if( !node.removed && !node.fake ) {
                    coord_index_[node.mount].push_back( idx );
                }
            }
        }

        size_t node_count() const noexcept {
            return nodes_.size();
        }

        std::vector<int> parts_at( const MountCoord3 &coord ) const {
            std::vector<int> result;
            const auto found = coord_index_.find( coord );
            if( found == coord_index_.end() ) {
                return result;
            }
            result.reserve( found->second.size() );
            for( const size_t node_idx : found->second ) {
                const PartNode &node = nodes_[node_idx];
                if( !node.removed && !node.fake ) {
                    result.push_back( node.part_index );
                }
            }
            return result;
        }

        bool is_connected_without( const MountCoord3 &from, const MountCoord3 &to,
                                   const MountCoord3 &excluded ) const {
            static constexpr std::array<MountCoord3, 6> neighbors = {{
                    { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
                    { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
                }
            };

            std::queue<MountCoord3> frontier;
            std::set<MountCoord3> visited;
            frontier.push( from );
            visited.insert( from );

            while( !frontier.empty() ) {
                const MountCoord3 current = frontier.front();
                frontier.pop();

                for( const MountCoord3 &offset : neighbors ) {
                    const MountCoord3 next = current + offset;
                    if( next == to ) {
                        return true;
                    }
                    if( next == excluded ) {
                        continue;
                    }
                    const auto found = coord_index_.find( next );
                    if( found == coord_index_.end() || found->second.empty() ) {
                        continue;
                    }
                    const PartNode &first = nodes_[found->second.front()];
                    if( first.removed || first.fake || !first.structural ||
                        first.protrusion || first.carried ) {
                        continue;
                    }
                    if( visited.insert( first.mount ).second ) {
                        frontier.push( first.mount );
                    }
                }
            }
            return false;
        }

        std::vector<std::vector<int>> find_split_components( const std::set<int> &excluded_parts,
                const size_t max_components = 6 ) const {
            static constexpr std::array<MountCoord3, 6> neighbors = {{
                    { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
                    { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
                }
            };

            std::vector<size_t> valid_structural;
            for( size_t idx = 0; idx < nodes_.size(); ++idx ) {
                const PartNode &node = nodes_[idx];
                if( !node.removed && !node.fake && node.structural ) {
                    valid_structural.push_back( idx );
                }
            }

            std::set<int> checked_parts = excluded_parts;
            std::vector<std::vector<int>> detached_components;

            for( size_t cnt = 0; cnt < max_components; ++cnt ) {
                int test_part = -1;
                for( const size_t node_idx : valid_structural ) {
                    const PartNode &node = nodes_[node_idx];
                    if( !node.removed && checked_parts.find( node.part_index ) == checked_parts.end() ) {
                        test_part = node.part_index;
                        break;
                    }
                }
                if( test_part == -1 ) {
                    break;
                }

                const auto start_it = part_to_node_.find( test_part );
                if( start_it == part_to_node_.end() ) {
                    break;
                }

                std::queue<std::pair<int, std::vector<int>>> search_queue;
                search_queue.emplace( test_part, parts_at( nodes_[start_it->second].mount ) );

                std::vector<int> component_parts;
                while( !search_queue.empty() ) {
                    auto test_set = std::move( search_queue.front() );
                    search_queue.pop();
                    test_part = test_set.first;
                    if( checked_parts.find( test_part ) != checked_parts.end() ) {
                        continue;
                    }
                    for( const int p : test_set.second ) {
                        component_parts.push_back( p );
                    }
                    checked_parts.insert( test_part );

                    const auto cur_it = part_to_node_.find( test_part );
                    if( cur_it == part_to_node_.end() ) {
                        continue;
                    }
                    const MountCoord3 base_mount = nodes_[cur_it->second].mount;

                    for( const MountCoord3 &offset : neighbors ) {
                        const MountCoord3 dp = base_mount + offset;
                        std::vector<int> all_neighbor_parts = parts_at( dp );
                        int neighbor_struct_part = -1;
                        for( const int p : all_neighbor_parts ) {
                            const auto nb_it = part_to_node_.find( p );
                            if( nb_it == part_to_node_.end() ) {
                                continue;
                            }
                            const PartNode &nb = nodes_[nb_it->second];
                            if( !nb.removed && !nb.fake && nb.structural ) {
                                neighbor_struct_part = p;
                                break;
                            }
                        }
                        if( neighbor_struct_part != -1 ) {
                            search_queue.emplace( neighbor_struct_part, std::move( all_neighbor_parts ) );
                        }
                    }
                }

                if( cnt > 0 ) {
                    detached_components.push_back( std::move( component_parts ) );
                }
            }

            return detached_components;
        }

        MountBounds2 mount_bounds() const noexcept {
            MountBounds2 bounds;
            for( const PartNode &node : nodes_ ) {
                if( node.removed || node.fake ) {
                    continue;
                }
                if( !bounds.valid ) {
                    bounds.min_x = bounds.max_x = node.mount.x;
                    bounds.min_y = bounds.max_y = node.mount.y;
                    bounds.valid = true;
                } else {
                    if( node.mount.x < bounds.min_x ) {
                        bounds.min_x = node.mount.x;
                    }
                    if( node.mount.x > bounds.max_x ) {
                        bounds.max_x = node.mount.x;
                    }
                    if( node.mount.y < bounds.min_y ) {
                        bounds.min_y = node.mount.y;
                    }
                    if( node.mount.y > bounds.max_y ) {
                        bounds.max_y = node.mount.y;
                    }
                }
            }
            return bounds;
        }

    private:
        std::vector<PartNode> nodes_;
        std::map<MountCoord3, std::vector<size_t>> coord_index_;
        std::unordered_map<int, size_t> part_to_node_;
};

} // namespace ccb::sim::vehicles

#endif // CATA_SRC_SIM_VEHICLES_VEHICLE_TOPOLOGY_H
