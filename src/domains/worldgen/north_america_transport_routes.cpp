#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "sim/world/world_runtime.h"

static const oter_str_id oter_atlas_avenue_flank_ew( "atlas_avenue_flank_ew" );
static const oter_str_id oter_atlas_avenue_flank_ns( "atlas_avenue_flank_ns" );
static const oter_str_id oter_atlas_highway_east_west( "atlas_highway_east_west" );
static const oter_str_id oter_atlas_highway_north_south( "atlas_highway_north_south" );

static const oter_type_str_id oter_type_atlas_road_bridge( "atlas_road_bridge" );
static const oter_type_str_id oter_type_bridge( "bridge" );
static const oter_type_str_id oter_type_bridgehead_ground( "bridgehead_ground" );
static const oter_type_str_id oter_type_bridgehead_ramp( "bridgehead_ramp" );
static const oter_type_str_id oter_type_road( "road" );

namespace north_america
{
namespace transport_detail
{
namespace
{
// Contour routing, route index, and transport_atlas live in north_america_transport_atlas.cpp.

std::size_t filter_placed_arterial_links( const ccb::sim::WorldRuntime *const world,
        overmapbuffer *const omb, point_abs_omt tile,
        std::size_t links, const oter_id &terrain, bool &underpass )
{
    if( !terrain ) {
        return links;
    }
    if( underpass && grounded_controlled_highway_at( world, tile ) ) {
        underpass = false;
    }
    const oter_type_str_id type = terrain->get_type_id();
    if( type == oter_type_road ) {
        return links & terrain->get_line();
    }
    if( type == oter_type_bridgehead_ground || type == oter_type_bridgehead_ramp ) {
        std::size_t connected = 0;
        for( const om_direction::type dir : om_direction::all ) {
            if( !om_lines::has_segment( links, dir ) || omb == nullptr ) {
                continue;
            }
            const oter_id &neighbor = omb->ter_existing(
                                          tripoint_abs_omt( tile + om_direction::displace( dir ), 0 ) );
            if( !neighbor || neighbor->is_road() || neighbor->has_flag( oter_flags::bridge ) ||
                is_avenue_flank( neighbor ) || neighbor == oter_atlas_highway_north_south ||
                neighbor == oter_atlas_highway_east_west ) {
                connected = om_lines::set_segment( connected, dir );
            }
        }
        return connected;
    }
    if( ( terrain == oter_atlas_highway_north_south || terrain == oter_atlas_highway_east_west ) &&
        !underpass ) {
        return 0;
    }
    if( terrain != oter_atlas_highway_north_south && terrain != oter_atlas_highway_east_west &&
        terrain != oter_atlas_avenue_flank_ns && terrain != oter_atlas_avenue_flank_ew &&
        type != oter_type_atlas_road_bridge && type != oter_type_bridge ) {
        underpass = false;
        return 0;
    }
    return links;
}

void emit_placed_arterial_tile( const ccb::sim::WorldRuntime *const world,
                                overmapbuffer *const omb, point_abs_omt tile,
                                const road_cell &cell, bool use_placed_streets,
                                const std::function<void( const wide_route & )> &visit )
{
    std::size_t links = cell.arterial_connections;
    bool underpass = false;
    oter_id terrain;
    if( use_placed_streets && omb != nullptr ) {
        terrain = omb->ter_existing( tripoint_abs_omt( tile, 0 ) );
        underpass = terrain && is_viaduct_underpass( world, tile, terrain );
        links = filter_placed_arterial_links( world, omb, tile, links, terrain, underpass );
    }
    const point center = tile.raw() * road_span + point( SEEX, SEEY ) * 2;
    std::array<point, 4> edges;
    std::array<om_direction::type, 4> dirs{};
    int count = 0;
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( links, dir ) &&
            ( underpass || !om_lines::has_segment( cell.mapped_wide_connections, dir ) ) ) {
            edges[count] = center + om_direction::displace( dir ).raw() * SEEX;
            dirs[count] = dir;
            ++count;
        }
    }
    const auto emit = [&]( point a, point b, bool sq_a, bool sq_b ) {
        if( b < a ) {
            std::swap( a, b );
            std::swap( sq_a, sq_b );
        }
        visit( wide_route{ a, b, 4, false, 0, false, cell.mapped_wide_connections != 0,
                           false, sq_a, sq_b } );
    };
    if( count == 2 && ( edges[0].x == edges[1].x || edges[0].y == edges[1].y ) ) {
        // Square straight segment ends so neighboring corners do not inherit a bulging round cap.
        emit( edges[0], edges[1], true, true );
    } else if( count == 1 && !use_placed_streets ) {
        emit( center, edges[0], false, false );
    } else if( count == 1 ) {
        const point step = om_direction::displace( dirs[0] ).raw();
        const std::size_t raw_local = ( terrain && terrain->get_type_id() == oter_type_road ) ?
                                      ( terrain->get_line() & ~links ) : 0;
        const std::size_t local_arms = ( raw_local != 0 && omb != nullptr ) ?
                                       without_service_lane_links( *omb, tripoint_abs_omt( tile, 0 ), raw_local ) : raw_local;
        const bool corner_with_branch = std::bitset<4>( local_arms ).count() == 1 &&
                                        ( om_lines::has_segment( local_arms, om_direction::turn_left( dirs[0] ) ) ||
                                          om_lines::has_segment( local_arms, om_direction::turn_right( dirs[0] ) ) );
        if( corner_with_branch ) {
            constexpr int local_street_half_width = 8;
            const bool wide_ns = dirs[0] == om_direction::type::north ||
                                 dirs[0] == om_direction::type::south;
            const point junction_center = tile.raw() * road_span +
                                          point( wide_ns ? 2 * SEEX : SEEX, wide_ns ? SEEY : 2 * SEEY );
            emit( junction_center - step * local_street_half_width, edges[0], true, true );
        } else {
            emit( center + step * 2, edges[0], true, false );
        }
    } else {
        for( int i = 0; i < count; ++i ) {
            emit( center, edges[i], false, false );
        }
    }
}

std::size_t resolve_placed_local_links( const ccb::sim::WorldRuntime *const world,
                                        overmapbuffer *const omb, point_abs_omt tile,
                                        const road_cell &cell, std::size_t links,
                                        bool mapped, bool city_streets )
{
    if( omb == nullptr ) {
        return links;
    }
    const oter_id &terrain = omb->ter_existing( tripoint_abs_omt( tile, 0 ) );
    if( !terrain ) {
        return links;
    }
    const oter_type_str_id type = terrain->get_type_id();
    if( type == oter_type_road || type == oter_type_atlas_road_bridge ) {
        links = terrain->get_line() & ~cell.arterial_connections;
        // Service lanes join the curb rather than forming road-center arms.
        links = without_service_lane_links( *omb, tripoint_abs_omt( tile, 0 ), links );
        if( !is_viaduct_underpass( world, tile, terrain ) ) {
            links &= ~cell.mapped_wide_connections;
        }
    } else if( type == oter_type_bridge || is_highway_omt( terrain ) ||
               ( mapped && !is_viaduct_underpass( world, tile, terrain ) &&
                 grounded_controlled_highway_at( world, tile ) ) ) {
        links = 0;
    } else {
        std::size_t connected = 0;
        for( const om_direction::type dir : om_direction::all ) {
            if( !om_lines::has_segment( links, dir ) ) {
                continue;
            }
            const oter_id &neighbor = omb->ter_existing(
                                          tripoint_abs_omt( tile + om_direction::displace( dir ), 0 ) );
            if( neighbor &&
                ( neighbor->get_type_id() == oter_type_road ||
                  neighbor->get_type_id() == oter_type_atlas_road_bridge ) &&
                om_lines::has_segment( neighbor->get_line(), om_direction::opposite( dir ) ) ) {
                connected = om_lines::set_segment( connected, dir );
            }
        }
        links = connected;
    }
    if( mapped && ( links & cell.mapped_narrow_connections ) != 0 ) {
        const bridge_span_owner owner = wide_bridge_spans_at( world, tile, mapped, city_streets );
        if( !owner->empty() ) {
            const point tile_center = tile.raw() * road_span + point( SEEX, SEEY );
            std::vector<const wide_bridge_span *> spans;
            for( const wide_bridge_span &s : *owner ) {
                if( s.contains( tile_center, road_span ) ) {
                    spans.push_back( &s );
                }
            }
            links = masked_diagonal_bridge_links( tile, links, cell, spans );
        }
    }
    return links;
}

void stamp_footprint_tile( const wide_route &route, const highway_stroke &stroke, int corridor,
                           int offset, point first, int width, int height,
                           unsigned char footprint, bool controlled, point sample,
                           std::vector<unsigned char> &result )
{
    const point local = sample - first;
    for( int row = std::max( 0, local.y - offset );
         row <= std::min( height - 1, local.y + offset ); ++row ) {
        for( int column = std::max( 0, local.x - offset );
             column <= std::min( width - 1, local.x + offset ); ++column ) {
            if( highway_tile_distance( route, stroke, first + point( column, row ) ) < corridor ) {
                unsigned char &cell = result[row * width + column];
                const unsigned char prev_val = static_cast<unsigned char>( cell & 0x7FU );
                const unsigned char prev_ctrl = static_cast<unsigned char>( cell & 0x80U );
                cell = static_cast<unsigned char>(
                           std::max( footprint, prev_val ) | prev_ctrl | ( controlled ? 0x80U : 0U ) );
            }
        }
    }
}

std::vector<unsigned char> highway_footprint_combined( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, int width, int height, bool mapped, bool arterials )
{
    std::vector<unsigned char> result( width * height );
    const point first = origin.raw();
    const point halo( wide_highway_halo, wide_highway_halo );
    visit_wide_routes( world, origin - halo, width + 2 * halo.x, height + 2 * halo.y,
    mapped, arterials, false, [&]( const wide_route & route ) {
        const bool controlled = route.controlled_access || route.ramp || route.auxiliary;
        const highway_stroke stroke = make_highway_stroke( route );
        const int corridor = stroke.half_width + highway_shoulder;
        const int offset = ( corridor + SEEX - 1 ) / road_span + 1;
        const unsigned eff_lanes = ( route.ramp || route.auxiliary ) ?
                                   std::max<unsigned>( 3U, route.lanes ) : route.lanes;
        const unsigned char footprint = static_cast<unsigned char>( ( eff_lanes * 2 + stroke.vertical ) &
                                        0x7FU );
        visit_road_raster( divide_xy_round_to_minus_infinity( route.begin, road_span ),
                           divide_xy_round_to_minus_infinity( route.end, road_span ),
                           first - point( offset, offset ),
                           first + point( width - 1 + offset, height - 1 + offset ),
        [&]( point, point sample ) {
            stamp_footprint_tile( route, stroke, corridor, offset, first, width, height,
                                  footprint, controlled, sample, result );
        } );
    } );
    return result;
}
} // namespace

