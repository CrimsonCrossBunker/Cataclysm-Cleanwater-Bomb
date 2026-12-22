#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <optional>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "sim/world/world_runtime.h"

static const oter_type_str_id oter_type_atlas_raised_bridge_deck( "atlas_raised_bridge_deck" );
static const oter_type_str_id oter_type_road( "road" );

namespace north_america::transport_detail
{
namespace
{

bool is_redundant_parallel_mapped_link(
    const ccb::sim::WorldRuntime *world, overmapbuffer *omb, point_abs_omt tile,
    om_direction::type dir, bool mapped, const std::vector<wide_route> &narrow_routes )
{
    if( !mapped || omb == nullptr || narrow_routes.empty() ) {
        return false;
    }
    const point_abs_omt nb = tile + om_direction::displace( dir ).raw();
    const oter_id ter_a = omb->ter_existing( tripoint_abs_omt( tile, 0 ) );
    const oter_id ter_b = omb->ter_existing( tripoint_abs_omt( nb, 0 ) );
    if( !ter_a || !ter_b || ter_a->get_type_id() != oter_type_road ||
        ter_b->get_type_id() != oter_type_road ) {
        return false;
    }
    const om_direction::type opp = om_direction::opposite( dir );
    if( !om_lines::has_segment( ter_a->get_line(), dir ) ||
        !om_lines::has_segment( ter_b->get_line(), opp ) ) {
        return false;
    }
    const road_cell cell_a = road_network( world, tile, 1, 1 ).front();
    const road_cell cell_b = road_network( world, nb, 1, 1 ).front();
    if( cell_a.arterial_connections != 0 || cell_b.arterial_connections != 0 ||
        cell_a.mapped_wide_connections != 0 || cell_b.mapped_wide_connections != 0 ||
        om_lines::has_segment( cell_a.mapped_narrow_connections, dir ) ||
        om_lines::has_segment( cell_b.mapped_narrow_connections, opp ) ) {
        return false;
    }
    const bool a_on_mapped = cell_a.mapped_narrow_connections != 0;
    if( a_on_mapped == ( cell_b.mapped_narrow_connections != 0 ) ) {
        return false;
    }
    const point_abs_omt side_tile = a_on_mapped ? nb : tile;
    const point_abs_omt mapped_tile = a_on_mapped ? tile : nb;
    const oter_id side_ter = a_on_mapped ? ter_b : ter_a;
    const om_direction::type side_edge = a_on_mapped ? opp : dir;
    if( ( side_ter->get_line() & ~om_lines::set_segment( 0, side_edge ) ) == 0 ) {
        return false;
    }
    const point c_side = side_tile.raw() * road_span + point( SEEX, SEEY );
    const point c_mapped = mapped_tile.raw() * road_span + point( SEEX, SEEY );
    const point step = om_direction::displace( dir ).raw();
    const double attach_radius = std::hypot( SEEX, SEEY );
    for( const wide_route &route : narrow_routes ) {
        const highway_stroke stroke = make_highway_stroke( route );
        if( stroke.length <= 0.0 ||
            std::abs( step.x * stroke.east + step.y * stroke.south ) < 0.7 ) {
            continue;
        }
        const int corridor = stroke.half_width + highway_shoulder;
        if( highway_tile_distance( route, stroke, mapped_tile.raw() ) >= corridor ) {
            continue;
        }
        const point off_s = c_side - route.begin;
        const double along_s = off_s.x * stroke.east + off_s.y * stroke.south;
        if( along_s < -SEEX || along_s > stroke.length + SEEX ||
            highway_distance( stroke, off_s.x, off_s.y ) >= corridor + attach_radius ) {
            continue;
        }
        const double perp_s = -off_s.x * stroke.south + off_s.y * stroke.east;
        const point off_m = c_mapped - route.begin;
        const double perp_m = -off_m.x * stroke.south + off_m.y * stroke.east;
        if( perp_s * perp_m < 0.0 && std::abs( perp_m ) > stroke.half_width ) {
            continue;
        }
        return true;
    }
    return false;
}

bool is_redundant_local_segment( const ccb::sim::WorldRuntime *world, overmapbuffer *omb,
                                 const wide_route &seg, bool mapped,
                                 const std::vector<wide_route> &narrow_routes )
{
    if( !mapped || narrow_routes.empty() || seg.controlled_access || seg.ramp || seg.auxiliary ) {
        return false;
    }
    const point delta = seg.end - seg.begin;
    if( std::abs( delta.x ) + std::abs( delta.y ) != SEEX ) {
        return false;
    }
    const bool begin_is_center = modulo( seg.begin.x, road_span ) == SEEX &&
                                 modulo( seg.begin.y, road_span ) == SEEY;
    const point center = begin_is_center ? seg.begin : seg.end;
    const point step = ( begin_is_center ? seg.end : seg.begin ) - center;
    const om_direction::type dir = step.x > 0 ? om_direction::type::east :
                                   step.x < 0 ? om_direction::type::west :
                                   step.y > 0 ? om_direction::type::south :
                                   om_direction::type::north;
    const point_abs_omt tile( divide_xy_round_to_minus_infinity( center, road_span ) );
    return is_redundant_parallel_mapped_link( world, omb, tile, dir, mapped, narrow_routes );
}

std::size_t prune_local_arms( const ccb::sim::WorldRuntime *world, overmapbuffer *omb,
                              point_abs_omt tile, const road_cell &road, std::size_t local_links,
                              bool mapped, const std::vector<wide_route> &narrow_routes )
{
    std::size_t local_arms = local_links & ~road.mapped_narrow_connections;
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( local_arms, dir ) &&
            is_redundant_parallel_mapped_link( world, omb, tile, dir, mapped, narrow_routes ) ) {
            local_arms &= ~om_lines::set_segment( 0, dir );
        }
    }
    return local_arms;
}

