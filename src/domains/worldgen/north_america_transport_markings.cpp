#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <functional>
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

static const ter_str_id ter_t_atlas_bridge_white( "t_atlas_bridge_white" );
static const ter_str_id ter_t_atlas_pavement_white( "t_atlas_pavement_white" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_guardrail( "t_guardrail" );
static const ter_str_id ter_t_guardrail_hw_air( "t_guardrail_hw_air" );
static const ter_str_id ter_t_pavement( "t_pavement" );
static const ter_str_id ter_t_pavement_hw_air( "t_pavement_hw_air" );
static const ter_str_id ter_t_pavement_y( "t_pavement_y" );
static const ter_str_id ter_t_pavement_y_hw_air( "t_pavement_y_hw_air" );
static const furn_str_id furn_f_traffic_light( "f_traffic_light" );
static const furn_str_id furn_f_sign_stop( "f_sign_stop" );
static const furn_str_id furn_f_street_light( "f_street_light" );
static const oter_type_str_id oter_type_road( "road" );
static const oter_type_str_id oter_type_atlas_service_lane( "atlas_service_lane" );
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
bool road_accepts_service_lane( const mapgendata &dat, const oter_id &road, point_abs_omt pos,
                                om_direction::type direction )
{
    if( road->get_type_id() == oter_type_road ) {
        const std::size_t links = road->get_line();
        if( om_lines::has_segment( links, direction ) ) {
            return true;
        }
        // A through street can accept a lane across its curb without a road branch.
        if( !om_lines::has_segment( links, om_direction::turn_left( direction ) ) ||
            !om_lines::has_segment( links, om_direction::turn_right( direction ) ) ) {
            return false;
        }
    } else {
        const bool north_south_road = static_cast<int>( direction ) % 2 != 0;
        if( road != avenue_flank( north_south_road ) &&
            road != wide_highway_flank( north_south_road ) ) {
            return false;
        }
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
            road_accepts_service_lane( dat, road, dat.pos().xy(), dir ) ) {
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
        return true;
    }
    return road_accepts_service_lane( dat, next, dat.pos().xy() + om_direction::displace( dir ).raw(),
                                      om_direction::opposite( dir ) );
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

void paint_lane_side_connections( mapgendata &dat )
{
    const oter_id &lane = dat.terrain_type();
    constexpr int pavement_start = SEEX - service_lane_half_width;
    constexpr int pavement_end = SEEX + service_lane_half_width;
    for( const om_direction::type dir : om_direction::all ) {
        if( is_service_lane_link( lane, dir ) || !is_service_lane_link( road_neighbor( dat, dir ), dir ) ) {
            continue;
        }
        const point outward = om_direction::displace( dir ).raw();
        for( int across = pavement_start; across < pavement_end; ++across ) {
            for( int depth = 0; depth < pavement_start; ++depth ) {
                dat.m.ter_set( service_lane_mouth_cell( outward, across, depth ), ter_t_pavement.id() );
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
        const bool planted_curb = !sidewalk && ( ground->has_flag( ter_furn_flag::TFLAG_TREE ) ||
                                  ground->has_flag( ter_furn_flag::TFLAG_SHRUB ) );
        if( ground != ter_t_sidewalk && !planted_curb &&
            !ground->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ) {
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
        paint_lane_side_connections( dat );
    }
}


namespace
{
bool is_corridor_on_level( const std::vector<active_corridor> &corridors, std::size_t idx,
                           point absolute, const wide_bridge_query *bridges, int zlevel )
{
    if( bridges == nullptr ) {
        return zlevel == 0;
    }
    const double r = bridges->ramp_distance( corridors[idx].route, absolute );
    return zlevel == 0 ? r < 2.0 : r >= 0.0;
}

bool corridor_continues_beyond( const std::vector<active_corridor> &corridors,
                                std::size_t chosen_idx, point absolute,
                                const wide_bridge_query *bridges, int zlevel,
                                double raw_along )
{
    const wide_route &chosen_route = corridors[chosen_idx].route;
    const point ep = raw_along < 0.0 ? chosen_route.begin : chosen_route.end;
    for( std::size_t j = 0; j < corridors.size(); ++j ) {
        if( j == chosen_idx || !is_corridor_on_level( corridors, j, absolute, bridges, zlevel ) ) {
            continue;
        }
        const wide_route &other = corridors[j].route;
        if( other.auxiliary || other.ramp ||
            other.controlled_access != chosen_route.controlled_access ) {
            continue;
        }
        if( std::min( std::hypot( other.begin.x - ep.x, other.begin.y - ep.y ),
                      std::hypot( other.end.x - ep.x, other.end.y - ep.y ) ) <= 4.0 ) {
            return true;
        }
    }
    return false;
}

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

bool endpoint_has_collinear_link( const std::vector<active_corridor> &corridors,
                                  std::size_t idx, point ep, const wide_bridge_query *bridges,
                                  int zlevel )
{
    const active_corridor &self = corridors[idx];
    const bool from_begin = std::hypot( ep.x - self.route.begin.x, ep.y - self.route.begin.y ) <=
                            std::hypot( ep.x - self.route.end.x, ep.y - self.route.end.y );
    const double sx = from_begin ? self.stroke.east : -self.stroke.east;
    const double sy = from_begin ? self.stroke.south : -self.stroke.south;
    for( std::size_t k = 0; k < corridors.size(); ++k ) {
        if( k == idx || !is_corridor_on_level( corridors, k, ep, bridges, zlevel ) ) {
            continue;
        }
        const active_corridor &other = corridors[k];
        if( other.route.auxiliary || other.route.ramp ||
            other.route.controlled_access != self.route.controlled_access ) {
            continue;
        }
        const double db = std::hypot( other.route.begin.x - ep.x, other.route.begin.y - ep.y );
        const double de = std::hypot( other.route.end.x - ep.x, other.route.end.y - ep.y );
        if( std::min( db, de ) > 4.0 ) {
            continue;
        }
        const double ox = db <= de ? other.stroke.east : -other.stroke.east;
        const double oy = db <= de ? other.stroke.south : -other.stroke.south;
        if( sx * ox + sy * oy <= -0.94 ) {
            return true;
        }
    }
    return false;
}

bool corridor_crosses_target( const std::vector<active_corridor> &corridors, std::size_t idx,
                              std::size_t target_idx, const wide_bridge_query *bridges, int zlevel )
{
    const active_corridor &a = corridors[idx];
    const active_corridor &b = corridors[target_idx];
    const double margin = b.stroke.half_width + 2.0;
    for( const point &ep : {
             a.route.begin, a.route.end
         } ) {
        const route_projection p = project_to_corridor(
                                       b.stroke, ep.x - b.route.begin.x, ep.y - b.route.begin.y,
                                       b.route.square_begin, b.route.square_end );
        if( p.distance <= margin &&
            !endpoint_has_collinear_link( corridors, idx, ep, bridges, zlevel ) ) {
            return false;
        }
    }
    return true;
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
    if( local_links == 0 ) {
        return;
    }
    std::size_t local_arms = had_mapped_narrow ?
                             local_links & ~road.mapped_narrow_connections : local_links;
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( local_arms, dir ) &&
            is_redundant_parallel_mapped_link( world, omb, dat.pos().xy(), dir, mapped,
                                               narrow_routes ) ) {
            local_arms &= ~om_lines::set_segment( 0, dir );
        }
    }
    const point center = project_to<coords::ms>( dat.pos().xy() ).raw() + point( SEEX, SEEY );
    if( local_arms != 0 && had_mapped_narrow && mapped_junction != nullptr &&
        *mapped_junction != center ) {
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

marking_adjustment resolve_corridor_markings( const std::vector<active_corridor> &corridors,
        std::size_t chosen_idx, point absolute, const route_projection &chosen_proj,
        const wide_bridge_query *bridges, int zlevel )
{
    const active_corridor &chosen = corridors[chosen_idx];
    const highway_stroke &stroke = chosen.stroke;
    const double step_major = std::max( std::abs( stroke.east ), std::abs( stroke.south ) );
    double stripe_distance = chosen_proj.distance;
    bool suppress_stripes = false;
    bool clear_median = false;
    if( !chosen_proj.on_segment ) {
        if( corridor_continues_beyond( corridors, chosen_idx, absolute, bridges, zlevel,
                                       chosen_proj.raw_along ) ) {
            stripe_distance = chosen_proj.perp;
        } else {
            suppress_stripes = true;
        }
    }
    if( !suppress_stripes && !chosen.route.auxiliary && !chosen.route.ramp ) {
        for( std::size_t j = 0; j < corridors.size(); ++j ) {
            if( j == chosen_idx || !is_corridor_on_level( corridors, j, absolute, bridges, zlevel ) ) {
                continue;
            }
            const active_corridor &other = corridors[j];
            if( other.route.auxiliary || other.route.ramp ) {
                continue;
            }
            if( chosen.route.controlled_access && !other.route.controlled_access ) {
                continue;
            }
            const route_projection op = project_to_corridor( other.stroke,
                                        absolute.x + 0.5 - other.route.begin.x,
                                        absolute.y + 0.5 - other.route.begin.y,
                                        other.route.square_begin, other.route.square_end );
            // Round end caps fill pavement at seams. Keep arterial stripes
            // across narrower ground-level approaches. The junction painter
            // clears the through stripes at full intersections.
            const bool wider_arterial = zlevel == 0 && chosen.route.lanes >= 4 &&
                                        chosen.route.lanes > other.route.lanes &&
                                        stroke.half_width > other.stroke.half_width;
            if( !chosen.route.controlled_access && !other.route.controlled_access &&
                ( !op.on_segment || wider_arterial ) ) {
                continue;
            }
            if( std::abs( stroke.east * other.stroke.east + stroke.south * other.stroke.south ) >= 0.94 ) {
                continue;
            }
            const bool t_pair = zlevel == 0 && !chosen.route.controlled_access &&
                                !other.route.controlled_access;
            const bool chosen_crosses = t_pair &&
                                        corridor_crosses_target( corridors, chosen_idx, j, bridges, zlevel );
            const bool other_crosses = t_pair &&
                                       corridor_crosses_target( corridors, j, chosen_idx, bridges, zlevel );
            if( chosen_crosses && !other_crosses ) {
                continue;
            }
            const bool minor_stem = !chosen_crosses && other_crosses;
            const double clear_dist = minor_stem ? other.stroke.half_width + 3.0 : other.stroke.half_width;
            if( op.distance >= clear_dist ) {
                continue;
            }
            if( !minor_stem ) {
                const double ep_sep = std::min( {
                    std::hypot( chosen.route.begin.x - other.route.begin.x, chosen.route.begin.y - other.route.begin.y ),
                    std::hypot( chosen.route.begin.x - other.route.end.x, chosen.route.begin.y - other.route.end.y ),
                    std::hypot( chosen.route.end.x - other.route.begin.x, chosen.route.end.y - other.route.begin.y ),
                    std::hypot( chosen.route.end.x - other.route.end.x, chosen.route.end.y - other.route.end.y )
                } );
                if( chosen.route.controlled_access == other.route.controlled_access &&
                    ( chosen.route.lanes == other.route.lanes || chosen.route.controlled_access ) &&
                    ep_sep <= 4.0 ) {
                    continue;
                }
            }
            suppress_stripes = true;
            clear_median = true;
            break;
        }
    }
    return { stripe_distance, step_major, suppress_stripes, clear_median };
}

ter_id highway_lane_surface( unsigned lanes, int stripe, bool dashed, bool controlled,
                             bool elevated, int half_width, bool ramp, bool auxiliary,
                             double exact_distance, double step_major, bool suppress_stripes,
                             bool clear_median )
{
    if( half_width == 0 ) {
        half_width = highway_half_width( lanes );
    }
    const ter_id asphalt = ( elevated ? ter_t_pavement_hw_air : ter_t_pavement ).id();
    const ter_id stripe_white = ( elevated ? ter_t_atlas_bridge_white :
                                  ter_t_atlas_pavement_white ).id();
    const auto on_line = [&]( int target_stripe ) {
        if( stripe != target_stripe ) {
            return false;
        }
        if( exact_distance < 0.0 || step_major >= 0.999 ) {
            return true;
        }
        return std::abs( exact_distance - ( target_stripe + 0.5 ) ) <= 0.5 * step_major + 1e-6;
    };
    if( suppress_stripes && clear_median ) {
        return asphalt;
    }
    if( auxiliary ) {
        return ( !suppress_stripes && ( on_line( half_width - 1 ) ||
                                        ( half_width >= 8 && on_line( 0 ) && dashed ) ) ) ?
               stripe_white : asphalt;
    }
    if( ramp ) {
        return ( !suppress_stripes && ( on_line( half_width - 1 ) ||
                                        ( half_width >= 8 && on_line( 0 ) && dashed ) ) ) ?
               stripe_white : asphalt;
    }
    const int median = controlled ? 2 : 0;
    if( stripe < median ) {
        return elevated ? ter_t_guardrail_hw_air.id() :
               stripe == 0 ? ter_t_guardrail.id() : ter_t_grass.id();
    }
    if( suppress_stripes ) {
        return asphalt;
    }
    if( on_line( median ) ) {
        return ( elevated ? ter_t_pavement_y_hw_air : ter_t_pavement_y ).id();
    }
    const int lanes_per_direction = std::max( 2, static_cast<int>( lanes ) );
    const int lane_width = std::max( 2, ( half_width - median ) / lanes_per_direction );
    const int across = stripe - median;
    const bool white = dashed && across > 0 && across % lane_width == 0 &&
                       across <= lane_width * ( lanes_per_direction - 1 ) &&
                       stripe < half_width - 1 && on_line( stripe );
    return white ? stripe_white : asphalt;
}

static bool allows_junction_markings( const oter_id &terrain )
{
    return is_junction_road( terrain ) || is_avenue_flank( terrain ) || is_highway_omt( terrain );
}

static bool uses_atlas_junction_controls( const mapgendata &dat, overmapbuffer &omb,
        bool mapped, bool arterials )
{
    if( !is_urban_junction( omb, dat.pos() ) ) {
        return false;
    }
    if( !mapped || !controlled_highway_at( dat.m.world(), dat.pos().xy(), arterials ) ) {
        return true;
    }
    return is_viaduct_underpass( dat.m.world(), dat.pos().xy(), dat.terrain_type() );
}

void filter_local_road_controls( mapgendata &dat, std::size_t lane_links )
{
    const oter_id &terrain = dat.terrain_type();
    if( !is_junction_road( terrain ) ) {
        return;
    }
    overmapbuffer *const omb = dat.m.world() != nullptr ? dat.m.world()->overmaps() : nullptr;
    const std::size_t links = omb ? without_service_lane_links( *omb, dat.pos(),
                              road_links_at( terrain ) ) :
                              ( road_links_at( terrain ) & ~lane_links );
    const bool mapped = dat.region.place_roads || dat.region.overmap_highway.has_value();
    const bool arterials = dat.region.city_spec && dat.region.get_settings_city().city_size > 0;
    const bool replace_stop_signs = omb && std::bitset<4>( links ).count() >= 3 &&
                                    ( uses_atlas_junction_controls( dat, *omb, mapped, arterials ) ||
                                      is_underpass_crossroads( *omb, dat.pos() ) );
    for( int y = 0; y < road_span; ++y ) {
        for( int x = 0; x < road_span; ++x ) {
            const point_bub_ms pos( x, y );
            const furn_id furniture = dat.m.furn( pos );
            if( furniture == furn_f_traffic_light || ( replace_stop_signs && furniture == furn_f_sign_stop ) ) {
                dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
            }
            if( dat.m.ter( pos ) == ter_t_zebra ) {
                dat.m.ter_set( pos, ter_t_pavement.id() );
            }
        }
    }
}

static void paint_junction_cell( map &here, point_bub_ms pos, crosswalk_tile mark )
{
    if( mark == crosswalk_tile::none ) {
        return;
    }
    const ter_id ground = here.ter( pos );
    if( mark == crosswalk_tile::signal || mark == crosswalk_tile::stop_sign ) {
        if( ground == ter_t_sidewalk &&
            ( !here.has_furn( pos ) || here.furn( pos ) == furn_f_street_light ) ) {
            here.furn_set( pos, mark == crosswalk_tile::signal ? furn_f_traffic_light.id() :
                           furn_f_sign_stop.id() );
        }
    } else if( is_paved_surface( ground ) ) {
        ter_id marked_ground = ter_t_pavement.id();
        if( mark == crosswalk_tile::zebra ) {
            marked_ground = ter_t_zebra.id();
        } else if( mark == crosswalk_tile::stop_line ) {
            marked_ground = ter_t_atlas_pavement_white.id();
        } else if( mark == crosswalk_tile::yellow_line ) {
            marked_ground = ter_t_pavement_y.id();
        }
        here.ter_set( pos, marked_ground );
    }
}

static void paint_rural_t_junction_controls(
    mapgendata &dat, overmapbuffer &omb,
    const std::array<bool, road_span *road_span> *protected_freeway )
{
    constexpr int half_width = 8;
    constexpr int stop_depth = 2;
    const road_cell cell = road_network( dat.m.world(), dat.pos().xy(), 1, 1 ).front();
    if( cell.mapped_narrow_connections != 0 || cell.arterial_connections != 0 ||
        cell.mapped_wide_connections != 0 ) {
        return;
    }
    const std::size_t links = without_service_lane_links( omb, dat.pos(),
                              road_links_at( dat.terrain_type() ) );
    if( std::bitset<4>( links ).count() != 3 ) {
        return;
    }
    const std::size_t missing = om_direction::bits & ~links;
    om_direction::type branch = om_direction::type::north;
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( missing, dir ) ) {
            branch = om_direction::opposite( dir );
            break;
        }
    }
    const oter_id stem_nb = omb.ter_existing( dat.pos() + om_direction::displace( branch ) );
    if( !is_junction_road( stem_nb ) ) {
        return;
    }
    const point outward = om_direction::displace( branch ).raw();
    const point right = om_direction::displace( om_direction::turn_right( branch ) ).raw();
    const point cell_corner( std::min( 0, outward.x + right.x ), std::min( 0, outward.y + right.y ) );
    const point mouth = point( SEEX, SEEY ) + outward * half_width + cell_corner;
    for( int across = -half_width; across < 0; ++across ) {
        const point pos = mouth + outward * stop_depth + right * across;
        if( pos.x < 0 || pos.x >= road_span || pos.y < 0 || pos.y >= road_span ) {
            continue;
        }
        if( protected_freeway != nullptr && ( *protected_freeway )[pos.y * road_span + pos.x] ) {
            continue;
        }
        if( is_paved_surface( dat.m.ter( point_bub_ms( pos ) ) ) ) {
            dat.m.ter_set( point_bub_ms( pos ), ter_t_atlas_pavement_white.id() );
        }
    }
    const point sign_pos = mouth + outward * stop_depth - right * ( half_width + 1 );
    if( sign_pos.x < 0 || sign_pos.x >= road_span || sign_pos.y < 0 || sign_pos.y >= road_span ) {
        return;
    }
    if( protected_freeway != nullptr && ( *protected_freeway )[sign_pos.y * road_span + sign_pos.x] ) {
        return;
    }
    const point_bub_ms sign_bub( sign_pos );
    const ter_id ground = dat.m.ter( sign_bub );
    if( ( ground == ter_t_sidewalk || ground == ter_t_grass || ground == ter_t_dirt ) &&
        ( !dat.m.has_furn( sign_bub ) || dat.m.furn( sign_bub ) == furn_f_street_light ) ) {
        dat.m.furn_set( sign_bub, furn_f_sign_stop.id() );
    }
}

void paint_junction_controls( mapgendata &dat,
                              const std::array<bool, road_span *road_span> *protected_freeway )
{
    if( !allows_junction_markings( dat.terrain_type() ) || dat.m.world() == nullptr ||
        dat.m.world()->overmaps() == nullptr ) {
        return;
    }
    overmapbuffer &omb = *dat.m.world()->overmaps();
    const bool mapped = dat.region.place_roads || dat.region.overmap_highway.has_value();
    const bool arterials = dat.region.city_spec && dat.region.get_settings_city().city_size > 0;
    const bool underpasses_only = !uses_atlas_junction_controls( dat, omb, mapped, arterials );
    if( underpasses_only && !is_junction_road( dat.terrain_type() ) ) {
        return;
    }
    if( underpasses_only && !is_underpass_crossroads( omb, dat.pos() ) ) {
        paint_rural_t_junction_controls( dat, omb, protected_freeway );
    }
    const auto marks = junction_markings_at( dat.m.world(), omb, dat.pos(), mapped, arterials,
                       underpasses_only );
    for( int y = 0; y < road_span; ++y ) {
        for( int x = 0; x < road_span; ++x ) {
            if( protected_freeway != nullptr && ( *protected_freeway )[y * road_span + x] ) {
                continue;
            }
            paint_junction_cell( dat.m, point_bub_ms( x, y ), marks[y * road_span + x] );
        }
    }
}

} // namespace north_america::transport_detail
