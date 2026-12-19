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
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/worldgen/overmap.h"
#include "sim/world/world_runtime.h"

static const oter_type_str_id oter_type_road( "road" );
static const oter_str_id oter_road_nesw_manhole( "road_nesw_manhole" );
static const oter_type_str_id oter_type_atlas_service_lane( "atlas_service_lane" );
static const furn_str_id furn_f_traffic_light( "f_traffic_light" );
static const furn_str_id furn_f_stop_sign( "f_stop_sign" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_pavement( "t_pavement" );
static const ter_str_id ter_t_pavement_y( "t_pavement_y" );
static const ter_str_id ter_t_sidewalk( "t_sidewalk" );
static const ter_str_id ter_t_zebra( "t_zebra" );

namespace north_america::transport_detail
{
bool is_service_lane_link( const oter_id &lane, om_direction::type direction )
{
    return lane->get_type_id() == oter_type_atlas_service_lane &&
           lane->get_rotation() % 2 == static_cast<int>( direction ) % 2;
}

std::size_t without_service_lane_links( overmapbuffer &omb, const tripoint_abs_omt &omt,
                                        std::size_t links )
{
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( links, dir ) &&
            is_service_lane_link( omb.ter_existing( omt + om_direction::displace( dir ) ), dir ) ) {
            links &= ~om_lines::set_segment( 0, dir );
        }
    }
    return links;
}

namespace
{

std::size_t major_junction_links( const road_cell &cell, std::size_t links )
{
    return links & ( cell.arterial_connections | cell.collector_connections |
                     cell.mapped_wide_connections );
}

bool mark_atlas_crossing( const road_cell &cell, std::size_t links, bool urban )
{
    // Road class and urban frontage stand in for the pedestrian and traffic
    // counts that an engineering study would use to select a marked crossing.
    return urban && std::bitset<4>( major_junction_links( cell, links ) ).count() >= 3;
}

bool lane_meets_flank( const mapgendata &dat, const oter_id &road, point_abs_omt pos,
                       om_direction::type direction )
{
    const bool north_south_road = static_cast<int>( direction ) % 2 != 0;
    if( road != avenue_flank( north_south_road ) &&
        road != wide_highway_flank( north_south_road ) ) {
        return false;
    }
    const bool mapped = dat.region.place_roads || dat.region.overmap_highway.has_value();
    const bool city_streets = dat.region.city_spec && dat.region.get_settings_city().city_size > 0;
    return !mapped || !controlled_highway_at( dat.m.world(), pos, city_streets );
}

} // namespace

std::size_t service_lane_links( const mapgendata &dat )
{
    const oter_id &road = dat.terrain_type();
    const bool street = road->get_type_id() == oter_type_road;
    if( !street && !is_avenue_flank( road ) && !is_highway_omt( road ) ) {
        return 0;
    }
    std::size_t lanes = 0;
    for( const om_direction::type dir : om_direction::all ) {
        if( is_service_lane_link( road_neighbor( dat, dir ), dir ) &&
            ( street ? om_lines::has_segment( road->get_line(), dir ) :
              lane_meets_flank( dat, road, dat.pos().xy(), dir ) ) ) {
            lanes = om_lines::set_segment( lanes, dir );
        }
    }
    return street && ( road->get_line() & ~lanes ) == 0 ? 0 : lanes;
}

