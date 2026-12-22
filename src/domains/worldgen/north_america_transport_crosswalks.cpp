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
    return in_urban_footprint( omt.xy() ) || omb.is_in_city( omt );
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

bool ahead_of_junction( const crossing_arm &arm, double x, double y )
{
    const point heading = arm.path[1] - arm.path.front();
    return ( x - arm.path.front().x ) * heading.x + ( y - arm.path.front().y ) * heading.y >= 0.0;
}

double distance_to_crossing_arm( const crossing_arm &arm, double x, double y,
                                 double *station = nullptr )
{
    double distance = std::numeric_limits<double>::max();
    double walked = 0.0;
    for( std::size_t i = 1; i < arm.path.size(); ++i ) {
        const point delta = arm.path[i] - arm.path[i - 1];
        const double length_squared = static_cast<double>( delta.x ) * delta.x +
                                      static_cast<double>( delta.y ) * delta.y;
        if( length_squared == 0 ) {
            continue;
        }
        const double along = std::clamp( ( ( x - arm.path[i - 1].x ) * delta.x +
                                           ( y - arm.path[i - 1].y ) * delta.y ) / length_squared, 0.0, 1.0 );
        const double length = station ? std::sqrt( length_squared ) : 0.0;
        const double candidate = std::hypot( x - arm.path[i - 1].x - along * delta.x,
                                             y - arm.path[i - 1].y - along * delta.y );
        if( candidate < distance ) {
            distance = candidate;
            if( station ) {
                *station = walked + along * length;
            }
        }
        walked += length;
    }
    return distance;
}

bool compute_crosswalk_curbs( const std::vector<crossing_arm> &arms, const crossing_arm &arm,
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
                if( std::none_of( arms.begin(), arms.end(), [px, py]( const crossing_arm & other ) {
                return distance_to_crossing_arm( other, px, py ) < other.half_width;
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

bool is_crosswalk_frame_clear( const std::vector<crossing_arm> &arms, std::size_t index,
                               const crossing_frame &frame )
{
    for( std::size_t other = 0; other < arms.size(); ++other ) {
        if( index == other ) {
            continue;
        }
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
                if( distance_to_crossing_arm( arms[other], px, py ) < arms[other].half_width + 2 ) {
                    return false;
                }
            }
        }
    }
    return true;
}

std::optional<planned_crosswalk> plan_crosswalk( const std::vector<crossing_arm> &arms,
        std::size_t index )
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
        if( compute_crosswalk_curbs( arms, arm, *frame ) &&
            is_crosswalk_frame_clear( arms, index, *frame ) ) {
            return planned_crosswalk{ *frame, static_cast<double>( distance ) };
        }
    }
    return std::nullopt;
}

std::shared_ptr<const crossing_plans> crosswalk_layouts( const ccb::sim::WorldRuntime *const world,
        const std::vector<crossing_arm> &arms )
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
    if( cache_owner != nullptr ) {
        if( const auto found = cache_owner->crosswalk_layouts.get( key, {} ) ) {
            return found;
        }
    }
    auto result = std::make_shared<crossing_plans>();
    result->reserve( arms.size() );
    for( std::size_t i = 0; i < arms.size(); ++i ) {
        result->push_back( plan_crosswalk( arms, i ) );
    }
    if( cache_owner != nullptr ) {
        cache_owner->crosswalk_layouts.insert( 512, key, result );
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
    return adjacent == paths.end() ? std::vector<point>{} : adjacent->second;
}

bool in_intersection_overlap( const std::vector<crossing_arm> &arms, point p )
{
    const crossing_arm *first = nullptr;
    for( const crossing_arm &arm : arms ) {
        if( !ahead_of_junction( arm, p.x + 0.5, p.y + 0.5 ) ||
            distance_to_crossing_arm( arm, p.x + 0.5, p.y + 0.5 ) >= arm.half_width ) {
            continue;
        }
        if( first == nullptr ) {
            first = &arm;
            continue;
        }
        const point a = first->path[1] - first->path.front();
        const point b = arm.path[1] - arm.path.front();
        const double dot = static_cast<double>( a.x ) * b.x + static_cast<double>( a.y ) * b.y;
        if( std::abs( dot ) < 0.94 * std::hypot( a.x, a.y ) * std::hypot( b.x, b.y ) ) {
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

void stamp_approach( const crossing_arm &arm, const planned_crosswalk &crossing,
                     point origin, crosswalk_tile control, junction_markings &marks )
{
    const crossing_frame &frame = crossing.frame;
    // The driver's right curb is on the negative side of this outward-facing frame.
    const double curb = -frame.left - 1.5;
    const point sign( static_cast<int>( std::floor( frame.x + 3.5 * frame.east - curb * frame.south ) ),
                      static_cast<int>( std::floor( frame.y + 3.5 * frame.south + curb * frame.east ) ) );
    stamp_road_control( sign - origin, control, marks );
    for( int row = 0; row < road_span; ++row ) {
        for( int col = 0; col < road_span; ++col ) {
            const double x = origin.x + col + 0.5;
            const double y = origin.y + row + 0.5;
            const double east = x - frame.x;
            const double south = y - frame.y;
            const double along = east * frame.east + south * frame.south;
            const double across = south * frame.east - east * frame.south;
            crosswalk_tile &mark = marks[row * road_span + col];
            // Leave a gap between the approach striping and the crossing. Limit
            // the gap to this arm so round end caps cannot wipe adjacent markings.
            double station = 0.0;
            if( ahead_of_junction( arm, x, y ) &&
                distance_to_crossing_arm( arm, x, y, &station ) < arm.half_width &&
                station <= crossing.distance + 5.0 ) {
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
                                        std::vector<point>{};
    const auto arms = build_crosswalk_arms( paths, center, adjacent, links, wide );
    if( arms.size() < 3 ) {
        return;
    }
    for( int row = 0; row < road_span; ++row ) {
        for( int col = 0; col < road_span; ++col ) {
            if( in_intersection_overlap( arms, local_origin + point( col, row ) ) ) {
                crosswalk_tile &mark = marks[row * road_span + col];
                mark = std::max( mark, crosswalk_tile::junction );
            }
        }
    }
    const auto control = links == om_direction::bits ? crosswalk_tile::signal :
                         crosswalk_tile::stop_sign;
    const auto layouts = crosswalk_layouts( world, arms );
    for( std::size_t i = 0; i < arms.size(); ++i ) {
        const auto &planned = ( *layouts )[i];
        if( planned ) {
            stamp_approach( arms[i], *planned, local_origin, control, marks );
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
