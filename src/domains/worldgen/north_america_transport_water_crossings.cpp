#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"
#include "domains/worldgen/north_america_transport_water_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "sim/world/world_runtime.h"

namespace north_america::transport_detail
{
bool wide_bridge_span::carries( const wide_route &route ) const
{
    const highway_stroke stroke = make_highway_stroke( route );
    if( !overpass ) {
        const double s0 = station( route.begin );
        const double s1 = station( route.end );
        const double r_lo = std::min( s0, s1 );
        const double r_hi = std::max( s0, s1 );
        const double s_lo = low - ( has_low_ramp ? low_approach : 0.0 );
        const double s_hi = high + ( has_high_ramp ? high_approach : 0.0 );
        return std::abs( stroke.east * east + stroke.south * south ) > 0.995 &&
               std::abs( across( route.begin ) - ( across_low + across_high ) / 2.0 ) < 2.0 &&
               r_hi >= s_lo - 2.0 && r_lo <= s_hi + 2.0;
    }
    if( route.ramp || ( follow_terrain && !route.controlled_access ) ) {
        return false;
    }
    const double alignment = std::abs( stroke.east * east + stroke.south * south );
    const point offset = at( ( low + high ) / 2 ) - route.begin;
    const double along_route = offset.x * stroke.east + offset.y * stroke.south;
    const double reach = ( high - low ) / 2.0 + std::max( low_approach, high_approach ) + road_span;
    return alignment > 0.995 &&
           along_route >= -reach && along_route <= stroke.length + reach &&
           std::abs( offset.y * stroke.east - offset.x * stroke.south ) < stroke.half_width;
}

double wide_bridge_span::across( point p ) const
{
    return p.y * east - p.x * south;
}

double wide_bridge_span::ramp_distance( point p ) const
{
    const double along = station( p );
    const double d_low = has_low_ramp ? ( along - low ) :
                         ( along >= low ? std::max( 4.0, along - low ) : -1.0 );
    const double d_high = has_high_ramp ? ( high - along ) :
                          ( along <= high ? std::max( 4.0, high - along ) : -1.0 );
    return std::min( d_low, d_high );
}

double wide_bridge_span::station( point p ) const
{
    return p.x * east + p.y * south;
}

point wide_bridge_span::at( double along ) const
{
    const double across_mid = ( across_low + across_high ) / 2;
    return point( std::lround( along * east - across_mid * south ),
                  std::lround( along * south + across_mid * east ) );
}

double wide_bridge_span::deck_at( const ccb::sim::WorldRuntime *const world, double along ) const
{
    if( !overpass ) {
        return deck_height;
    }
    if( follow_terrain ) {
        return surface_elevation( world, point_abs_ms( at( std::clamp( along, low, high ) ) ) ) +
               clearance;
    }
    const double fraction = std::clamp( ( along - low ) / std::max( 1.0, high - low ), 0.0, 1.0 );
    return std::max( deck_height, low_height + fraction * ( high_height - low_height ) );
}

double wide_bridge_span::height_at( const ccb::sim::WorldRuntime *const world, point p,
                                    double ground ) const
{
    const auto smooth = []( double t ) {
        const double c = std::clamp( t, 0.0, 1.0 );
        return c * c * ( 3.0 - 2.0 * c );
    };
    const double along = station( p );
    if( follow_terrain ) {
        double height = ground + clearance;
        if( has_low_ramp && low_approach > 0.0 && along < low ) {
            height = ground + smooth( ( along - low + low_approach ) / low_approach ) * clearance;
        } else if( has_high_ramp && high_approach > 0.0 && along > high ) {
            height = ground + smooth( ( high + high_approach - along ) / high_approach ) * clearance;
        }
        return height;
    }
    double height = deck_at( world, along );
    if( has_low_ramp && low_approach > 0.0 && along < low ) {
        height = ground + smooth( ( along - low + low_approach ) / low_approach ) *
                 ( deck_at( world, low ) - ground );
    } else if( has_high_ramp && high_approach > 0.0 && along > high ) {
        height = ground + smooth( ( high + high_approach - along ) / high_approach ) *
                 ( deck_at( world, high ) - ground );
    }
    return height;
}

bool wide_bridge_span::contains( point p, double margin ) const
{
    if( high < low ) {
        return false;
    }
    const double along = station( p );
    const double normal = across( p );
    constexpr double side_margin = 0.75;
    const double ext_low = has_low_ramp ? low_approach : 0.0;
    const double ext_high = has_high_ramp ? high_approach : 0.0;
    return along >= low - ext_low - margin && along <= high + ext_high + margin &&
           normal >= across_low - side_margin - margin &&
           normal <= across_high + side_margin + margin;
}

bool span_cross_section_wet( point p, double east, double south, double half_width,
                             bool check_shore, const std::function<bool( point, bool )> &wet_tile )
{
    for( std::int64_t offset = 0; static_cast<double>( offset ) <= 2.0 * half_width; offset += 2 ) {
        const double across = static_cast<double>( offset ) - half_width;
        const point sample = p + point( std::lround( -across * south ),
                                        std::lround( across * east ) );
        if( wet_tile( sample, check_shore ) ) {
            return true;
        }
    }
    return false;
}

void append_procedural_junction_roads( const ccb::sim::WorldRuntime *const world,
                                       point_abs_omt origin, int width, int height,
                                       const std::vector<road_cell> &roads,
                                       std::vector<wide_route> &junction_roads,
                                       std::vector<bool> &junction_is_local )
{
    ( void )world;
    for( int y = 1; y < height - 1; ++y ) {
        for( int x = 1; x < width - 1; ++x ) {
            const road_cell &cell = roads[y * width + x];
            for( const om_direction::type dir : {
                     om_direction::type::east, om_direction::type::south
                 } ) {
                if( !om_lines::has_segment( cell.street_connections, dir ) ) {
                    continue;
                }
                const point next = point( x, y ) + om_direction::displace( dir ).raw();
                const road_cell &ncell = roads[next.y * width + next.x];
                const bool arterial = om_lines::has_segment( cell.arterial_connections, dir ) &&
                                      om_lines::has_segment( ncell.arterial_connections,
                                              om_direction::opposite( dir ) );
                const point center = ( origin.raw() + point( x, y ) ) * road_span +
                                     point( SEEX, SEEY ) * ( arterial ? 2 : 1 );
                const point step = om_direction::displace( dir ).raw() * road_span;
                junction_roads.push_back( { center, center + step,
                                            arterial ? 4U : 2U, false, arterial ? 0 : 8 } );
                junction_is_local.push_back( !arterial );
            }
        }
    }
}

// Component resolution lives in north_america_transport_water_components.cpp.

wide_route mapped_route_from_segment( const road_segment &road )
{
    const point offset = point( SEEX, SEEY ) +
                         ( road.lanes >= 4 ? highway_alignment( road ) : point::zero );
    return wide_route{ road.begin *road_span + offset, road.end *road_span + offset,
                       road.lanes, road.lanes >= 4, road.lanes < 4 ? 8 : 0 };
}

static oriented_mapped_segment make_oriented_mapped_segment( std::size_t seg_id, const road_segment &road )
{
    oriented_mapped_segment os;
    os.seg_id = seg_id;
    os.route = mapped_route_from_segment( road );
    os.stroke = make_highway_stroke( os.route );
    os.dir_east = os.stroke.east;
    os.dir_south = os.stroke.south;
    if( std::abs( os.dir_east ) >= std::abs( os.dir_south ) ? os.dir_east < 0.0 : os.dir_south < 0.0 ) {
        os.dir_east = -os.dir_east;
        os.dir_south = -os.dir_south;
    }
    os.half_width = os.stroke.half_width + highway_shoulder;
    os.p_lo = os.route.begin;
    os.p_hi = os.route.end;
    os.omt_lo = road.begin;
    os.omt_hi = road.end;
    os.st_lo = os.p_lo.x * os.dir_east + os.p_lo.y * os.dir_south;
    os.st_hi = os.p_hi.x * os.dir_east + os.p_hi.y * os.dir_south;
    if( os.st_hi < os.st_lo ) {
        std::swap( os.p_lo, os.p_hi );
        std::swap( os.omt_lo, os.omt_hi );
        std::swap( os.st_lo, os.st_hi );
    }
    return os;
}

void append_cross_junction( std::vector<bridge_cross_junction> &out, const wide_bridge_span &span,
                            const wide_route &jr, const highway_stroke &other, bool is_local,
                            const std::function<bool( point )> &on_land )
{
    if( std::abs( other.east * span.east + other.south * span.south ) >= 0.7 ) {
        return;
    }
    const double j_ac_lo = std::min( span.across( jr.begin ), span.across( jr.end ) ) -
                           other.half_width - highway_shoulder;
    const double j_ac_hi = std::max( span.across( jr.begin ), span.across( jr.end ) ) +
                           other.half_width + highway_shoulder;
    if( j_ac_hi < span.across_low || j_ac_lo > span.across_high ||
        ( !on_land( jr.begin ) && !on_land( jr.end ) ) ) {
        return;
    }
    const double s0 = span.station( jr.begin );
    const double s1 = span.station( jr.end );
    const double pad = other.half_width + highway_shoulder + 2.0;
    out.push_back( { std::min( s0, s1 ) - pad, std::max( s0, s1 ) + pad, is_local } );
}

bool bridge_portal_junction_blocked( const std::vector<bridge_cross_junction> &cross_juncs,
                                     double along, bool low_end, bool include_local )
{
    const double portal_dir = low_end ? 1.0 : -1.0;
    for( const double probe_s : {
             along, along + portal_dir * 4.0, along + portal_dir * 12.0
         } ) {
        for( const bridge_cross_junction &cj : cross_juncs ) {
            if( ( include_local || !cj.local ) && probe_s >= cj.lo - 6.0 && probe_s <= cj.hi + 6.0 ) {
                return true;
            }
        }
    }
    return false;
}

static bool bridge_portal_clear( const wide_bridge_span &span,
                          const std::vector<bridge_cross_junction> &cross_juncs,
                          double half_width, double along, bool low_end, bool include_local,
                          const wet_fn_t &wet )
{
    const double portal_dir = low_end ? 1.0 : -1.0;
    for( const double probe_s : {
             along, along + portal_dir * 4.0
         } ) {
        if( wet( span.at( probe_s ), span.east, span.south, half_width, true ) ) {
            return false;
        }
    }
    return !bridge_portal_junction_blocked( cross_juncs, along, low_end, include_local );
}

static double bridge_min_safe_run( const ccb::sim::WorldRuntime *const world,
                            const wide_bridge_span &span, double portal )
{
    constexpr double max_delayed_approach_grade = 0.25;
    const double g = surface_elevation( world, point_abs_ms( span.at( portal ) ) );
    const double rise = std::max( 0.0, span.deck_height - g );
    return std::max<double>( road_span, 1.5 * rise / max_delayed_approach_grade );
}

static bool bridge_crowds_major( const ccb::sim::WorldRuntime *const world, const wide_bridge_span &span,
                          const std::vector<bridge_cross_junction> &cross_juncs,
                          double portal, bool low_end )
{
    const double mr = bridge_min_safe_run( world, span, portal );
    return std::any_of( cross_juncs.begin(), cross_juncs.end(),
    [&]( const bridge_cross_junction & cj ) {
        if( cj.local ) {
            return false;
        }
        return low_end ? ( cj.hi <= portal && portal - cj.hi < mr ) :
               ( cj.lo >= portal && cj.lo - portal < mr );
    } );
}

bool push_portal_onto_bank( wide_bridge_span &span,
                            const std::vector<bridge_cross_junction> &cross_juncs,
                            double half_width, bool low_end, double min_station, double max_station,
                            const wet_fn_t &wet )
{
    double &portal = low_end ? span.low : span.high;
    const double step_delta = low_end ? -6.0 : 6.0;
    for( int step = 0; step < 64 && !bridge_portal_clear( span, cross_juncs, half_width,
            portal, low_end, false, wet ); ++step ) {
        const double next = portal + step_delta;
        if( low_end ? ( next < min_station ) : ( next > max_station ) ) {
            break;
        }
        portal = next;
    }
    return bridge_portal_clear( span, cross_juncs, half_width, portal, low_end, false, wet );
}

void refine_bridge_portal( const ccb::sim::WorldRuntime *const world, wide_bridge_span &span,
                           const std::vector<bridge_cross_junction> &cross_juncs,
                           double half_width, bool low_end, bool mapped,
                           double min_station, double max_station, const wet_fn_t &wet )
{
    double &portal = low_end ? span.low : span.high;
    const double step_delta = low_end ? -6.0 : 6.0;
    if( bridge_crowds_major( world, span, cross_juncs, portal, low_end ) ) {
        double cand = portal;
        for( int step = 0; step < 16; ++step ) {
            cand += step_delta;
            if( low_end ? ( cand < min_station ) : ( cand > max_station ) ) {
                break;
            }
            const double span_len = low_end ? ( span.high - cand ) : ( cand - span.low );
            if( !wet( span.at( cand ), span.east, span.south, half_width, true ) &&
                bridge_portal_clear( span, cross_juncs, half_width, cand, low_end, false, wet ) &&
                !bridge_crowds_major( world, span, cross_juncs, cand, low_end ) &&
                ( mapped || span_len <= 40 * road_span ) ) {
                portal = cand;
                break;
            }
        }
    }
    const double setback_cand = portal + ( low_end ? -12.0 : 12.0 );
    if( ( low_end ? ( setback_cand >= min_station ) : ( setback_cand <= max_station ) ) &&
        bridge_portal_clear( span, cross_juncs, half_width, setback_cand, low_end, true, wet ) &&
        !wet( span.at( setback_cand ), span.east, span.south, half_width, true ) ) {
        const double mr = bridge_min_safe_run( world, span, setback_cand );
        const bool ok = std::none_of( cross_juncs.begin(), cross_juncs.end(),
        [&]( const bridge_cross_junction & cj ) {
            const double cur_gap = low_end ? ( portal - cj.hi ) : ( cj.lo - portal );
            const double next_gap = low_end ? ( setback_cand - cj.hi ) : ( cj.lo - setback_cand );
            return cur_gap >= mr && next_gap < mr;
        } );
        if( ok ) {
            portal = setback_cand;
        }
    }
}

void compute_bridge_approach( const ccb::sim::WorldRuntime *const world, wide_bridge_span &span,
                              const std::vector<bridge_cross_junction> &cross_juncs, bool low_end )
{
    double &approach = low_end ? span.low_approach : span.high_approach;
    double &end_height = low_end ? span.low_height : span.high_height;
    const double portal = low_end ? span.low : span.high;
    const double sign = low_end ? -1.0 : 1.0;
    for( int pass = 0; pass < 3; ++pass ) {
        end_height = surface_elevation( world, point_abs_ms( span.at( portal + sign * approach ) ) );
        approach = std::max( approach, 1.5 * std::abs( span.deck_height - end_height ) / 0.08 );
    }
    const double mr = bridge_min_safe_run( world, span, portal );
    for( const bridge_cross_junction &cj : cross_juncs ) {
        if( low_end ? ( cj.hi <= portal ) : ( cj.lo >= portal ) ) {
            const double gap = low_end ? ( portal - cj.hi ) : ( cj.lo - portal );
            if( ( !cj.local && gap >= 8.0 ) || ( cj.local && gap >= mr ) ) {
                approach = std::min( approach, gap );
            }
        }
    }
}

void add_unique_bridge_span( std::vector<wide_bridge_span> &result, wide_bridge_span &&span )
{
    if( std::none_of( result.begin(), result.end(), [&]( const wide_bridge_span & other ) {
    return std::abs( other.low - span.low ) < 1.0 &&
               std::abs( other.high - span.high ) < 1.0 &&
               std::abs( other.across_low - span.across_low ) < 1.0 &&
               std::abs( other.east - span.east ) < 0.001 &&
               std::abs( other.south - span.south ) < 0.001;
    } ) ) {
        result.push_back( std::move( span ) );
    }
}

[[maybe_unused]] static bool bridge_span_overlaps_window( const wide_bridge_span &span, point ms_min, point ms_max )
{
    const double ext_lo = span.low - ( span.has_low_ramp ? span.low_approach : 0.0 );
    const double ext_hi = span.high + ( span.has_high_ramp ? span.high_approach : 0.0 );
    double min_x = std::numeric_limits<double>::max();
    double max_x = std::numeric_limits<double>::lowest();
    double min_y = std::numeric_limits<double>::max();
    double max_y = std::numeric_limits<double>::lowest();
    for( const double al : {
             ext_lo, ext_hi
         } ) {
        for( const double ac : {
                 span.across_low, span.across_high
             } ) {
            const double x = span.east * al - span.south * ac;
            const double y = span.south * al + span.east * ac;
            min_x = std::min( min_x, x );
            max_x = std::max( max_x, x );
            min_y = std::min( min_y, y );
            max_y = std::max( max_y, y );
        }
    }
    return max_x >= ms_min.x - road_span && min_x <= ms_max.x + road_span &&
           max_y >= ms_min.y - road_span && min_y <= ms_max.y + road_span;
}

bool has_collinear_atlas_neighbor( const transport_atlas &atlas, std::size_t seg_id,
                                   point vertex, double out_east, double out_south, unsigned lanes )
{
    const auto it = atlas.endpoint_segments.find( vertex );
    if( it == atlas.endpoint_segments.end() ) {
        return false;
    }
    for( std::size_t other_id : it->second ) {
        if( other_id == seg_id || atlas.segments[other_id].lanes != lanes ) {
            continue;
        }
        const road_segment &other = atlas.segments[other_id];
        const point far_end = other.begin == vertex ? other.end : other.begin;
        const point delta = far_end - vertex;
        const double len = std::hypot( delta.x, delta.y );
        if( len >= 1.0 && ( delta.x * out_east + delta.y * out_south ) / len > 0.995 ) {
            return true;
        }
    }
    return false;
}

analyzed_segment analyze_water_segment( const transport_atlas &atlas, std::size_t seg_id,
                                        const wet_fn_t &global_wet )
{
    analyzed_segment res;
    res.os = make_oriented_mapped_segment( seg_id, atlas.segments[seg_id] );
    if( res.os.stroke.length < 1.0 ) {
        return res;
    }
    res.samples.push_back( res.os.p_lo );
    for( std::int64_t offset = 6; static_cast<double>( offset ) < res.os.stroke.length; offset += 6 ) {
        const double t = static_cast<double>( offset );
        res.samples.push_back( res.os.p_lo + point( std::lround( t * res.os.dir_east ),
                               std::lround( t * res.os.dir_south ) ) );
    }
    res.samples.push_back( res.os.p_hi );
    for( std::size_t i = 0; i < res.samples.size(); ) {
        if( !global_wet( res.samples[i], res.os.dir_east, res.os.dir_south, res.os.half_width, false ) ) {
            ++i;
            continue;
        }
        const std::size_t first = i;
        while( i < res.samples.size() &&
               global_wet( res.samples[i], res.os.dir_east, res.os.dir_south, res.os.half_width, false ) ) {
            ++i;
        }
        res.wet_intervals.emplace_back( first, i );
    }
    if( !res.wet_intervals.empty() ) {
        res.wet_begin = res.wet_intervals.front().first == 0;
        res.wet_end = res.wet_intervals.back().second == res.samples.size();
        res.shore_near_begin = res.wet_intervals.front().first <= 4 &&
                               global_wet( res.os.p_lo, res.os.dir_east, res.os.dir_south,
                                           res.os.half_width, true );
        res.shore_near_end = ( res.samples.size() - res.wet_intervals.back().second ) <= 4 &&
                             global_wet( res.os.p_hi, res.os.dir_east, res.os.dir_south,
                                         res.os.half_width, true );
    }
    return res;
}

} // namespace north_america::transport_detail