double highway_tile_distance( const wide_route &route, const highway_stroke &stroke, point tile )
{
    const point low = tile * road_span;
    const point high = low + point( road_span, road_span );
    if( clip_highway_stroke( route, stroke, low, high ) ) {
        return 0.0;
    }
    const auto endpoint_distance = [low, high]( point endpoint ) {
        return std::hypot( endpoint.x - std::clamp( endpoint.x, low.x, high.x ),
                           endpoint.y - std::clamp( endpoint.y, low.y, high.y ) );
    };
    double distance = std::min( endpoint_distance( route.begin ), endpoint_distance( route.end ) );
    for( const point &corner : {
             low, point( low.x, high.y ), point( high.x, low.y ), high
         } ) {
        const point offset = corner - route.begin;
        distance = std::min( distance, highway_distance( stroke, offset.x, offset.y ) );
    }
    return distance;
}

int highway_half_width( unsigned lanes )
{
    return std::clamp( static_cast<int>( lanes ), 4, 12 ) * SEEX / 2 - highway_shoulder;
}

highway_stroke make_highway_stroke( const wide_route &segment )
{
    const point delta = segment.end - segment.begin;
    const double length = std::hypot( delta.x, delta.y );
    const int width = segment.half_width > 0 ? segment.half_width : highway_half_width( segment.lanes );
    if( length == 0 ) {
        return { 0, 0, 0, width, false };
    }
    return { delta.x / length, delta.y / length, length, width,
             std::abs( delta.y ) > std::abs( delta.x ) };
}