namespace
{

constexpr int service_lane_sidewalk_width = 2;

point_bub_ms service_lane_mouth_cell( point outward, int across, int depth )
{
    return point_bub_ms( boundary_local( outward, across, depth ) );
}

bool lane_has_sidewalks( point_abs_omt pos, bool vertical )
{
    // Use the coordinate across the lane so adjoining tiles agree on the treatment.
    const auto across = static_cast<std::uint32_t>( vertical ? pos.x() : pos.y() );
    return street_hash( across ^ ( vertical ? 0x73F0425BU : 0xE45AE83FU ) ) % 2 == 0;
}

bool service_lane_continues( const mapgendata &dat, om_direction::type dir )
{
    const oter_id &next = road_neighbor( dat, dir );
    if( next->get_type_id() == oter_type_atlas_service_lane ) {
        return is_service_lane_link( next, dir );
    }
    return ( next->get_type_id() == oter_type_road &&
             om_lines::has_segment( next->get_line(), om_direction::opposite( dir ) ) ) ||
           lane_meets_flank( dat, next, dat.pos().xy() + om_direction::displace( dir ).raw(), dir );
}

void paint_lane_verges( mapgendata &dat )
{
    const bool vertical = dat.terrain_type()->get_rotation() % 2 == 0;
    const bool sidewalks = lane_has_sidewalks( dat.pos().xy(), vertical );
    const auto before = vertical ? om_direction::type::north : om_direction::type::west;
    constexpr int end_setback = 4;
    const int begin = service_lane_continues( dat, before ) ? 0 : end_setback;
    const int end = service_lane_continues( dat, om_direction::opposite( before ) ) ?
                    road_span : road_span - end_setback;
    constexpr int pavement_start = SEEX - service_lane_half_width;
    constexpr int pavement_end = SEEX + service_lane_half_width;
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    const int along_origin = vertical ? origin.y() : origin.x();
    const ter_id tree = sidewalks ? street_tree_at( dat.pos().xy() ) : ter_id();
    const auto place = [&]( int across, int along, ter_id terrain ) {
        dat.m.ter_set( vertical ? point_bub_ms( across, along ) : point_bub_ms( along, across ),
                       terrain );
    };
    for( int along = 0; along < road_span; ++along ) {
        if( along < begin || along >= end ) {
            for( int across = pavement_start; across < pavement_end; ++across ) {
                place( across, along, ter_t_grass.id() );
            }
        } else if( sidewalks ) {
            // Front paths in residential templates reach the property line.
            for( int offset = 0; offset < service_lane_sidewalk_width; ++offset ) {
                place( offset, along, ter_t_sidewalk.id() );
                place( road_span - 1 - offset, along, ter_t_sidewalk.id() );
            }
            if( tree != ter_str_id::NULL_ID().id() ) {
                const int slot = modulo( along_origin + along, 16 );
                if( slot == 4 || slot == 12 ) {
                    place( slot == 4 ? pavement_start - 3 : pavement_end + 2, along, tree );
                }
            }
        }
    }
}

int service_lane_approach_depth( const mapgendata &dat, point outward, int across, bool sidewalk )
{
    for( int depth = 0; depth < road_span / 2; ++depth ) {
        const ter_id ground = dat.m.ter( service_lane_mouth_cell( outward, across, depth ) );
        if( is_paved_surface( ground ) ) {
            return sidewalk ? 0 : depth;
        }
        if( ground == ter_t_sidewalk && sidewalk ) {
            return depth;
        }
        if( ground != ter_t_sidewalk && !ground->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ) {
            break;
        }
    }
    return 0;
}

void paint_service_lane_mouth( mapgendata &dat, point outward )
{
    const bool sidewalks = lane_has_sidewalks( dat.pos().xy() + outward, outward.x == 0 );
    constexpr int pavement_start = SEEX - service_lane_half_width;
    constexpr int pavement_end = SEEX + service_lane_half_width;
    for( int across = 0; across < road_span; ++across ) {
        const bool sidewalk = across < pavement_start || across >= pavement_end;
        const bool at_curb = across == pavement_start - 1 || across == pavement_end;
        const bool at_sidewalk = sidewalks && ( across < service_lane_sidewalk_width ||
                                 across >= road_span - service_lane_sidewalk_width );
        if( sidewalk && !at_curb && !at_sidewalk ) {
            continue;
        }
        int length = service_lane_approach_depth( dat, outward, across, sidewalk );
        if( !sidewalk ) {
            while( length < 2 && dat.m.ter( service_lane_mouth_cell( outward, across,
                                          length ) ) == ter_t_pavement_y ) {
                ++length;
            }
        }
        for( int depth = 0; depth < length; ++depth ) {
            const point_bub_ms pos = service_lane_mouth_cell( outward, across, depth );
            dat.m.ter_set( pos, ( sidewalk ? ter_t_sidewalk : ter_t_pavement ).id() );
            if( !sidewalk && dat.m.has_furn( pos ) ) {
                dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
            }
        }
    }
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

double distance_to_crossing_arm( const crossing_arm &arm, double x, double y,
                                 double *station = nullptr )
{
    double distance = std::numeric_limits<double>::max();
    double walked = 0;
    for( std::size_t i = 1; i < arm.path.size(); ++i ) {
        const point delta = arm.path[i] - arm.path[i - 1];
        const double length_squared = static_cast<double>( delta.x ) * delta.x +
                                      static_cast<double>( delta.y ) * delta.y;
        if( length_squared == 0 ) {
            continue;
        }
        const double along = std::clamp( ( ( x - arm.path[i - 1].x ) * delta.x +
                                           ( y - arm.path[i - 1].y ) * delta.y ) / length_squared, 0.0, 1.0 );
        const double length = std::sqrt( length_squared );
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
        point center, const std::vector<point> &adj, std::size_t local_links )
{
    std::vector<crossing_arm> arms;
    for( const point &first : adj ) {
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
        if( om_lines::has_segment( local_links, direction ) ) {
            arms.push_back( { { center, center + om_direction::displace( direction ).raw() * 4 * road_span }, 8 } );
        }
    }
    return arms;
}

void stamp_junction_crosswalks( const ccb::sim::WorldRuntime *const world,
                                std::map<point, std::vector<point>> &paths, point_abs_omt junction,
                                const road_cell &cell, std::size_t links, bool mark_crossings,
                                point local_origin,
                                std::array<crosswalk_tile, road_span *road_span> &marks,
                                std::array<bool, road_span *road_span> &clear_markings )
{
    point center = project_to<coords::ms>( junction ).raw() + point( 2 * SEEX, 2 * SEEY );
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
    if( adjacent == paths.end() ) {
        return;
    }
    const std::size_t local_links = links & ~( cell.arterial_connections |
                                    cell.mapped_wide_connections );
    const std::vector<crossing_arm> arms = build_crosswalk_arms( paths, center, adjacent->second,
                                           local_links );
    if( arms.size() < 3 ) {
        return;
    }
    for( int row = 0; row < road_span; ++row ) {
        for( int col = 0; col < road_span; ++col ) {
            const point p = local_origin + point( col, row );
            const int overlapping = static_cast<int>( std::count_if( arms.begin(), arms.end(),
            [p]( const crossing_arm & arm ) {
                return distance_to_crossing_arm( arm, p.x + 0.5, p.y + 0.5 ) < arm.half_width;
            } ) );
            if( overlapping >= 2 ) {
                clear_markings[row * road_span + col] = true;
            }
        }
    }
    if( !mark_crossings ) {
        return;
    }
    const auto layouts = crosswalk_layouts( world, arms );
    for( std::size_t index = 0; index < arms.size(); ++index ) {
        const auto &planned = ( *layouts )[index];
        if( !planned ) {
            continue;
        }
        const crossing_frame *crossing = &planned->frame;
        const double crossing_distance = planned->distance;
        for( int row = 0; row < road_span; ++row ) {
            for( int col = 0; col < road_span; ++col ) {
                const point p = local_origin + point( col, row );
                double station = 0;
                if( distance_to_crossing_arm( arms[index], p.x + 0.5, p.y + 0.5, &station ) <
                    arms[index].half_width && station <= crossing_distance + 5 ) {
                    clear_markings[row * road_span + col] = true;
                }
                const double east = local_origin.x + col + 0.5 - crossing->x;
                const double south = local_origin.y + row + 0.5 - crossing->y;
                const double along = east * crossing->east + south * crossing->south;
                const double across = south * crossing->east - east * crossing->south;
                if( across <= -crossing->left || across >= crossing->right ) {
                    continue;
                }
                crosswalk_tile &mark = marks[row * road_span + col];
                if( along >= -1 && along < 1 ) {
                    const crosswalk_tile stripe = modulo( static_cast<int>( std::floor(
                            across + crossing->left ) ), 2 ) ?
                                                  crosswalk_tile::zebra : crosswalk_tile::asphalt;
                    mark = std::max( mark, stripe );
                }
            }
        }
    }
}
} // namespace

void paint_service_lane_mouths( mapgendata &dat, std::size_t lane_links )
{
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( lane_links, dir ) ) {
            paint_service_lane_mouth( dat, om_direction::displace( dir ).raw() );
        }
    }
}

