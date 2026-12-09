#pragma once
#ifndef CATA_SRC_NORTH_AMERICA_TRANSPORT_WATER_INTERNAL_H
#define CATA_SRC_NORTH_AMERICA_TRANSPORT_WATER_INTERNAL_H

#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

#include "domains/map/point.h"
#include "domains/worldgen/north_america_transport_internal.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace north_america::transport_detail
{

using wet_fn_t = std::function<bool( point, double, double, double, bool )>;

struct analyzed_segment {
    oriented_mapped_segment os;
    std::vector<point> samples;
    std::vector<std::pair<std::size_t, std::size_t>> wet_intervals;
    bool wet_begin = false;
    bool wet_end = false;
    bool shore_near_begin = false;
    bool shore_near_end = false;
};

struct comp_candidate {
    std::size_t seg_id = 0;
    wide_bridge_span span;
    point omt_lo;
    point omt_hi;
    double st_lo = 0.0;
    double st_hi = 0.0;
    bool collinear_lo = false;
    bool collinear_hi = false;
    std::vector<bridge_cross_junction> cross_juncs;
    bool drop = false;
};

wide_route mapped_route_from_segment( const road_segment &road );
void append_cross_junction( std::vector<bridge_cross_junction> &out, const wide_bridge_span &span,
                            const wide_route &jr, const highway_stroke &other, bool is_local,
                            const std::function<bool( point )> &on_land );
bool bridge_portal_junction_blocked( const std::vector<bridge_cross_junction> &cross_juncs,
                                     double along, bool low_end, bool include_local );
bool push_portal_onto_bank( wide_bridge_span &span,
                            const std::vector<bridge_cross_junction> &cross_juncs,
                            double half_width, bool low_end, double min_station, double max_station,
                            const wet_fn_t &wet );
void refine_bridge_portal( const ccb::sim::WorldRuntime *world, wide_bridge_span &span,
                           const std::vector<bridge_cross_junction> &cross_juncs,
                           double half_width, bool low_end, bool mapped,
                           double min_station, double max_station, const wet_fn_t &wet );
void compute_bridge_approach( const ccb::sim::WorldRuntime *world, wide_bridge_span &span,
                              const std::vector<bridge_cross_junction> &cross_juncs, bool low_end );
void add_unique_bridge_span( std::vector<wide_bridge_span> &result, wide_bridge_span &&span );
bool has_collinear_atlas_neighbor( const transport_atlas &atlas, std::size_t seg_id,
                                   point vertex, double out_east, double out_south, unsigned lanes );
analyzed_segment analyze_water_segment( const transport_atlas &atlas, std::size_t seg_id,
                                        const wet_fn_t &global_wet );

} // namespace north_america::transport_detail

#endif // CATA_SRC_NORTH_AMERICA_TRANSPORT_WATER_INTERNAL_H
