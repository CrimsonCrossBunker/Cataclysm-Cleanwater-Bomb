#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "sim/world/world_runtime.h"

namespace north_america::transport_detail
{
namespace
{
struct exit_candidate {
    point center;
    std::size_t highway_idx;
    std::size_t city_idx;
    double dist_to_city;
    bool synthetic = true;
};

struct synthetic_exit_plan {
    int city_side;
    point target_road;
};

bool covered_by_viaduct_registry( const urban_viaduct_registry &viaduct_reg,
                                  const wide_route &route, point p, double extra_margin = 0.0 )
{
    const auto it = viaduct_reg.intervals_by_route.find( canonical_route_endpoints( route ) );
    if( it == viaduct_reg.intervals_by_route.end() ) {
        return false;
    }
    const highway_stroke st = make_highway_stroke( route );
    const double stn = p.x * st.east + p.y * st.south;
    for( const auto &[v_low, v_high] : it->second ) {
        const double low_bound = extra_margin > 0.0 ?
                                 ( v_low - urban_viaduct_ramp * 0.5 - extra_margin ) : ( v_low + 4.0 );
        const double high_bound = extra_margin > 0.0 ?
                                  ( v_high + urban_viaduct_ramp * 0.5 + extra_margin ) : ( v_high - 4.0 );
        if( stn >= low_bound && stn <= high_bound ) {
            return true;
        }
    }
    return false;
}

// search_graded_ramp_path and rural_ramp_road live in north_america_transport_overpass_paths.cpp.

void collect_service_plazas( std::size_t mapped_count, point_abs_omt origin, int side,
                             const std::vector<wide_route> &routes,
                             const std::function<bool( point )> &dry,
                             std::map<point, wide_route> &service_routes )
{
    constexpr int service_spacing = 3200 * road_span;
    for( std::size_t i = 0; i < mapped_count; ++i ) {
        const wide_route &route = routes[i];
        if( !route.controlled_access ) {
            continue;
        }
        const highway_stroke stroke = make_highway_stroke( route );
        const bool vertical = std::abs( stroke.south ) > std::abs( stroke.east );
        const int first = vertical ? route.begin.y : route.begin.x;
        const int last = vertical ? route.end.y : route.end.x;
        const auto segment = clip_highway_stroke( route, stroke, origin.raw() * road_span,
                             ( origin.raw() + point( side, side ) ) * road_span );
        if( !segment || first == last ) {
            continue;
        }
        const int c0 = vertical ? segment->first.y : segment->first.x;
        const int c1 = vertical ? segment->second.y : segment->second.x;
        const int lo = std::min( c0, c1 );
        const int hi = std::max( c0, c1 );
        const int start = static_cast<int>( std::floor( static_cast<double>( lo ) / service_spacing ) ) - 1;
        const int finish = static_cast<int>( std::floor( static_cast<double>( hi ) / service_spacing ) ) +
                           1;
        for( int index = start; index <= finish; ++index ) {
            const int station = index * service_spacing + static_cast<int>( street_hash(
                                    static_cast<std::uint32_t>( index ) ^ ( vertical ? 0x7d1aU : 0x3bc9U ) ) %
                                ( service_spacing / 2 ) ) - service_spacing / 4;
            if( station <= lo || station > hi ) {
                continue;
            }
            const double t = static_cast<double>( station - first ) / ( last - first );
            const point center( std::lround( route.begin.x + t * ( route.end.x - route.begin.x ) ),
                                std::lround( route.begin.y + t * ( route.end.y - route.begin.y ) ) );
            const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( center ) );
            if( in_urban_footprint( tile, 4 ) ||
                project_to<coords::om>( tile - point( 16, 16 ) ) !=
                project_to<coords::om>( tile + point( 16, 16 ) ) ||
                !dry( center ) || std::min( t, 1.0 - t ) * stroke.length < 360.0 ) {
                continue;
            }
            service_routes.emplace( center, route );
        }
    }
}

void collect_perimeter_candidates( std::size_t mapped_count, const std::vector<wide_route> &routes,
                                   const highway_route_index &initial_highways,
                                   const urban_viaduct_registry &viaduct_reg,
                                   const std::function<bool( point )> &dry,
                                   std::map<std::size_t, std::vector<exit_candidate>> &city_exits )
{
    for( std::size_t i = 0; i < mapped_count; ++i ) {
        const wide_route &route = routes[i];
        if( !route.controlled_access ) {
            continue;
        }
        const highway_stroke &a = initial_highways.strokes[i];
        for( const std::size_t j : initial_highways.crossing_candidates( route, a ) ) {
            if( routes[j].controlled_access ) {
                continue;
            }
            const highway_stroke &b = initial_highways.strokes[j];
            const double cross = a.east * b.south - a.south * b.east;
            if( std::abs( cross ) < 0.35 ) {
                continue;
            }
            const point offset = routes[j].begin - route.begin;
            const double along_a = ( offset.x * b.south - offset.y * b.east ) / cross;
            const double along_b = ( offset.x * a.south - offset.y * a.east ) / cross;
            if( along_a < -1 || along_b < -2 * road_span || along_a > a.length + 1 ||
                along_b > b.length + 2 * road_span ) {
                continue;
            }
            const point center = route.begin + point( std::lround( along_a * a.east ),
                                 std::lround( along_a * a.south ) );
            const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( center ) );
            if( in_urban_footprint( tile, 1 ) || !in_urban_footprint( tile, 28 ) || !dry( center ) ) {
                continue;
            }
            if( const std::optional<std::size_t> c_idx = dominant_urban_city( tile ) ) {
                const auto &all_cities = cities();
                const double d = *c_idx < all_cities.size() ?
                                 std::hypot( tile.x() - all_cities[*c_idx].position.x(),
                                             tile.y() - all_cities[*c_idx].position.y() ) : 0.0;
                city_exits[*c_idx].push_back( { center, i, *c_idx, d, false } );
            }
        }
        if( a.length < 4.0 * road_span ) {
            continue;
        }
        const int steps = static_cast<int>( std::floor( a.length / road_span ) );
        bool prev_inside = false;
        const auto record_outer = [&]( double start_along, int dir ) {
            for( int k = 5; k <= 16; ++k ) {
                const double cand_s = start_along + dir * k * road_span;
                if( cand_s < 260.0 || cand_s > a.length - 260.0 ) {
                    break;
                }
                const point cand = route.begin + point( std::lround( cand_s * a.east ),
                                                        std::lround( cand_s * a.south ) );
                const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( cand ) );
                if( !in_urban_footprint( tile, 4 ) && in_urban_footprint( tile, 28 ) && dry( cand ) &&
                    !covered_by_viaduct_registry( viaduct_reg, route, cand, urban_viaduct_ramp ) ) {
                    const point_abs_omt edge_tile = project_to<coords::omt>( point_abs_ms(
                                                        route.begin + point( std::lround( start_along * a.east ),
                                                                std::lround( start_along * a.south ) ) ) );
                    if( const std::optional<std::size_t> c_idx = dominant_urban_city( edge_tile ) ) {
                        const auto &all_cities = cities();
                        const double d = *c_idx < all_cities.size() ?
                                         std::hypot( tile.x() - all_cities[*c_idx].position.x(),
                                                     tile.y() - all_cities[*c_idx].position.y() ) : 0.0;
                        city_exits[*c_idx].push_back( { cand, i, *c_idx, d, true } );
                    }
                    break;
                }
            }
        };
        for( int s = 0; s <= steps; ++s ) {
            const double along = s * static_cast<double>( road_span );
            const point pt = route.begin + point( std::lround( along * a.east ),
                                                  std::lround( along * a.south ) );
            const bool now_in = in_urban_footprint( project_to<coords::omt>( point_abs_ms( pt ) ), 3 );
            if( now_in && !prev_inside && s > 0 ) {
                record_outer( along, -1 );
            } else if( !now_in && prev_inside ) {
                record_outer( ( s - 1 ) * static_cast<double>( road_span ), 1 );
            }
            prev_inside = now_in;
        }
    }
}

