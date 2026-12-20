#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/regional_settings.h"
#include "sim/world/world_runtime.h"

static const ter_str_id ter_t_atlas_bridge_white( "t_atlas_bridge_white" );
static const ter_str_id ter_t_atlas_pavement_white( "t_atlas_pavement_white" );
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
} // namespace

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
            if( op.distance >= other.stroke.half_width ||
                std::abs( stroke.east * other.stroke.east + stroke.south * other.stroke.south ) >= 0.94 ) {
                continue;
            }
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
    const std::size_t links = omb ? without_service_lane_links( *omb, dat.pos(), road_links_at( terrain ) ) :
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
