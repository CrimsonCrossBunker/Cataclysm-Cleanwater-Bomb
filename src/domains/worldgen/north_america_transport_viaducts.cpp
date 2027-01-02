#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"

namespace north_america::transport_detail
{
namespace
{
struct viaduct_seg_link {
    std::size_t other;
    bool aligned;
    bool touches_other_begin;
};

struct viaduct_graph {
    std::vector<wide_route> routes;
    std::vector<highway_stroke> strokes;
    std::vector<std::vector<viaduct_seg_link>> links_begin;
    std::vector<std::vector<viaduct_seg_link>> links_end;
};

struct urban_footprint_cursor {
    explicit urban_footprint_cursor( int m ) : margin( m ) {}

    int margin = 0;
    int step = urban_district_size();
    bool has_last = false;
    point last_lo = point::zero;
    point last_hi = point::zero;
    bool last_hit = false;

    bool test( point_abs_omt tile ) {
        const point offset( margin, margin );
        const point lo = divide_xy_round_to_minus_infinity( tile.raw() - offset, step );
        const point hi = divide_xy_round_to_minus_infinity( tile.raw() + offset, step );
        if( has_last && lo == last_lo && hi == last_hi ) {
            return last_hit;
        }
        has_last = true;
        last_lo = lo;
        last_hi = hi;
        last_hit = in_urban_footprint( tile, margin );
        return last_hit;
    }
};

struct dominant_city_cursor {
    std::unordered_map<point_abs_om, std::optional<std::size_t>> by_om;
    bool has_last = false;
    point_abs_om last_om = point_abs_om();
    std::optional<std::size_t> last_city;