point highway_alignment( const road_segment &route )
{
    return route.lanes % 4 == 0 ? point( SEEX, SEEY ) : point::zero;
}

double highway_distance( const highway_stroke &stroke, double east, double south )
{
    const double along = std::clamp( east * stroke.east + south * stroke.south, 0.0, stroke.length );
    const double dx = east - stroke.east * along, dy = south - stroke.south * along;
    return std::sqrt( dx * dx + dy * dy );
}

route_projection project_to_corridor( const highway_stroke &stroke, double east, double south,
                                      bool square_begin, bool square_end )
{
    const double raw_along = east * stroke.east + south * stroke.south;
    const double clamped = std::clamp( raw_along, 0.0, stroke.length );
    const double perp = std::abs( south * stroke.east - east * stroke.south );
    double distance = std::hypot( east - stroke.east * clamped, south - stroke.south * clamped );
    if( ( square_begin && raw_along < 0.0 ) || ( square_end && raw_along > stroke.length ) ) {
        const double overshoot = raw_along < 0.0 ? -raw_along : raw_along - stroke.length;
        if( overshoot > highway_shoulder + 0.5 ) {
            distance = std::numeric_limits<double>::max();
        } else {
            const double side_excess = std::max( 0.0, perp - stroke.half_width );
            distance = stroke.half_width + std::hypot( side_excess, overshoot );
        }
    }
    return { raw_along, distance, perp, raw_along >= 0.0 && raw_along <= stroke.length };
}

