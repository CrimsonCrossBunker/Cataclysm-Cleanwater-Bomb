#pragma once
#ifndef CATA_SRC_NORTH_AMERICA_TRANSPORT_H
#define CATA_SRC_NORTH_AMERICA_TRANSPORT_H

#include <array>
#include <cstddef>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"

class mapgendata;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace north_america
{

enum class urban_road { none, local, collector, arterial };

inline constexpr int max_road_flanks = 3;

struct road_cell {
    unsigned lanes = 0;
    std::size_t connections = 0;
    std::size_t mapped_connections = 0;
    std::size_t mapped_narrow_connections = 0;
    std::size_t mapped_wide_connections = 0;
    std::array<unsigned, 4> mapped_lanes{};
    std::size_t street_connections = 0;
    std::size_t arterial_connections = 0;
    urban_road street = urban_road::none;
};

struct wide_bridge_cell {
    bool present = false;
    bool approach = false;
    bool vertical = false;
    bool lower_end = false;
    bool elevated_underpass = false;
    bool overpass_ns = false;
    bool overpass_ew = false;
    bool block_local_ns = false;
    bool block_local_ew = false;
    bool covered_by_span = false;
    std::size_t masked_diagonal_links = 0;
};

struct highway_service_site {
    point_abs_omt position;
    point facing;
    overmap_special_id building;
    std::vector<point_abs_omt> lots;
    std::array<point_abs_ms, 2> mouths;
};

struct highway_ramp_outlet {
    point_abs_omt tile;
    point_abs_ms terminal;
    bool system_interchange = false;
};

// Connection masks use north, east, south, west. Only chart_roads downsamples
// geometry for the continent-scale map.
std::vector<road_cell> road_network( const ccb::sim::WorldRuntime *world, point_abs_omt origin,
                                     int width, int height, bool include_local_streets = true );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::vector<road_cell> road_network( point_abs_omt origin, int width, int height,
                                     bool include_local_streets = true );
std::vector<bool> mapped_road_footprint( point_abs_omt origin, int width, int height,
        unsigned minimum_lanes );
std::vector<unsigned> chart_roads( const ccb::sim::WorldRuntime *world, point_abs_omt origin,
                                   int width, int height, int stride );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::vector<unsigned> chart_roads( point_abs_omt origin, int width, int height, int stride );
std::vector<std::size_t> rail_network( point_abs_omt origin, int width, int height );
std::vector<unsigned char> chart_railroads( point_abs_omt origin, int width, int height,
        int stride );
oter_id avenue_flank( bool north_south );
bool is_avenue_flank( const oter_id &terrain );
bool draw_mapped_road( mapgendata &dat );
std::vector<unsigned char> wide_highway_footprint( const ccb::sim::WorldRuntime *world,
        point_abs_omt origin, int width, int height, bool mapped, bool arterials );
bool controlled_highway_at( const ccb::sim::WorldRuntime *world, point_abs_omt tile,
                            bool city_streets );
std::vector<unsigned char> controlled_highway_footprint( const ccb::sim::WorldRuntime *world,
        point_abs_omt origin, int width, int height, bool city_streets );
bool wide_highway_at( const ccb::sim::WorldRuntime *world, point_abs_omt tile,
                      bool mapped, bool city_streets );
bool highway_service_connection_at( const ccb::sim::WorldRuntime *world, point_abs_omt tile,
                                    bool city_streets );
bool dry_road_site( const ccb::sim::WorldRuntime *world, point_abs_omt position );
std::vector<highway_service_site> highway_services( const ccb::sim::WorldRuntime *world,
        point_abs_omt origin, int width, int height, bool city_streets );
std::vector<highway_ramp_outlet> highway_ramp_outlets( const ccb::sim::WorldRuntime *world,
        point_abs_omt origin, int width, int height, bool city_streets );
std::vector<wide_bridge_cell> wide_bridge_footprint( const ccb::sim::WorldRuntime *world,
        point_abs_omt origin, int width, int height, bool mapped, bool arterials,
        const std::vector<unsigned char> &roads );
std::vector<unsigned char> building_blocked_road_footprint( const ccb::sim::WorldRuntime *world,
        point_abs_omt origin, int width, int height, bool mapped, bool arterials );
bool building_blocked_road_at( const ccb::sim::WorldRuntime *world, point_abs_omt tile,
                               bool mapped, bool city_streets );
oter_id wide_highway_flank( bool north_south );
void place_wide_highway_surface( mapgendata &dat );
void grade_water_crossing( mapgendata &dat );
void connect_wide_road_driveways( mapgendata &dat );
void prewarm_static_atlases();
void prewarm_static_atlases_async();
void prefetch_overmap_caches_async( const ccb::sim::WorldRuntime *world,
                                    point_abs_om target_om, bool city_streets = true );
void prefetch_overmap_caches_sync( const ccb::sim::WorldRuntime *world,
                                   point_abs_om target_om, bool city_streets = true );
void drain_overmap_prefetch( const ccb::sim::WorldRuntime *world );
bool is_overmap_cache_prefetched( const ccb::sim::WorldRuntime *world, point_abs_om target_om );
void maybe_prefetch_adjacent_overmap( ccb::sim::WorldRuntime &wr, point_abs_omt player_ompos );

} // namespace north_america

#endif // CATA_SRC_NORTH_AMERICA_TRANSPORT_H