    std::optional<std::size_t> at( point_abs_omt tile ) {
        const point_abs_om om = project_to<coords::om>( tile );
        if( has_last && om == last_om ) {
            return last_city;
        }
        auto [it, inserted] = by_om.emplace( om, std::nullopt );
        if( inserted ) {
            it->second = dominant_urban_city( tile );
        }
        has_last = true;
        last_om = om;
        last_city = it->second;
        return last_city;
    }
};

bool route_touches_urban_box( const wide_route &route, int margin )
{
    const point min_ms( std::min( route.begin.x, route.end.x ) - 1,
                        std::min( route.begin.y, route.end.y ) - 1 );
    const point max_ms( std::max( route.begin.x, route.end.x ) + 1,
                        std::max( route.begin.y, route.end.y ) + 1 );
    return urban_footprint_intersects_box( project_to<coords::omt>( point_abs_ms( min_ms ) ),
                                           project_to<coords::omt>( point_abs_ms( max_ms ) ),
                                           margin );
}

void collect_urban_viaduct_routes( viaduct_graph &graph )
{
    urban_footprint_cursor footprint( 4 );
    visit_all_roads( [&]( const road_segment & seg ) {
        if( seg.lanes < 4 || seg.begin == seg.end ) {
            return;
        }
        const point offset = point( SEEX, SEEY ) + highway_alignment( seg );
        wide_route route{ seg.begin *road_span + offset, seg.end *road_span + offset,
                          seg.lanes, true };
        const point delta = route.end - route.begin;
        if( std::abs( delta.x ) >= std::abs( delta.y ) ? delta.x < 0 : delta.y < 0 ) {
            std::swap( route.begin, route.end );
        }
        if( !route_touches_urban_box( route, 4 ) ) {
            return;
        }
        const highway_stroke st = make_highway_stroke( route );
        if( st.length < 1.0 ) {
            return;
        }
        const int check_steps = std::max( 1,
                                          static_cast<int>( std::ceil( st.length / ( road_span / 2.0 ) ) ) );
        for( int s = 0; s <= check_steps; ++s ) {
            const double along = std::min( s * ( road_span / 2.0 ), st.length );
            const point pt = route.begin + point( std::lround( along * st.east ),
                                                  std::lround( along * st.south ) );
            if( footprint.test( project_to<coords::omt>( point_abs_ms( pt ) ) ) ) {
                graph.routes.push_back( route );
                graph.strokes.push_back( st );
                return;
            }
        }
    } );
}

void try_link_viaduct_pair( viaduct_graph &graph, std::size_t i, std::size_t k,
                            std::set<std::pair<std::size_t, std::size_t>> &linked_pairs )
{
    if( k <= i || !linked_pairs.emplace( i, k ).second ) {
        return;
    }
    const std::vector<wide_route> &routes = graph.routes;
    const std::vector<highway_stroke> &strokes = graph.strokes;
    const bool aligned = std::abs( strokes[i].east * strokes[k].east +
                                   strokes[i].south * strokes[k].south ) > 0.995;
    struct ep_pair {
        bool i_begin;
        bool k_begin;
        double dist;
    };
    const std::array<ep_pair, 4> pairs{{
            { true, true, std::hypot( routes[i].begin.x - routes[k].begin.x, routes[i].begin.y - routes[k].begin.y ) },
            { true, false, std::hypot( routes[i].begin.x - routes[k].end.x, routes[i].begin.y - routes[k].end.y ) },
            { false, true, std::hypot( routes[i].end.x - routes[k].begin.x, routes[i].end.y - routes[k].begin.y ) },
            { false, false, std::hypot( routes[i].end.x - routes[k].end.x, routes[i].end.y - routes[k].end.y ) }
        }};
    const ep_pair &best = *std::min_element( pairs.begin(), pairs.end(),
    []( const ep_pair & a, const ep_pair & b ) {
        return a.dist < b.dist;
    } );
    if( best.dist <= 20.0 ) {
        ( best.i_begin ? graph.links_begin[i] : graph.links_end[i] ).push_back( { k, aligned, best.k_begin } );
        ( best.k_begin ? graph.links_begin[k] : graph.links_end[k] ).push_back( { i, aligned, best.i_begin } );
    }
}

void build_viaduct_endpoint_links( viaduct_graph &graph )
{
    const std::size_t n = graph.routes.size();
    graph.links_begin.assign( n, {} );
    graph.links_end.assign( n, {} );
    constexpr int ep_cell = 64;
    std::unordered_map<point, std::vector<std::size_t>> ep_grid;
    for( std::size_t i = 0; i < n; ++i ) {
        const point c_begin = divide_xy_round_to_minus_infinity( graph.routes[i].begin, ep_cell );
        const point c_end = divide_xy_round_to_minus_infinity( graph.routes[i].end, ep_cell );
        ep_grid[c_begin].push_back( i );
        if( c_end != c_begin ) {
            ep_grid[c_end].push_back( i );
        }
    }
    std::set<std::pair<std::size_t, std::size_t>> linked_pairs;
    for( std::size_t i = 0; i < n; ++i ) {
        for( const point &ep : {
                 graph.routes[i].begin, graph.routes[i].end
             } ) {
            const point cell = divide_xy_round_to_minus_infinity( ep, ep_cell );
            for( int dy = -1; dy <= 1; ++dy ) {
                for( int dx = -1; dx <= 1; ++dx ) {
                    const auto found = ep_grid.find( cell + point( dx, dy ) );
                    if( found == ep_grid.end() ) {
                        continue;
                    }
                    for( std::size_t k : found->second ) {
                        try_link_viaduct_pair( graph, i, k, linked_pairs );
                    }
                }
            }
        }
    }
}

bool route_touches_city( const viaduct_graph &graph, std::size_t idx, std::size_t city_idx,
                         dominant_city_cursor &city_cache )
{
    if( !route_touches_urban_box( graph.routes[idx], 4 ) ) {
        return false;
    }
    const highway_stroke &st = graph.strokes[idx];
    const int check_steps = std::max( 1,
                                      static_cast<int>( std::ceil( st.length / ( road_span / 2.0 ) ) ) );
    urban_footprint_cursor footprint( 4 );
    for( int s = 0; s <= check_steps; ++s ) {
        const double along = std::min( s * ( road_span / 2.0 ), st.length );
        const point pt = graph.routes[idx].begin + point( std::lround( along * st.east ),
                         std::lround( along * st.south ) );
        const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( pt ) );
        if( footprint.test( tile ) && city_cache.at( tile ) == city_idx ) {
            return true;
        }
    }
    return false;
}

bool corridor_elevated_at( const viaduct_graph &graph, std::size_t idx, point_abs_omt tile,
                           dominant_city_cursor &city_cache,
                           std::map<std::pair<std::size_t, std::size_t>, bool> &chain_city_elevated )
{
    const std::optional<std::size_t> city = city_cache.at( tile );
    if( !city ) {
        return false;
    }
    const auto cached = chain_city_elevated.find( { idx, *city } );
    if( cached != chain_city_elevated.end() ) {
        return cached->second;
    }
    std::vector<std::size_t> comp{ idx };
    std::unordered_set<std::size_t> visited{ idx };
    for( std::size_t cur = 0; cur < comp.size(); ++cur ) {
        const std::size_t u = comp[cur];
        const highway_stroke &su = graph.strokes[u];
        const auto explore = [&]( const std::vector<viaduct_seg_link> &adj ) {
            for( const viaduct_seg_link &lk : adj ) {
                if( visited.count( lk.other ) ) {
                    continue;
                }
                const highway_stroke &sv = graph.strokes[lk.other];
                if( std::abs( su.east * sv.east + su.south * sv.south ) > 0.85 &&
                    route_touches_city( graph, lk.other, *city, city_cache ) ) {
                    visited.insert( lk.other );
                    comp.push_back( lk.other );
                }
            }
        };
        explore( graph.links_begin[u] );
        explore( graph.links_end[u] );
    }
    std::sort( comp.begin(), comp.end(), [&]( std::size_t a_idx, std::size_t b_idx ) {
        return std::tie( graph.routes[a_idx].begin, graph.routes[a_idx].end ) <
               std::tie( graph.routes[b_idx].begin, graph.routes[b_idx].end );
    } );
    double sum_dx = 0.0;
    double sum_dy = 0.0;
    for( std::size_t member : comp ) {
        const double dx = graph.routes[member].end.x - graph.routes[member].begin.x;
        const double dy = graph.routes[member].end.y - graph.routes[member].begin.y;
        const double sign = ( sum_dx * dx + sum_dy * dy < 0.0 ) ? -1.0 : 1.0;
        sum_dx += sign * dx;
        sum_dy += sign * dy;
    }
    const bool elevated = urban_viaduct_for_city( *city, std::abs( sum_dy ) > std::abs( sum_dx ) );
    for( std::size_t member : comp ) {
        chain_city_elevated[ { member, *city }] = elevated;
    }
    return elevated;
}

using interval_list = std::vector<std::vector<std::pair<double, double>>>;

interval_list scan_viaduct_intervals( const viaduct_graph &graph )
{
    const std::size_t n = graph.routes.size();
    interval_list seg_intervals( n );
    std::map<std::pair<std::size_t, std::size_t>, bool> chain_city_elevated;
    urban_footprint_cursor footprint( 2 );
    dominant_city_cursor city_cache;
    for( std::size_t i = 0; i < n; ++i ) {
        const wide_route &route = graph.routes[i];
        if( !route_touches_urban_box( route, 2 ) ) {
            continue;
        }
        const highway_stroke &stroke = graph.strokes[i];
        constexpr double step_len = road_span / 2.0;
        const int steps = std::max( 1, static_cast<int>( std::ceil( stroke.length / step_len ) ) );
        bool inside = false;
        double run_start = 0.0;
        int gap_steps = 0;
        for( int s = 0; s <= steps; ++s ) {
            const double along = std::min( s * step_len, stroke.length );
            const point pt = route.begin + point( std::lround( along * stroke.east ),
                                                  std::lround( along * stroke.south ) );
            const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( pt ) );
            const bool active = footprint.test( tile ) &&
                                corridor_elevated_at( graph, i, tile, city_cache, chain_city_elevated );
            if( active ) {
                if( !inside ) {
                    inside = true;
                    run_start = along;
                }
                gap_steps = 0;
            } else if( inside && ++gap_steps > 6 ) {
                const double run_end = std::max( run_start, ( s - gap_steps ) * step_len );
                if( run_end - run_start >= 4.0 * road_span ) {
                    seg_intervals[i].emplace_back( run_start, run_end );
                }
                inside = false;
            }
        }
        if( inside ) {
            seg_intervals[i].emplace_back( run_start, stroke.length );
        }
    }
    return seg_intervals;
}

