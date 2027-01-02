#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "sim/world/world_runtime.h"

namespace north_america::transport_detail
{
namespace
{
// Exit, perimeter, and service-plaza selection live in north_america_transport_overpass_exits.cpp.
// search_graded_ramp_path and rural_ramp_road live in north_america_transport_overpass_paths.cpp.

void recompute_overpass_approaches( const ccb::sim::WorldRuntime *const world,
                                    wide_bridge_span &target )
{
    constexpr double overpass_grade = 0.055;
    target.low_approach = std::max( target.low_approach, 5.0 / overpass_grade );
    target.high_approach = std::max( target.high_approach, 5.0 / overpass_grade );
    for( int pass = 0; pass < 3; ++pass ) {
        target.low_height = surface_elevation( world,
                                               point_abs_ms( target.at( target.low - target.low_approach ) ) );
        target.high_height = surface_elevation( world,
                                                point_abs_ms( target.at( target.high + target.high_approach ) ) );
        target.low_approach = std::max( target.low_approach,
                                        ( target.deck_at( world, target.low ) - target.low_height ) / overpass_grade );
        target.high_approach = std::max( target.high_approach,
                                         ( target.deck_at( world, target.high ) - target.high_height ) / overpass_grade );
    }
    target.low_height = surface_elevation( world,
                                           point_abs_ms( target.at( target.low - target.low_approach ) ) );
    target.high_height = surface_elevation( world,
                                            point_abs_ms( target.at( target.high + target.high_approach ) ) );
}

void attach_local_crossing_roads( const wide_route &route_j, const highway_stroke &upper,
                                  const highway_stroke &lower, point center, int local_sides,
                                  const std::map<point, synthetic_exit_plan> &synthetic_exits,
                                  const std::function<bool( point )> &dry,
                                  const wide_route &route_i, const highway_stroke &a,
                                  wide_bridge_span &span )
{
    if( route_j.controlled_access ) {
        return;
    }
    ( void )lower;
    ( void )route_i;
    const auto syn_it = synthetic_exits.find( center );
    if( syn_it == synthetic_exits.end() ) {
        const double low_end = ( ( local_sides & 1 ) != 0 ) ?
                               span.low - span.low_approach - 2 * road_span : span.low;
        const double high_end = ( ( local_sides & 2 ) != 0 ) ?
                                span.high + span.high_approach + 2 * road_span : span.high;
        span.connections.push_back( { span.at( low_end ), span.at( high_end ),
                                      route_j.lanes, false, upper.half_width } );
        return;
    }
    const int cs = syn_it->second.city_side;
    const double half_span_l = ( span.high - span.low ) * 0.5;
    const double city_dist = half_span_l + ( cs < 0 ? span.low_approach : span.high_approach ) + 34.0;
    const double opp_dist = half_span_l + ( cs < 0 ? span.high_approach : span.low_approach ) + 34.0;
    const double mid_s = ( span.low + span.high ) * 0.5;
    const point city_local = span.at( mid_s + cs * city_dist );
    const point opp_local = span.at( mid_s - cs * opp_dist );
    span.connections.push_back( { opp_local, city_local, route_j.lanes, false, upper.half_width } );
    const point target_pt = syn_it->second.target_road;
    const point elbow_a( target_pt.x, city_local.y );
    const point elbow_b( city_local.x, target_pt.y );
    const auto seg_clear = [&]( point p0, point p1 ) {
        const double dist = std::hypot( p1.x - p0.x, p1.y - p0.y );
        const int steps = std::max( 4, static_cast<int>( std::ceil( dist / road_span ) ) );
        for( int s = 1; s <= steps; ++s ) {
            const double frac = static_cast<double>( s ) / steps;
            const point sp( std::lround( p0.x + frac * ( p1.x - p0.x ) ),
                            std::lround( p0.y + frac * ( p1.y - p0.y ) ) );
            if( !dry( sp ) ||
                highway_distance( a, sp.x - route_i.begin.x, sp.y - route_i.begin.y ) <
                a.half_width + highway_shoulder + 12.0 ) {
                return false;
            }
        }
        return true;
    };
    const bool diff = std::abs( city_local.x - target_pt.x ) > 12 &&
                      std::abs( city_local.y - target_pt.y ) > 12;
    const bool orth_ok_a = diff && seg_clear( city_local, elbow_a ) && seg_clear( elbow_a, target_pt );
    const bool orth_ok_b = diff && seg_clear( city_local, elbow_b ) && seg_clear( elbow_b, target_pt );
    if( orth_ok_a || orth_ok_b ) {
        const point elbow = ( !orth_ok_b || ( orth_ok_a &&
                                              std::hypot( elbow_a.x - center.x, elbow_a.y - center.y ) >=
                                              std::hypot( elbow_b.x - center.x, elbow_b.y - center.y ) ) ) ?
                            elbow_a : elbow_b;
        span.connections.push_back( { city_local, elbow, 2, false, upper.half_width } );
        span.connections.push_back( { elbow, target_pt, 2, false, upper.half_width } );
    } else {
        span.connections.push_back( { city_local, target_pt, 2, false, upper.half_width } );
    }
}

bool overpass_span_conflicts( const urban_viaduct_registry &viaduct_reg,
                              const std::vector<wide_bridge_span> &spans,
                              const std::vector<overpass_span_meta> &meta,
                              const wide_bridge_span &span,
                              std::size_t skip_index = std::numeric_limits<std::size_t>::max() )
{
    // Never emit a z=1 road overpass whose deck or ramps collide with an elevated
    // highway viaduct or another non-collinear overpass on the same z=1 level.
    if( span_conflicts_viaducts( viaduct_reg, span, 2.0 ) ) {
        return true;
    }
    for( std::size_t k = 0; k < spans.size(); ++k ) {
        if( k == skip_index || meta[k].connections_only || meta[k].is_viaduct ) {
            continue;
        }
        const bool collinear = std::abs( spans[k].east * span.east +
                                         spans[k].south * span.south ) > 0.995;
        if( !collinear && spans_obb_overlap( span, spans[k], 2.0 ) ) {
            return true;
        }
    }
    return false;
}

bool merge_existing_overpass_span( const ccb::sim::WorldRuntime *const world, point center,
                                   const wide_route &route_j, const highway_stroke &upper,
                                   double half_length, int local_sides, bool is_perim_exit,
                                   const urban_viaduct_registry &viaduct_reg,
                                   const std::map<point, synthetic_exit_plan> &synthetic_exits,
                                   std::vector<wide_bridge_span> &spans,
                                   std::vector<overpass_span_meta> &meta )
{
    for( std::size_t k = 0; k < spans.size(); ++k ) {
        if( meta[k].is_viaduct || meta[k].connections_only ) {
            continue;
        }
        wide_bridge_span &existing = spans[k];
        const double mid_across = ( existing.across_low + existing.across_high ) / 2.0;
        const bool same_axis = std::abs( existing.east * upper.east + existing.south * upper.south ) > 0.995
                               &&
                               std::abs( existing.across( center ) - mid_across ) <
                               upper.half_width + highway_shoulder;
        const double st = existing.station( center );
        if( same_axis &&
            std::abs( st - ( existing.low + existing.high ) * 0.5 ) <
            ( existing.high - existing.low ) * 0.5 + half_length + road_span ) {
            wide_bridge_span candidate = existing;
            candidate.low = std::min( candidate.low, st - half_length );
            candidate.high = std::max( candidate.high, st + half_length );
            candidate.deck_height = std::max( candidate.deck_height,
                                              surface_elevation( world, point_abs_ms( center ) ) + 5.0 );
            recompute_overpass_approaches( world, candidate );
            if( !route_j.controlled_access &&
                overpass_span_conflicts( viaduct_reg, spans, meta, candidate, k ) ) {
                return true;
            }
            if( route_j.controlled_access ) {
                for( std::size_t m = 0; m < spans.size(); ++m ) {
                    if( m == k || meta[m].connections_only || meta[m].is_viaduct ) {
                        continue;
                    }
                    const bool collinear = std::abs( spans[m].east * candidate.east +
                                                     spans[m].south * candidate.south ) > 0.995;
                    if( !collinear && spans_obb_overlap( candidate, spans[m], 2.0 ) ) {
                        return true;
                    }
                }
            }
            existing = std::move( candidate );
            meta[k].is_perimeter_exit = meta[k].is_perimeter_exit || is_perim_exit;
            meta[k].local_sides |= local_sides;
            if( !route_j.controlled_access && !meta[k].b.controlled_access &&
                synthetic_exits.find( meta[k].center ) == synthetic_exits.end() ) {
                const double low_end = ( ( meta[k].local_sides & 1 ) != 0 ) ?
                                       existing.low - existing.low_approach - 2 * road_span : existing.low;
                const double high_end = ( ( meta[k].local_sides & 2 ) != 0 ) ?
                                        existing.high + existing.high_approach + 2 * road_span : existing.high;
                existing.connections.clear();
                existing.connections.push_back( { existing.at( low_end ), existing.at( high_end ),
                                                  route_j.lanes, false, upper.half_width } );
            }
            return true;
        }
        if( std::hypot( center.x - meta[k].center.x, center.y - meta[k].center.y ) < 2 * road_span ) {
            return true;
        }
    }
    return false;
}

bool surface_crossing_allowed( const wide_route &route_i, const highway_stroke &a,
                               const wide_route &route_j, const highway_stroke &b,
                               point center, const urban_viaduct_registry &viaduct_reg,
                               std::vector<std::pair<point, highway_stroke>> &kept_crossings )
{
    if( covered_by_viaduct_registry( viaduct_reg, route_i, center ) ) {
        // Surface roads and arterials pass cleanly beneath an elevated viaduct.
        return false;
    }
    const double cross = a.east * b.south - a.south * b.east;
    const point_abs_omt center_omt = project_to<coords::omt>( point_abs_ms( center ) );
    const bool urban = in_urban_footprint( center_omt, 2 );
    // Urban arterial superblocks are spaced ~14-16 OMT apart; keep bridges
    // rather than letting arterials smash into grounded highways at grade.
    const double min_sep = urban
                           ? ( route_j.lanes >= 4 ? 8.0 * road_span : 18.0 * road_span )
                           : 28.0 * road_span;
    const bool too_dense = std::any_of( kept_crossings.begin(), kept_crossings.end(),
    [&]( const std::pair<point, highway_stroke> &kept ) {
        return std::abs( kept.second.east * a.east + kept.second.south * a.south ) >= 0.85 &&
               std::abs( ( kept.first.y - center.y ) * a.east - ( kept.first.x - center.x ) * a.south ) <
               a.half_width + road_span &&
               std::hypot( kept.first.x - center.x, kept.first.y - center.y ) < min_sep;
    } );
    if( too_dense ) {
        return false;
    }
    const double cross_span = ( a.half_width + highway_shoulder +
                                ( b.half_width + highway_shoulder ) *
                                std::abs( a.east * b.east + a.south * b.south ) ) / std::abs( cross );
    const double ramp_margin = route_j.lanes >= 4
                               ? ( urban_viaduct_ramp * 0.5 + cross_span )
                               : ( urban_viaduct_ramp * 0.5 + 2.0 * road_span + cross_span );
    if( covered_by_viaduct_registry( viaduct_reg, route_i, center, ramp_margin ) ) {
        return false;
    }
    kept_crossings.emplace_back( center, a );
    return true;
}

void precompute_controlled_candidates( std::size_t mapped_count,
                                       const std::vector<wide_route> &routes,
                                       const highway_route_index &route_index,
                                       std::vector<std::vector<std::size_t>> &cands_per_route )
{
    cands_per_route.resize( mapped_count );
    highway_route_index::crossing_scratch scratch;
    constexpr double max_ext = 2.0 * road_span;
    for( std::size_t i = 0; i < mapped_count; ++i ) {
        std::vector<std::size_t> &dst = cands_per_route[i];
        dst.clear();
        if( !routes[i].controlled_access ) {
            continue;
        }
        const highway_stroke &a = route_index.strokes[i];
        route_index.fill_crossing_candidates( routes[i], a, scratch, false );
        for( const std::size_t j : scratch.candidates ) {
            const highway_stroke &b = route_index.strokes[j];
            const double cross = a.east * b.south - a.south * b.east;
            if( std::abs( cross ) < 0.35 ) {
                continue;
            }
            const point offset = routes[j].begin - routes[i].begin;
            const double along_a = ( offset.x * b.south - offset.y * b.east ) / cross;
            const double along_b = ( offset.x * a.south - offset.y * a.east ) / cross;
            if( along_a < -1.0 || along_b < -max_ext ||
                along_a > a.length + 1.0 || along_b > b.length + max_ext ) {
                continue;
            }
            dst.push_back( j );
        }
        std::sort( dst.begin(), dst.end() );
    }
}

bool has_synthetic_exit_candidate( const std::map<std::size_t, std::vector<exit_candidate>>
                                   &city_exits )
{
    for( const auto &pair : city_exits ) {
        for( const exit_candidate &cand : pair.second ) {
            if( cand.synthetic ) {
                return true;
            }
        }
    }
    return false;
}

int evaluate_through_connections( point center, const highway_stroke &axis,
                                  const std::vector<wide_route> &routes,
                                  const highway_route_index &route_index )
{
    int connected = 0;
    for( const int s : {
             -1, 1
             } ) {
        const point sample = center + point( std::lround( s * 120 * axis.east ),
                                             std::lround( s * 120 * axis.south ) );
        const auto &nearby = route_index.nearby_routes( sample );
        if( std::any_of( nearby.begin(), nearby.end(), [&]( std::size_t idx ) {
        const point offset = sample - routes[idx].begin;
            const highway_stroke &st = route_index.strokes[idx];
            return std::abs( st.east * axis.east + st.south * axis.south ) > 0.9 &&
                   highway_distance( st, offset.x, offset.y ) < st.half_width;
        } ) ) {
            connected |= s < 0 ? 1 : 2;
        }
    }
    return connected;
}

void process_crossing_candidate( const ccb::sim::WorldRuntime *const world, std::size_t i,
                                 std::size_t j, int pass, const std::vector<wide_route> &routes,
                                 const highway_route_index &route_index,
                                 const urban_viaduct_registry &viaduct_reg,
                                 const std::set<point> &approved_perimeter_ramps,
                                 const std::map<point, synthetic_exit_plan> &synthetic_exits,
                                 const std::function<bool( point )> &dry,
                                 const std::function<int( point, const highway_stroke & )> &through,
                                 std::vector<std::pair<point, highway_stroke>> &kept_crossings,
                                 std::vector<wide_bridge_span> &spans,
                                 std::vector<overpass_span_meta> &meta )
{
    const highway_stroke &a = route_index.strokes[i];
    const highway_stroke &b = route_index.strokes[j];
    const double cross = a.east * b.south - a.south * b.east;
    if( std::abs( cross ) < 0.35 ) {
        return;
    }
    const bool priority = routes[j].controlled_access ||
                          ( routes[j].lanes >= 4 && std::abs( cross ) >= 0.85 );
    if( ( pass == 0 ) != priority ) {
        return;
    }
    const point offset = routes[j].begin - routes[i].begin;
    const double along_a = ( offset.x * b.south - offset.y * b.east ) / cross;
    const double along_b = ( offset.x * a.south - offset.y * a.east ) / cross;
    const int ext = routes[j].controlled_access ? 1 : 2 * road_span;
    if( along_a < -1 || along_b < -ext || along_a > a.length + 1 || along_b > b.length + ext ) {
        return;
    }
    const point center = routes[i].begin + point( std::lround( along_a * a.east ),
                         std::lround( along_a * a.south ) );
    if( !dry( center ) ) {
        return;
    }
    const int local_sides = through( center, b );
    if( through( center, a ) != 3 || local_sides != 3 ) {
        return;
    }
    const bool is_perim_exit = std::any_of( approved_perimeter_ramps.begin(),
    approved_perimeter_ramps.end(), [&center]( const point & p ) {
        return std::hypot( center.x - p.x, center.y - p.y ) < 8.0;
    } );
    const bool elev_i = covered_by_viaduct_registry( viaduct_reg, routes[i], center );
    const bool elev_j = routes[j].controlled_access &&
                        covered_by_viaduct_registry( viaduct_reg, routes[j], center );
    if( !routes[j].controlled_access && !is_perim_exit &&
        !surface_crossing_allowed( routes[i], a, routes[j], b, center, viaduct_reg,
                                   kept_crossings ) ) {
        return;
    }
    const bool lift_a = routes[j].controlled_access && (
                            elev_i != elev_j ? elev_i :
                            ( routes[i].lanes > routes[j].lanes ||
                              ( routes[i].lanes == routes[j].lanes &&
                                std::tie( routes[i].begin, routes[i].end ) <
                                std::tie( routes[j].begin, routes[j].end ) ) ) );
    const highway_stroke &upper = lift_a ? a : b;
    const highway_stroke &lower = lift_a ? b : a;
    if( routes[j].controlled_access && elev_i != elev_j ) {
        wide_bridge_span conn_span;
        conn_span.overpass = true;
        conn_span.east = upper.east;
        conn_span.south = upper.south;
        const double st = conn_span.station( center );
        const double nm = conn_span.across( center );
        conn_span.low = st + 1.0;
        conn_span.high = st - 1.0;
        conn_span.across_low = nm;
        conn_span.across_high = nm;
        spans.push_back( std::move( conn_span ) );
        meta.push_back( { center, routes[i], routes[j], local_sides, false, true, false, false } );
        return;
    }
    const double half_length = ( lower.half_width + highway_shoulder +
                                 ( upper.half_width + highway_shoulder ) *
                                 std::abs( upper.east * lower.east + upper.south * lower.south ) ) /
                               std::abs( cross ) + road_span;
    if( merge_existing_overpass_span( world, center, routes[j], upper, half_length, local_sides,
                                      is_perim_exit, viaduct_reg, synthetic_exits, spans, meta ) ) {
        return;
    }
    wide_bridge_span span;
    span.overpass = true;
    span.east = upper.east;
    span.south = upper.south;
    const double station = span.station( center );
    const double normal = span.across( center );
    span.low = station - half_length;
    span.high = station + half_length;
    span.across_low = normal - upper.half_width - highway_shoulder;
    span.across_high = normal + upper.half_width + highway_shoulder;
    span.deck_height = surface_elevation( world, point_abs_ms( center ) ) + 5;
    recompute_overpass_approaches( world, span );
    if( !routes[j].controlled_access && overpass_span_conflicts( viaduct_reg, spans, meta, span ) ) {
        return;
    }
    attach_local_crossing_roads( routes[j], upper, lower, center, local_sides, synthetic_exits, dry,
                                 routes[i], a, span );
    spans.push_back( std::move( span ) );
    meta.push_back( { center, routes[i], routes[j], local_sides, false, false, false, is_perim_exit } );
}
void append_narrow_rural_routes( point_abs_omt origin, int side,
                                 const std::vector<road_cell> &network,
                                 const highway_route_index &highways,
                                 std::vector<wide_route> &routes )
{
    for( int y = 0; y < side; ++y ) {
        for( int x = 0; x < side; ++x ) {
            const road_cell &cell = network[y * side + x];
            const std::size_t links = cell.mapped_narrow_connections & ~cell.arterial_connections;
            const point_abs_omt omt_pos = origin + point( x, y );
            if( links == 0 || in_urban_footprint( omt_pos, 2 ) ) {
                continue;
            }
            const point center = omt_pos.raw() * road_span + point( SEEX, SEEY );
            if( highways.nearby_routes( center ).empty() ) {
                continue;
            }
            for( const om_direction::type dir : om_direction::all ) {
                if( om_lines::has_segment( links, dir ) ) {
                    const point edge = center + om_direction::displace( dir ).raw() * SEEX;
                    routes.push_back( { std::min( center, edge ), std::max( center, edge ), 2, false, 8,
                                        false, false } );
                }
            }
        }
    }
}

void run_overpass_crossing_passes( const ccb::sim::WorldRuntime *const world,
                                   std::size_t mapped_count,
                                   const std::vector<wide_route> &routes,
                                   const highway_route_index &route_index,
                                   const std::vector<std::vector<std::size_t>> &cands_per_route,
                                   const urban_viaduct_registry &viaduct_reg,
                                   const std::set<point> &approved_perimeter_ramps,
                                   const std::map<point, synthetic_exit_plan> &synthetic_exits,
                                   const std::function<bool( point )> &dry,
                                   std::vector<wide_bridge_span> &spans,
                                   std::vector<overpass_span_meta> &meta )
{
    const auto through = [&routes, &route_index]( point center, const highway_stroke & axis ) {
        return evaluate_through_connections( center, axis, routes, route_index );
    };
    std::vector<std::pair<point, highway_stroke>> kept_crossings;
    for( int pass = 0; pass < 2; ++pass ) {
        for( std::size_t i = 0; i < mapped_count; ++i ) {
            if( !routes[i].controlled_access ) {
                continue;
            }
            for( const std::size_t j : cands_per_route[i] ) {
                if( j > i ) {
                    process_crossing_candidate( world, i, j, pass, routes, route_index, viaduct_reg,
                                                approved_perimeter_ramps, synthetic_exits, dry,
                                                through, kept_crossings, spans, meta );
                }
            }
        }
    }
}
} // namespace

void append_highway_overpasses( const ccb::sim::WorldRuntime *const world,
                                std::vector<wide_bridge_span> &spans,
                                point_abs_omt bucket, bool city_streets )
{
    constexpr int side = 224;
    const point_abs_omt origin = bucket - point( 80, 80 );
    std::vector<wide_route> routes;
    visit_wide_routes( world, origin, side, side, true, false, false,
    [&routes]( wide_route route ) {
        const point delta = route.end - route.begin;
        if( std::abs( delta.x ) >= std::abs( delta.y ) ? delta.x < 0 : delta.y < 0 ) {
            std::swap( route.begin, route.end );
        }
        routes.push_back( route );
    }, false );
    const point near_lo = ( bucket.raw() - point( 32, 32 ) ) * road_span;
    const point near_hi = ( bucket.raw() + point( 96, 96 ) ) * road_span;
    const bool has_near_controlled = std::any_of( routes.begin(), routes.end(),
    [near_lo, near_hi]( const wide_route & route ) {
        return route.controlled_access &&
               std::max( route.begin.x, route.end.x ) >= near_lo.x &&
               std::min( route.begin.x, route.end.x ) <= near_hi.x &&
               std::max( route.begin.y, route.end.y ) >= near_lo.y &&
               std::min( route.begin.y, route.end.y ) <= near_hi.y;
    } );
    const urban_viaduct_registry &viaduct_reg = get_urban_viaduct_registry();
    const auto viaduct_it = viaduct_reg.by_bucket.find( bucket.raw() );
    if( !has_near_controlled && viaduct_it == viaduct_reg.by_bucket.end() ) {
        return;
    }
    const highway_route_index highways( routes, origin.raw() * road_span - point( 128, 128 ),
                                        ( origin.raw() + point( side, side ) ) * road_span + point( 128, 128 ), 256 );
    const auto network = road_network( world, origin, side, side, city_streets );
    if( city_streets ) {
        emit_arterial_routes_from_network( world, origin, side, side, network, false,
        [&routes, &highways]( const wide_route & route ) {
            if( !highways.nearby_routes( ( route.begin + route.end ) / 2 ).empty() ) {
                routes.push_back( route );
            }
        } );
    }
    const std::size_t mapped_count = routes.size();
    const auto water = atlas_terrain_rect( world, origin, side, side );
    const auto dry = [origin, &water]( point p ) {
        const point tile = project_to<coords::omt>( point_abs_ms( p ) ).raw() - origin.raw();
        return tile.x >= 16 && tile.y >= 16 && tile.x < side - 16 && tile.y < side - 16 &&
               water[tile.y * side + tile.x] == terrain::land;
    };
    append_narrow_rural_routes( origin, side, network, highways, routes );
    std::map<point, wide_route> service_routes;
    collect_service_plazas( mapped_count, origin, side, routes, dry, service_routes );
    std::vector<overpass_span_meta> meta;
    if( viaduct_it != viaduct_reg.by_bucket.end() ) {
        for( const urban_viaduct_entry &entry : viaduct_it->second ) {
            spans.push_back( entry.span );
            meta.push_back( { entry.center, entry.route, entry.route, 0, true, false, false, false } );
        }
    }
    std::map<std::size_t, std::vector<exit_candidate>> city_exits;
    const point index_low = origin.raw() * road_span - point( 128, 128 );
    const point index_high = ( origin.raw() + point( side, side ) ) * road_span + point( 128, 128 );
    highway_route_index route_index( routes, index_low, index_high );
    std::vector<std::vector<std::size_t>> cands_per_route;
    precompute_controlled_candidates( mapped_count, routes, route_index, cands_per_route );
    collect_perimeter_candidates( mapped_count, routes, route_index, cands_per_route, viaduct_reg,
                                  dry, city_exits );
    std::optional<highway_route_index> initial_highways;
    if( has_synthetic_exit_candidate( city_exits ) ) {
        initial_highways.emplace( routes, index_low, index_high, 256 );
    }
    std::set<point> approved_perimeter_ramps;
    std::map<point, synthetic_exit_plan> synthetic_exits;
    const std::size_t prev_route_count = routes.size();
    select_perimeter_exits( world, city_streets, city_exits, routes,
                            initial_highways ? *initial_highways : route_index, viaduct_reg, dry,
                            approved_perimeter_ramps, synthetic_exits );
    if( routes.size() > prev_route_count ) {
        route_index.append_routes( routes, prev_route_count );
        precompute_controlled_candidates( mapped_count, routes, route_index, cands_per_route );
    }
    run_overpass_crossing_passes( world, mapped_count, routes, route_index, cands_per_route,
                                  viaduct_reg, approved_perimeter_ramps, synthetic_exits, dry,
                                  spans, meta );
    build_overpass_ramps_and_services( world, bucket, origin, side, network, water, service_routes,
                                       spans, meta );
}

} // namespace north_america::transport_detail
