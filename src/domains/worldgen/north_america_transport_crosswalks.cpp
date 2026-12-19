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

#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/regional_settings.h"
#include "sim/world/world_runtime.h"

static const oter_type_str_id oter_type_road( "road" );
static const oter_str_id oter_road_nesw_manhole( "road_nesw_manhole" );
static const furn_str_id furn_f_traffic_light( "f_traffic_light" );
static const furn_str_id furn_f_stop_sign( "f_stop_sign" );
static const furn_str_id furn_f_street_light( "f_street_light" );
static const ter_str_id ter_t_atlas_pavement_white( "t_atlas_pavement_white" );
static const ter_str_id ter_t_pavement( "t_pavement" );
static const ter_str_id ter_t_sidewalk( "t_sidewalk" );
static const ter_str_id ter_t_zebra( "t_zebra" );

namespace north_america::transport_detail
{
namespace
{

bool signalized_crossroads( std::size_t links, bool urban )
{
    return urban && links == om_direction::bits;
}

bool mark_atlas_crossing( const road_cell &cell, std::size_t links, bool urban )
{
    // Four-way urban roads have a travel lane and a passing lane in each
    // direction. T junctions need three collector or arterial approaches.
    const auto major = links & ( cell.arterial_connections | cell.collector_connections |
                                cell.mapped_wide_connections );
    return signalized_crossroads( links, urban ) || ( urban && std::bitset<4>( major ).count() >= 3 );
}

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

enum class crosswalk_tile : unsigned char { none, junction, asphalt, stop_line, zebra, signal };

using junction_markings = std::array<crosswalk_tile, road_span * road_span>;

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

double distance_to_crossing_arm( const crossing_arm &arm, double x, double y )
{
    const point heading = arm.path[1] - arm.path.front();
    const double from_start = ( x - arm.path.front().x ) * heading.x +
                              ( y - arm.path.front().y ) * heading.y;
    if( from_start < 0.0 ) {
        return std::numeric_limits<double>::max();
    }
    double distance = std::numeric_limits<double>::max();
    for( std::size_t i = 1; i < arm.path.size(); ++i ) {
        const point delta = arm.path[i] - arm.path[i - 1];
        const double length_squared = static_cast<double>( delta.x ) * delta.x +
                                      static_cast<double>( delta.y ) * delta.y;
        if( length_squared == 0 ) {
            continue;
        }
        const double along = std::clamp( ( ( x - arm.path[i - 1].x ) * delta.x +
                                           ( y - arm.path[i - 1].y ) * delta.y ) / length_squared, 0.0, 1.0 );
        const double candidate = std::hypot( x - arm.path[i - 1].x - along * delta.x,
                                             y - arm.path[i - 1].y - along * delta.y );
        distance = std::min( distance, candidate );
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
                 -1.0, 0.0, 1.0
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
                     -1.0, 1.0
                 } ) {
                const double px = frame.x + offset * frame.east - frame.south * across;
                const double py = frame.y + offset * frame.south + frame.east * across;
                if( distance_to_crossing_arm( arms[other], px, py ) < arms[other].half_width + 0.5 ) {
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
            const int width = om_lines::has_segment( wide, direction ) ? highway_half_width( 4 ) : 8;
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
        if( distance_to_crossing_arm( arm, p.x + 0.5, p.y + 0.5 ) >= arm.half_width ) {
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

void stamp_approach( const crossing_frame &frame, point origin, bool signalized,
                     junction_markings &marks )
{
    if( signalized ) {
        // The driver's right curb is on the negative side of this outward-facing frame.
        const double across = -frame.left - 1.5;
        const point light( static_cast<int>( std::floor( frame.x + 2.5 * frame.east - across * frame.south ) ),
                           static_cast<int>( std::floor( frame.y + 2.5 * frame.south + across * frame.east ) ) );
        const point local = light - origin;
        if( local.x >= 0 && local.x < road_span && local.y >= 0 && local.y < road_span ) {
            marks[local.y * road_span + local.x] = crosswalk_tile::signal;
        }
    }
    for( int row = 0; row < road_span; ++row ) {
        for( int col = 0; col < road_span; ++col ) {
            const double east = origin.x + col + 0.5 - frame.x;
            const double south = origin.y + row + 0.5 - frame.y;
            const double along = east * frame.east + south * frame.south;
            const double across = south * frame.east - east * frame.south;
            crosswalk_tile &mark = marks[row * road_span + col];
            if( across <= -frame.left || across >= frame.right ) {
                continue;
            }
            if( along >= -1 && along < 1 ) {
                const bool stripe = modulo( static_cast<int>( std::floor( across + frame.left ) ), 2 );
                mark = std::max( mark, stripe ? crosswalk_tile::zebra : crosswalk_tile::asphalt );
            } else if( signalized && along >= 2 && along < 3 && across < 0 ) {
                mark = std::max( mark, crosswalk_tile::stop_line );
            }
        }
    }
}

void stamp_junction_crosswalks( const ccb::sim::WorldRuntime *world,
                                std::map<point, std::vector<point>> &paths, point_abs_omt junction,
                                std::size_t links, std::size_t wide, bool marked, bool signalized,
                                point local_origin, junction_markings &marks )
{
    const auto north_south = om_lines::set_segment( om_lines::set_segment(
                                 0, om_direction::type::north ), om_direction::type::south );
    const bool wide_ns = ( wide & north_south ) != 0;
    const bool wide_ew = ( wide & ~north_south ) != 0;
    point center = project_to<coords::ms>( junction ).raw() +
                   point( wide_ns ? 2 * SEEX : SEEX, wide_ew ? 2 * SEEY : SEEY );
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
    if( marked ) {
        const auto layouts = crosswalk_layouts( world, arms );
        for( const auto &planned : *layouts ) {
            if( planned ) {
                stamp_approach( planned->frame, local_origin, signalized, marks );
            }
        }
    }
}

bool allows_junction_markings( const oter_id &terrain )
{
    return is_junction_road( terrain ) || is_avenue_flank( terrain ) || is_highway_omt( terrain );
}

} // namespace

void filter_local_road_controls( mapgendata &dat, std::size_t lane_links )
{
    const oter_id &terrain = dat.terrain_type();
    if( !is_junction_road( terrain ) ) {
        return;
    }
    overmapbuffer *const omb = dat.m.world() != nullptr ? dat.m.world()->overmaps() : nullptr;
    const std::size_t links = omb ? without_service_lane_links( *omb, dat.pos(), road_links_at( terrain ) ) :
                              ( road_links_at( terrain ) & ~lane_links );
    const bool signalized = omb && signalized_crossroads( links, is_urban_junction( *omb, dat.pos() ) );
    for( int y = 0; y < road_span; ++y ) {
        for( int x = 0; x < road_span; ++x ) {
            const point_bub_ms pos( x, y );
            const furn_id furniture = dat.m.furn( pos );
            if( furniture == furn_f_traffic_light || ( signalized && furniture == furn_f_stop_sign ) ) {
                dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
            }
            if( dat.m.ter( pos ) == ter_t_zebra ) {
                dat.m.ter_set( pos, ter_t_pavement.id() );
            }
        }
    }
}

namespace
{
junction_markings junction_markings_at( const ccb::sim::WorldRuntime *world,
                                       overmapbuffer &omb, const tripoint_abs_omt &omt,
                                       bool mapped, bool arterials )
{
    junction_markings marks{};
    constexpr int radius = max_road_flanks + 1;
    constexpr int side = 2 * radius + 1;
    const point_abs_omt origin = omt.xy() - point( radius, radius );
    const auto network = road_network( world, origin, side, side, arterials );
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
            if( std::bitset<4>( links ).count() < 3 ) {
                continue;
            }
            const road_cell &cell = network[y * side + x];
            const std::size_t wide = arterials ? links & cell.arterial_connections &
                                     ~cell.mapped_wide_connections : 0;
            if( ( wide == 0 && square_dist( junction.xy(), omt.xy() ) > 1 ) ||
                !is_urban_junction( omb, junction ) ) {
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
            stamp_junction_crosswalks( world, paths, junction.xy(), links, wide,
                                       mark_atlas_crossing( cell, links, true ),
                                       signalized_crossroads( links, true ), local_origin, marks );
        }
    }
    return marks;
}

void paint_junction_cell( map &here, point_bub_ms pos, crosswalk_tile mark )
{
    if( mark == crosswalk_tile::none ) {
        return;
    }
    const ter_id ground = here.ter( pos );
    if( mark == crosswalk_tile::signal ) {
        if( ground == ter_t_sidewalk &&
            ( !here.has_furn( pos ) || here.furn( pos ) == furn_f_street_light ) ) {
            here.furn_set( pos, furn_f_traffic_light.id() );
        }
    } else if( is_paved_surface( ground ) ) {
        const ter_id marked_ground = mark == crosswalk_tile::zebra ? ter_t_zebra.id() :
                                     mark == crosswalk_tile::stop_line ? ter_t_atlas_pavement_white.id() :
                                     ter_t_pavement.id();
        here.ter_set( pos, marked_ground );
    }
}
} // namespace

void paint_junction_controls( mapgendata &dat )
{
    if( !allows_junction_markings( dat.terrain_type() ) || dat.m.world() == nullptr ||
        dat.m.world()->overmaps() == nullptr ) {
        return;
    }
    overmapbuffer &omb = *dat.m.world()->overmaps();
    if( !is_urban_junction( omb, dat.pos() ) ) {
        return;
    }
    const bool mapped = dat.region.place_roads || dat.region.overmap_highway.has_value();
    const bool arterials = dat.region.city_spec && dat.region.get_settings_city().city_size > 0;
    if( mapped && controlled_highway_at( dat.m.world(), dat.pos().xy(), arterials ) ) {
        return;
    }
    const auto marks = junction_markings_at( dat.m.world(), omb, dat.pos(), mapped, arterials );
    for( int y = 0; y < road_span; ++y ) {
        for( int x = 0; x < road_span; ++x ) {
            paint_junction_cell( dat.m, point_bub_ms( x, y ), marks[y * road_span + x] );
        }
    }
}

} // namespace north_america::transport_detail