bool continues_elevated_at( const viaduct_graph &graph, const interval_list &seg_intervals,
                            std::size_t idx, bool at_begin )
{
    const auto endpoint_has_deck = [&]( std::size_t id, bool at_beg ) {
        const double len = graph.strokes[id].length;
        return std::any_of( seg_intervals[id].begin(), seg_intervals[id].end(),
        [at_beg, len]( const std::pair<double, double> &iv ) {
            return at_beg ? ( iv.first <= 1.0 ) : ( iv.second >= len - 1.0 );
        } );
    };
    const auto &adj = at_begin ? graph.links_begin[idx] : graph.links_end[idx];
    return std::any_of( adj.begin(), adj.end(), [&]( const viaduct_seg_link & lk ) {
        return lk.aligned && endpoint_has_deck( lk.other, lk.touches_other_begin );
    } );
}

using viaduct_chain_rank = std::tuple<unsigned, double, std::pair<point, point>>;

viaduct_chain_rank compute_viaduct_chain_rank( const viaduct_graph &graph, std::size_t seed,
        std::vector<std::optional<viaduct_chain_rank>> &cache )
{
    if( cache[seed] ) {
        return *cache[seed];
    }
    std::vector<std::size_t> comp{ seed };
    std::unordered_set<std::size_t> visited{ seed };
    unsigned max_lanes = 0;
    double total_len = 0.0;
    std::pair<point, point> min_ep = canonical_route_endpoints( graph.routes[seed] );
    for( std::size_t cur = 0; cur < comp.size(); ++cur ) {
        const std::size_t u = comp[cur];
        const highway_stroke &su = graph.strokes[u];
        max_lanes = std::max( max_lanes, graph.routes[u].lanes );
        total_len += su.length;
        min_ep = std::min( min_ep, canonical_route_endpoints( graph.routes[u] ) );
        const auto explore = [&]( const std::vector<viaduct_seg_link> &adj ) {
            for( const viaduct_seg_link &lk : adj ) {
                if( !lk.aligned || visited.count( lk.other ) ) {
                    continue;
                }
                const highway_stroke &sv = graph.strokes[lk.other];
                if( std::abs( su.east * sv.east + su.south * sv.south ) > 0.85 ) {
                    visited.insert( lk.other );
                    comp.push_back( lk.other );
                }
            }
        };
        explore( graph.links_begin[u] );
        explore( graph.links_end[u] );
    }
    // Larger lanes and longer aligned corridor win; smaller canonical endpoints break ties.
    const viaduct_chain_rank rank{ max_lanes, total_len,
                                   std::make_pair( point( -min_ep.first.x, -min_ep.first.y ),
                                           point( -min_ep.second.x, -min_ep.second.y ) ) };
    for( std::size_t member : comp ) {
        cache[member] = rank;
    }
    return rank;
}

