#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "sim/world/world_runtime.h"

namespace north_america::transport_detail
{
namespace
{

std::vector<point> reconstruct_ramp_path( point_abs_omt origin, point start, point goal,
        point terminal, point min_p, int win_w,
        const std::vector<int> &previous )
{
    const auto center = [origin]( point p ) {
        return ( origin.raw() + p ) * road_span + point( SEEX, SEEY );
    };
    const auto windex = [min_p, win_w]( point p ) {
        return ( p.y - min_p.y ) * win_w + ( p.x - min_p.x );
    };
    std::vector<point> path;
    for( point next = goal; next != start; ) {
        path.push_back( center( next ) );
        const int parent = previous[windex( next )];
        next = point( min_p.x + parent % win_w, min_p.y + parent / win_w );
    }
    path.push_back( center( start ) );
    path.push_back( terminal );
    std::reverse( path.begin(), path.end() );
    if( path.back() != center( goal ) ) {
        path.push_back( center( goal ) );
    }
    std::vector<point> simplified;
    for( const point &next : path ) {
        if( simplified.size() >= 2 ) {
            const point a = simplified.back() - simplified[simplified.size() - 2];
            const point b = next - simplified.back();
            if( a.x * b.y == a.y * b.x && a.x * b.x + a.y * b.y > 0 ) {
                simplified.pop_back();
            }
        }
        if( simplified.empty() || simplified.back() != next ) {
            simplified.push_back( next );
        }
    }
    return simplified;
}

std::vector<point> search_graded_ramp_path( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, point start, point terminal, point min_p, point max_p, int width,
        const std::vector<unsigned char> &state, double max_grade, bool enforce_grade,
        bool &grade_blocked )
{
    const int win_w = max_p.x - min_p.x + 1;
    const int win_h = max_p.y - min_p.y + 1;
    const auto windex = [min_p, win_w]( point p ) {
        return ( p.y - min_p.y ) * win_w + ( p.x - min_p.x );
    };
    struct ramp_node {
        point pos;
        point prev_step;
        int g;
        bool operator<( const ramp_node &rhs ) const {
            return g > rhs.g;
        }
    };
    constexpr int inf = std::numeric_limits<int>::max();
    std::vector<int> best_g( win_w * win_h, inf );
    std::vector<int> previous( win_w * win_h, -1 );
    std::vector<unsigned char> closed( win_w * win_h, 0 );
    std::priority_queue<ramp_node> pending;
    const int start_widx = windex( start );
    best_g[start_widx] = 0;
    previous[start_widx] = start_widx;
    pending.push( { start, point::zero, 0 } );
    ( void )width;
    const bool grade_roads = elevation_active( world );
    while( !pending.empty() ) {
        const ramp_node cur = pending.top();
        pending.pop();
        const point p = cur.pos;
        const int pidx = windex( p );
        if( closed[pidx] ) {
            continue;
        }
        closed[pidx] = 1;
        if( state[pidx] == 2 ) {
            return reconstruct_ramp_path( origin, start, p, terminal, min_p, win_w, previous );
        }
        for( const tripoint &offset : eight_horizontal_neighbors ) {
            const point step = offset.xy();
            const point next = p + step;
            if( next.x < min_p.x || next.x > max_p.x || next.y < min_p.y || next.y > max_p.y ) {
                continue;
            }
            const int nidx = windex( next );
            if( state[nidx] == 0 || closed[nidx] ||
                ( step.x != 0 && step.y != 0 &&
                  ( state[windex( p + point( step.x, 0 ) )] == 0 ||
                    state[windex( p + point( 0, step.y ) )] == 0 ) ) ) {
                continue;
            }
            int step_cost = step.x != 0 && step.y != 0 ? 14 : 10;
            if( cur.prev_step != point::zero && cur.prev_step != step ) {
                step_cost += 6;
            }
            if( grade_roads ) {
                const double grade = road_edge_grade( world, origin + p, origin + next );
                if( enforce_grade && grade > max_grade ) {
                    grade_blocked = true;
                    continue;
                }
                step_cost += static_cast<int>( std::lround( std::min( 40000.0, grade * grade * 12000.0 ) ) );
            }
            if( cur.g <= inf - step_cost && cur.g + step_cost < best_g[nidx] ) {
                best_g[nidx] = cur.g + step_cost;
                previous[nidx] = pidx;
                pending.push( { next, step, best_g[nidx] } );
            }
        }
    }
    return {};
}
} // namespace

std::vector<point> rural_ramp_road( const ccb::sim::WorldRuntime *const world, point terminal,
                                    const wide_route &highway, point_abs_omt origin, int width,
                                    const std::vector<road_cell> &network,
                                    const std::vector<terrain> &water )
{
    const highway_stroke axis = make_highway_stroke( highway );
    const point from_highway = terminal - highway.begin;
    const double side = from_highway.y * axis.east - from_highway.x * axis.south;
    const double clearance = axis.half_width + highway_shoulder + road_span;
    const point start = project_to<coords::omt>( point_abs_ms( terminal ) ).raw() - origin.raw();
    constexpr int radius = 64;
    if( start.x < 1 || start.y < 1 || start.x >= width - 1 || start.y >= width - 1 ||
        water[start.y * width + start.x] != terrain::land ) {
        return {};
    }
    const point min_p( std::max( 1, start.x - radius ), std::max( 1, start.y - radius ) );
    const point max_p( std::min( width - 2, start.x + radius ),
                       std::min( width - 2, start.y + radius ) );
    const int win_w = max_p.x - min_p.x + 1;
    const int win_h = max_p.y - min_p.y + 1;
    std::vector<unsigned char> state( win_w * win_h, 0 );
    bool has_target = false;
    for( int y = min_p.y; y <= max_p.y; ++y ) {
        for( int x = min_p.x; x <= max_p.x; ++x ) {
            const point p( x, y );
            const int pidx = y * width + x;
            const road_cell &cell = network[pidx];
            if( water[pidx] != terrain::land || cell.mapped_wide_connections != 0 ) {
                continue;
            }
            const point offset = ( origin.raw() + p ) * road_span + point( SEEX, SEEY ) - highway.begin;
            if( ( offset.y * axis.east - offset.x * axis.south ) * side <= 0 ||
                highway_distance( axis, offset.x, offset.y ) < clearance ) {
                continue;
            }
            const bool is_target = ( cell.street_connections | cell.mapped_narrow_connections ) != 0;
            state[( y - min_p.y ) * win_w + ( x - min_p.x )] = is_target ? 2 : 1;
            has_target = has_target || is_target;
        }
    }
    if( !has_target ) {
        return {};
    }
    if( elevation_active( world ) ) {
        bool blocked = false;
        if( std::vector<point> gentle = search_graded_ramp_path(
                                            world, origin, start, terminal, min_p, max_p, width,
                                            state, 0.12, true, blocked ); !gentle.empty() ) {
            return gentle;
        }
        if( !blocked ) {
            return {};
        }
        blocked = false;
        if( std::vector<point> steeper = search_graded_ramp_path(
                                             world, origin, start, terminal, min_p, max_p, width,
                                             state, 0.22, true, blocked ); !steeper.empty() ) {
            return steeper;
        }
        if( !blocked ) {
            return {};
        }
    }
    bool unused_blocked = false;
    return search_graded_ramp_path( world, origin, start, terminal, min_p, max_p, width, state,
                                    10.0, false, unused_blocked );
}

} // namespace north_america::transport_detail