std::optional<point> find_synthetic_exit_target( const ccb::sim::WorldRuntime *const world,
        const exit_candidate &cand, std::size_t c_idx, bool city_streets,
        const std::vector<wide_route> &routes, const highway_route_index &initial_highways,
        const urban_viaduct_registry &viaduct_reg, const std::function<bool( point )> &dry )
{
    const highway_stroke st = make_highway_stroke( routes[cand.highway_idx] );
    const point_abs_omt cand_omt = project_to<coords::omt>( point_abs_ms( cand.center ) );
    constexpr int search_r = 28;
    const point_abs_omt win_org = cand_omt - point( search_r, search_r );
    const int win_side = 2 * search_r + 1;
    const auto local_net = road_network( world, win_org, win_side, win_side, city_streets );
    std::optional<point> best_target;
    int best_tier = 99;
    double best_score = std::numeric_limits<double>::max();
    const double min_clear = st.half_width + 7.5 * road_span;
    for( int ly = 0; ly < win_side; ++ly ) {
        for( int lx = 0; lx < win_side; ++lx ) {
            const road_cell &rc = local_net[ly * win_side + lx];
            if( rc.connections == 0 || rc.lanes >= 4 || rc.mapped_wide_connections != 0 ) {
                continue;
            }
            const point_abs_omt t_omt = win_org + point( lx, ly );
            const point t_pt = t_omt.raw() * road_span + point( SEEX, SEEY );
            if( !dry( t_pt ) || covered_by_viaduct_registry( viaduct_reg, routes[cand.highway_idx], t_pt ) ) {
                continue;
            }
            const point offset_st = t_pt - routes[cand.highway_idx].begin;
            if( highway_distance( st, offset_st.x, offset_st.y ) < min_clear ) {
                continue;
            }
            const double dist = std::hypot( t_pt.x - cand.center.x, t_pt.y - cand.center.y );
            if( dist > search_r * road_span ) {
                continue;
            }
            const int tier = ( rc.arterial_connections != 0 || rc.mapped_connections != 0 ) ? 0 : 1;
            const double score = dist - ( dominant_urban_city( t_omt ) == c_idx ? 6.0 * road_span : 0.0 );
            if( tier < best_tier || ( tier == best_tier && score < best_score ) ) {
                const bool hw_blocked = std::any_of( initial_highways.nearby_routes( t_pt ).begin(),
                initial_highways.nearby_routes( t_pt ).end(), [&]( std::size_t k ) {
                    if( !routes[k].controlled_access ) {
                        return false;
                    }
                    const highway_stroke &ost = initial_highways.strokes[k];
                    const point off_o = t_pt - routes[k].begin;
                    return highway_distance( ost, off_o.x, off_o.y ) < ost.half_width + 4.0 * road_span;
                } );
                if( !hw_blocked ) {
                    best_tier = tier;
                    best_score = score;
                    best_target = t_pt;
                }
            }
        }
    }
    return best_target;
}