bool interval_touches_end( const viaduct_graph &graph, const interval_list &seg_intervals,
                           std::size_t id, bool at_beg )
{
    const double len = graph.strokes[id].length;
    return std::any_of( seg_intervals[id].begin(), seg_intervals[id].end(),
    [at_beg, len]( const std::pair<double, double> &iv ) {
        return at_beg ? ( iv.first <= 1.0 ) : ( iv.second >= len - 1.0 );
    } );
}

void merge_segment_intervals( std::vector<std::pair<double, double>> &dst,
                              const std::vector<std::pair<double, double>> &added )
{
    if( added.empty() ) {
        return;
    }
    dst.insert( dst.end(), added.begin(), added.end() );
    std::sort( dst.begin(), dst.end() );
    std::vector<std::pair<double, double>> merged;
    for( const auto &iv : dst ) {
        if( merged.empty() || iv.first > merged.back().second + 1.0 ) {
            merged.push_back( iv );
        } else {
            merged.back().second = std::max( merged.back().second, iv.second );
        }
    }
    dst = std::move( merged );
}

void elevate_aligned_run_in_city( const viaduct_graph &graph, interval_list &seg_intervals,
                                  std::size_t seed, bool seed_at_begin )
{
    std::vector<std::size_t> queue{ seed };
    std::unordered_set<std::size_t> seen{ seed };
    const auto hub_pt = seed_at_begin ? graph.routes[seed].begin : graph.routes[seed].end;
    const std::optional<std::size_t> hub_city =
        dominant_urban_city( project_to<coords::omt>( point_abs_ms( hub_pt ) ) );
    if( !hub_city ) {
        return;
    }
    for( std::size_t q = 0; q < queue.size(); ++q ) {
        const std::size_t idx = queue[q];
        const wide_route &route = graph.routes[idx];
        const highway_stroke &stroke = graph.strokes[idx];
        constexpr double step_len = road_span / 2.0;
        const int steps = std::max( 1, static_cast<int>( std::ceil( stroke.length / step_len ) ) );
        std::vector<std::pair<double, double>> found;
        bool inside = false;
        double run_start = 0.0;
        int gap_steps = 0;
        for( int s = 0; s <= steps; ++s ) {
            const double along = std::min( s * step_len, stroke.length );
            const point pt = route.begin + point( std::lround( along * stroke.east ),
                                                  std::lround( along * stroke.south ) );
            const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( pt ) );
            const bool active = in_urban_footprint( tile, 2 ) &&
                                dominant_urban_city( tile ) == hub_city;
            if( active ) {
                if( !inside ) {
                    inside = true;
                    run_start = along;
                }
                gap_steps = 0;
            } else if( inside && ++gap_steps > 6 ) {
                const double run_end = std::max( run_start, ( s - gap_steps ) * step_len );
                if( run_end - run_start >= 4.0 * road_span ) {
                    found.emplace_back( run_start, run_end );
                }
                inside = false;
            }
        }
        if( inside ) {
            found.emplace_back( run_start, stroke.length );
        }
        merge_segment_intervals( seg_intervals[idx], found );
        if( interval_touches_end( graph, seg_intervals, idx, true ) ) {
            for( const viaduct_seg_link &lk : graph.links_begin[idx] ) {
                if( lk.aligned && seen.insert( lk.other ).second ) {
                    queue.push_back( lk.other );
                }
            }
        }
        if( interval_touches_end( graph, seg_intervals, idx, false ) ) {
            for( const viaduct_seg_link &lk : graph.links_end[idx] ) {
                if( lk.aligned && seen.insert( lk.other ).second ) {
                    queue.push_back( lk.other );
                }
            }
        }
    }
}