void paint_service_lane_edges( mapgendata &dat )
{
    if( dat.terrain_type()->get_type_id() == oter_type_atlas_service_lane ) {
        paint_lane_verges( dat );
    }
}

void filter_local_road_controls( mapgendata &dat, std::size_t lane_links )
{
    const oter_id &terrain = dat.terrain_type();
    const bool manhole = terrain == oter_road_nesw_manhole;
    if( terrain->get_type_id() != oter_type_road && !manhole ) {
        return;
    }
    const auto pos = dat.pos().xy();
    const std::size_t links = ( manhole ? om_direction::bits : terrain->get_line() ) & ~lane_links;
    const road_cell cell = std::bitset<4>( links ).count() >= 3 ?
                           road_network( dat.m.world(), pos, 1, 1 ).front() : road_cell{};
    overmapbuffer *const omb = dat.m.world() != nullptr ? dat.m.world()->overmaps() : nullptr;
    const bool urban = in_urban_footprint( pos ) || ( omb && omb->is_in_city( dat.pos() ) );
    const bool marked = mark_atlas_crossing( cell, links, urban );
    const auto arterial_links = links & ( cell.arterial_connections | cell.mapped_wide_connections );
    const bool signal = marked && std::bitset<4>( arterial_links ).count() >= 2;
    bool has_signal = false;
    for( int y = 0; y < road_span; ++y ) {
        for( int x = 0; x < road_span; ++x ) {
            const point_bub_ms p( x, y );
            if( dat.m.furn( p ) == furn_f_traffic_light ) {
                if( signal ) {
                    has_signal = true;
                } else {
                    dat.m.furn_set( p, furn_str_id::NULL_ID().id() );
                }
            }
            if( !marked && dat.m.ter( p ) == ter_t_zebra ) {
                dat.m.ter_set( p, ter_t_pavement.id() );
            }
        }
    }
    if( has_signal ) {
        for( int y = 0; y < road_span; ++y ) {
            for( int x = 0; x < road_span; ++x ) {
                const point_bub_ms p( x, y );
                if( dat.m.furn( p ) == furn_f_stop_sign ) {
                    dat.m.furn_set( p, furn_str_id::NULL_ID().id() );
                }
            }
        }
    }
}

