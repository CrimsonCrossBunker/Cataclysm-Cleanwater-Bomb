#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "sim/world/world_runtime.h"

static const oter_type_str_id oter_type_road( "road" );
static const oter_type_str_id oter_type_atlas_raised_bridge_deck( "atlas_raised_bridge_deck" );
static const oter_str_id oter_road_nesw_manhole( "road_nesw_manhole" );

namespace north_america::transport_detail
{
bool is_junction_road( const oter_id &terrain )
{
    return terrain && ( terrain->get_type_id() == oter_type_road || terrain == oter_road_nesw_manhole );
}

std::size_t road_links_at( const oter_id &terrain )
{
    return terrain == oter_road_nesw_manhole ? om_direction::bits : terrain->get_line();
}

bool is_urban_junction( overmapbuffer &omb, const tripoint_abs_omt &omt )
{
    if( in_urban_footprint( omt.xy() ) ) {
        return true;
    }
    const overmap_with_local_coords loc = omb.get_existing_om_global( omt );
    return loc && loc.om->is_in_city( loc.local );
}

bool is_underpass_crossroads( overmapbuffer &omb, const tripoint_abs_omt &omt )
{
    if( omt.z() != 0 ) {
        return false;
    }
    const oter_id deck = omb.ter_existing( tripoint_abs_omt( omt.xy(), 1 ) );
    if( !deck || deck->get_type_id() != oter_type_atlas_raised_bridge_deck ) {
        return false;
    }
    const oter_id center = omb.ter_existing( omt );
    if( !is_junction_road( center ) ) {
        return false;
    }
    const std::size_t links = without_service_lane_links( omb, omt, road_links_at( center ) );
    if( std::bitset<4>( links ).count() < 3 ) {
        return false;
    }
    // A deck above the crossing does not itself supply any ground-level approaches.
    for( const om_direction::type dir : om_direction::all ) {
        if( !om_lines::has_segment( links, dir ) ) {
            continue;
        }
        const oter_id arm = omb.ter_existing( omt + om_direction::displace( dir ) );
        if( !is_junction_road( arm ) ||
            !om_lines::has_segment( road_links_at( arm ), om_direction::opposite( dir ) ) ) {
            return false;
        }
    }
    return true;
}

namespace
{

constexpr int local_street_half_width = 8;

struct arm_seg {
    double x0 = 0.0;
    double y0 = 0.0;
    double dx = 0.0;
    double dy = 0.0;
    double len_sq = 0.0;
    double inv_len_sq = 0.0;
    double len = 0.0;
    double walked_before = 0.0;
};

struct arm_geom {
    std::array<arm_seg, 15> segs{};
    std::size_t seg_count = 0;
    double half_width = 0.0;
    double half_width_sq = 0.0;
    double p0_x = 0.0;
    double p0_y = 0.0;
    double heading_x = 0.0;
    double heading_y = 0.0;
    double heading_len = 0.0;
    double min_x = 0.0;
    double max_x = 0.0;
    double min_y = 0.0;
    double max_y = 0.0;
};

arm_geom build_arm_geom( const crossing_arm &arm )
{
    arm_geom g;
    g.half_width = arm.half_width;
    g.half_width_sq = static_cast<double>( arm.half_width ) * arm.half_width;
    if( !arm.path.empty() ) {
        g.p0_x = arm.path.front().x;
        g.p0_y = arm.path.front().y;
        g.min_x = g.max_x = g.p0_x;
        g.min_y = g.max_y = g.p0_y;
    }
    if( arm.path.size() >= 2 ) {
        g.heading_x = arm.path[1].x - arm.path.front().x;
        g.heading_y = arm.path[1].y - arm.path.front().y;
        g.heading_len = std::hypot( g.heading_x, g.heading_y );
    }
    double walked = 0.0;
    for( std::size_t i = 1; i < arm.path.size() && g.seg_count < g.segs.size(); ++i ) {
        const point p0 = arm.path[i - 1];
        const point p1 = arm.path[i];
        g.min_x = std::min( g.min_x, static_cast<double>( p1.x ) );
        g.max_x = std::max( g.max_x, static_cast<double>( p1.x ) );
        g.min_y = std::min( g.min_y, static_cast<double>( p1.y ) );
        g.max_y = std::max( g.max_y, static_cast<double>( p1.y ) );
        const double dx = p1.x - p0.x;
        const double dy = p1.y - p0.y;
        const double len_sq = dx * dx + dy * dy;
        if( len_sq == 0.0 ) {
            continue;
        }
        g.segs[g.seg_count++] = arm_seg{
            static_cast<double>( p0.x ), static_cast<double>( p0.y ),
            dx, dy, len_sq, 1.0 / len_sq, std::sqrt( len_sq ), walked
        };
        walked += g.segs[g.seg_count - 1].len;
    }
    return g;
}

inline bool aabb_within_limit_sq( const arm_geom &g, double x, double y, double limit_sq )
{
    const double dx = x < g.min_x ? g.min_x - x : ( x > g.max_x ? x - g.max_x : 0.0 );
    const double dy = y < g.min_y ? g.min_y - y : ( y > g.max_y ? y - g.max_y : 0.0 );
    return dx * dx + dy * dy < limit_sq;
}

inline bool ahead_of_junction( const arm_geom &g, double x, double y )
{
    return ( x - g.p0_x ) * g.heading_x + ( y - g.p0_y ) * g.heading_y >= 0.0;
}

inline bool arm_closer_than_sq( const arm_geom &g, double x, double y, double limit_sq )
{
    if( !aabb_within_limit_sq( g, x, y, limit_sq ) ) {
        return false;
    }
    for( std::size_t i = 0; i < g.seg_count; ++i ) {
        const arm_seg &s = g.segs[i];
        const double along = std::clamp( ( ( x - s.x0 ) * s.dx + ( y - s.y0 ) * s.dy ) * s.inv_len_sq,
                                         0.0, 1.0 );
        const double rx = x - s.x0 - along * s.dx;
        const double ry = y - s.y0 - along * s.dy;
        if( rx * rx + ry * ry < limit_sq ) {
            return true;
        }
    }
    return false;
}

inline bool arm_dist_and_station_lt_sq( const arm_geom &g, double x, double y, double limit_sq,
                                        double &out_station )
{
    if( !aabb_within_limit_sq( g, x, y, limit_sq ) ) {
        return false;
    }
    double best_sq = limit_sq;
    bool hit = false;
    for( std::size_t i = 0; i < g.seg_count; ++i ) {
        const arm_seg &s = g.segs[i];
        const double along = std::clamp( ( ( x - s.x0 ) * s.dx + ( y - s.y0 ) * s.dy ) * s.inv_len_sq,
                                         0.0, 1.0 );
        const double rx = x - s.x0 - along * s.dx;
        const double ry = y - s.y0 - along * s.dy;
        const double d2 = rx * rx + ry * ry;
        if( d2 < best_sq ) {
            best_sq = d2;
            out_station = s.walked_before + along * s.len;
            hit = true;
        }
    }
    return hit;
}

std::optional<crossing_frame> crossing_at( const crossing_arm &arm, double distance )
{
    for( std::size_t i = 1; i < arm.path.size(); ++i ) {
        const point delta = arm.path[i] - arm.path[i - 1];
        const double length = std::hypot( delta.x, delta.y );
        if( length > 0 && distance <= length ) {
            return crossing_frame{ arm.path[i - 1].x + distance *delta.x / length,
                                   arm.path[i - 1].y + distance *delta.y / length,
                                   delta.x / length, delta.y / length };
        }
        distance -= length;
    }
    return std::nullopt;
}

bool compute_crosswalk_curbs( const std::vector<arm_geom> &geoms, const crossing_arm &arm,
                              crossing_frame &frame )
{
    bool curbs = true;
    for( const int side : {
             -1, 1
             } ) {
        double edge = 0;
        for( const double offset : {
                 -2.0, 0.0, 2.0
                 } ) {
            double across = 0;
            for( int step = 0; ; ++step ) {
                across = step * 0.5;
                if( across > 2 * arm.half_width + highway_shoulder ) {
                    break;
                }
                const double px = frame.x + offset * frame.east - side * across * frame.south;
                const double py = frame.y + offset * frame.south + side * across * frame.east;
                if( std::none_of( geoms.begin(), geoms.end(), [px, py]( const arm_geom & other ) {
                return arm_closer_than_sq( other, px, py, other.half_width_sq );
                } ) ) {
                    break;
                }
            }
            curbs = curbs && across <= 2 * arm.half_width + highway_shoulder;
            edge = std::max( edge, across );
        }
        ( side < 0 ? frame.left : frame.right ) = edge;
    }
    return curbs;
}

bool is_crosswalk_frame_clear( const std::vector<arm_geom> &geoms, std::size_t index,
                               const crossing_frame &frame )
{
    for( std::size_t other = 0; other < geoms.size(); ++other ) {
        if( index == other ) {
            continue;
        }
        const double clear_r = geoms[other].half_width + 2.0;
        const double clear_r_sq = clear_r * clear_r;
        for( int step = 0; ; ++step ) {
            const double across = -frame.left + step * 2.0;
            if( across > frame.right ) {
                break;
            }
            for( const double offset : {
                     -2.0, 2.0
                     } ) {
                const double px = frame.x + offset * frame.east - frame.south * across;
                const double py = frame.y + offset * frame.south + frame.east * across;
                if( arm_closer_than_sq( geoms[other], px, py, clear_r_sq ) ) {
                    return false;
                }
            }
        }
    }
    return true;
}

std::optional<planned_crosswalk> plan_crosswalk( const std::vector<crossing_arm> &arms,
        const std::vector<arm_geom> &geoms, std::size_t index )
{
    const crossing_arm &arm = arms[index];
    for( int distance = 1; distance < 2 * road_span; ++distance ) {
        auto frame = crossing_at( arm, distance );
        if( !frame ) {
            break;
        }
        const auto before = crossing_at( arm, std::max( 0, distance - SEEX ) );
        const auto after = crossing_at( arm, distance + SEEX );
        if( before && after ) {
            const double east = after->x - before->x;
            const double south = after->y - before->y;
            const double length = std::hypot( east, south );
            if( length > 0 ) {
                frame->east = east / length;
                frame->south = south / length;
            }
        }
        if( compute_crosswalk_curbs( geoms, arm, *frame ) &&
            is_crosswalk_frame_clear( geoms, index, *frame ) ) {
            return planned_crosswalk{ *frame, static_cast<double>( distance ) };
        }
    }
    return std::nullopt;
}

std::shared_ptr<const crossing_plans> crosswalk_layouts( const ccb::sim::WorldRuntime *const world,
        const std::vector<crossing_arm> &arms, const std::vector<arm_geom> &geoms )
{
    std::string key;
    for( const crossing_arm &arm : arms ) {
        key += std::to_string( arm.half_width );
        key += ':';
        for( const point &p : arm.path ) {
            key += std::to_string( p.x ) + ',' + std::to_string( p.y ) + ';';
        }
        key += '|';
    }
    TransportWorldCache *const cache_owner = get_transport_cache( world );
    using plans_owner = std::shared_ptr<const crossing_plans>;
    if( cache_owner != nullptr ) {
        if( const auto found = cache_owner->get_locked( cache_owner->crosswalk_layouts, key,
                               plans_owner{} ) ) {
            return found;
        }
    }
    auto result = std::make_shared<crossing_plans>();
    result->reserve( arms.size() );
    for( std::size_t i = 0; i < arms.size(); ++i ) {
        result->push_back( plan_crosswalk( arms, geoms, i ) );
    }
    if( cache_owner != nullptr ) {
        cache_owner->insert_locked( cache_owner->crosswalk_layouts, 512, key, plans_owner( result ) );
    }
    return result;
}

std::optional<std::pair<std::pair<point, point>, point>> find_nearest_path_split(
            const std::map<point, std::vector<point>> &paths, point center )
{
    std::optional<std::pair<point, point>> segment;
    point projected;
    double nearest = highway_half_width( 4 ) / 2.0;
    for( const auto &entry : paths ) {
        for( const point &end : entry.second ) {
            const point delta = end - entry.first;
            const double length_squared = delta.x * delta.x + delta.y * delta.y;
            if( length_squared == 0 ) {
                continue;
            }
            const point offset = center - entry.first;
            const double fraction = ( offset.x * delta.x + offset.y * delta.y ) / length_squared;
            if( fraction <= 0 || fraction >= 1 ) {
                continue;
            }
            const double distance = std::hypot( offset.x - fraction * delta.x,
                                                offset.y - fraction * delta.y );
            const point candidate = entry.first + point( std::lround( fraction * delta.x ),
                                    std::lround( fraction * delta.y ) );
            if( candidate != entry.first && candidate != end && distance < nearest ) {
                nearest = distance;
                projected = candidate;
                segment = std::make_pair( entry.first, end );
            }
        }
    }
    if( !segment ) {
        return std::nullopt;
    }
    return std::make_pair( *segment, projected );
}

std::vector<crossing_arm> build_crosswalk_arms( const std::map<point, std::vector<point>> &paths,
        point center, const std::vector<point> &adj, std::size_t links, std::size_t wide )
{
    std::vector<crossing_arm> arms;
    std::size_t represented = 0;
    for( const point &first : adj ) {
        const point delta = first - center;
        const auto dir = std::abs( delta.x ) > std::abs( delta.y ) ?
                         ( delta.x > 0 ? om_direction::type::east : om_direction::type::west ) :
                         ( delta.y > 0 ? om_direction::type::south : om_direction::type::north );
        if( !om_lines::has_segment( wide, dir ) || om_lines::has_segment( represented, dir ) ) {
            continue;
        }
        represented = om_lines::set_segment( represented, dir );
        crossing_arm arm{ { center, first }, highway_half_width( 4 ) };
        while( arm.path.size() < 16 ) {
            const point current = arm.path.back();
            const auto next = paths.find( current );
            if( next == paths.end() ) {
                break;
            }
            const point previous = arm.path[arm.path.size() - 2];
            std::optional<point> continuation;
            for( const point &candidate : next->second ) {
                if( candidate == previous ) {
                    continue;
                }
                if( continuation && *continuation != candidate ) {
                    continuation.reset();
                    break;
                }
                continuation = candidate;
            }
            if( !continuation ||
                std::find( arm.path.begin(), arm.path.end(), *continuation ) != arm.path.end() ) {
                break;
            }
            arm.path.push_back( *continuation );
        }
        arms.push_back( std::move( arm ) );
    }
    for( const om_direction::type direction : om_direction::all ) {
        if( om_lines::has_segment( links & ~represented, direction ) ) {
            const int width = om_lines::has_segment( wide, direction ) ? highway_half_width( 4 ) :
                              local_street_half_width;
            arms.push_back( { { center, center + om_direction::displace( direction ).raw() * 4 * road_span }, width } );
        }
    }
    return arms;
}

std::vector<point> junction_path_neighbors( std::map<point, std::vector<point>> &paths,
        point &center )
{
    auto adjacent = paths.find( center );
    if( adjacent == paths.end() ) {
        const auto split = find_nearest_path_split( paths, center );
        if( split ) {
            center = split->second;
            for( const auto &ends : {
                     split->first, std::make_pair( split->first.second, split->first.first )
                 } ) {
                auto &neighbors = paths[ends.first];
                neighbors.erase( std::remove( neighbors.begin(), neighbors.end(), ends.second ),
                                 neighbors.end() );
                neighbors.push_back( center );
            }
            paths[center] = { split->first.first, split->first.second };
            adjacent = paths.find( center );
        }
    }
    return adjacent == paths.end() ? std::vector<point> {} :
           adjacent->second;
}

bool in_intersection_overlap( const std::vector<const arm_geom *> &arms, double x, double y )
{
    const arm_geom *first = nullptr;
    for( const arm_geom *arm : arms ) {
        if( !ahead_of_junction( *arm, x, y ) ||
            !arm_closer_than_sq( *arm, x, y, arm->half_width_sq ) ) {
            continue;
        }
        if( first == nullptr ) {
            first = arm;
            continue;
        }
        const double dot = first->heading_x * arm->heading_x + first->heading_y * arm->heading_y;
        if( std::abs( dot ) < 0.94 * first->heading_len * arm->heading_len ) {
            return true;
        }
    }
    return false;
}

void stamp_road_control( point local, crosswalk_tile control, junction_markings &marks )
{
    if( local.x >= 0 && local.x < road_span && local.y >= 0 && local.y < road_span ) {
        crosswalk_tile &mark = marks[local.y * road_span + local.x];
        mark = std::max( mark, control );
    }
}

void stamp_approach( const arm_geom &geom, const planned_crosswalk &crossing,
                     point origin, crosswalk_tile control, junction_markings &marks )
{
    const crossing_frame &frame = crossing.frame;
    // The driver's right curb is on the negative side of this outward-facing frame.
    const double curb = -frame.left - 1.5;
    const point sign( static_cast<int>( std::floor( frame.x + 3.5 * frame.east - curb * frame.south ) ),
                      static_cast<int>( std::floor( frame.y + 3.5 * frame.south + curb * frame.east ) ) );
    stamp_road_control( sign - origin, control, marks );
    double min_x = std::numeric_limits<double>::max();
    double max_x = -min_x;
    double min_y = min_x;
    double max_y = -min_x;
    const double expand = geom.half_width + 1.0;
    const double gap_end = crossing.distance + 5.0;
    for( std::size_t i = 0; i < geom.seg_count; ++i ) {
        const arm_seg &s = geom.segs[i];
        if( s.walked_before > gap_end ) {
            break;
        }
        min_x = std::min( min_x, std::min( s.x0, s.x0 + s.dx ) - expand );
        max_x = std::max( max_x, std::max( s.x0, s.x0 + s.dx ) + expand );
        min_y = std::min( min_y, std::min( s.y0, s.y0 + s.dy ) - expand );
        max_y = std::max( max_y, std::max( s.y0, s.y0 + s.dy ) + expand );
    }
    for( const double along : {
             -1.5, 4.5
             } ) {
        for( const double across : {
                 -frame.left - 0.5, frame.right + 0.5
                 } ) {
            const double cx = frame.x + along * frame.east - across * frame.south;
            const double cy = frame.y + along * frame.south + across * frame.east;
            min_x = std::min( min_x, cx );
            max_x = std::max( max_x, cx );
            min_y = std::min( min_y, cy );
            max_y = std::max( max_y, cy );
        }
    }
    const int col_lo = std::max( 0, static_cast<int>( std::floor( min_x - origin.x ) ) );
    const int col_hi = std::min( road_span - 1, static_cast<int>( std::ceil( max_x - origin.x ) ) );
    const int row_lo = std::max( 0, static_cast<int>( std::floor( min_y - origin.y ) ) );
    const int row_hi = std::min( road_span - 1, static_cast<int>( std::ceil( max_y - origin.y ) ) );
    if( col_lo > col_hi || row_lo > row_hi ) {
        return;
    }
    for( int row = row_lo; row <= row_hi; ++row ) {
        const double y = origin.y + row + 0.5;
        for( int col = col_lo; col <= col_hi; ++col ) {
            const double x = origin.x + col + 0.5;
            const double east = x - frame.x;
            const double south = y - frame.y;
            const double along = east * frame.east + south * frame.south;
            const double across = south * frame.east - east * frame.south;
            crosswalk_tile &mark = marks[row * road_span + col];
            double station = 0.0;
            if( ahead_of_junction( geom, x, y ) &&
                arm_dist_and_station_lt_sq( geom, x, y, geom.half_width_sq, station ) &&
                station <= gap_end ) {
                mark = std::max( mark, crosswalk_tile::junction );
            }
            if( across <= -frame.left || across >= frame.right ) {
                continue;
            }
            if( along >= -1 && along < 1 ) {
                const bool stripe = modulo( static_cast<int>( std::floor( across + frame.left ) ), 2 );
                mark = std::max( mark, stripe ? crosswalk_tile::zebra : crosswalk_tile::asphalt );
            } else if( along >= 3 && along < 4 ) {
                const auto stop = across < -1 ? crosswalk_tile::stop_line : crosswalk_tile::asphalt;
                mark = std::max( mark, stop );
            }
        }
    }
}

std::optional<om_direction::type> arterial_side_street( std::size_t links, std::size_t wide )
{
    if( std::bitset<4>( links ).count() != 3 || std::bitset<4>( wide ).count() != 2 ) {
        return std::nullopt;
    }
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( links & ~wide, dir ) &&
            om_lines::has_segment( wide, om_direction::turn_right( dir ) ) &&
            om_lines::has_segment( wide, om_direction::turn_left( dir ) ) ) {
            return dir;
        }
    }
    return std::nullopt;
}

