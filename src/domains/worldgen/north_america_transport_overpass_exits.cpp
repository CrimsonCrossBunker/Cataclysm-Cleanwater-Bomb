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
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "sim/world/world_runtime.h"

namespace north_america::transport_detail
{
namespace
{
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
} // namespace

bool covered_by_viaduct_registry( const urban_viaduct_registry &viaduct_reg,
                                  const wide_route &route, point p, double extra_margin )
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
        const int finish = static_cast<int>( std::floor( static_cast<double>( hi ) / service_spacing ) ) + 1;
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
            if( in_urban_footprint( tile, 1 ) || !in_urban_footprint( tile, 28 ) || !dry( center ) ||
                covered_by_viaduct_registry( viaduct_reg, route, center, urban_viaduct_ramp ) ) {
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

bool spans_obb_overlap( const wide_bridge_span &a, const wide_bridge_span &b, double pad )
{
    struct obb {
        double cx;
        double cy;
        double ux;
        double uy;
        double hl;
        double hw;
    };
    const auto to_obb = [pad]( const wide_bridge_span & s ) -> obb {
        const double lo_s = s.low - ( s.has_low_ramp ? s.low_approach : 0.0 );
        const double hi_s = s.high + ( s.has_high_ramp ? s.high_approach : 0.0 );
        const double mid_s = 0.5 * ( lo_s + hi_s );
        const double mid_a = 0.5 * ( s.across_low + s.across_high );
        const double cx = mid_s * s.east - mid_a * s.south;
        const double cy = mid_s * s.south + mid_a * s.east;
        return { cx, cy, s.east, s.south, 0.5 * ( hi_s - lo_s ) + pad,
                 0.5 * ( s.across_high - s.across_low ) + pad };
    };
    const obb oa = to_obb( a );
    const obb ob = to_obb( b );
    const double dx = ob.cx - oa.cx;
    const double dy = ob.cy - oa.cy;
    const auto separated = [&]( double ax, double ay ) {
        const double dist = std::abs( dx * ax + dy * ay );
        const double ra = oa.hl * std::abs( oa.ux * ax + oa.uy * ay ) +
                          oa.hw * std::abs( -oa.uy * ax + oa.ux * ay );
        const double rb = ob.hl * std::abs( ob.ux * ax + ob.uy * ay ) +
                          ob.hw * std::abs( -ob.uy * ax + ob.ux * ay );
        return dist >= ra + rb;
    };
    return !separated( oa.ux, oa.uy ) && !separated( -oa.uy, oa.ux ) &&
           !separated( ob.ux, ob.uy ) && !separated( -ob.uy, ob.ux );
}

bool span_conflicts_viaducts( const urban_viaduct_registry &viaduct_reg,
                              const wide_bridge_span &span, double pad )
{
    const double mid_s = 0.5 * ( span.low + span.high );
    const point mid_omt = project_to<coords::omt>( point_abs_ms( span.at( mid_s ) ) ).raw();
    const point bucket = divide_xy_round_to_minus_infinity( mid_omt, 64 ) * 64;
    for( int dy = -64; dy <= 64; dy += 64 ) {
        for( int dx = -64; dx <= 64; dx += 64 ) {
            const auto found = viaduct_reg.by_bucket.find( bucket + point( dx, dy ) );
            if( found == viaduct_reg.by_bucket.end() ) {
                continue;
            }
            for( const urban_viaduct_entry &entry : found->second ) {
                if( spans_obb_overlap( span, entry.span, pad ) ) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool arterial_blocked_by_highway_hub( const ccb::sim::WorldRuntime *const world, point_abs_omt tile )
{
    if( !grounded_controlled_highway_at( world, tile ) ) {
        return false;
    }
    const urban_viaduct_registry &reg = get_urban_viaduct_registry();
    const point bucket = divide_xy_round_to_minus_infinity( tile.raw(), 64 ) * 64;
    const point tc = tile.raw() * road_span + point( SEEX, SEEY );
    // A bridge carrying an arterial over a grounded highway extends ~200 ms with ramps;
    // suppress crossing links that would collide on z=1 with a nearby elevated viaduct.
    constexpr double hub_clear = urban_viaduct_ramp + 5.0 * road_span;
    for( int dy = -64; dy <= 64; dy += 64 ) {
        for( int dx = -64; dx <= 64; dx += 64 ) {
            const auto found = reg.by_bucket.find( bucket + point( dx, dy ) );
            if( found == reg.by_bucket.end() ) {
                continue;
            }
            for( const urban_viaduct_entry &entry : found->second ) {
                if( entry.span.contains( tc, hub_clear ) ) {
                    return true;
                }
            }
        }
    }
    return false;
}

} // namespace north_america::transport_detail