bool corridor_preferred( bool paved, const wide_route &cand, double cand_dist, double cand_perp,
                         bool has_chosen, bool chosen_paved, const wide_route &chosen,
                         double chosen_dist, double chosen_perp )
{
    if( !has_chosen ) {
        return true;
    }
    const bool cand_freeway = cand.controlled_access && !cand.ramp && !cand.auxiliary;
    const bool chosen_freeway = chosen.controlled_access && !chosen.ramp && !chosen.auxiliary;
    const bool cand_street = !cand.controlled_access && !cand.ramp && !cand.auxiliary;
    const bool chosen_street = !chosen.controlled_access && !chosen.ramp && !chosen.auxiliary;
    if( cand_freeway && chosen_street ) {
        return true;
    }
    if( chosen_freeway && cand_street ) {
        return false;
    }
    if( paved != chosen_paved ) {
        return paved;
    }
    if( cand.controlled_access != chosen.controlled_access ) {
        return cand.controlled_access;
    }
    if( cand.lanes != chosen.lanes ) {
        return cand.lanes > chosen.lanes;
    }
    if( std::abs( cand_dist - chosen_dist ) > 1e-4 ) {
        return cand_dist < chosen_dist;
    }
    return cand_perp < chosen_perp;
}

std::optional<std::pair<point, point>> clip_highway_stroke( const wide_route &route,
                                    const highway_stroke &stroke, point low, point high )
{
    double first = 0;
    double last = stroke.length;
    for( int axis = 0; axis < 2; ++axis ) {
        const double start = axis == 0 ? route.begin.x : route.begin.y;
        const double direction = axis == 0 ? stroke.east : stroke.south;
        const int minimum = axis == 0 ? low.x : low.y;
        const int maximum = axis == 0 ? high.x : high.y;
        if( std::abs( direction ) < 1e-12 ) {
            if( start < minimum || start > maximum ) {
                return std::nullopt;
            }
            continue;
        }
        const double a = ( minimum - start ) / direction;
        const double b = ( maximum - start ) / direction;
        first = std::max( first, std::min( a, b ) );
        last = std::min( last, std::max( a, b ) );
        if( first > last ) {
            return std::nullopt;
        }
    }
    return std::make_pair( route.begin + point( std::lround( first * stroke.east ),
                           std::lround( first * stroke.south ) ),
                           route.begin + point( std::lround( last * stroke.east ),
                                   std::lround( last * stroke.south ) ) );
}

