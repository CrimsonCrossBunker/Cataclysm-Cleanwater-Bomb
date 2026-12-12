#pragma once
#ifndef CATA_SRC_NORTH_AMERICA_TRANSPORT_H
#define CATA_SRC_NORTH_AMERICA_TRANSPORT_H

#include <point.h>
#include <array>
#include <cstddef>
#include <vector>

#include "coordinates.h"
#include "type_id.h"

class mapgendata;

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

// Connection masks use north, east, south, west. chart_roads downsamples
// geometry for the continent-scale map.
std::vector<road_cell> road_network( point_abs_omt origin, int width, int height,
                                     bool include_local_streets = true );
std::vector<bool> mapped_road_footprint( point_abs_omt origin, int width, int height,
                                       unsigned minimum_lanes );
std::vector<unsigned> chart_roads( point_abs_omt origin, int width, int height, int stride );
oter_id avenue_flank( bool north_south );
bool is_avenue_flank( const oter_id &terrain );
bool draw_mapped_road( mapgendata &dat );
std::vector<unsigned char> wide_highway_footprint( point_abs_omt origin, int width, int height,
        bool mapped, bool arterials );
bool controlled_highway_at( point_abs_omt tile, bool city_streets );
bool wide_highway_at( point_abs_omt tile, bool mapped, bool city_streets );
bool highway_service_connection_at( point_abs_omt tile, bool city_streets );
bool dry_road_site( point_abs_omt position );

struct wide_bridge_cell {
    bool present = false;
    bool approach = false;
    bool vertical = false;
    bool lower_end = false;
    bool elevated_underpass = false;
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

std::vector<highway_service_site> highway_services( point_abs_omt origin, int width, int height,
        bool city_streets );
std::vector<highway_ramp_outlet> highway_ramp_outlets( point_abs_omt origin, int width, int height,
        bool city_streets );

std::vector<wide_bridge_cell> wide_bridge_footprint( point_abs_omt origin, int width, int height,
        bool mapped, bool arterials, const std::vector<unsigned char> &roads );
std::vector<unsigned char> building_blocked_road_footprint( point_abs_omt origin, int width,
        int height, bool mapped, bool arterials );
bool building_blocked_road_at( point_abs_omt tile, bool mapped, bool city_streets );
oter_id wide_highway_flank( bool north_south );
void place_wide_highway_surface( mapgendata &dat );
void grade_water_crossing( mapgendata &dat );
void connect_wide_road_driveways( mapgendata &dat );

} // namespace north_america

#endif // CATA_SRC_NORTH_AMERICA_TRANSPORT_H