constexpr int side_street_zebra_depth = 2;
constexpr int side_street_stop_depth = side_street_zebra_depth + 1;
constexpr int side_street_centerline_lead = 2;

crosswalk_tile side_street_mark_at( int depth, int across )
{
    if( depth < side_street_zebra_depth ) {
        const bool stripe = modulo( across + local_street_half_width, 2 ) != 0;
        return stripe ? crosswalk_tile::zebra : crosswalk_tile::asphalt;
    }
    if( depth == side_street_stop_depth && across <= 0 ) {
        return crosswalk_tile::stop_line;
    }
    if( depth > side_street_stop_depth && ( across == -1 || across == 0 ) ) {
        return crosswalk_tile::yellow_line;
    }
    return crosswalk_tile::asphalt;
}

void stamp_side_street_controls( point center, om_direction::type branch, point origin,
                                 junction_markings &marks )
{
    const point outward = om_direction::displace( branch ).raw();
    const point right = om_direction::displace( om_direction::turn_right( branch ) ).raw();
    // The centerline coordinates lie between cells. Select the first cell on
    // the branch side of the curb and keep both rows out of the through lanes.
    const point cell_corner( std::min( 0, outward.x + right.x ), std::min( 0, outward.y + right.y ) );
    const point mouth = center + outward * highway_half_width( 4 ) + cell_corner - origin;
    stamp_road_control( mouth + outward * side_street_stop_depth -
                        right * ( local_street_half_width + 2 ), crosswalk_tile::stop_sign, marks );
    // One clear row separates the zebra crossing from the stop bar, which
    // reaches across the double centerline. Bring the yellow stripes up to it.
    for( int depth = 0; depth <= side_street_stop_depth + side_street_centerline_lead; ++depth ) {
        for( int across = -local_street_half_width; across < local_street_half_width; ++across ) {
            const point pos = mouth + outward * depth + right * across;
            if( pos.x < 0 || pos.x >= road_span || pos.y < 0 || pos.y >= road_span ) {
                continue;
            }
            crosswalk_tile &mark = marks[pos.y * road_span + pos.x];
            mark = std::max( mark, side_street_mark_at( depth, across ) );
        }
    }
}

