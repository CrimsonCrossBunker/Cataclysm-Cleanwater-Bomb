#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"

static const ter_str_id ter_t_atlas_bridge_white( "t_atlas_bridge_white" );
static const ter_str_id ter_t_atlas_pavement_white( "t_atlas_pavement_white" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_guardrail( "t_guardrail" );
static const ter_str_id ter_t_guardrail_hw_air( "t_guardrail_hw_air" );
static const ter_str_id ter_t_pavement( "t_pavement" );
static const ter_str_id ter_t_pavement_hw_air( "t_pavement_hw_air" );
static const ter_str_id ter_t_pavement_y( "t_pavement_y" );
static const ter_str_id ter_t_pavement_y_hw_air( "t_pavement_y_hw_air" );

namespace north_america::transport_detail
{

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
            const route_projection op = project_to_corridor( other.stroke,
                                        absolute.x + 0.5 - other.route.begin.x,
                                        absolute.y + 0.5 - other.route.begin.y,
                                        other.route.square_begin, other.route.square_end );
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
        return ( !suppress_stripes && ( on_line( half_width - 1 ) || ( on_line( 0 ) && dashed ) ) ) ?
               stripe_white : asphalt;
    }
    if( ramp ) {
        return ( !suppress_stripes && ( on_line( half_width - 1 ) ||
                                        ( half_width >= 4 && on_line( 0 ) && dashed ) ) ) ?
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

} // namespace north_america::transport_detail