void elevate_urban_hub_winners( const viaduct_graph &graph, interval_list &seg_intervals,
                                std::vector<std::optional<viaduct_chain_rank>> &ranks )
{
    const std::size_t n = graph.routes.size();
    for( std::size_t i = 0; i < n; ++i ) {
        for( const bool at_beg : {
                 true, false
             } ) {
            const point hub_pt = at_beg ? graph.routes[i].begin : graph.routes[i].end;
            if( !in_urban_footprint( project_to<coords::omt>( point_abs_ms( hub_pt ) ), 2 ) ) {
                continue;
            }
            const auto &adj = at_beg ? graph.links_begin[i] : graph.links_end[i];
            for( const viaduct_seg_link &lk : adj ) {
                if( lk.aligned || lk.other < i ) {
                    continue;
                }
                if( interval_touches_end( graph, seg_intervals, i, at_beg ) ||
                    interval_touches_end( graph, seg_intervals, lk.other, lk.touches_other_begin ) ) {
                    continue;
                }
                const auto ri = compute_viaduct_chain_rank( graph, i, ranks );
                const auto rk = compute_viaduct_chain_rank( graph, lk.other, ranks );
                if( ri >= rk ) {
                    elevate_aligned_run_in_city( graph, seg_intervals, i, at_beg );
                } else {
                    elevate_aligned_run_in_city( graph, seg_intervals, lk.other,
                                                 lk.touches_other_begin );
                }
            }
        }
    }
}