struct arterial_corner {
    om_direction::type wide_dir;
    om_direction::type branch;
};

std::optional<arterial_corner> arterial_corner_junction( std::size_t links, std::size_t wide )
{
    if( std::bitset<4>( links ).count() != 2 || std::bitset<4>( wide ).count() != 1 ) {
        return std::nullopt;
    }
    for( const om_direction::type wide_dir : om_direction::all ) {
        if( !om_lines::has_segment( wide, wide_dir ) ) {
            continue;
        }
        const std::size_t rem = links & ~wide;
        for( const om_direction::type branch : {
                 om_direction::turn_left( wide_dir ),
                 om_direction::turn_right( wide_dir )
             } ) {
            if( om_lines::has_segment( rem, branch ) ) {
                return arterial_corner{ wide_dir, branch };
            }
        }
    }
    return std::nullopt;
}

void stamp_arterial_corner_controls( point center, arterial_corner corner, point origin,
                                     junction_markings &marks )
{
    stamp_side_street_controls( center, corner.branch, origin, marks );
    const point outward = om_direction::displace( corner.wide_dir ).raw();
    const point right = om_direction::displace( om_direction::turn_right( corner.wide_dir ) ).raw();
    const point cell_corner( std::min( 0, outward.x + right.x ), std::min( 0, outward.y + right.y ) );
    const point mouth = center + outward * local_street_half_width + cell_corner - origin;
    const int wide_half = highway_half_width( 4 );
    for( int depth = -2 * local_street_half_width; depth <= side_street_stop_depth; ++depth ) {
        for( int across = -wide_half; across < wide_half; ++across ) {
            const point pos = mouth + outward * depth + right * across;
            if( pos.x < 0 || pos.x >= road_span || pos.y < 0 || pos.y >= road_span ) {
                continue;
            }
            crosswalk_tile mark = crosswalk_tile::junction;
            if( depth >= 0 && depth < side_street_zebra_depth ) {
                const bool stripe = modulo( across + wide_half, 2 ) != 0;
                mark = stripe ? crosswalk_tile::zebra : crosswalk_tile::asphalt;
            } else if( depth == side_street_stop_depth ) {
                mark = across < -1 ? crosswalk_tile::stop_line : crosswalk_tile::asphalt;
            }
            crosswalk_tile &dst = marks[pos.y * road_span + pos.x];
            dst = std::max( dst, mark );
        }
    }
}