bool local_arms_reach_mapped_tile( const ccb::sim::WorldRuntime *world, point_abs_omt tile,
                                   std::size_t local_arms )
{
    for( const om_direction::type dir : om_direction::all ) {
        if( !om_lines::has_segment( local_arms, dir ) ) {
            continue;
        }
        const point_abs_omt nb = tile + om_direction::displace( dir ).raw();
        if( road_network( world, nb, 1, 1 ).front().mapped_narrow_connections != 0 ) {
            return true;
        }
    }
    return false;
}

std::optional<point> nearest_mapped_junction( point center,
        const std::vector<wide_route> &narrow_routes )
{
    std::optional<point> best;
    double best_dist = std::numeric_limits<double>::max();
    const double attach_radius = std::hypot( SEEX, SEEY );
    for( const wide_route &route : narrow_routes ) {
        const highway_stroke stroke = make_highway_stroke( route );
        if( stroke.length <= 0.0 ) {
            continue;
        }
        const point off = center - route.begin;
        const int corridor = stroke.half_width + highway_shoulder;
        if( highway_distance( stroke, off.x, off.y ) >= corridor + attach_radius ) {
            continue;
        }
        const double along = std::clamp( off.x * stroke.east + off.y * stroke.south,
                                         0.0, stroke.length );
        const point junction = route.begin + point( std::lround( along * stroke.east ),
                               std::lround( along * stroke.south ) );
        const double dist = std::hypot( center.x - junction.x, center.y - junction.y );
        if( dist < best_dist ) {
            best = junction;
            best_dist = dist;
        }
    }
    return best;
}