void erase_viaduct_run( const viaduct_graph &graph, interval_list &seg_intervals,
                        std::size_t seed, bool seed_at_begin )
{
    std::vector<std::pair<std::size_t, bool>> queue{ { seed, seed_at_begin } };
    std::set<std::pair<std::size_t, bool>> seen{ { seed, seed_at_begin } };
    while( !queue.empty() ) {
        const auto [idx, at_beg] = queue.back();
        queue.pop_back();
        const double len = graph.strokes[idx].length;
        bool reached_opposite = false;
        std::vector<std::pair<double, double>> kept;
        for( const auto &iv : seg_intervals[idx] ) {
            const bool touches = at_beg ? ( iv.first <= 1.0 ) : ( iv.second >= len - 1.0 );
            if( touches ) {
                if( at_beg ? ( iv.second >= len - 1.0 ) : ( iv.first <= 1.0 ) ) {
                    reached_opposite = true;
                }
                continue;
            }
            kept.push_back( iv );
        }
        seg_intervals[idx] = std::move( kept );
        if( !reached_opposite ) {
            continue;
        }
        const auto &opp_adj = at_beg ? graph.links_end[idx] : graph.links_begin[idx];
        for( const viaduct_seg_link &lk : opp_adj ) {
            if( lk.aligned && seen.emplace( lk.other, lk.touches_other_begin ).second ) {
                queue.emplace_back( lk.other, lk.touches_other_begin );
            }
        }
    }
}

void resolve_viaduct_hub_conflicts( const viaduct_graph &graph, interval_list &seg_intervals )
{
    const std::size_t n = graph.routes.size();
    std::vector<std::optional<viaduct_chain_rank>> ranks( n );
    elevate_urban_hub_winners( graph, seg_intervals, ranks );
    struct conflict_edge {
        viaduct_chain_rank winner_rank;
        std::size_t winner;
        bool winner_at_begin;
        std::size_t loser;
        bool loser_at_begin;
    };
    std::vector<conflict_edge> conflicts;
    for( std::size_t i = 0; i < n; ++i ) {
        for( const bool at_beg : {
                 true, false
             } ) {
            if( !interval_touches_end( graph, seg_intervals, i, at_beg ) ) {
                continue;
            }
            const auto &adj = at_beg ? graph.links_begin[i] : graph.links_end[i];
            for( const viaduct_seg_link &lk : adj ) {
                if( lk.aligned || lk.other < i ||
                    !interval_touches_end( graph, seg_intervals, lk.other,
                                           lk.touches_other_begin ) ) {
                    continue;
                }
                const auto ri = compute_viaduct_chain_rank( graph, i, ranks );
                const auto rk = compute_viaduct_chain_rank( graph, lk.other, ranks );
                if( ri >= rk ) {
                    conflicts.push_back( { ri, i, at_beg, lk.other, lk.touches_other_begin } );
                } else {
                    conflicts.push_back( { rk, lk.other, lk.touches_other_begin, i, at_beg } );
                }
            }
        }
    }
    std::sort( conflicts.begin(), conflicts.end(),
    []( const conflict_edge & a, const conflict_edge & b ) {
        if( a.winner_rank != b.winner_rank ) {
            return a.winner_rank > b.winner_rank;
        }
        return std::tie( a.winner, a.winner_at_begin, a.loser, a.loser_at_begin ) <
               std::tie( b.winner, b.winner_at_begin, b.loser, b.loser_at_begin );
    } );
    for( const conflict_edge &edge : conflicts ) {
        // Re-check dynamically so a grounded winner never causes cascading false deletions.
        if( !interval_touches_end( graph, seg_intervals, edge.winner, edge.winner_at_begin ) ||
            !interval_touches_end( graph, seg_intervals, edge.loser, edge.loser_at_begin ) ) {
            continue;
        }
        erase_viaduct_run( graph, seg_intervals, edge.loser, edge.loser_at_begin );
    }
}