void select_perimeter_exits( const ccb::sim::WorldRuntime *const world, bool city_streets,
                             std::map<std::size_t, std::vector<exit_candidate>> &city_exits,
                             std::vector<wide_route> &routes,
                             const highway_route_index &initial_highways,
                             const urban_viaduct_registry &viaduct_reg,
                             const std::function<bool( point )> &dry,
                             std::set<point> &approved_perimeter_ramps,
                             std::map<point, synthetic_exit_plan> &synthetic_exits )
{
    std::vector<point> chosen_centers;
    for( auto &pair : city_exits ) {
        const std::size_t c_idx = pair.first;
        const int cap = city_interchange_cap( c_idx );
        auto &cands = pair.second;
        std::sort( cands.begin(), cands.end(), []( const exit_candidate & l, const exit_candidate & r ) {
            if( l.synthetic != r.synthetic ) {
                return !l.synthetic;
            }
            if( l.dist_to_city != r.dist_to_city ) {
                return l.dist_to_city < r.dist_to_city;
            }
            return l.center < r.center;
        } );
        int count = 0;
        for( const exit_candidate &cand : cands ) {
            if( count >= cap ) {
                break;
            }
            if( std::any_of( chosen_centers.begin(), chosen_centers.end(), [&]( const point & p ) {
            return std::hypot( p.x - cand.center.x, p.y - cand.center.y ) < 30.0 * road_span;
            } ) ) {
                continue;
            }
            if( cand.synthetic ) {
                const bool near_cross = std::any_of( initial_highways.nearby_routes( cand.center ).begin(),
                initial_highways.nearby_routes( cand.center ).end(), [&]( std::size_t k ) {
                    const highway_stroke st_cand = make_highway_stroke( routes[cand.highway_idx] );
                    const highway_stroke &st_other = initial_highways.strokes[k];
                    const point off = cand.center - routes[k].begin;
                    return std::abs( st_cand.east * st_other.south - st_cand.south * st_other.east ) >= 0.35 &&
                           highway_distance( st_other, off.x, off.y ) < 22.0 * road_span;
                } );
                if( near_cross ) {
                    continue;
                }
                const auto best_target = find_synthetic_exit_target( world, cand, c_idx, city_streets, routes,
                                         initial_highways, viaduct_reg, dry );
                if( !best_target ) {
                    continue;
                }
                const highway_stroke st = make_highway_stroke( routes[cand.highway_idx] );
                const int city_side = ( ( best_target->y - cand.center.y ) * st.east -
                                        ( best_target->x - cand.center.x ) * st.south ) < 0 ? -1 : 1;
                const double half_reach = st.half_width + 200;
                const point reach( std::lround( -st.south * half_reach ),
                                   std::lround( st.east * half_reach ) );
                routes.push_back( { cand.center - reach, cand.center + reach, 2, false, 8 } );
                synthetic_exits.emplace( cand.center, synthetic_exit_plan{ city_side, *best_target } );
            }
            chosen_centers.push_back( cand.center );
            approved_perimeter_ramps.insert( cand.center );
            ++count;
        }
    }
}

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
        for( int s = 1; s <= 4; ++s ) {
            const double frac = s / 4.0;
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

bool merge_existing_overpass_span( const ccb::sim::WorldRuntime *const world, point center,
                                   const wide_route &route_j, const highway_stroke &upper,
                                   double half_length, int local_sides, bool is_perim_exit,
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
            existing.low = std::min( existing.low, st - half_length );
            existing.high = std::max( existing.high, st + half_length );
            existing.deck_height = std::max( existing.deck_height,
                                             surface_elevation( world, point_abs_ms( center ) ) + 5.0 );
            meta[k].is_perimeter_exit = meta[k].is_perimeter_exit || is_perim_exit;
            meta[k].local_sides |= local_sides;
            recompute_overpass_approaches( world, existing );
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
    if( !routes[j].controlled_access && !is_perim_exit ) {
        const point_abs_omt center_omt = project_to<coords::omt>( point_abs_ms( center ) );
        const double min_sep = in_urban_footprint( center_omt, 2 ) ? 18.0 * road_span : 28.0 * road_span;
        const bool too_dense = std::any_of( kept_crossings.begin(), kept_crossings.end(),
        [&]( const std::pair<point, highway_stroke> &kept ) {
            return std::abs( kept.second.east * a.east + kept.second.south * a.south ) >= 0.85 &&
                   std::abs( ( kept.first.y - center.y ) * a.east - ( kept.first.x - center.x ) * a.south ) <
                   a.half_width + road_span &&
                   std::hypot( kept.first.x - center.x, kept.first.y - center.y ) < min_sep;
        } );
        if( too_dense ) {
            return;
        }
        kept_crossings.emplace_back( center, a );
        const double cross_span = ( a.half_width + highway_shoulder +
                                    ( b.half_width + highway_shoulder ) *
                                    std::abs( a.east * b.east + a.south * b.south ) ) / std::abs( cross );
        if( covered_by_viaduct_registry( viaduct_reg, routes[i], center,
                                         urban_viaduct_ramp * 0.5 + 2.0 * road_span + cross_span ) ) {
            return;
        }
    }
    const bool elev_i = covered_by_viaduct_registry( viaduct_reg, routes[i], center );
    const bool elev_j = routes[j].controlled_access &&
                        covered_by_viaduct_registry( viaduct_reg, routes[j], center );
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
                                      is_perim_exit, synthetic_exits, spans, meta ) ) {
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
    attach_local_crossing_roads( routes[j], upper, lower, center, local_sides, synthetic_exits, dry,
                                 routes[i], a, span );
    spans.push_back( std::move( span ) );
    meta.push_back( { center, routes[i], routes[j], local_sides, false, false, false, is_perim_exit } );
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
        if( route.end < route.begin ) {
            std::swap( route.begin, route.end );
        }
        routes.push_back( route );
    }, false );
    if( std::none_of( routes.begin(), routes.end(), []( const wide_route & route ) {
    return route.controlled_access;
} ) ) {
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
    std::map<point, wide_route> service_routes;
    collect_service_plazas( mapped_count, origin, side, routes, dry, service_routes );
    std::vector<overpass_span_meta> meta;
    const urban_viaduct_registry &viaduct_reg = get_urban_viaduct_registry();
    if( const auto found = viaduct_reg.by_bucket.find( bucket.raw() );
        found != viaduct_reg.by_bucket.end() ) {
        for( const urban_viaduct_entry &entry : found->second ) {
            spans.push_back( entry.span );
            meta.push_back( { entry.center, entry.route, entry.route, 0, true, false, false, false } );
        }
    }
    std::map<std::size_t, std::vector<exit_candidate>> city_exits;
    const highway_route_index initial_highways( routes, origin.raw() * road_span - point( 128, 128 ),
            ( origin.raw() + point( side, side ) ) * road_span + point( 128, 128 ), 256 );
    collect_perimeter_candidates( mapped_count, routes, initial_highways, viaduct_reg, dry,
                                  city_exits );
    std::set<point> approved_perimeter_ramps;
    std::map<point, synthetic_exit_plan> synthetic_exits;
    select_perimeter_exits( world, city_streets, city_exits, routes, initial_highways, viaduct_reg,
                            dry, approved_perimeter_ramps, synthetic_exits );
    const highway_route_index route_index( routes, origin.raw() * road_span - point( 128, 128 ),
                                           ( origin.raw() + point( side, side ) ) * road_span + point( 128, 128 ) );
    const auto through = [&routes, &route_index]( point center, const highway_stroke & axis ) {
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
    };
    std::vector<std::pair<point, highway_stroke>> kept_crossings;
    for( int pass = 0; pass < 2; ++pass ) {
        for( std::size_t i = 0; i < mapped_count; ++i ) {
            if( !routes[i].controlled_access ) {
                continue;
            }
            for( const std::size_t j : route_index.crossing_candidates( routes[i], route_index.strokes[i] ) ) {
                if( j > i ) {
                    process_crossing_candidate( world, i, j, pass, routes, route_index, viaduct_reg,
                                                approved_perimeter_ramps, synthetic_exits, dry,
                                                through, kept_crossings, spans, meta );
                }
            }
        }
    }
    build_overpass_ramps_and_services( world, origin, side, network, water, service_routes, spans,
                                       meta );
}

} // namespace north_america::transport_detail