void stamp_junction_crosswalks( const ccb::sim::WorldRuntime *world,
                                std::map<point, std::vector<point>> &paths, point_abs_omt junction,
                                std::size_t links, std::size_t wide,
                                point local_origin, junction_markings &marks )
{
    const auto north_south = om_lines::set_segment( om_lines::set_segment(
                                 0, om_direction::type::north ), om_direction::type::south );
    const bool wide_ns = ( wide & north_south ) != 0;
    const bool wide_ew = ( wide & ~north_south ) != 0;
    point center = project_to<coords::ms>( junction ).raw() +
                   point( wide_ns ? 2 * SEEX : SEEX, wide_ew ? 2 * SEEY : SEEY );
    if( const auto branch = arterial_side_street( links, wide ) ) {
        stamp_side_street_controls( center, *branch, local_origin, marks );
        return;
    }
    if( const auto corner = arterial_corner_junction( links, wide ) ) {
        stamp_arterial_corner_controls( center, *corner, local_origin, marks );
        return;
    }
    const std::vector<point> adjacent = wide ? junction_path_neighbors( paths, center ) :
                                        std::vector<point> {};
    const auto arms = build_crosswalk_arms( paths, center, adjacent, links, wide );
    if( arms.size() < 3 ) {
        return;
    }
    std::vector<arm_geom> geoms;
    geoms.reserve( arms.size() );
    std::vector<const arm_geom *> active_arms;
    active_arms.reserve( arms.size() );
    const double ox0 = local_origin.x;
    const double oy0 = local_origin.y;
    const double ox1 = local_origin.x + road_span;
    const double oy1 = local_origin.y + road_span;
    for( const crossing_arm &arm : arms ) {
        geoms.push_back( build_arm_geom( arm ) );
    }
    for( const arm_geom &g : geoms ) {
        const double pad = g.half_width + 1.0;
        if( g.max_x + pad >= ox0 && g.min_x - pad <= ox1 &&
            g.max_y + pad >= oy0 && g.min_y - pad <= oy1 ) {
            active_arms.push_back( &g );
        }
    }
    if( active_arms.size() >= 2 ) {
        int col_lo = road_span;
        int col_hi = -1;
        int row_lo = road_span;
        int row_hi = -1;
        for( std::size_t i = 0; i < active_arms.size(); ++i ) {
            const arm_geom &a = *active_arms[i];
            const double pa = a.half_width + 1.0;
            for( std::size_t j = i + 1; j < active_arms.size(); ++j ) {
                const arm_geom &b = *active_arms[j];
                const double pb = b.half_width + 1.0;
                const double ix0 = std::max( { ox0, a.min_x - pa, b.min_x - pb } );
                const double ix1 = std::min( { ox1, a.max_x + pa, b.max_x + pb } );
                const double iy0 = std::max( { oy0, a.min_y - pa, b.min_y - pb } );
                const double iy1 = std::min( { oy1, a.max_y + pa, b.max_y + pb } );
                if( ix0 <= ix1 && iy0 <= iy1 ) {
                    col_lo = std::min( col_lo, std::max( 0, static_cast<int>( std::floor( ix0 - ox0 ) ) ) );
                    col_hi = std::max( col_hi, std::min( road_span - 1, static_cast<int>( std::ceil( ix1 - ox0 ) ) ) );
                    row_lo = std::min( row_lo, std::max( 0, static_cast<int>( std::floor( iy0 - oy0 ) ) ) );
                    row_hi = std::max( row_hi, std::min( road_span - 1, static_cast<int>( std::ceil( iy1 - oy0 ) ) ) );
                }
            }
        }
        for( int row = row_lo; row <= row_hi; ++row ) {
            const double y = oy0 + row + 0.5;
            for( int col = col_lo; col <= col_hi; ++col ) {
                if( in_intersection_overlap( active_arms, ox0 + col + 0.5, y ) ) {
                    crosswalk_tile &mark = marks[row * road_span + col];
                    mark = std::max( mark, crosswalk_tile::junction );
                }
            }
        }
    }
    const auto control = links == om_direction::bits ? crosswalk_tile::signal :
                         crosswalk_tile::stop_sign;
    const auto layouts = crosswalk_layouts( world, arms, geoms );
    for( std::size_t i = 0; i < arms.size(); ++i ) {
        const auto &planned = ( *layouts )[i];
        if( planned ) {
            stamp_approach( geoms[i], *planned, local_origin, control, marks );
        }
    }
}

} // namespace