void trim_viaduct_bend_intervals( const viaduct_graph &graph, interval_list &seg_intervals )
{
    const std::size_t n = graph.routes.size();
    const auto has_angled = [&]( std::size_t idx, bool at_begin ) {
        const auto &adj = at_begin ? graph.links_begin[idx] : graph.links_end[idx];
        return std::any_of( adj.begin(), adj.end(), []( const viaduct_seg_link & lk ) {
            return !lk.aligned;
        } );
    };
    for( int pass = 0; pass < 32; ++pass ) {
        bool changed = false;
        for( std::size_t i = 0; i < n; ++i ) {
            if( seg_intervals[i].empty() ) {
                continue;
            }
            const highway_stroke &stroke = graph.strokes[i];
            const double bend_margin = urban_viaduct_ramp + stroke.half_width + highway_shoulder + road_span;
            const bool cont_beg = continues_elevated_at( graph, seg_intervals, i, true );
            const bool cont_end = continues_elevated_at( graph, seg_intervals, i, false );
            const bool angled_beg = has_angled( i, true );
            const bool angled_end = has_angled( i, false );
            std::vector<std::pair<double, double>> kept;
            for( auto iv : seg_intervals[i] ) {
                const auto orig = iv;
                const bool at_beg = iv.first <= 1.0 && cont_beg;
                const bool at_end = iv.second >= stroke.length - 1.0 && cont_end;
                if( !at_beg && angled_beg && iv.first < bend_margin ) {
                    iv.first = bend_margin;
                }
                if( !at_end && angled_end && iv.second > stroke.length - bend_margin ) {
                    iv.second = stroke.length - bend_margin;
                }
                const double min_len = ( at_beg || at_end ) ? road_span : 2.0 * road_span;
                if( iv.second - iv.first >= min_len ) {
                    kept.push_back( iv );
                    changed = changed || std::abs( iv.first - orig.first ) > 0.5 ||
                              std::abs( iv.second - orig.second ) > 0.5;
                } else {
                    changed = true;
                }
            }
            seg_intervals[i] = std::move( kept );
        }
        if( !changed ) {
            break;
        }
    }
}