void visit_road_raster( point begin, point end, point low, point high,
                        const std::function<void( point, point )> &visit )
{
    const point delta = end - begin;
    const point extent = delta.abs();
    const int length = std::max( extent.x, extent.y );
    if( length == 0 ) {
        visit( begin, begin );
        return;
    }
    const point direction( ( delta.x > 0 ) - ( delta.x < 0 ),
                           ( delta.y > 0 ) - ( delta.y < 0 ) );
    const bool east_west = extent.x >= extent.y;
    const int start = east_west ? begin.x : begin.y;
    const int sign = east_west ? direction.x : direction.y;
    const int minimum = east_west ? low.x : low.y;
    const int maximum = east_west ? high.x : high.y;
    const int first = std::max( 0, sign > 0 ? minimum - start : start - maximum );
    const int last = std::min( length, sign > 0 ? maximum - start : start - minimum );
    const int short_axis = std::min( extent.x, extent.y );
    const auto at = [begin, length, short_axis, direction, east_west]( int step ) {
        if( length == short_axis ) {
            return begin + direction * step;
        }
        const int minor = step == 0 ? 0 : static_cast<int>(
                              ( static_cast<std::int64_t>( short_axis ) * ( step - 1 ) + length - 1 ) / length );
        return begin + ( east_west ? point( direction.x * step, direction.y * minor ) :
                         point( direction.x * minor, direction.y * step ) );
    };
    for( int step = first; step <= last; ++step ) {
        visit( at( std::max( 0, step - 1 ) ), at( step ) );
    }
}

void emit_arterial_routes_from_network( const ccb::sim::WorldRuntime *const world,
                                        point_abs_omt origin, int width, int height,
                                        const std::vector<road_cell> &network,
                                        bool use_placed_streets,
                                        const std::function<void( const wide_route & )> &visit )
{
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    for( int row = 0; row < height; ++row ) {
        for( int column = 0; column < width; ++column ) {
            emit_placed_arterial_tile( world, omb, origin + point( column, row ),
                                       network[row * width + column], use_placed_streets, visit );
        }
    }
}

void visit_wide_routes( const ccb::sim::WorldRuntime *const world, point_abs_omt origin, int width,
                        int height, bool mapped, bool arterials, bool use_placed_streets,
                        const std::function<void( const wide_route & )> &visit, bool connections )
{
    const point first = origin.raw();
    if( mapped ) {
        if( connections ) {
            for( const wide_route &route :
                 highway_connection_routes( world, origin, width, height, arterials ) ) {
                visit( route );
            }
        }
        visit_roads( first, first + point( width - 1, height - 1 ),
        [&]( const road_segment & route ) {
            if( route.lanes >= 4 && route.begin != route.end ) {
                const point offset = point( SEEX, SEEY ) + highway_alignment( route );
                visit( wide_route{ route.begin * road_span + offset,
                                   route.end * road_span + offset, route.lanes, true } );
            }
        }, 4 );
    }
    if( !arterials ) {
        return;
    }
    const std::vector<road_cell> streets = road_network_impl( world, origin, width, height, true, 4 );
    emit_arterial_routes_from_network( world, origin, width, height, streets, use_placed_streets,
                                       visit );
}

void visit_mapped_narrow_routes( point_abs_omt origin, int width, int height,
                                 const std::function<void( const wide_route & )> &visit )
{
    visit_roads( origin.raw(), origin.raw() + point( width - 1, height - 1 ),
    [&]( const road_segment & road ) {
        if( road.lanes < 4 && road.begin != road.end ) {
            visit( mapped_route_from_segment( road ) );
        }
    } );
}

void visit_local_road_routes( const ccb::sim::WorldRuntime *const world, point_abs_omt origin,
                              int width, int height, bool mapped, bool city_streets,
                              bool use_placed_streets,
                              const std::function<void( const wide_route & )> &visit )
{
    const auto network = road_network( world, origin, width, height, city_streets );
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    for( int y = 0; y < height; ++y ) {
        for( int x = 0; x < width; ++x ) {
            const road_cell &cell = network[y * width + x];
            std::size_t links = ( cell.street_connections | cell.mapped_narrow_connections ) &
                                ~cell.arterial_connections;
            const point_abs_omt tile = origin + point( x, y );
            if( use_placed_streets ) {
                links = resolve_placed_local_links( world, omb, tile, cell, links, mapped, city_streets );
            }
            if( mapped ) {
                // The source polyline supplies the road, not its cardinal raster arms.
                links &= ~cell.mapped_narrow_connections;
            }
            const point center = tile.raw() * road_span + point( SEEX, SEEY );
            int link_count = 0;
            for( const om_direction::type dir : om_direction::all ) {
                if( om_lines::has_segment( links, dir ) ) {
                    ++link_count;
                }
            }
            for( const om_direction::type dir : om_direction::all ) {
                if( om_lines::has_segment( links, dir ) ) {
                    const point edge = center + om_direction::displace( dir ).raw() * SEEX;
                    const bool dead_end = use_placed_streets && link_count == 1;
                    visit( wide_route{ std::min( center, edge ), std::max( center, edge ), 2, false, 8,
                                       false, false, false,
                                       dead_end &&center < edge, dead_end &&edge < center } );
                }
            }
        }
    }
}