std::optional<wide_route> neighbor_mapped_connector(
    const ccb::sim::WorldRuntime *world, overmapbuffer *omb, point_abs_omt tile,
    bool mapped, bool arterials, const std::vector<wide_route> &narrow_routes )
{
    if( !mapped || omb == nullptr || narrow_routes.empty() ) {
        return std::nullopt;
    }
    const tripoint_abs_omt pos( tile, 0 );
    const oter_id ter = omb->ter_existing( pos );
    if( !ter || ter->get_type_id() != oter_type_road ) {
        return std::nullopt;
    }
    const oter_id above = omb->ter_existing( tripoint_abs_omt( tile, 1 ) );
    if( above && above->get_type_id() == oter_type_atlas_raised_bridge_deck ) {
        return std::nullopt;
    }
    const road_cell road = road_network( world, tile, 1, 1 ).front();
    const std::size_t wide_links = ( arterials ? road.arterial_connections : 0 ) |
                                   road.mapped_wide_connections;
    const std::size_t street_links = without_service_lane_links( *omb, pos, ter->get_line() );
    const std::size_t local_links = street_links & ~wide_links;
    const std::size_t local_arms = prune_local_arms( world, omb, tile, road, local_links,
                                   mapped, narrow_routes );
    if( local_arms == 0 || local_arms_reach_mapped_tile( world, tile, local_arms ) ) {
        return std::nullopt;
    }
    const point center = project_to<coords::ms>( tile ).raw() + point( SEEX, SEEY );
    const auto junction = nearest_mapped_junction( center, narrow_routes );
    if( !junction || *junction == center ) {
        return std::nullopt;
    }
    return wide_route{ std::min( center, *junction ), std::max( center, *junction ),
                       2, false, 8 };
}

} // namespace

void sample_local_road_sources( mapgendata &dat, bool mapped, bool arterials,
                                const road_cell &road, std::size_t local_links,
                                bool had_mapped_narrow, bool had_ramp_outlet,
                                const point *mapped_junction,
                                const std::vector<wide_route> &narrow_routes,
                                const std::function<void( const wide_route & )> &sample_route )
{
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    const point halo( wide_highway_halo, wide_highway_halo );
    visit_local_road_routes( world, dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1,
    mapped, arterials, true, [&]( const wide_route & route ) {
        if( !is_redundant_local_segment( world, omb, route, mapped, narrow_routes ) ) {
            sample_route( route );
        }
    } );
    if( mapped && !narrow_routes.empty() ) {
        for( int dy = -1; dy <= 1; ++dy ) {
            for( int dx = -1; dx <= 1; ++dx ) {
                if( dx == 0 && dy == 0 ) {
                    continue;
                }
                const auto conn = neighbor_mapped_connector(
                                      world, omb, dat.pos().xy() + point( dx, dy ),
                                      mapped, arterials, narrow_routes );
                if( conn ) {
                    sample_route( *conn );
                }
            }
        }
    }
    if( local_links == 0 ) {
        return;
    }
    const std::size_t local_arms = had_mapped_narrow ?
                                   prune_local_arms( world, omb, dat.pos().xy(), road, local_links,
                                           mapped, narrow_routes ) :
                                   local_links;
    const point center = project_to<coords::ms>( dat.pos().xy() ).raw() + point( SEEX, SEEY );
    if( local_arms != 0 && had_mapped_narrow && mapped_junction != nullptr &&
        *mapped_junction != center &&
        !local_arms_reach_mapped_tile( world, dat.pos().xy(), local_arms ) ) {
        sample_route( wide_route{ std::min( center, *mapped_junction ),
                                  std::max( center, *mapped_junction ),
                                  2, false, 8 } );
    }
    int local_count = 0;
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( local_arms, dir ) ) {
            ++local_count;
        }
    }
    const bool dead_end = local_count == 1 && road.arterial_connections == 0 && !had_ramp_outlet;
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( local_arms, dir ) ) {
            const point edge = center + om_direction::displace( dir ).raw() * SEEX;
            sample_route( { std::min( center, edge ), std::max( center, edge ), 2, false, 8,
                            false, false, false, dead_end &&center < edge,
                            dead_end &&edge < center } );
        }
    }
}

} // namespace north_america::transport_detail