std::array<crosswalk_tile, road_span *road_span> wide_urban_crosswalks(
    const ccb::sim::WorldRuntime *const world, const tripoint_abs_omt &omt,
    bool mapped, bool arterials )
{
    std::array<crosswalk_tile, road_span *road_span> marks{};
    std::array<bool, road_span *road_span> clear_markings{};
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    if( !arterials || omb == nullptr ) {
        return marks;
    }
    constexpr int radius = max_road_flanks + 1;
    constexpr int side = 2 * radius + 1;
    const point_abs_omt origin = omt.xy() - point( radius, radius );
    const auto network = road_network( world, origin, side, side );
    std::map<point, std::vector<point>> paths;
    visit_wide_routes( world, omt.xy() - point( 2 * radius + 2, 2 * radius + 2 ),
                       4 * radius + 5, 4 * radius + 5, mapped, arterials, true,
    [&paths]( const wide_route & route ) {
        if( !route.controlled_access ) {
            paths[route.begin].push_back( route.end );
            paths[route.end].push_back( route.begin );
        }
    } );
    const point local_origin = project_to<coords::ms>( omt.xy() ).raw();
    for( int y = 0; y < side; ++y ) {
        for( int x = 0; x < side; ++x ) {
            const road_cell &cell = network[y * side + x];
            if( cell.arterial_connections == 0 ) {
                continue;
            }
            const tripoint_abs_omt junction( origin + point( x, y ), omt.z() );
            const oter_id &terrain = omb->ter_existing( junction );
            if( !terrain ) {
                continue;
            }
            const std::size_t links = without_service_lane_links( *omb, junction,
                                      terrain->get_type_id() == oter_type_road ?
                                      terrain->get_line() : cell.connections );
            if( std::bitset<4>( links ).count() >= 3 ) {
                const bool urban = in_urban_footprint( junction.xy() ) || omb->is_in_city( junction );
                stamp_junction_crosswalks( world, paths, junction.xy(), cell, links,
                                           mark_atlas_crossing( cell, links, urban ), local_origin,
                                           marks, clear_markings );
            }
        }
    }
    for( std::size_t i = 0; i < marks.size(); ++i ) {
        if( clear_markings[i] && marks[i] == crosswalk_tile::none ) {
            marks[i] = crosswalk_tile::junction;
        }
    }
    return marks;
}

} // namespace north_america::transport_detail