namespace
{
std::shared_ptr<const std::vector<unsigned char>> highway_footprint_chunk(
            const ccb::sim::WorldRuntime *const world, point bucket, bool mapped, bool city_streets )
{
    constexpr int side = 64;
    const tripoint key( bucket, ( mapped ? 1 : 0 ) | ( city_streets ? 2 : 0 ) |
                        ( elevation_active( world ) ? 4 : 0 ) );
    TransportWorldCache *const cache_owner = get_transport_cache( world );
    using chunk_owner = std::shared_ptr<const std::vector<unsigned char>>;
    chunk_owner cells;
    if( cache_owner != nullptr ) {
        cells = cache_owner->get_locked( cache_owner->highway_footprint, key, chunk_owner{} );
    }
    if( !cells ) {
        cells = std::make_shared<const std::vector<unsigned char>>(
                    highway_footprint_combined( world, point_abs_omt( bucket ), side, side,
                                                mapped, city_streets ) );
        if( cache_owner != nullptr ) {
            cache_owner->insert_locked( cache_owner->highway_footprint, 512, key, cells );
        }
    }
    return cells;
}
} // namespace

unsigned char highway_footprint_at( const ccb::sim::WorldRuntime *const world, point_abs_omt tile,
                                    bool mapped, bool city_streets, bool controlled_only )
{
    const bool near_mapped_hw =
        mapped && has_any_road( tile.raw() - point( 64, 64 ), tile.raw() + point( 64, 64 ), 4 );
    if( controlled_only ) {
        if( !near_mapped_hw ) {
            return 0;
        }
    } else if( !near_mapped_hw &&
               ( !city_streets ||
                 !urban_footprint_intersects_box( tile - point( 6, 6 ), tile + point( 6, 6 ), 0 ) ) ) {
        return 0;
    }
    constexpr int side = 64;
    const point bucket = divide_xy_round_to_minus_infinity( tile.raw(), side ) * side;
    const auto cells = highway_footprint_chunk( world, bucket, mapped, city_streets );
    const point local = tile.raw() - bucket;
    const unsigned char raw = ( *cells )[local.y * side + local.x];
    return controlled_only ? static_cast<unsigned char>( ( raw & 0x80U ) != 0 ? 1U : 0U )
           : static_cast<unsigned char>( raw & 0x7FU );
}

std::vector<unsigned char> highway_footprint_rect_raw( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, int width, int height, bool mapped, bool city_streets )
{
    if( width <= 0 || height <= 0 ) {
        return {};
    }
    const point first = origin.raw();
    const point last = first + point( width - 1, height - 1 );
    const bool near_mapped_hw =
        mapped && has_any_road( first - point( 64, 64 ), last + point( 64, 64 ), 4 );
    if( !near_mapped_hw &&
        ( !city_streets ||
          !urban_footprint_intersects_box( origin - point( 6, 6 ),
                                           origin + point( width + 5, height + 5 ), 0 ) ) ) {
        return std::vector<unsigned char>( static_cast<std::size_t>( width ) * height, 0 );
    }
    if( world == nullptr ) {
        return highway_footprint_combined( nullptr, origin, width, height, mapped, city_streets );
    }
    constexpr int side = 64;
    std::vector<unsigned char> result( static_cast<std::size_t>( width ) * height );
    const point c_min = divide_xy_round_to_minus_infinity( first, side ) * side;
    const point c_max = divide_xy_round_to_minus_infinity( last, side ) * side;
    for( int cy = c_min.y; cy <= c_max.y; cy += side ) {
        for( int cx = c_min.x; cx <= c_max.x; cx += side ) {
            const auto chunk = highway_footprint_chunk( world, point( cx, cy ), mapped, city_streets );
            const int y0 = std::max( first.y, cy );
            const int y1 = std::min( last.y + 1, cy + side );
            const int x0 = std::max( first.x, cx );
            const int x1 = std::min( last.x + 1, cx + side );
            const int count = x1 - x0;
            for( int y = y0; y < y1; ++y ) {
                const unsigned char *const src = chunk->data() + ( y - cy ) * side + ( x0 - cx );
                unsigned char *const dst = result.data() + ( y - first.y ) * width + ( x0 - first.x );
                std::copy_n( src, count, dst );
            }
        }
    }
    return result;
}

