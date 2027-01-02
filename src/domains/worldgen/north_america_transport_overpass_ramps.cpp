#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <utility>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/omdata.h"
#include "sim/world/world_runtime.h"

static const overmap_special_id overmap_special_Gas_Station( "Gas Station" );
static const overmap_special_id overmap_special_Rest_Area( "Rest_Area" );
static const overmap_special_id overmap_special_Rural_Gas_Station( "Rural Gas Station" );
static const overmap_special_id overmap_special_s_lot( "s_lot" );

namespace north_america::transport_detail
{
namespace
{
void append_bezier_ramp( std::vector<wide_route> &out, const point &p0, const point &p1,
                         const point &p2, const point &p3, int half_width, int segments )
{
    point previous = p0;
    for( int step = 1; step <= segments; ++step ) {
        const double t = static_cast<double>( step ) / segments;
        const double u = 1.0 - t;
        const point next(
            std::lround( u * u * u * p0.x + 3.0 * u * u * t * p1.x +
                         3.0 * u * t * t * p2.x + t * t * t * p3.x ),
            std::lround( u * u * u * p0.y + 3.0 * u * u * t * p1.y +
                         3.0 * u * t * t * p2.y + t * t * t * p3.y ) );
        if( previous != next ) {
            out.push_back( { previous, next, 2, false, half_width, true, false, false } );
        }
        previous = next;
    }
}

point auxiliary_taper_nose( const point &center, const highway_stroke &axis,
                            double station_anchor, int normal_side, int aux_half_width )
{
    const double outer_offset = normal_side * ( axis.half_width + aux_half_width - 2 );
    return center + point(
               std::lround( station_anchor * axis.east - outer_offset * axis.south ),
               std::lround( station_anchor * axis.south + outer_offset * axis.east ) );
}

point append_auxiliary_taper( std::vector<wide_route> &out, const point &center,
                              const highway_stroke &axis, double station_anchor, int along,
                              int normal_side, int aux_half_width, double parallel_len,
                              double taper_len )
{
    const auto pt = [&]( double along_s, double across_n ) {
        return center + point(
                   std::lround( along_s * axis.east - across_n * axis.south ),
                   std::lround( along_s * axis.south + across_n * axis.east ) );
    };
    const double outer_offset = normal_side * ( axis.half_width + aux_half_width - 2 );
    const double inner_offset = normal_side * std::max( 3, axis.half_width - 2 );
    const point nose = pt( station_anchor, outer_offset );
    const point parallel_end = pt( station_anchor + along * parallel_len, outer_offset );
    const point taper_end = pt( station_anchor + along * ( parallel_len + taper_len ),
                                inner_offset );
    if( nose != parallel_end ) {
        out.push_back( { nose, parallel_end, 2, false, aux_half_width, true, false, true } );
    }
    if( parallel_end != taper_end ) {
        out.push_back( { parallel_end, taper_end, 2, false, std::max( 3, aux_half_width - 1 ),
                         true, false, true } );
    }
    return nose;
}

void build_system_interchange_ramps( const ccb::sim::WorldRuntime *const world,
                                     point_abs_omt origin, int side,
                                     const std::vector<road_cell> &network,
                                     const std::vector<terrain> &water,
                                     const overpass_span_meta &smeta,
                                     const std::function<bool( point )> &dry,
                                     wide_bridge_span &span )
{
    const highway_stroke main_a = make_highway_stroke( smeta.a );
    const highway_stroke main_b = make_highway_stroke( smeta.b );
    const double cross_ab = main_a.east * main_b.south - main_a.south * main_b.east;
    if( std::abs( cross_ab ) < 0.35 ) {
        return;
    }
    const point center = smeta.center;
    // Flat z=0 slip and loop ramps slice diagonally across urban street grids and viaducts.
    if( in_urban_footprint( project_to<coords::omt>( point_abs_ms( center ) ), 2 ) ) {
        return;
    }
    const double span_len = smeta.connections_only ?
                            ( 2.0 * ( std::max( main_a.half_width, main_b.half_width ) +
                                      highway_shoulder + road_span / 2.0 ) / std::abs( cross_ab ) ) :
                            ( span.high - span.low );
    const double overpass_clear = ( smeta.connections_only ? ( 5.0 / 0.055 ) :
                                    std::max( span.low_approach, span.high_approach ) ) +
                                  span_len / 2.0 + 28.0;
    const double slip_anchor = std::max( 165.0, overpass_clear );
    const double loop_anchor = std::max( 95.0, span_len / 2.0 +
                                         std::max( main_a.half_width, main_b.half_width ) + 32.0 );
    for( const int sa : {
             -1, 1
             } ) {
        for( const int sb : {
                 -1, 1
                 } ) {
            const int na = sb * ( main_b.south * main_a.east - main_b.east * main_a.south ) < 0 ? -1 : 1;
            const int nb = sa * ( main_a.south * main_b.east - main_a.east * main_b.south ) < 0 ? -1 : 1;
            const point nose_a = auxiliary_taper_nose( center, main_a, sa * slip_anchor, na, 5 );
            const point nose_b = auxiliary_taper_nose( center, main_b, sb * slip_anchor, nb, 5 );
            const point ctrl_a = nose_a - point( std::lround( sa * 85.0 * main_a.east ),
                                                 std::lround( sa * 85.0 * main_a.south ) );
            const point ctrl_b = nose_b - point( std::lround( sb * 85.0 * main_b.east ),
                                                 std::lround( sb * 85.0 * main_b.south ) );
            const point mid( ( nose_a.x + ctrl_a.x + ctrl_b.x + nose_b.x ) / 4,
                             ( nose_a.y + ctrl_a.y + ctrl_b.y + nose_b.y ) / 4 );
            if( dry( nose_a ) && dry( nose_b ) && dry( mid ) ) {
                append_auxiliary_taper( span.connections, center, main_a, sa * slip_anchor, sa, na, 5, 48.0, 36.0 );
                append_auxiliary_taper( span.connections, center, main_b, sb * slip_anchor, sb, nb, 5, 48.0, 36.0 );
                append_bezier_ramp( span.connections, nose_a, ctrl_a, ctrl_b, nose_b, 5, 24 );
            }
            if( sa * sb > 0 ) {
                const double loop_r = 56.0;
                const point lp_a = center + point(
                                       std::lround( sa * loop_anchor * main_a.east -
                                                    na * ( main_a.half_width + 3 ) * main_a.south ),
                                       std::lround( sa * loop_anchor * main_a.south +
                                                    na * ( main_a.half_width + 3 ) * main_a.east ) );
                const point lp_b = center + point(
                                       std::lround( sb * loop_anchor * main_b.east -
                                                    nb * ( main_b.half_width + 3 ) * main_b.south ),
                                       std::lround( sb * loop_anchor * main_b.south +
                                                    nb * ( main_b.half_width + 3 ) * main_b.east ) );
                const point apex = center + point(
                                       std::lround( sa * ( loop_anchor + loop_r ) * main_a.east +
                                                    sb * ( loop_anchor + loop_r ) * main_b.east ),
                                       std::lround( sa * ( loop_anchor + loop_r ) * main_a.south +
                                                    sb * ( loop_anchor + loop_r ) * main_b.south ) );
                if( dry( apex ) ) {
                    const point lc1 = lp_a + point(
                                          std::lround( sa * 44.0 * main_a.east - na * 24.0 * main_a.south ),
                                          std::lround( sa * 44.0 * main_a.south + na * 24.0 * main_a.east ) );
                    const point lc2 = apex + point( std::lround( sb * 28.0 * main_b.east ),
                                                    std::lround( sb * 28.0 * main_b.south ) );
                    const point lc3 = apex + point( std::lround( sa * 28.0 * main_a.east ),
                                                    std::lround( sa * 28.0 * main_a.south ) );
                    const point lc4 = lp_b + point(
                                          std::lround( sb * 44.0 * main_b.east - nb * 24.0 * main_b.south ),
                                          std::lround( sb * 44.0 * main_b.south + nb * 24.0 * main_b.east ) );
                    append_bezier_ramp( span.connections, lp_a, lc1, lc2, apex, 4, 16 );
                    append_bezier_ramp( span.connections, apex, lc3, lc4, lp_b, 4, 16 );
                }
            }
        }
    }
    const double access_station = slip_anchor + 220.0;
    for( const int normal_side : {
             -1, 1
             } ) {
        const double offset = normal_side * ( main_a.half_width + 120.0 );
        const point local = center + point( std::lround( access_station * main_a.east - offset *
                                            main_a.south ),
                                            std::lround( access_station * main_a.south + offset * main_a.east ) );
        const auto road = rural_ramp_road( world, local, smeta.a, origin, side, network, water );
        if( road.empty() ) {
            continue;
        }
        span.ramp_outlets.push_back( {
            project_to<coords::omt>( point_abs_ms( local ) ), point_abs_ms( local ), true
        } );
        for( std::size_t step = 1; step < road.size(); ++step ) {
            span.connections.push_back( { road[step - 1], road[step], 2, false, 8 } );
        }
        for( const int along : {
                 -1, 1
                 } ) {
            const double taper_station = access_station + along * 110.0;
            if( taper_station < 0.0 || taper_station > smeta.a.length ) {
                continue;
            }
            const point nose_probe = center + point( std::lround( taper_station * main_a.east ),
                                     std::lround( taper_station * main_a.south ) );
            const point mid_probe = ( nose_probe + local ) / 2;
            if( !dry( nose_probe ) || !dry( mid_probe ) ) {
                continue;
            }
            const point nose = append_auxiliary_taper( span.connections, center, main_a,
                               taper_station, along, normal_side, 5, 36.0, 72.0 );
            const point control = nose - point( std::lround( along * 70.0 * main_a.east ),
                                                std::lround( along * 70.0 * main_a.south ) );
            const point approach = local + point( std::lround( along * 35.0 * main_a.east ),
                                                  std::lround( along * 35.0 * main_a.south ) );
            append_bezier_ramp( span.connections, nose, control, approach, local, 5, 20 );
        }
    }
}

bool should_build_rural_ramps( std::size_t idx, const overpass_span_meta &smeta,
                               const std::vector<overpass_span_meta> &meta )
{
    const point_abs_omt center_tile = project_to<coords::omt>( point_abs_ms( smeta.center ) );
    if( in_urban_footprint( center_tile, 2 ) ) {
        return false;
    }
    if( in_urban_footprint( center_tile, 28 ) ) {
        return smeta.is_perimeter_exit;
    }
    constexpr int spacing = 128;
    const highway_stroke main = make_highway_stroke( smeta.a );
    const point tile = center_tile.raw();
    const point cell = divide_xy_round_to_minus_infinity( tile, spacing ) * spacing;
    const point target = ( cell + point( spacing / 2, spacing / 2 ) ) * road_span;
    const double score = std::hypot( smeta.center.x - target.x, smeta.center.y - target.y );
    for( std::size_t j = 0; j < meta.size(); ++j ) {
        if( idx == j || meta[j].is_viaduct || meta[j].connections_only || meta[j].b.controlled_access ) {
            continue;
        }
        const highway_stroke other = make_highway_stroke( meta[j].a );
        const point other_tile = project_to<coords::omt>( point_abs_ms( meta[j].center ) ).raw();
        const double other_score = std::hypot( meta[j].center.x - target.x, meta[j].center.y - target.y );
        const double across = ( meta[j].center.y - smeta.center.y ) * main.east -
                              ( meta[j].center.x - smeta.center.x ) * main.south;
        if( std::abs( main.east * other.east + main.south * other.south ) > 0.99 &&
            std::abs( across ) < main.half_width &&
            divide_xy_round_to_minus_infinity( other_tile, spacing ) * spacing == cell &&
            ( other_score < score || ( other_score == score && meta[j].center < smeta.center ) ) ) {
            return false;
        }
    }
    return true;
}

void build_service_interchange_ramps( const ccb::sim::WorldRuntime *const world,
                                      point_abs_omt origin, int side,
                                      const std::vector<road_cell> &network,
                                      const std::vector<terrain> &water,
                                      const overpass_span_meta &smeta,
                                      const std::function<bool( point )> &dry,
                                      wide_bridge_span &span )
{
    const highway_stroke main = make_highway_stroke( smeta.a );
    const point center = smeta.center;
    const int sides_mask = smeta.local_sides;
    for( const int exit_side : {
             -1, 1
             } ) {
        if( exit_side < 0 ? ( sides_mask & 1 ) == 0 : ( sides_mask & 2 ) == 0 ) {
            continue;
        }
        const double local_distance = ( span.high - span.low ) / 2 +
                                      ( exit_side < 0 ? span.low_approach : span.high_approach ) + 34;
        const point local = span.at( ( span.low + span.high ) / 2 + exit_side * local_distance );
        const std::vector<point> road = rural_ramp_road( world, local, smeta.a, origin, side,
                                        network, water );
        if( dry( local ) ) {
            span.ramp_outlets.push_back( {
                project_to<coords::omt>( point_abs_ms( local ) ), point_abs_ms( local ), false
            } );
        }
        for( std::size_t step = 1; step < road.size(); ++step ) {
            span.connections.push_back( { road[step - 1], road[step], 2, false, 8 } );
        }
        const int normal_side = ( ( local.y - center.y ) * main.east -
                                  ( local.x - center.x ) * main.south ) < 0 ? -1 : 1;
        const double local_station = ( local.x - center.x ) * main.east +
                                     ( local.y - center.y ) * main.south;
        const double bridge_half = ( span.high - span.low ) * 0.5;
        const double min_flare = std::max( 180.0,
                                           bridge_half * std::abs( main.east * span.east +
                                                   main.south * span.south ) + 110.0 );
        for( const int along : {
                 -1, 1
                 } ) {
            // Symmetric diamond interchange ramps flare cleanly from both sides of the
            // highway shoulder to meet the crossing road right outside the bridge landing.
            const double anchor_s = along < 0 ? std::min( local_station - 150.0, -min_flare ) :
                                    std::max( local_station + 150.0, min_flare );
            const point nose = auxiliary_taper_nose( center, main, anchor_s, normal_side, 4 );
            const point control_a = nose - point( std::lround( along * 52.0 * main.east ),
                                                  std::lround( along * 52.0 * main.south ) );
            const point control_b = local + point(
                                        std::lround( along * 26.0 * main.east + normal_side * 34.0 * main.south ),
                                        std::lround( along * 26.0 * main.south - normal_side * 34.0 * main.east ) );
            const point mid( ( nose.x + control_a.x + control_b.x + local.x ) / 4,
                             ( nose.y + control_a.y + control_b.y + local.y ) / 4 );
            if( dry( nose ) && dry( mid ) ) {
                append_auxiliary_taper( span.connections, center, main, anchor_s,
                                        along, normal_side, 4, 48.0, 32.0 );
                append_bezier_ramp( span.connections, nose, control_a, control_b, local, 4, 24 );
            }
        }
    }
}

void build_service_plaza_sites( point_abs_omt bucket,
                                const std::map<point, wide_route> &service_routes,
                                const std::function<bool( point )> &dry,
                                std::vector<wide_bridge_span> &spans )
{
    for( const auto &service_route : service_routes ) {
        const point &center = service_route.first;
        const point plaza_tile = project_to<coords::omt>( point_abs_ms( center ) ).raw();
        if( plaza_tile.x < bucket.x() - 1 || plaza_tile.y < bucket.y() - 1 ||
            plaza_tile.x >= bucket.x() + 65 || plaza_tile.y >= bucket.y() + 65 ) {
            continue;
        }
        const highway_stroke main = make_highway_stroke( service_route.second );
        if( std::any_of( spans.begin(), spans.end(), [&center]( const wide_bridge_span & span ) {
        return span.contains( center, 360.0 );
        } ) ) {
            continue;
        }
        for( const int side : {
                 -1, 1
                 } ) {
            const point normal( std::lround( -main.south * side ), std::lround( main.east * side ) );
            const point facing = std::abs( main.south ) > std::abs( main.east ) ?
                                 point( normal.x > 0 ? -1 : 1, 0 ) : point( 0, normal.y > 0 ? -1 : 1 );
            const double setback = main.half_width + 4.0 * road_span;
            const point plot = center + point( std::lround( -main.south * side * setback ),
                                               std::lround( main.east * side * setback ) );
            const point_abs_omt lot = project_to<coords::omt>( point_abs_ms( plot ) );
            const std::uint32_t key = static_cast<std::uint32_t>( center.x ) ^
                                      street_hash( static_cast<std::uint32_t>( center.y ) );
            static const std::array<overmap_special_id, 4> buildings = {
                overmap_special_Gas_Station, overmap_special_Rural_Gas_Station,
                overmap_special_Rest_Area, overmap_special_s_lot
            };
            const overmap_special_id &building = buildings[( street_hash( key ) + side ) % buildings.size()];
            const int plot_width = ( building.str() == "Gas Station" || building.str() == "Rest_Area" ) ? 2 : 1;
            const int aisle = building.str() == "Gas Station" ? 24 :
                              building.str() == "Rest_Area" ? 18 :
                              building.str() == "s_lot" ? 11 : 2;
            const om_direction::type rotation = facing.x > 0 ? om_direction::type::east :
                                                facing.x < 0 ? om_direction::type::west :
                                                facing.y > 0 ? om_direction::type::south : om_direction::type::north;
            const point corner = facing.x > 0 ? point( road_span - 1, 0 ) :
                                 facing.x < 0 ? point( 0, road_span - 1 ) :
                                 facing.y > 0 ? point( road_span - 1, road_span - 1 ) : point::zero;
            const auto absolute = [&]( point local ) {
                return project_to<coords::ms>( lot ) + corner + om_direction::rotate( local, rotation );
            };
            highway_service_site site{ lot, facing, building, {}, {
                    absolute( point( 0, aisle ) ), absolute( point( plot_width * road_span - 1, aisle ) )
                } };
            for( int y = 0; y < plot_width; ++y ) {
                for( int x = 0; x < plot_width; ++x ) {
                    site.lots.push_back( lot + om_direction::rotate( point( x, y ), rotation ) );
                }
            }
            wide_bridge_span service;
            service.overpass = true;
            service.east = main.east;
            service.south = main.south;
            const double station = service.station( center );
            service.low = station + 1.0;
            service.high = station - 1.0;
            service.across_low = service.across_high = service.across( center );
            const point plot_axis( -facing.y, facing.x );
            const double alignment = plot_axis.x * main.east + plot_axis.y * main.south;
            for( const int along : {
                     -1, 1
                     } ) {
                const int mouth = along * alignment > 0 ? 1 : 0;
                const point terminal = site.mouths[mouth].raw();
                const point outward = plot_axis * ( mouth == 0 ? -1 : 1 );
                const point nose = append_auxiliary_taper( service.connections, center, main,
                                   along * 240.0, along, side, 3, 64.0, 48.0 );
                append_bezier_ramp( service.connections, nose,
                                    nose - point( std::lround( along * 80.0 * main.east ),
                                                  std::lround( along * 80.0 * main.south ) ),
                                    terminal + outward * 64, terminal, 3, 32 );
            }
            const bool dry_access = std::all_of( service.connections.begin(), service.connections.end(),
            [&dry]( const wide_route & access ) {
                return dry( access.begin ) && dry( access.end );
            } );
            const bool dry_lots = std::all_of( site.lots.begin(), site.lots.end(),
            [&dry]( point_abs_omt tile ) {
                return dry( project_to<coords::ms>( tile ).raw() + point( SEEX, SEEY ) );
            } );
            if( dry_access && dry_lots ) {
                service.service_sites.push_back( std::move( site ) );
                spans.push_back( std::move( service ) );
            }
        }
    }
}
} // namespace

void build_overpass_ramps_and_services( const ccb::sim::WorldRuntime *const world,
                                        point_abs_omt bucket, point_abs_omt origin, int side,
                                        const std::vector<road_cell> &network,
                                        const std::vector<terrain> &water,
                                        const std::map<point, wide_route> &service_routes,
                                        std::vector<wide_bridge_span> &spans,
                                        const std::vector<overpass_span_meta> &meta )
{
    const auto dry = [origin, side, &water]( point p ) {
        const point tile = project_to<coords::omt>( point_abs_ms( p ) ).raw() - origin.raw();
        return tile.x >= 16 && tile.y >= 16 && tile.x < side - 16 && tile.y < side - 16 &&
               water[tile.y * side + tile.x] == terrain::land;
    };
    for( std::size_t i = 0; i < spans.size(); ++i ) {
        if( meta[i].is_viaduct ) {
            continue;
        }
        const point center_tile = project_to<coords::omt>(
                                      point_abs_ms( spans[i].at( ( spans[i].low + spans[i].high ) / 2 ) ) ).raw();
        if( divide_xy_round_to_minus_infinity( center_tile, 64 ) * 64 != bucket.raw() ) {
            continue;
        }
        if( meta[i].b.controlled_access ) {
            build_system_interchange_ramps( world, origin, side, network, water, meta[i], dry, spans[i] );
        } else if( should_build_rural_ramps( i, meta[i], meta ) ) {
            build_service_interchange_ramps( world, origin, side, network, water, meta[i], dry, spans[i] );
        }
    }
    build_service_plaza_sites( bucket, service_routes, dry, spans );
}

} // namespace north_america::transport_detail