junction_markings junction_markings_at( const ccb::sim::WorldRuntime *world,
                                        overmapbuffer &omb, const tripoint_abs_omt &omt,
                                        bool mapped, bool arterials, bool underpasses_only )
{
    junction_markings marks{};
    constexpr int radius = max_road_flanks + 1;
    constexpr int side = 2 * radius + 1;
    const point_abs_omt origin = omt.xy() - point( radius, radius );
    std::vector<road_cell> network;
    const point local_origin = project_to<coords::ms>( omt.xy() ).raw();
    std::map<point, std::vector<point>> paths;
    bool sampled_routes = false;
    for( int y = 0; y < side; ++y ) {
        for( int x = 0; x < side; ++x ) {
            const tripoint_abs_omt junction( origin + point( x, y ), omt.z() );
            const oter_id &terrain = omb.ter_existing( junction );
            if( !is_junction_road( terrain ) ) {
                continue;
            }
            const std::size_t links = without_service_lane_links( omb, junction, road_links_at( terrain ) );
            const std::size_t link_count = std::bitset<4>( links ).count();
            if( link_count < 2 ) {
                continue;
            }
            if( !is_underpass_crossroads( omb, junction ) &&
                ( underpasses_only || !is_urban_junction( omb, junction ) ) ) {
                continue;
            }
            if( arterials && network.empty() ) {
                network = road_network( world, origin, side, side, arterials );
            }
            const std::size_t wide = arterials ? links & network[y * side + x].arterial_connections &
                                     ~network[y * side + x].mapped_wide_connections : 0;
            if( link_count < 3 && !arterial_corner_junction( links, wide ) ) {
                continue;
            }
            if( wide == 0 && square_dist( junction.xy(), omt.xy() ) > 1 ) {
                continue;
            }
            if( wide != 0 && !sampled_routes ) {
                visit_wide_routes( world, omt.xy() - point( 2 * radius + 2, 2 * radius + 2 ),
                                   4 * radius + 5, 4 * radius + 5, mapped, arterials, true,
                [&paths]( const wide_route & route ) {
                    if( !route.controlled_access && !route.ramp && !route.auxiliary ) {
                        paths[route.begin].push_back( route.end );
                        paths[route.end].push_back( route.begin );
                    }
                } );
                sampled_routes = true;
            }
            stamp_junction_crosswalks( world, paths, junction.xy(), links, wide, local_origin, marks );
        }
    }
    return marks;
}

} // namespace north_america::transport_detail