namespace
{
std::shared_ptr<const std::vector<terrain>> atlas_terrain_chunk(
            const ccb::sim::WorldRuntime *const world, point chunk_origin )
{
    constexpr int chunk_side = 64;
    using chunk_owner = std::shared_ptr<const std::vector<terrain>>;
    TransportWorldCache *const cache_owner = get_transport_cache( world );
    chunk_owner grid;
    if( cache_owner != nullptr ) {
        grid = cache_owner->get_locked( cache_owner->atlas_terrain, chunk_origin, chunk_owner{} );
    }
    if( !grid ) {
        grid = std::make_shared<const std::vector<terrain>>(
                   raster( point_abs_omt( chunk_origin ), chunk_side, chunk_side ) );
        if( cache_owner != nullptr ) {
            cache_owner->insert_locked( cache_owner->atlas_terrain, 256, chunk_origin, grid );
        }
    }
    return grid;
}
} // namespace

terrain atlas_terrain_at( const ccb::sim::WorldRuntime *const world, point_abs_omt tile )
{
    constexpr int chunk_side = 64;
    const point chunk_origin = divide_xy_round_to_minus_infinity( tile.raw(), chunk_side ) * chunk_side;
    const auto grid = atlas_terrain_chunk( world, chunk_origin );
    const point local = tile.raw() - chunk_origin;
    return ( *grid )[local.y * chunk_side + local.x];
}

std::vector<terrain> atlas_terrain_rect( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, int width, int height )
{
    if( width <= 0 || height <= 0 ) {
        return {};
    }
    if( world == nullptr ) {
        return raster( origin, width, height );
    }
    constexpr int chunk_side = 64;
    std::vector<terrain> result( static_cast<std::size_t>( width ) * height );
    const point first = origin.raw();
    const point last = first + point( width - 1, height - 1 );
    const point c_min = divide_xy_round_to_minus_infinity( first, chunk_side ) * chunk_side;
    const point c_max = divide_xy_round_to_minus_infinity( last, chunk_side ) * chunk_side;
    for( int cy = c_min.y; cy <= c_max.y; cy += chunk_side ) {
        for( int cx = c_min.x; cx <= c_max.x; cx += chunk_side ) {
            const auto chunk = atlas_terrain_chunk( world, point( cx, cy ) );
            const int y0 = std::max( first.y, cy );
            const int y1 = std::min( last.y + 1, cy + chunk_side );
            const int x0 = std::max( first.x, cx );
            const int x1 = std::min( last.x + 1, cx + chunk_side );
            const int count = x1 - x0;
            for( int y = y0; y < y1; ++y ) {
                const terrain *const src = chunk->data() + ( y - cy ) * chunk_side + ( x0 - cx );
                terrain *const dst = result.data() + ( y - first.y ) * width + ( x0 - first.x );
                std::copy_n( src, count, dst );
            }
        }
    }
    return result;
}

bool atlas_shore_wet_at( const ccb::sim::WorldRuntime *const world, point sample )
{
    const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( sample ) );
    if( atlas_terrain_at( world, tile ) != terrain::land ) {
        return true;
    }
    using shore_owner = std::shared_ptr<const shore_entry>;
    const tripoint key( tile.raw(), elevation_active( world ) ? 1 : 0 );
    TransportWorldCache *const cache_owner = get_transport_cache( world );
    shore_owner entry;
    if( cache_owner != nullptr ) {
        entry = cache_owner->get_locked( cache_owner->atlas_shore, key, shore_owner{} );
    }
    if( !entry ) {
        auto created = std::make_shared<shore_entry>();
        created->near_water = shoreline_water_tiles( world, tile, created->kinds );
        if( cache_owner != nullptr ) {
            cache_owner->insert_locked( cache_owner->atlas_shore, 2048, key,
                                        shore_owner( created ) );
        }
        entry = std::move( created );
    }
    if( !entry->near_water ) {
        return false;
    }
    const point local = sample - project_to<coords::ms>( tile ).raw();
    if( local.x < 0 || local.y < 0 || local.x >= road_span || local.y >= road_span ) {
        return false;
    }
    return entry->kinds[local.y * road_span + local.x] != terrain::land;
}

