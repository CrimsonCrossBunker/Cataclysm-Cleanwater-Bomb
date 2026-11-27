#pragma once
#ifndef CATA_SRC_SIM_WORLD_SIMULATION_REGION_H
#define CATA_SRC_SIM_WORLD_SIMULATION_REGION_H

#include <string>
#include <vector>

#include "core/world_services_fwd.h"
#include "protocol/handles.h"

namespace ccb::sim
{

/** Stable identity of the observer owning a SimulationRegion. */
struct ObserverId {
    std::string id;
    bool is_primary = false;

    static ObserverId primary();
    bool valid() const noexcept;
    bool operator==( const ObserverId &other ) const noexcept;
    bool operator!=( const ObserverId &other ) const noexcept;
    bool operator<( const ObserverId &other ) const noexcept;
};

/**
 * Spatial simulation view covering a loaded window of submaps for a single
 * observer (one primary region in solo play; one per active remote observer
 * in multiplayer/Zeus).
 */
class SimulationRegion
{
    public:
        using loaded_submap_probe = bool ( * )( const map *, const protocol::world_coord & );

        SimulationRegion() = default;
        explicit SimulationRegion( ObserverId observer );

        void set_observer( ObserverId observer );
        void bind( map *map_view, scent_map *scent_view, protocol::world_coord origin_sm,
                   int span_sm, bool zlevels = true, loaded_submap_probe probe = nullptr ) noexcept;
        void set_origin( protocol::world_coord origin_sm ) noexcept;
        void deactivate() noexcept;

        const ObserverId &observer() const noexcept {
            return observer_;
        }
        bool is_primary() const noexcept {
            return observer_.is_primary;
        }
        map *raw_map() noexcept {
            return map_view_;
        }
        const map *raw_map() const noexcept {
            return map_view_;
        }
        scent_map *scent() noexcept {
            return scent_;
        }
        const scent_map *scent() const noexcept {
            return scent_;
        }
        const protocol::world_coord &origin_sm() const noexcept {
            return origin_sm_;
        }
        int span_sm() const noexcept {
            return span_sm_;
        }
        bool zlevels() const noexcept {
            return zlevels_;
        }
        bool active() const noexcept {
            return active_;
        }

        bool covers_submap( const protocol::world_coord &sm ) const noexcept;

    private:
        ObserverId observer_;
        map *map_view_ = nullptr;
        scent_map *scent_ = nullptr;
        protocol::world_coord origin_sm_{};
        int span_sm_ = 11;
        bool zlevels_ = true;
        bool active_ = false;
        loaded_submap_probe probe_ = nullptr;
};

/**
 * Deterministic ownership registry across all active SimulationRegions.
 * Primary region always takes precedence, followed by non-primary regions
 * sorted stably by ObserverId.
 */
class SimulationRegionRegistry
{
    public:
        void register_primary( SimulationRegion *region );
        void register_region( SimulationRegion *region );
        void unregister_region( const SimulationRegion *region );
        void clear() noexcept;

        SimulationRegion *primary() const noexcept;
        SimulationRegion *find( const ObserverId &id ) const noexcept;
        SimulationRegion *find( const map *map_view ) const noexcept;
        SimulationRegion *owner_at( const protocol::world_coord &sm ) const noexcept;
        bool owns( const SimulationRegion &region, const protocol::world_coord &sm ) const noexcept;
        bool loaded_elsewhere( const SimulationRegion &region,
                               const protocol::world_coord &sm ) const noexcept;

        const std::vector<SimulationRegion *> &regions() const noexcept {
            return regions_;
        }

    private:
        void sort_regions();
        std::vector<SimulationRegion *> regions_;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_SIMULATION_REGION_H
