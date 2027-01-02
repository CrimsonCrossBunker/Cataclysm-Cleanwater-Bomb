#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_location.h"
#include "domains/worldgen/regional_settings.h"
#include "sim/world/world_runtime.h"

static const oter_str_id oter_atlas_highway_east_west( "atlas_highway_east_west" );
static const oter_str_id oter_atlas_highway_north_south( "atlas_highway_north_south" );

static const oter_type_str_id oter_type_atlas_raised_bridge_deck( "atlas_raised_bridge_deck" );
static const oter_type_str_id oter_type_atlas_road_bridge( "atlas_road_bridge" );
static const oter_type_str_id oter_type_bridge( "bridge" );
static const oter_type_str_id oter_type_bridge_road( "bridge_road" );
static const oter_type_str_id oter_type_bridgehead_ground( "bridgehead_ground" );
static const oter_type_str_id oter_type_bridgehead_ramp( "bridgehead_ramp" );
static const oter_type_str_id oter_type_road( "road" );

static const overmap_location_id overmap_location_land( "land" );

static const ter_str_id ter_t_concrete( "t_concrete" );
static const ter_str_id ter_t_concrete_wall( "t_concrete_wall" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_guardrail( "t_guardrail" );
static const ter_str_id ter_t_guardrail_hw_air( "t_guardrail_hw_air" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_pavement( "t_pavement" );
static const ter_str_id ter_t_pavement_hw_air( "t_pavement_hw_air" );
static const ter_str_id ter_t_pavement_y_hw_air( "t_pavement_y_hw_air" );
static const ter_str_id ter_t_ramp_down_high( "t_ramp_down_high" );
static const ter_str_id ter_t_ramp_down_low( "t_ramp_down_low" );
static const ter_str_id ter_t_ramp_up_high( "t_ramp_up_high" );
static const ter_str_id ter_t_ramp_up_low( "t_ramp_up_low" );
static const ter_str_id ter_t_sidewalk( "t_sidewalk" );
static const ter_str_id ter_t_sidewalk_hw_air( "t_sidewalk_hw_air" );
static const ter_str_id ter_t_water_moving_dp( "t_water_moving_dp" );

namespace north_america
{
namespace transport_detail
{
// Bridge query and embankment helpers live in north_america_transport_bridge_queries.cpp.

int count_open_rail_sides( point p, const wide_route &chosen_route,
                           const highway_stroke &chosen_stroke,
                           const std::function<bool( point )> &inside )
{
    const int chosen_corridor = chosen_stroke.half_width + highway_shoulder;
    int open = 0;
    for( const point &step : four_cardinal_directions ) {
        const point next = p + step;
        if( inside( next ) ) {
            continue;
        }
        const point offset = next - chosen_route.begin;
        if( highway_distance( chosen_stroke, offset.x + 0.5, offset.y + 0.5 ) < chosen_corridor ) {
            continue;
        }
        ++open;
    }
    return open;
}

namespace
{
std::vector<point> deck_centerline( std::size_t links )
{
    constexpr int center = SEEX;
    std::vector<point> endpoints;
    for( const auto direction : om_direction::all ) {
        if( om_lines::has_segment( links, direction ) ) {
            endpoints.push_back( point( center, center ) + center * om_direction::displace(
                                     direction ).raw() );
        }
    }
    const point middle( center, center );
    std::vector<point> curve;
    if( endpoints.size() == 2 && endpoints[0] + endpoints[1] != 2 * middle ) {
        for( int i = 0; i <= 32; ++i ) {
            const double t = i / 32.0;
            const double a = ( 1.0 - t ) * ( 1.0 - t );
            const double b = 2.0 * t * ( 1.0 - t );
            const double c = t * t;
            curve.emplace_back( std::lround( a * endpoints[0].x + b * center + c * endpoints[1].x ),
                                std::lround( a * endpoints[0].y + b * center + c * endpoints[1].y ) );
        }
    } else {
        for( const point &endpoint : endpoints ) {
            curve.insert( curve.end(), 1, middle );
            const auto arm = line_to( middle, endpoint );
            curve.insert( curve.end(), arm.begin(), arm.end() );
        }
    }
    return curve;
}

bool bridge_pier_at( const wide_bridge_query &bridges, point absolute )
{
    for( const wide_bridge_span *span : bridges.candidates ) {
        if( !span->overpass || span->ramp_distance( absolute ) < 5.0 ) {
            continue;
        }
        const double cx = absolute.x + 0.5;
        const double cy = absolute.y + 0.5;
        const double st_c = cx * span->east + cy * span->south;
        const double ac_c = cy * span->east - cx * span->south;
        const double bent_st = std::round( st_c / 24.0 ) * 24.0;
        if( bent_st < span->low + 3.0 || bent_st > span->high - 3.0 ||
            std::abs( st_c - bent_st ) > 1.0 ) {
            continue;
        }
        const double mid = ( span->across_low + span->across_high ) * 0.5;
        const double half_span = ( span->across_high - span->across_low ) * 0.5;
        const double outer = std::max( 0.0, half_span - std::min( 5.0, half_span * 0.35 ) );
        const auto hits_col = [ac_c]( double target_ac ) {
            return std::abs( ac_c - std::round( target_ac ) ) <= 1.0;
        };
        if( half_span <= 11.5 ) {
            if( hits_col( mid - outer ) || hits_col( mid + outer ) ) {
                return true;
            }
            continue;
        }
        const int side_cols = std::max( 1, static_cast<int>( std::round( outer / 11.0 ) ) );
        const double step = outer / side_cols;
        for( int k = -side_cols; k <= side_cols; ++k ) {
            if( hits_col( mid + k * step ) ) {
                return true;
            }
        }
    }
    return false;
}

bool wild_bridge_allowed( mapgendata &dat, overmapbuffer *const omb, bool mapped,
                          bool arterials )
{
    if( dat.zlevel() == 1 && dat.terrain_type()->get_uniform_terrain() != ter_t_open_air ) {
        return false;
    }
    const tripoint_abs_omt ground_pos( dat.pos().xy(), 0 );
    const oter_id ground = dat.zlevel() == 0 ? dat.terrain_type() :
                           ( omb != nullptr ? omb->ter_existing( ground_pos ) : oter_id() );
    if( !ground || ground->is_water() ||
        ( omb != nullptr && omb->overmap_special_at( ground_pos ) ) ||
        ( ground->get_type_id() != oter_type_road &&
          ground != oter_atlas_highway_north_south && ground != oter_atlas_highway_east_west &&
          !overmap_location_land->test( ground ) &&
          ground->get_type_id().str().compare( 0, 9, "na_biome_" ) != 0 ) ||
        !wide_highway_at( dat.m.world(), dat.pos().xy(), mapped, arterials ) ) {
        return false;
    }
    const std::vector<unsigned char> roads{
        highway_footprint_at( dat.m.world(), dat.pos().xy(), mapped, arterials, false )
    };
    return wide_bridge_footprint( dat.m.world(), dat.pos().xy(), 1, 1, mapped, arterials,
                                  roads ).front().present;
}

ter_id resolve_bridge_ground( mapgendata &dat, point absolute,
                              const std::vector<active_corridor> &corridors,
                              const wide_bridge_query &bridges, std::size_t chosen_idx,
                              const route_projection &chosen_proj, double ramp,
                              const std::function<bool( point, bool )> &inside,
                              int &out_paint_stripe )
{
    const wide_route *chosen = &corridors[chosen_idx].route;
    const highway_stroke &stroke = corridors[chosen_idx].stroke;
    const int stripe = static_cast<int>( chosen_proj.distance );
    const bool roadway = stripe < stroke.half_width;
    const bool elevated = dat.zlevel() == 1;
    const bool highway = chosen->controlled_access || chosen->ramp;
    const int open_sides = !roadway ? count_open_rail_sides( absolute, *chosen, stroke,
    [&]( point next ) {
        return inside( next, highway );
    } ) : 0;
    const bool rail = !roadway && open_sides > 0 && ( elevated || highway ) &&
                      !( chosen->auxiliary && open_sides == 1 && stripe == stroke.half_width );
    ter_id ground = ter_t_open_air.id();
    out_paint_stripe = stripe;
    if( rail ) {
        ground = ( elevated ? ter_t_guardrail_hw_air : ter_t_guardrail ).id();
    } else if( !roadway ) {
        ground = ( highway ? ( elevated ? ter_t_pavement_hw_air : ter_t_pavement ) :
                   ( elevated ? ter_t_sidewalk_hw_air : ter_t_sidewalk ) ).id();
    } else {
        const marking_adjustment mark = resolve_corridor_markings( corridors, chosen_idx,
                                        absolute, chosen_proj, &bridges, dat.zlevel() );
        out_paint_stripe = static_cast<int>( mark.stripe_distance );
        const int dash_step = static_cast<int>( std::floor(
                ( absolute.x + 0.5 ) * stroke.east +
                ( absolute.y + 0.5 ) * stroke.south ) );
        const bool dashed = ( ( dash_step % 6 ) + 6 ) % 6 < 3;
        ground = highway_lane_surface( chosen->lanes, out_paint_stripe, dashed,
                                       chosen->controlled_access, elevated, stroke.half_width,
                                       chosen->ramp, chosen->auxiliary, mark.stripe_distance,
                                       mark.step_major, mark.suppress_stripes, mark.clear_median );
    }
    if( ramp >= 0 && ramp < 2 && !rail &&
        !( chosen->controlled_access && out_paint_stripe < 2 ) ) {
        const bool low = ramp < 1;
        ground = ( elevated ? ( low ? ter_t_ramp_down_low : ter_t_ramp_down_high ) :
                   ( low ? ter_t_ramp_up_low : ter_t_ramp_up_high ) ).id();
    }
    return ground;
}

void draw_bridge_cell( mapgendata &dat, point absolute, const tripoint_bub_ms &p,
                       std::size_t idx, bool dry_ground, bool near_shore,
                       const std::array<terrain, road_span *road_span> &shore_kinds,
                       bool mapped, bool arterials, bool grade_surface,
                       const std::vector<active_corridor> &corridors,
                       const wide_bridge_query &bridges )
{
    const auto allowed = [&]( const active_corridor & entry, point pt ) {
        const double ramp = bridges.ramp_distance( entry.route, pt );
        return !bridges.replaces( entry.route, entry.stroke, pt ) &&
               ( dat.zlevel() == 0 ? ramp < 2 && ( dry_ground || ramp >= 0 ) : ramp >= 0 );
    };
    const auto inside = [&]( point pt, bool highway_only ) {
        return std::any_of( corridors.begin(), corridors.end(), [&]( const active_corridor & entry ) {
            if( ( highway_only && !entry.route.controlled_access && !entry.route.ramp &&
                  !entry.route.auxiliary ) || !allowed( entry, pt ) ) {
                return false;
            }
            const point offset = pt - entry.route.begin;
            return project_to_corridor( entry.stroke, offset.x + 0.5, offset.y + 0.5,
                                        entry.route.square_begin, entry.route.square_end ).distance <
                   entry.stroke.half_width + highway_shoulder;
        } );
    };
    std::optional<std::size_t> chosen_idx;
    route_projection chosen_proj{};
    double ground_sum = 0;
    double ground_weight = 0;
    embankment_sample embankment;
    for( std::size_t r_idx = 0; r_idx < corridors.size(); ++r_idx ) {
        const wide_route &route = corridors[r_idx].route;
        const highway_stroke &stroke = corridors[r_idx].stroke;
        const point offset = absolute - route.begin;
        const route_projection proj = project_to_corridor( stroke, offset.x + 0.5, offset.y + 0.5,
                                      route.square_begin, route.square_end );
        const double corridor = stroke.half_width + highway_shoulder;
        if( bridges.replaces( route, stroke, absolute ) ) {
            continue;
        }
        if( proj.distance >= corridor || !allowed( corridors[r_idx], absolute ) ) {
            if( dry_ground && grade_surface ) {
                embankment.accumulate( dat.m.world(), absolute, route, stroke, proj.distance,
                                       corridor, bridges );
            }
            continue;
        }
        if( grade_surface ) {
            const double along = std::clamp( proj.raw_along, 0.0, stroke.length );
            const point projected = route.begin + point( std::lround( along * stroke.east ),
                                    std::lround( along * stroke.south ) );
            const double weight = ( corridor - proj.distance ) * ( corridor - proj.distance );
            ground_sum += weight * surface_elevation( dat.m.world(), point_abs_ms( projected ) );
            ground_weight += weight;
            if( dry_ground ) {
                embankment.accumulate( dat.m.world(), absolute, route, stroke, proj.distance,
                                       corridor, bridges );
            }
        }
        const bool paved = proj.distance < stroke.half_width;
        const bool existing_paved = chosen_idx &&
                                    chosen_proj.distance < corridors[*chosen_idx].stroke.half_width;
        if( !chosen_idx ||
            corridor_preferred( paved, route, proj.distance, proj.perp, true, existing_paved,
                                corridors[*chosen_idx].route, chosen_proj.distance,
                                chosen_proj.perp ) ) {
            chosen_idx = r_idx;
            chosen_proj = proj;
        }
    }
    if( !chosen_idx ) {
        if( dry_ground && dat.zlevel() == 0 && embankment.weight == 0 &&
            bridge_pier_at( bridges, absolute ) ) {
            const ter_id existing = dat.m.ter( p );
            if( !existing->has_flag( ter_furn_flag::TFLAG_RAIL ) &&
                !existing->has_flag( ter_furn_flag::TFLAG_ROAD ) &&
                existing != ter_t_sidewalk.id() && existing != ter_t_concrete.id() ) {
                dat.m.ter_set( p, ter_t_concrete_wall.id() );
            }
        }
        if( dry_ground && grade_surface && embankment.weight > 0 ) {
            const double height = embankment.blended_elevation( dat.m.world(), absolute );
            dat.m.set_surface_grade( p, { static_cast<int>( std::lround( height * 100 ) ), 0 } );
        }
        return;
    }
    const wide_route *chosen = &corridors[*chosen_idx].route;
    const highway_stroke &stroke = corridors[*chosen_idx].stroke;
    const double ramp = bridges.ramp_distance( *chosen, absolute );
    if( near_shore && shore_kinds[idx] != terrain::land && ramp < 0 ) {
        return;
    }
    int unused_paint_stripe = 0;
    const ter_id ground = resolve_bridge_ground(
                              dat, absolute, corridors, bridges, *chosen_idx, chosen_proj,
                              ramp, inside, unused_paint_stripe );
    dat.m.ter_set( p, ground );
    if( !grade_surface ) {
        return;
    }
    double height = ( ground_weight > 0 ? ground_sum / ground_weight :
                      surface_elevation( dat.m.world(), point_abs_ms( absolute ) ) ) +
                    embankment.lift_offset();
    if( ramp >= 0 ) {
        const point offset = absolute - chosen->begin;
        const double along = std::clamp( ( offset.x + 0.5 ) * stroke.east +
                                         ( offset.y + 0.5 ) * stroke.south, 0.0, stroke.length );
        const point projected = chosen->begin + point( std::lround( along * stroke.east ),
                                std::lround( along * stroke.south ) );
        height = wide_road_height( dat.m.world(), point_abs_ms( projected ),
                                   point_abs_ms( absolute ), mapped, arterials, chosen, &bridges );
    }
    height -= dat.zlevel() * floor_height_m;
    dat.m.set_surface_grade( p, { static_cast<int>( std::lround( height * 100 ) ), 0 } );
}

std::optional<double> mapped_crossing_height( const ccb::sim::WorldRuntime *const world,
        point_abs_omt tile )
{
    TransportWorldCache *const cache_owner = get_transport_cache( world );
    const tripoint key( tile.raw(), elevation_active( world ) ? 1 : 0 );
    const double missing = std::numeric_limits<double>::lowest();
    if( cache_owner != nullptr ) {
        const double cached = cache_owner->get_locked(
                                  cache_owner->crossing_heights,
                                  key, std::numeric_limits<double>::quiet_NaN() );
        if( !std::isnan( cached ) ) {
            return cached == missing ? std::nullopt : std::optional<double>( cached );
        }
    }
    const auto store_and_return = [&]( double val ) -> std::optional<double> {
        if( cache_owner != nullptr )
        {
            cache_owner->insert_locked( cache_owner->crossing_heights, 2048, key, val );
        }
        return val == missing ? std::nullopt : std::optional<double>( val );
    };
    constexpr int radius = 32;
    constexpr int side = 2 * radius + 1;
    const point_abs_omt origin = tile - point( radius, radius );
    const auto water = atlas_terrain_rect( world, origin, side, side );
    const auto roads = road_network( world, origin, side, side );
    const auto links = [&roads]( int i ) {
        return roads[i].mapped_connections | roads[i].arterial_connections;
    };
    int seed = radius * side + radius;
    if( water[seed] == terrain::land ) {
        bool found = false;
        for( const om_direction::type dir : om_direction::all ) {
            const point step = om_direction::displace( dir ).raw();
            const int next = seed + step.y * side + step.x;
            if( om_lines::has_segment( links( seed ), dir ) && water[next] != terrain::land ) {
                seed = next;
                found = true;
                break;
            }
        }
        if( !found ) {
            return store_and_return( missing );
        }
    }
    std::vector<int> pending{ seed };
    std::set<int> seen{ seed };
    std::set<int> banks;
    double deck = missing;
    for( std::size_t i = 0; i < pending.size(); ++i ) {
        const int key = pending[i];
        const point p( key % side, key / side );
        if( p.x == 0 || p.y == 0 || p.x == side - 1 || p.y == side - 1 ) {
            return store_and_return( missing );
        }
        const point_abs_ms center = project_to<coords::ms>( origin + p ) + point( SEEX, SEEY );
        const std::optional<water_level> level = generated_water_surface( world, center );
        deck = std::max( deck, ( level ? level->metres : surface_elevation( world, center ) ) + 5.0 );
        for( const om_direction::type dir : om_direction::all ) {
            if( !om_lines::has_segment( links( key ), dir ) ) {
                continue;
            }
            const point next = p + om_direction::displace( dir ).raw();
            const int n = next.y * side + next.x;
            if( !om_lines::has_segment( links( n ), om_direction::opposite( dir ) ) ) {
                continue;
            }
            if( water[n] == terrain::land ) {
                banks.insert( n );
                deck = std::max( deck, surface_elevation( world,
                                 project_to<coords::ms>( origin + next ) + point( SEEX, SEEY ) +
                                 om_direction::displace( dir ).raw() * SEEX ) );
            } else if( seen.insert( n ).second ) {
                pending.push_back( n );
            }
        }
    }
    if( banks.size() < 2 ) {
        return store_and_return( missing );
    }
    if( cache_owner != nullptr ) {
        ccb::sim::OpaqueLock lock( cache_owner->mutex );
        for( const int idx : seen ) {
            const tripoint entry_key( ( origin + point( idx % side, idx / side ) ).raw(), key.z );
            cache_owner->crossing_heights.insert( 2048, entry_key, deck );
        }
        for( const int idx : banks ) {
            const tripoint entry_key( ( origin + point( idx % side, idx / side ) ).raw(), key.z );
            cache_owner->crossing_heights.insert( 2048, entry_key, deck );
        }
    }
    return deck;
}
} // namespace

void draw_bridge_water( mapgendata &dat )
{
    if( dat.has_predecessor() && dat.last_predecessor()->is_water() ) {
        const oter_id predecessor = dat.last_predecessor();
        mapgendata water_dat( dat, predecessor );
        water_dat.pop_last_predecessor();
        if( run_mapgen_func( predecessor->get_mapgen_id(), water_dat ) ) {
            return;
        }
    }
    ccb::domains::maps::draw_fill_background( dat.m, ter_t_water_moving_dp.id() );
}

void draw_curve_support( mapgendata &dat, const oter_id &deck )
{
    draw_bridge_water( dat );
    const auto curve = deck_centerline( deck->get_line() );
    if( !curve.empty() ) {
        const point pier = curve[curve.size() / 2];
        ccb::domains::maps::draw_square_ter( dat.m, ter_t_concrete_wall.id(),
                                             point_bub_ms( pier - point::south_east ),
                                             point_bub_ms( pier + point::south_east ), dat.zlevel() );
    }
}

void draw_raised_deck( mapgendata &dat )
{
    constexpr int span = 2 * SEEX;
    const auto curve = deck_centerline( dat.terrain_type()->get_line() );
    ccb::domains::maps::draw_fill_background( dat.m, ter_t_open_air.id() );
    for( int y = 0; y < span; ++y ) {
        for( int x = 0; x < span; ++x ) {
            const point tile( x, y );
            int distance = span * span;
            for( const point &sample : curve ) {
                const point offset = sample - tile;
                distance = std::min( distance, offset.x * offset.x + offset.y * offset.y );
            }
            if( distance <= 100 ) {
                const ter_str_id &terrain = distance == 0 && ( x + y ) % 6 < 3 ?
                                            ter_t_pavement_y_hw_air :
                                            distance < 81 ? ter_t_pavement_hw_air :
                                            distance < 93 ? ter_t_sidewalk_hw_air : ter_t_guardrail_hw_air;
                dat.m.ter_set( point_bub_ms( tile ), terrain.id() );
            }
        }
    }
}

bool draw_wide_bridge( mapgendata &dat )
{
    if( dat.zlevel() < 0 || dat.zlevel() > 1 ) {
        return false;
    }
    overmapbuffer *const omb = dat.m.world() != nullptr ? dat.m.world()->overmaps() : nullptr;
    const oter_type_str_id type = dat.terrain_type()->get_type_id();
    const oter_id above = ( dat.zlevel() == 0 && type == oter_type_road && omb != nullptr ) ?
                          omb->ter_existing( dat.pos() + tripoint::above ) : oter_id();
    const bool street_underpass = dat.zlevel() == 0 && type == oter_type_road &&
                                  above && above->get_type_id() == oter_type_atlas_raised_bridge_deck;
    const bool bridge = type == oter_type_bridge || type == oter_type_bridge_road ||
                        type == oter_type_atlas_raised_bridge_deck ||
                        type == oter_type_bridgehead_ground || type == oter_type_bridgehead_ramp ||
                        street_underpass;
    const bool mapped = dat.region.place_roads || dat.region.overmap_highway.has_value();
    const bool arterials = dat.region.city_spec && dat.region.get_settings_city().city_size > 0;
    if( !bridge && !wild_bridge_allowed( dat, omb, mapped, arterials ) ) {
        return false;
    }
    const wide_bridge_query bridges( dat.m.world(), dat.pos().xy(), mapped, arterials );
    if( bridges.candidates.empty() ) {
        return false;
    }
    std::vector<active_corridor> corridors;
    const point halo( wide_highway_halo, wide_highway_halo );
    const bool grade_surface = elevation_active( dat.m.world() );
    const double collect_pad = std::hypot( SEEX, SEEY ) +
                               ( dat.zlevel() == 0 && grade_surface ? embankment_skirt_width : 0.0 );
    const auto collect = [&]( const wide_route & route ) {
        const highway_stroke stroke = make_highway_stroke( route );
        const point local = dat.pos().xy().raw() * road_span - route.begin;
        if( highway_distance( stroke, local.x + SEEX, local.y + SEEY ) <
            stroke.half_width + highway_shoulder + collect_pad ) {
            corridors.push_back( { route, stroke } );
        }
    };
    visit_wide_routes( dat.m.world(), dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1,
                       mapped, arterials, true, collect );
    visit_local_road_routes( dat.m.world(), dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1,
                             mapped, arterials, true, collect );
    if( dat.region.place_roads ) {
        visit_mapped_narrow_routes( dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1,
                                    collect );
    }
    for( const wide_bridge_span *span : bridges.candidates ) {
        if( !span->overpass ) {
            for( const wide_route &route : span->connections ) {
                collect( route );
            }
        }
    }
    if( corridors.empty() ) {
        return false;
    }
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    const bool dry_ground = dat.zlevel() == 0 &&
                            atlas_terrain_at( dat.m.world(), dat.pos().xy() ) == terrain::land;
    std::array<terrain, road_span *road_span> shore_kinds{};
    const bool near_shore = dry_ground && type == oter_type_bridgehead_ground &&
                            shoreline_water_tiles( dat.m.world(), dat.pos().xy(), shore_kinds );
    if( dat.zlevel() == 1 ) {
        ccb::domains::maps::draw_fill_background( dat.m, ter_t_open_air.id() );
    } else if( !dry_ground ) {
        draw_bridge_water( dat );
    } else {
        ccb::domains::maps::draw_fill_background( dat.m, ter_t_grass.id() );
    }
    for( int y = 0; y < road_span; ++y ) {
        for( int x = 0; x < road_span; ++x ) {
            draw_bridge_cell( dat, origin.raw() + point( x, y ), tripoint_bub_ms( x, y, dat.zlevel() ),
                              y * road_span + x, dry_ground, near_shore, shore_kinds, mapped,
                              arterials, grade_surface, corridors, bridges );
        }
    }
    return true;
}
} // namespace transport_detail

void grade_water_crossing( mapgendata &dat )
{
    if( !elevation_active( dat.m.world() ) || dat.zlevel() < 0 || dat.zlevel() > 1 ) {
        return;
    }
    const oter_id terrain = dat.terrain_type();
    const oter_type_str_id type = terrain->get_type_id();
    const bool approach = type == oter_type_bridgehead_ground || type == oter_type_bridgehead_ramp;
    const bool deck_tile = type == oter_type_bridge_road ||
                           type == oter_type_atlas_raised_bridge_deck;
    const bool ground_bridge = dat.zlevel() == 0 && type == oter_type_atlas_road_bridge;
    std::vector<point> water_directions;
    if( dat.zlevel() == 0 && type == oter_type_road && dat.region.place_roads ) {
        const road_cell road = road_network( dat.m.world(), dat.pos().xy(), 1, 1 ).front();
        for( const om_direction::type dir : om_direction::all ) {
            if( om_lines::has_segment( road.mapped_narrow_connections, dir ) &&
                transport_detail::road_neighbor( dat, dir )->get_type_id() ==
                oter_type_atlas_road_bridge ) {
                water_directions.push_back( om_direction::displace( dir ).raw() );
            }
        }
    }
    const bool narrow_bank = !water_directions.empty();
    const bool narrow_crossing = ground_bridge || narrow_bank;
    if( !approach && !narrow_crossing && !( deck_tile && dat.zlevel() == 1 ) ) {
        return;
    }
    if( !narrow_crossing &&
        dat.m.get_surface_grade( tripoint_bub_ms( SEEX, SEEY, dat.zlevel() ) ) ) {
        return;
    }
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    std::optional<double> deck =
        transport_detail::mapped_crossing_height( dat.m.world(), dat.pos().xy() );
    if( !deck && narrow_crossing ) {
        const point water = narrow_bank ?
                            water_directions.front() * transport_detail::road_span : point::zero;
        if( const auto level = generated_water_surface(
                                   dat.m.world(), origin + point( SEEX, SEEY ) + water ) ) {
            deck = level->metres + 5.0;
        }
    }
    if( !deck ) {
        return;
    }
    const point outward = approach ? om_direction::displace( terrain->get_dir() ).raw() :
                          narrow_bank ? -water_directions.front() : point::zero;
    const double land = approach || narrow_bank ?
                        surface_elevation( dat.m.world(), origin + point( SEEX, SEEY ) +
                                           outward * SEEX ) : *deck;
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            const tripoint_bub_ms p( x, y, dat.zlevel() );
            const ter_id id = dat.m.ter( p );
            if( ( !narrow_crossing && dat.m.get_surface_grade( p ) ) ||
                !( id->has_flag( ter_furn_flag::TFLAG_ROAD ) ||
                   id->has_flag( ter_furn_flag::TFLAG_RAMP ) ||
                   id->has_flag( ter_furn_flag::TFLAG_RAMP_UP ) ||
                   id->has_flag( ter_furn_flag::TFLAG_RAMP_DOWN ) ||
                   id == ter_t_guardrail || id == ter_t_guardrail_hw_air ) ) {
                continue;
            }
            double fraction = approach ? std::clamp( 0.5 -
                              ( ( x - SEEX ) * outward.x + ( y - SEEY ) * outward.y ) /
                              static_cast<double>( transport_detail::road_span ), 0.0, 1.0 ) : 1.0;
            if( narrow_bank ) {
                fraction = 0;
                for( const point &direction : water_directions ) {
                    fraction = std::max( fraction, std::clamp( 0.5 +
                                         ( ( x - SEEX ) * direction.x + ( y - SEEY ) * direction.y ) /
                                         static_cast<double>( transport_detail::road_span ), 0.0, 1.0 ) );
                }
            }
            const double height = land + fraction * ( *deck - land );
            dat.m.set_surface_grade( p, {
                static_cast<int>( std::lround( ( height - dat.zlevel() * floor_height_m ) * 100 ) ), 0
            } );
        }
    }
}

} // namespace north_america