bool is_highway_omt( const oter_id &omt )
{
    if( !omt ) {
        return false;
    }
    const std::string &tid = omt->get_type_id().str();
    return tid == "atlas_highway_north_south" || tid == "atlas_highway_east_west";
}
} // namespace transport_detail

std::vector<bool> mapped_road_footprint( point_abs_omt origin, int width, int height,
        unsigned minimum_lanes )
{
    std::vector<bool> result( width * height, false );
    const point halo( transport_detail::wide_highway_halo, transport_detail::wide_highway_halo );
    transport_detail::visit_roads(
        origin.raw() - halo, origin.raw() + point( width - 1, height - 1 ) + halo,
    [&]( const transport_detail::road_segment & segment ) {
        const transport_detail::wide_route route =
            transport_detail::mapped_route_from_segment( segment );
        const transport_detail::highway_stroke stroke =
            transport_detail::make_highway_stroke( route );
        const int radius = stroke.half_width + transport_detail::highway_shoulder;
        const point padding( radius, radius );
        const point low_ms( std::min( route.begin.x, route.end.x ),
                            std::min( route.begin.y, route.end.y ) );
        const point high_ms( std::max( route.begin.x, route.end.x ),
                             std::max( route.begin.y, route.end.y ) );
        const point low = divide_xy_round_to_minus_infinity(
                              low_ms - padding, transport_detail::road_span ) - origin.raw();
        const point high = divide_xy_round_to_minus_infinity(
                               high_ms + padding, transport_detail::road_span ) - origin.raw();
        for( int y = std::max( 0, low.y ); y <= std::min( height - 1, high.y ); ++y ) {
            for( int x = std::max( 0, low.x ); x <= std::min( width - 1, high.x ); ++x ) {
                if( transport_detail::highway_tile_distance(
                        route, stroke, origin.raw() + point( x, y ) ) < radius ) {
                    result[y * width + x] = true;
                }
            }
        }
    }, minimum_lanes );
    return result;
}

std::vector<unsigned char> wide_highway_footprint( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, int width, int height, bool mapped, bool arterials )
{
    std::vector<unsigned char> cells =
        transport_detail::highway_footprint_rect_raw( world, origin, width, height, mapped, arterials );
    for( unsigned char &cell : cells ) {
        cell &= 0x7FU;
    }
    return cells;
}

bool controlled_highway_at( const ccb::sim::WorldRuntime *const world, point_abs_omt tile,
                            bool city_streets )
{
    return transport_detail::highway_footprint_at( world, tile, true, city_streets, true ) != 0;
}

std::vector<unsigned char> controlled_highway_footprint( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, int width, int height, bool city_streets )
{
    std::vector<unsigned char> cells =
        transport_detail::highway_footprint_rect_raw( world, origin, width, height, true, city_streets );
    for( unsigned char &cell : cells ) {
        cell = ( cell & 0x80U ) != 0 ? 1U : 0U;
    }
    return cells;
}

std::vector<terrain> cached_terrain_rect( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, int width, int height )
{
    return transport_detail::atlas_terrain_rect( world, origin, width, height );
}

bool wide_highway_at( const ccb::sim::WorldRuntime *const world, point_abs_omt tile,
                      bool mapped, bool city_streets )
{
    return transport_detail::highway_footprint_at( world, tile, mapped, city_streets, false ) != 0;
}

bool highway_service_connection_at( const ccb::sim::WorldRuntime *const world, point_abs_omt tile,
                                    bool city_streets )
{
    for( const highway_service_site &site :
         highway_services( world, tile - point( 2, 2 ), 5, 5, city_streets ) ) {
        for( const point_abs_omt &lot : site.lots ) {
            if( lot + site.facing == tile &&
                std::find( site.lots.begin(), site.lots.end(), tile ) == site.lots.end() ) {
                return true;
            }
        }
    }
    return false;
}

} // namespace north_america
