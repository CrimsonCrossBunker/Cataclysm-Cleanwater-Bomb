#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <set>
#include <tuple>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "sim/world/world_runtime.h"

namespace north_america
{
namespace transport_detail
{
namespace
{
bool tile_intersects_rotated_box( point box_min, double east, double south,
                                  double st_lo, double st_hi, double ac_lo, double ac_hi )
{
    if( st_hi < st_lo || ac_hi < ac_lo ) {
        return false;
    }
    constexpr double half_tile = 0.5 * ( road_span - 1 );
    const double cx = box_min.x + half_tile;
    const double cy = box_min.y + half_tile;
    const double u0 = cx * east + cy * south;
    const double v0 = cy * east - cx * south;
    const double uc = 0.5 * ( st_lo + st_hi );
    const double hu = 0.5 * ( st_hi - st_lo );
    const double vc = 0.5 * ( ac_lo + ac_hi );
    const double hv = 0.5 * ( ac_hi - ac_lo );
    const double du = uc - u0;
    const double dv = vc - v0;
    const double dx = east * du - south * dv;
    const double dy = south * du + east * dv;
    const double ae = std::abs( east );
    const double as = std::abs( south );
    return std::abs( dx ) <= half_tile + ae * hu + as * hv &&
           std::abs( dy ) <= half_tile + as * hu + ae * hv &&
           std::abs( du ) <= hu + half_tile * ( ae + as ) &&
           std::abs( dv ) <= hv + half_tile * ( ae + as );
}

bool intersects_approach_building_setback( const wide_bridge_span &span, point box_min )
{
    // Reserve one lot beside the ramp, including its graded shoulder.
    const double left = span.across_low - road_span;
    const double right = span.across_high + road_span;
    return ( span.has_low_ramp && tile_intersects_rotated_box( box_min, span.east, span.south,
             span.low - span.low_approach, span.low + 2.0, left, right ) ) ||
           ( span.has_high_ramp && tile_intersects_rotated_box( box_min, span.east, span.south,
                   span.high - 2.0, span.high + span.high_approach, left, right ) );
}

bool has_steep_approach( const ccb::sim::WorldRuntime *const world, const wide_bridge_span &span,
                         double min_station, double max_station )
{
    const double mid_st = 0.5 * ( min_station + max_station );
    const double ext_lo = span.low - ( span.has_low_ramp ? span.low_approach : 0.0 );
    const double ext_hi = span.high + ( span.has_high_ramp ? span.high_approach : 0.0 );
    for( const double s_probe : {
             std::clamp( mid_st - 6.0, min_station, max_station ),
             mid_st,
             std::clamp( mid_st + 6.0, min_station, max_station )
         } ) {
        if( s_probe < ext_lo || s_probe > ext_hi ) {
            continue;
        }
        if( s_probe >= span.low - 2.0 && s_probe <= span.high + 2.0 ) {
            return true;
        }
        if( elevation_active( world ) ) {
            const point sp = span.at( s_probe );
            const double g = surface_elevation( world, point_abs_ms( sp ) );
            if( std::abs( span.height_at( world, sp, g ) - g ) > 0.40 ) {
                return true;
            }
        }
    }
    return false;
}

std::array<double, 4> span_corner_bounds( const wide_bridge_span &span, point box_min )
{
    const std::array<point, 4> corners{
        box_min,
        box_min + point( road_span - 1, 0 ),
        box_min + point( 0, road_span - 1 ),
        box_min + point( road_span - 1, road_span - 1 )
    };
    double min_st = std::numeric_limits<double>::max();
    double max_st = std::numeric_limits<double>::lowest();
    double min_ac = std::numeric_limits<double>::max();
    double max_ac = std::numeric_limits<double>::lowest();
    for( const point &c : corners ) {
        min_st = std::min( min_st, span.station( c ) );
        max_st = std::max( max_st, span.station( c ) );
        min_ac = std::min( min_ac, span.across( c ) );
        max_ac = std::max( max_ac, span.across( c ) );
    }
    return { min_st, max_st, min_ac, max_ac };
}

struct span_tile_bounds {
    int x0 = 0;
    int y0 = 0;
    int x1 = -1;
    int y1 = -1;
};

span_tile_bounds compute_span_tile_bounds( const wide_bridge_span &span )
{
    const double low_ext = span.has_low_ramp ? span.low_approach : 0.0;
    const double high_ext = span.has_high_ramp ? span.high_approach : 0.0;
    const double u_lo = span.low - low_ext - road_span;
    const double u_hi = span.high + high_ext + road_span;
    const double v_lo = span.across_low - road_span;
    const double v_hi = span.across_high + road_span;
    const double uc = 0.5 * ( u_lo + u_hi );
    const double hu = 0.5 * ( u_hi - u_lo );
    const double vc = 0.5 * ( v_lo + v_hi );
    const double hv = 0.5 * ( v_hi - v_lo );
    const double ae = std::abs( span.east );
    const double as = std::abs( span.south );
    const double cx = uc * span.east - vc * span.south;
    const double cy = uc * span.south + vc * span.east;
    const double hx = hu * ae + hv * as + road_span;
    const double hy = hu * as + hv * ae + road_span;
    const point lo = divide_xy_round_to_minus_infinity(
                         point( static_cast<int>( std::floor( cx - hx ) ),
                                static_cast<int>( std::floor( cy - hy ) ) ), road_span );
    const point hi = divide_xy_round_to_minus_infinity(
                         point( static_cast<int>( std::ceil( cx + hx ) ),
                                static_cast<int>( std::ceil( cy + hy ) ) ), road_span );
    return span_tile_bounds{ lo.x, lo.y, hi.x, hi.y };
}

void mark_blocked_spans_in_bucket( const ccb::sim::WorldRuntime *const world,
                                   const std::vector<wide_bridge_span> &spans,
                                   point origin_raw, int width, int x0, int y0, int x1, int y1,
                                   std::vector<unsigned char> &result )
{
    for( const wide_bridge_span &span : spans ) {
        if( span.overpass || span.high < span.low ) {
            continue;
        }
        const span_tile_bounds b = compute_span_tile_bounds( span );
        const int tx0 = std::max( origin_raw.x + x0, b.x0 );
        const int tx1 = std::min( origin_raw.x + x1 - 1, b.x1 );
        const int ty0 = std::max( origin_raw.y + y0, b.y0 );
        const int ty1 = std::min( origin_raw.y + y1 - 1, b.y1 );
        if( tx0 > tx1 || ty0 > ty1 ) {
            continue;
        }
        const double ext_lo = span.low - ( span.has_low_ramp ? span.low_approach : 0.0 );
        const double ext_hi = span.high + ( span.has_high_ramp ? span.high_approach : 0.0 );
        for( int ty = ty0; ty <= ty1; ++ty ) {
            const int y = ty - origin_raw.y;
            for( int tx = tx0; tx <= tx1; ++tx ) {
                const int x = tx - origin_raw.x;
                const std::size_t idx = static_cast<std::size_t>( y ) * width + x;
                if( result[idx] != 0 ) {
                    continue;
                }
                const point box_min = project_to<coords::ms>( point_abs_omt( tx, ty ) ).raw();
                const auto bounds = span_corner_bounds( span, box_min );
                const bool overlaps_deck_or_ramp =
                    bounds[1] > ext_lo && bounds[0] < ext_hi &&
                    bounds[3] > span.across_low && bounds[2] < span.across_high;
                if( overlaps_deck_or_ramp ||
                    intersects_approach_building_setback( span, box_min ) ) {
                    result[idx] = 1;
                }
            }
        }
    }
    ( void )world;
}

wide_bridge_cell eval_bridge_footprint_cell( const ccb::sim::WorldRuntime *const world,
        point_abs_omt tile, bool mapped, bool arterials, bool has_road,
        const road_cell *net_cell, const bridge_span_owner &spans,
        const std::vector<span_tile_bounds> &span_bounds,
        bool grounded_highway )
{
    wide_bridge_cell cell{};
    const point box_min = project_to<coords::ms>( tile ).raw();
    const point center = ( project_to<coords::ms>( tile ) + point( SEEX, SEEY ) ).raw();
    int best_score = -1;
    std::vector<const wide_bridge_span *> diag_spans;
    ( void )arterials;
    for( std::size_t si = 0; si < spans->size(); ++si ) {
        const wide_bridge_span &span = ( *spans )[si];
        const span_tile_bounds &sb = span_bounds[si];
        if( span.high < span.low ||
            tile.x() < sb.x0 || tile.x() > sb.x1 ||
            tile.y() < sb.y0 || tile.y() > sb.y1 ) {
            continue;
        }
        const auto bounds = span_corner_bounds( span, box_min );
        const double min_station = bounds[0];
        const double max_station = bounds[1];
        const double min_across = bounds[2];
        const double max_across = bounds[3];
        if( !span.overpass && std::abs( span.east ) > 0.05 &&
            std::abs( span.south ) > 0.05 && span.contains( center, road_span ) ) {
            diag_spans.push_back( &span );
        }
        const bool span_underpass = max_station >= span.low + 2.0 && min_station <= span.high - 2.0 &&
                                    max_across >= span.across_low - road_span &&
                                    min_across <= span.across_high + road_span &&
                                    span.ramp_distance( center ) >= 4.0;
        if( span_underpass && !grounded_highway ) {
            cell.elevated_underpass = true;
        }
        const bool road_overpass = span.overpass && !span.follow_terrain &&
                                   std::any_of( span.connections.begin(), span.connections.end(),
        []( const wide_route & r ) {
            return !r.controlled_access && !r.ramp && !r.auxiliary;
        } );
        if( road_overpass ) {
            const double low_ext = span.has_low_ramp ? span.low_approach : 0.0;
            const double high_ext = span.has_high_ramp ? span.high_approach : 0.0;
            if( tile_intersects_rotated_box(
                    box_min, span.east, span.south,
                    span.low - low_ext - SEEX, span.high + high_ext + SEEX,
                    span.across_low - SEEX, span.across_high + SEEX ) ) {
                if( std::abs( span.south ) > 0.35 ) {
                    cell.overpass_ns = true;
                }
                if( std::abs( span.east ) > 0.35 ) {
                    cell.overpass_ew = true;
                }
            }
        }
        if( !span.overpass && !span_underpass &&
            max_across >= span.across_low - 1.0 && min_across <= span.across_high + 1.0 &&
            has_steep_approach( world, span, min_station, max_station ) ) {
            if( std::abs( span.south ) > std::abs( span.east ) ) {
                cell.block_local_ew = true;
            } else {
                cell.block_local_ns = true;
            }
        }
        if( !span.overpass && tile_intersects_rotated_box(
                box_min, span.east, span.south, span.low - SEEX, span.high + SEEX,
                span.across_low - road_span, span.across_high + road_span ) ) {
            cell.covered_by_span = true;
        }
        const double ac_inset = std::max( 0.0, std::min<double>( highway_shoulder,
                                          0.5 * ( span.across_high - span.across_low ) - 1.0 ) );
        const double paved_lo = span.across_low + ac_inset;
        const double paved_hi = span.across_high - ac_inset;
        const bool deck_touches = tile_intersects_rotated_box(
                                      box_min, span.east, span.south, span.low - 1.0, span.high + 1.0,
                                      paved_lo, paved_hi );
        if( !deck_touches || ( span.overpass && !has_road &&
                               !( max_across >= span.across_low && min_across <= span.across_high ) ) ) {
            continue;
        }
        const bool portal_low = span.has_low_ramp && tile_intersects_rotated_box(
                                    box_min, span.east, span.south, span.low - 1.0, span.low + 3.0,
                                    paved_lo, paved_hi );
        const bool portal_high = span.has_high_ramp && tile_intersects_rotated_box(
                                     box_min, span.east, span.south, span.high - 3.0, span.high + 1.0,
                                     paved_lo, paved_hi );
        const bool approach = portal_low || portal_high;
        const int score = ( !approach ? 4 : 2 ) + ( span.overpass ? 1 : 0 );
        if( score > best_score ) {
            best_score = score;
            cell.present = true;
            cell.approach = approach;
            cell.vertical = std::abs( span.south ) > std::abs( span.east );
            cell.lower_end = span.station( center ) < ( span.low + span.high ) / 2;
        }
    }
    if( mapped && !cell.present && !diag_spans.empty() && net_cell != nullptr &&
        net_cell->mapped_narrow_connections != 0 ) {
        std::size_t elbow_links = 0;
        masked_diagonal_bridge_links( tile, net_cell->mapped_narrow_connections, *net_cell,
                                      diag_spans, &elbow_links );
        cell.masked_diagonal_links = elbow_links;
    }
    return cell;
}
} // namespace

std::vector<wide_route> highway_connection_routes( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, int width, int height, bool city_streets )
{
    std::vector<wide_route> result;
    const point first = divide_xy_round_to_minus_infinity( origin.raw() - point( 86, 86 ), 64 ) * 64;
    const point last = divide_xy_round_to_minus_infinity(
                           origin.raw() + point( width + 85, height + 85 ), 64 ) * 64;
    if( !has_any_road( first - point( 24, 24 ), last + point( 87, 87 ), 4 ) ) {
        return result;
    }
    std::set<std::tuple<point, point, int, bool, bool>> seen;
    const point low = origin.raw() * road_span - point( 12, 12 );
    const point high = ( origin.raw() + point( width, height ) ) * road_span + point( 12, 12 );
    for( int y = first.y; y <= last.y; y += 64 ) {
        for( int x = first.x; x <= last.x; x += 64 ) {
            if( !has_any_road( point( x - 24, y - 24 ), point( x + 87, y + 87 ), 4 ) ) {
                continue;
            }
            const bridge_span_owner plans = highway_plans_at( world, point_abs_omt( x, y ), city_streets );
            for( const wide_bridge_span &span : *plans ) {
                for( const wide_route &route : span.connections ) {
                    if( std::max( route.begin.x, route.end.x ) >= low.x &&
                        std::min( route.begin.x, route.end.x ) <= high.x &&
                        std::max( route.begin.y, route.end.y ) >= low.y &&
                        std::min( route.begin.y, route.end.y ) <= high.y &&
                        seen.emplace( route.begin, route.end, route.half_width,
                                      route.ramp, route.auxiliary ).second ) {
                        result.push_back( route );
                    }
                }
            }
        }
    }
    return result;
}

std::size_t masked_diagonal_bridge_links( point_abs_omt tile, std::size_t links,
        const road_cell &cell, const std::vector<const wide_bridge_span *> &spans,
        std::size_t *elbow_only )
{
    if( elbow_only != nullptr ) {
        *elbow_only = 0;
    }
    const std::size_t narrow = links & cell.mapped_narrow_connections;
    if( narrow == 0 || spans.empty() ) {
        return links;
    }
    const point center = tile.raw() * road_span + point( SEEX, SEEY );
    std::size_t masked = links;
    for( const om_direction::type dir : om_direction::all ) {
        if( !om_lines::has_segment( narrow, dir ) ) {
            continue;
        }
        const point_abs_omt neighbor_tile = tile + om_direction::displace( dir );
        const point nbr_center = neighbor_tile.raw() * road_span + point( SEEX, SEEY );
        const point midpoint = ( center + nbr_center ) / 2;
        for( const wide_bridge_span *span : spans ) {
            if( span->overpass || std::abs( span->east ) <= 0.05 ||
                std::abs( span->south ) <= 0.05 ||
                !span->contains( center, road_span ) || !span->contains( nbr_center, road_span ) ) {
                continue;
            }
            if( span->contains( midpoint, 4.0 ) ||
                ( span->contains( center, 2.0 ) && span->contains( nbr_center, 2.0 ) ) ) {
                masked &= ~om_lines::set_segment( 0, dir );
                break;
            }
            const bool tile_in = span->contains( center, 2.0 );
            const bool nbr_in = span->contains( nbr_center, 2.0 );
            if( tile_in == nbr_in ) {
                continue;
            }
            const double ext_low = span->has_low_ramp ? span->low_approach : 0.0;
            const double ext_high = span->has_high_ramp ? span->high_approach : 0.0;
            const double mid_st = span->station( midpoint );
            if( mid_st < span->low - ext_low + road_span * 0.5 ||
                mid_st > span->high + ext_high - road_span * 0.5 ) {
                continue;
            }
            const point_abs_omt outer_omt = tile_in ? neighbor_tile : tile;
            const point_abs_omt inner_omt = tile_in ? tile : neighbor_tile;
            const om_direction::type to_inner = tile_in ? om_direction::opposite( dir ) : dir;
            const std::size_t outer_narrow =
                ( outer_omt == tile ? cell :
                  road_network( nullptr, outer_omt, 1, 1 ).front() ).mapped_narrow_connections;
            if( !om_lines::has_segment( outer_narrow, to_inner ) ||
                om_lines::has_segment( outer_narrow, om_direction::opposite( to_inner ) ) ) {
                continue;
            }
            const auto partner_in_span = [&]( om_direction::type perp_dir ) {
                if( !om_lines::has_segment( outer_narrow, perp_dir ) ) {
                    return false;
                }
                const point partner = ( outer_omt + om_direction::displace( perp_dir ) ).raw() * road_span +
                                      point( SEEX, SEEY );
                return ( outer_omt + om_direction::displace( perp_dir ) ) != inner_omt &&
                       span->contains( partner, 2.0 );
            };
            if( partner_in_span( om_direction::turn_left( to_inner ) ) ||
                partner_in_span( om_direction::turn_right( to_inner ) ) ) {
                const std::size_t bit = om_lines::set_segment( 0, dir );
                masked &= ~bit;
                if( elbow_only != nullptr && !tile_in ) {
                    *elbow_only |= bit;
                }
                break;
            }
        }
    }
    return masked;
}
} // namespace transport_detail

std::vector<highway_service_site> highway_services( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, int width, int height, bool city_streets )
{
    std::vector<highway_service_site> result;
    std::set<point_abs_omt> seen;
    const point first = divide_xy_round_to_minus_infinity( origin.raw() - point( 16, 16 ), 64 ) * 64;
    const point last = divide_xy_round_to_minus_infinity( origin.raw() + point( width + 15,
                       height + 15 ), 64 ) * 64;
    for( int y = first.y; y <= last.y; y += 64 ) {
        for( int x = first.x; x <= last.x; x += 64 ) {
            const transport_detail::bridge_span_owner plans =
                transport_detail::highway_plans_at( world, point_abs_omt( x, y ), city_streets );
            for( const transport_detail::wide_bridge_span &span : *plans ) {
                for( const highway_service_site &site : span.service_sites ) {
                    const point offset = site.position.raw() - origin.raw();
                    if( offset.x >= 0 && offset.y >= 0 && offset.x < width && offset.y < height &&
                        seen.insert( site.position ).second ) {
                        result.push_back( site );
                    }
                }
            }
        }
    }
    return result;
}

std::vector<highway_ramp_outlet> highway_ramp_outlets( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, int width, int height, bool city_streets )
{
    std::vector<highway_ramp_outlet> result;
    std::set<point_abs_omt> seen;
    const point first = divide_xy_round_to_minus_infinity( origin.raw() - point( 16, 16 ), 64 ) * 64;
    const point last = divide_xy_round_to_minus_infinity( origin.raw() + point( width + 15,
                       height + 15 ), 64 ) * 64;
    for( int y = first.y; y <= last.y; y += 64 ) {
        for( int x = first.x; x <= last.x; x += 64 ) {
            const transport_detail::bridge_span_owner plans =
                transport_detail::highway_plans_at( world, point_abs_omt( x, y ), city_streets );
            for( const transport_detail::wide_bridge_span &span : *plans ) {
                for( const highway_ramp_outlet &outlet : span.ramp_outlets ) {
                    const point offset = outlet.tile.raw() - origin.raw();
                    if( offset.x >= 0 && offset.y >= 0 && offset.x < width && offset.y < height &&
                        seen.insert( outlet.tile ).second ) {
                        result.push_back( outlet );
                    }
                }
            }
        }
    }
    return result;
}

namespace transport_detail
{
namespace
{
void apply_bridge_bucket_span( const ccb::sim::WorldRuntime *const world,
                               point origin_raw, int width, int height,
                               int x0, int y0, int x1, int y1,
                               bool mapped, bool arterials,
                               const std::vector<unsigned char> &roads,
                               const std::vector<road_cell> &network,
                               const std::vector<unsigned char> &grounded_mask,
                               const bridge_span_owner &spans,
                               const std::vector<span_tile_bounds> &span_bounds,
                               const wide_bridge_span &span,
                               const span_tile_bounds &b,
                               std::vector<wide_bridge_cell> &result )
{
    if( span.high < span.low ) {
        return;
    }
    const int ty0 = std::max( origin_raw.y + y0, b.y0 );
    const int ty1 = std::min( origin_raw.y + y1 - 1, b.y1 );
    const int tx0 = std::max( origin_raw.x + x0, b.x0 );
    const int tx1 = std::min( origin_raw.x + x1 - 1, b.x1 );
    if( ty0 > ty1 || tx0 > tx1 || width <= 0 || height <= 0 ) {
        return;
    }
    for( int ty = ty0; ty <= ty1; ++ty ) {
        const int y = ty - origin_raw.y;
        for( int tx = tx0; tx <= tx1; ++tx ) {
            const int x = tx - origin_raw.x;
            const std::size_t idx = static_cast<std::size_t>( y ) * width + x;
            const wide_bridge_cell &cur = result[idx];
            if( cur.present || cur.elevated_underpass || cur.overpass_ns || cur.overpass_ew ||
                cur.block_local_ns || cur.block_local_ew || cur.covered_by_span ||
                cur.masked_diagonal_links != 0 ) {
                continue;
            }
            const road_cell *net_cell = mapped ? &network[idx] : nullptr;
            const bool grounded = !grounded_mask.empty() ? grounded_mask[idx] != 0 :
                                  grounded_controlled_highway_at( world, point_abs_omt( tx, ty ) );
            result[idx] = eval_bridge_footprint_cell(
                              world, point_abs_omt( tx, ty ), mapped, arterials,
                              roads[idx] != 0, net_cell, spans, span_bounds, grounded );
        }
    }
}
} // namespace
} // namespace transport_detail

std::vector<wide_bridge_cell> wide_bridge_footprint( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, int width, int height, bool mapped, bool arterials,
        const std::vector<unsigned char> &roads )
{
    std::vector<wide_bridge_cell> result( static_cast<std::size_t>( width ) * height );
    if( width <= 0 || height <= 0 ) {
        return result;
    }
    constexpr int side = 64;
    const point first = origin.raw();
    const point last = first + point( width - 1, height - 1 );
    const point c_min = divide_xy_round_to_minus_infinity( first, side ) * side;
    const point c_max = divide_xy_round_to_minus_infinity( last, side ) * side;
    struct active_bucket {
        int cx = 0;
        int cy = 0;
        transport_detail::bridge_span_owner spans;
    };
    std::vector<active_bucket> active_buckets;
    for( int cy = c_min.y; cy <= c_max.y; cy += side ) {
        for( int cx = c_min.x; cx <= c_max.x; cx += side ) {
            const transport_detail::bridge_span_owner spans =
                transport_detail::wide_bridge_spans_at(
                    world, point_abs_omt( cx, cy ), mapped, arterials );
            if( !spans->empty() ) {
                active_buckets.push_back( { cx, cy, spans } );
            }
        }
    }
    if( active_buckets.empty() ) {
        return result;
    }
    const auto network = mapped ? road_network( world, origin, width, height, arterials ) :
                         std::vector<road_cell> {};
    std::vector<unsigned char> grounded_mask;
    if( world != nullptr ) {
        transport_detail::fill_grounded_controlled_highway_rect(
            world, origin, width, height, grounded_mask );
    }
    for( const active_bucket &bucket : active_buckets ) {
        const int y0 = std::max( 0, bucket.cy - first.y );
        const int y1 = std::min( height, bucket.cy + side - first.y );
        const int x0 = std::max( 0, bucket.cx - first.x );
        const int x1 = std::min( width, bucket.cx + side - first.x );
        std::vector<transport_detail::span_tile_bounds> span_bounds;
        span_bounds.reserve( bucket.spans->size() );
        for( const transport_detail::wide_bridge_span &span : *bucket.spans ) {
            span_bounds.push_back( transport_detail::compute_span_tile_bounds( span ) );
        }
        for( std::size_t si = 0; si < bucket.spans->size(); ++si ) {
            transport_detail::apply_bridge_bucket_span(
                world, first, width, height, x0, y0, x1, y1, mapped, arterials,
                roads, network, grounded_mask, bucket.spans, span_bounds,
                ( *bucket.spans )[si], span_bounds[si], result );
        }
    }
    return result;
}

std::vector<unsigned char> building_blocked_road_footprint(
    const ccb::sim::WorldRuntime *const world, point_abs_omt origin, int width, int height,
    bool mapped, bool arterials )
{
    std::vector<unsigned char> result = mapped ?
                                        wide_highway_footprint( world, origin, width, height, true, false ) :
                                        std::vector<unsigned char>( width * height, 0 );
    const std::vector<unsigned char> controlled_raw =
        transport_detail::highway_footprint_rect_raw( world, origin, width, height, true, arterials );
    for( std::size_t i = 0; i < result.size(); ++i ) {
        if( ( controlled_raw[i] & 0x80U ) != 0 ) {
            result[i] = std::max( result[i], static_cast<unsigned char>( controlled_raw[i] & 0x7FU ) );
        }
    }
    if( width <= 0 || height <= 0 ) {
        return result;
    }
    constexpr int side = 64;
    const point first = origin.raw();
    const point last = first + point( width - 1, height - 1 );
    const point c_min = divide_xy_round_to_minus_infinity( first, side ) * side;
    const point c_max = divide_xy_round_to_minus_infinity( last, side ) * side;
    for( int cy = c_min.y; cy <= c_max.y; cy += side ) {
        for( int cx = c_min.x; cx <= c_max.x; cx += side ) {
            const transport_detail::bridge_span_owner spans =
                transport_detail::wide_bridge_spans_at(
                    world, point_abs_omt( cx, cy ), mapped, arterials );
            if( spans->empty() ) {
                continue;
            }
            const int y0 = std::max( 0, cy - first.y );
            const int y1 = std::min( height, cy + side - first.y );
            const int x0 = std::max( 0, cx - first.x );
            const int x1 = std::min( width, cx + side - first.x );
            transport_detail::mark_blocked_spans_in_bucket(
                world, *spans, first, width, x0, y0, x1, y1, result );
        }
    }
    return result;
}

bool building_blocked_road_at( const ccb::sim::WorldRuntime *const world, point_abs_omt tile,
                               bool mapped, bool city_streets )
{
    constexpr int side = 64;
    const point bucket = divide_xy_round_to_minus_infinity( tile.raw(), side ) * side;
    const int flags = ( mapped ? 1 : 0 ) | ( city_streets ? 2 : 0 ) |
                      ( elevation_active( world ) ? 4 : 0 );
    const tripoint key( bucket, flags );
    transport_detail::TransportWorldCache *const cache_owner =
        transport_detail::get_transport_cache( world );
    std::shared_ptr<const std::vector<unsigned char>> cells;
    if( cache_owner != nullptr ) {
        cells = cache_owner->get_locked( cache_owner->building_blocked, key,
                                         std::shared_ptr<const std::vector<unsigned char>> {} );
    }
    if( !cells ) {
        cells = std::make_shared<const std::vector<unsigned char>>(
                    building_blocked_road_footprint( world, point_abs_omt( bucket ), side, side,
                            mapped, city_streets ) );
        if( cache_owner != nullptr ) {
            cache_owner->insert_locked( cache_owner->building_blocked, 512, key, cells );
        }
    }
    const point local = tile.raw() - bucket;
    return ( *cells )[local.y * side + local.x] != 0;
}

} // namespace north_america