void emit_viaduct_chunks( const viaduct_graph &graph, const interval_list &seg_intervals,
                          urban_viaduct_registry &result )
{
    for( std::size_t i = 0; i < graph.routes.size(); ++i ) {
        const wide_route &route = graph.routes[i];
        const highway_stroke &stroke = graph.strokes[i];
        const auto rkey = canonical_route_endpoints( route );
        for( const auto &iv : seg_intervals[i] ) {
            const bool cont_low = iv.first <= 1.0 && continues_elevated_at( graph, seg_intervals, i, true );
            const bool cont_high = iv.second >= stroke.length - 1.0 &&
                                   continues_elevated_at( graph, seg_intervals, i, false );
            const double miter_pad = stroke.half_width + highway_shoulder;
            const double base_low = cont_low ? -miter_pad : iv.first;
            const double base_high = cont_high ? stroke.length + miter_pad : iv.second;
            const double total_len = base_high - base_low;
            const int chunks = std::max( 1,
                                         static_cast<int>( std::ceil( total_len / max_urban_viaduct_chunk ) ) );
            const double chunk_len = total_len / chunks;
            for( int c = 0; c < chunks; ++c ) {
                wide_bridge_span vspan;
                vspan.overpass = true;
                vspan.follow_terrain = true;
                vspan.clearance = 5.0;
                vspan.east = stroke.east;
                vspan.south = stroke.south;
                const double s_origin = vspan.station( route.begin );
                const double normal = vspan.across( route.begin );
                vspan.low = s_origin + base_low + c * chunk_len - ( c == 0 ? 0.0 : 2.0 );
                vspan.high = s_origin + base_low + ( c + 1 ) * chunk_len + ( c + 1 == chunks ? 0.0 : 2.0 );
                vspan.across_low = normal - stroke.half_width - highway_shoulder;
                vspan.across_high = normal + stroke.half_width + highway_shoulder;
                vspan.has_low_ramp = c == 0 && !cont_low;
                vspan.has_high_ramp = c + 1 == chunks && !cont_high;
                vspan.low_approach = vspan.has_low_ramp ? urban_viaduct_ramp : 0.0;
                vspan.high_approach = vspan.has_high_ramp ? urban_viaduct_ramp : 0.0;
                const point mid_pt = vspan.at( ( vspan.low + vspan.high ) / 2.0 );
                result.intervals_by_route[rkey].emplace_back( vspan.low, vspan.high );
                const double s_min = vspan.low - vspan.low_approach;
                const double s_max = vspan.high + vspan.high_approach;
                const auto corner = [&]( double s, double ac ) {
                    return point( std::lround( s * vspan.east - ac * vspan.south ),
                                  std::lround( s * vspan.south + ac * vspan.east ) );
                };
                const std::array<point, 4> corners = {
                    corner( s_min, vspan.across_low ),
                    corner( s_min, vspan.across_high ),
                    corner( s_max, vspan.across_low ),
                    corner( s_max, vspan.across_high ),
                };
                int min_x = corners[0].x;
                int max_x = corners[0].x;
                int min_y = corners[0].y;
                int max_y = corners[0].y;
                for( const point &cp : corners ) {
                    min_x = std::min( min_x, cp.x );
                    max_x = std::max( max_x, cp.x );
                    min_y = std::min( min_y, cp.y );
                    max_y = std::max( max_y, cp.y );
                }
                const point min_omt = project_to<coords::omt>( point_abs_ms( min_x, min_y ) ).raw();
                const point max_omt = project_to<coords::omt>( point_abs_ms( max_x, max_y ) ).raw();
                const point min_bucket = divide_xy_round_to_minus_infinity( min_omt, 64 ) * 64;
                const point max_bucket = divide_xy_round_to_minus_infinity( max_omt, 64 ) * 64;
                for( int by = min_bucket.y; by <= max_bucket.y; by += 64 ) {
                    for( int bx = min_bucket.x; bx <= max_bucket.x; bx += 64 ) {
                        result.by_bucket[point( bx, by )].push_back( { vspan, route, mid_pt } );
                    }
                }
            }
        }
    }
}

urban_viaduct_registry build_urban_viaduct_registry()
{
    viaduct_graph graph;
    collect_urban_viaduct_routes( graph );
    build_viaduct_endpoint_links( graph );
    interval_list seg_intervals = scan_viaduct_intervals( graph );
    resolve_viaduct_hub_conflicts( graph, seg_intervals );
    trim_viaduct_bend_intervals( graph, seg_intervals );
    urban_viaduct_registry result;
    emit_viaduct_chunks( graph, seg_intervals, result );
    return result;
}
} // namespace

const urban_viaduct_registry &get_urban_viaduct_registry()
{
    static const urban_viaduct_registry registry = build_urban_viaduct_registry();
    return registry;
}

} // namespace north_america::transport_detail
