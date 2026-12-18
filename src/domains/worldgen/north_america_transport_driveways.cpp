#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/map/cube_direction.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/regional_settings.h"
#include "sim/world/world_runtime.h"

static const furn_str_id furn_f_street_light( "f_street_light" );

static const ter_str_id ter_t_atlas_pavement_white( "t_atlas_pavement_white" );
static const ter_str_id ter_t_concrete( "t_concrete" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_dirtfloor_no_roof( "t_dirtfloor_no_roof" );
static const ter_str_id ter_t_guardrail( "t_guardrail" );
static const ter_str_id ter_t_pavement( "t_pavement" );
static const ter_str_id ter_t_pavement_y( "t_pavement_y" );
static const ter_str_id ter_t_railroad_rubble( "t_railroad_rubble" );
static const ter_str_id ter_t_sidewalk( "t_sidewalk" );
static const ter_str_id ter_t_zebra( "t_zebra" );

namespace north_america
{

using namespace transport_detail;

namespace
{

bool is_paved_surface( ter_id ground )
{
    return ground == ter_t_pavement || ground == ter_t_pavement_y ||
           ground == ter_t_atlas_pavement_white || ground == ter_t_zebra;
}

bool is_dirt_surface( ter_id ground )
{
    return ground == ter_t_dirt || ground == ter_t_dirtfloor_no_roof ||
           ground == ter_t_railroad_rubble;
}

bool is_apron_surface( ter_id ground, bool dirt_apron )
{
    return is_paved_surface( ground ) || ( dirt_apron && is_dirt_surface( ground ) );
}

template<std::size_t N>
bool has_any_key( std::string_view s, const std::array<std::string_view, N> &keys )
{
    return std::any_of( keys.begin(), keys.end(), [s]( std::string_view k ) {
        return s.find( k ) != std::string::npos;
    } );
}

bool is_rural_driveway_lot( const oter_id &omt )
{
    if( !omt || omt->is_road() || is_avenue_flank( omt ) || omt->is_water() ||
        omt->has_flag( oter_flags::bridge ) ) {
        return false;
    }
    static constexpr std::array<std::string_view, 8> keys = {{
            "farm", "ranch", "dairy", "cabin", "cottage", "camp",
            "trailhead", "rural"
        }
    };
    return has_any_key( omt->get_type_id().str(), keys ) ||
           has_any_key( omt->get_mapgen_id(), keys );
}

bool is_pure_lot_fallback( const oter_id &omt )
{
    if( !omt ) {
        return false;
    }
    static constexpr std::array<std::string_view, 3> keys = {{
            "parking", "s_lot", "s_gas"
        }
    };
    return has_any_key( omt->get_type_id().str(), keys ) ||
           has_any_key( omt->get_mapgen_id(), keys );
}

bool clearable_road_curb( const oter_id &road_omt, ter_id ground, furn_id furn )
{
    if( furn && furn->has_flag( ter_furn_flag::TFLAG_WALL ) ) {
        return false;
    }
    if( is_paved_surface( ground ) || ground == ter_t_sidewalk || ground == ter_t_concrete ||
        ground->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ||
        ground->has_flag( ter_furn_flag::TFLAG_TREE ) ||
        ground->has_flag( ter_furn_flag::TFLAG_SHRUB ) ) {
        return true;
    }
    return !is_highway_omt( road_omt ) && ground == ter_t_guardrail;
}

bool clearable_lot_curb( ter_id ground, furn_id furn, int depth )
{
    if( furn && ( depth > 2 || furn != furn_f_street_light ) ) {
        return false;
    }
    return is_paved_surface( ground ) || ground == ter_t_sidewalk || ground == ter_t_concrete ||
           ( ground->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) &&
             !ground->has_flag( ter_furn_flag::TFLAG_TREE ) &&
             !ground->has_flag( ter_furn_flag::TFLAG_SHRUB ) &&
             ground->movecost > 0 );
}

std::pair<submap *, point_sm_ms> submap_tile( mapbuffer *mb, const tripoint_abs_omt &omt,
        point local )
{
    if( mb == nullptr || local.x < 0 || local.x >= road_span || local.y < 0 || local.y >= road_span ) {
        return { nullptr, point_sm_ms::zero };
    }
    const tripoint_abs_sm sm_pos = project_to<coords::sm>( omt ) +
                                   point( local.x / SEEX, local.y / SEEY );
    return { mb->get_submap_if_loaded( sm_pos ), point_sm_ms( local.x % SEEX, local.y % SEEY ) };
}

point boundary_local( point outward, int across, int depth )
{
    return outward.x != 0 ?
           point( outward.x < 0 ? depth : road_span - 1 - depth, across ) :
           point( across, outward.y < 0 ? depth : road_span - 1 - depth );
}

std::vector<wide_route> load_driveway_streets( const mapgendata &dat, bool mapped, bool arterials )
{
    std::vector<wide_route> streets;
    if( !mapped && !arterials ) {
        return streets;
    }
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    const point halo( wide_highway_halo, wide_highway_halo );
    visit_wide_routes( world, dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1,
    mapped, arterials, true, [&streets]( const wide_route & route ) {
        if( !route.controlled_access && !route.ramp && !route.auxiliary ) {
            streets.push_back( route );
        }
    } );
    visit_local_road_routes( world, dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1,
    mapped, arterials, true, [&streets]( const wide_route & route ) {
        streets.push_back( route );
    } );
    if( dat.region.place_roads ) {
        visit_mapped_narrow_routes( dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1,
        [&streets]( const wide_route & route ) {
            streets.push_back( route );
        } );
    }
    return streets;
}

double road_elevation_near( const ccb::sim::WorldRuntime *world,
                            const std::vector<wide_route> &streets,
                            point_abs_ms road_tile_abs, bool mapped, bool arterials )
{
    const point outside = road_tile_abs.raw();
    double nearest = std::numeric_limits<double>::max();
    std::optional<point> road_center;
    for( const wide_route &route : streets ) {
        const highway_stroke stroke = make_highway_stroke( route );
        const point offset = outside - route.begin;
        const double distance = highway_distance( stroke, offset.x, offset.y );
        if( distance < stroke.half_width + highway_shoulder && distance < nearest ) {
            nearest = distance;
            const double along = std::clamp( offset.x * stroke.east + offset.y * stroke.south,
                                             0.0, stroke.length );
            road_center = route.begin + point( std::lround( along * stroke.east ),
                                               std::lround( along * stroke.south ) );
        }
    }
    if( !road_center ) {
        const point_abs_omt omt = project_to<coords::omt>( road_tile_abs );
        road_center = project_to<coords::ms>( omt ).raw() + point( SEEX, SEEY );
    }
    return wide_road_height( world, point_abs_ms( *road_center ), road_tile_abs, mapped, arterials );
}

void blend_service_mouth_lane( mapgendata &dat, const ccb::sim::WorldRuntime *world,
                               point start, point inward, point across, int lane,
                               double road_height )
{
    constexpr int blend = 6;
    const point end = start + inward * blend + across * lane;
    if( end.x < 0 || end.y < 0 || end.x >= road_span || end.y >= road_span ) {
        return;
    }
    const double lot_height = altitude_at( dat.m, tripoint_bub_ms( end.x, end.y, 0 ) );
    for( int depth = 0; depth <= blend; ++depth ) {
        const point p = start + inward * depth + across * lane;
        if( p.x < 0 || p.y < 0 || p.x >= road_span || p.y >= road_span ) {
            continue;
        }
        const point_bub_ms local( p );
        const ter_id ground = dat.m.ter( local );
        if( dat.m.has_furn( local ) ||
            ( ground != ter_t_pavement && ground != ter_t_pavement_y &&
              ground != ter_t_atlas_pavement_white && ground != ter_t_sidewalk &&
              ground != ter_t_concrete ) ) {
            continue;
        }
        dat.m.ter_set( local, ter_t_pavement.id() );
        if( elevation_active( world ) ) {
            const double fraction = static_cast<double>( depth ) / blend;
            dat.m.set_surface_grade( tripoint_bub_ms( p.x, p.y, 0 ), {
                static_cast<int>( std::lround( ( road_height + fraction *
                                                 ( lot_height - road_height ) ) * 100 ) ), 0
            } );
        }
    }
}

bool connect_highway_service_mouths( mapgendata &dat )
{
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    if( omb == nullptr ) {
        return false;
    }
    const std::optional<overmap_special_id> special = omb->overmap_special_at( dat.pos() );
    if( !special ) {
        return false;
    }
    const bool city_streets = dat.region.city_spec && dat.region.get_settings_city().city_size > 0;
    for( const highway_service_site &site :
         highway_services( world, dat.pos().xy() - point( 2, 2 ), 5, 5, city_streets ) ) {
        if( site.building != *special ||
            std::find( site.lots.begin(), site.lots.end(), dat.pos().xy() ) == site.lots.end() ) {
            continue;
        }
        const point origin = project_to<coords::ms>( dat.pos().xy() ).raw();
        for( int mouth = 0; mouth < 2; ++mouth ) {
            if( project_to<coords::omt>( site.mouths[mouth] ) != dat.pos().xy() ) {
                continue;
            }
            const point delta = site.mouths[1 - mouth].raw() - site.mouths[mouth].raw();
            const point inward( ( delta.x > 0 ) - ( delta.x < 0 ),
                                ( delta.y > 0 ) - ( delta.y < 0 ) );
            const point across( -inward.y, inward.x );
            const point start = site.mouths[mouth].raw() - origin;
            const double road_height = wide_road_height( world, site.mouths[mouth],
                                       site.mouths[mouth], true, city_streets );
            for( int lane = -3; lane <= 3; ++lane ) {
                blend_service_mouth_lane( dat, world, start, inward, across, lane, road_height );
            }
        }
        return true;
    }
    return false;
}

int probe_road_apron( const map &m, const oter_id &terrain, point outward, int across )
{
    const int limit = driveway_road_probe_depth( terrain );
    for( int depth = 0; depth <= limit; ++depth ) {
        const point p = boundary_local( outward, across, depth );
        const ter_id ground = m.ter( point_bub_ms( p ) );
        const furn_id furn = m.furn( point_bub_ms( p ) );
        if( is_paved_surface( ground ) && !furn ) {
            return depth;
        }
        if( !clearable_road_curb( terrain, ground, furn ) ) {
            return -1;
        }
    }
    return -1;
}

int probe_neighbor_lot_apron( mapbuffer *mb, const tripoint_abs_omt &n_omt, point outward,
                              int across, bool allow_dirt, bool &neighbor_loaded,
                              bool &out_is_dirt, bool &out_packed )
{
    for( int depth = 0; depth <= 6 && neighbor_loaded; ++depth ) {
        auto [sm, lp] = submap_tile( mb, n_omt, boundary_local( -outward, across, depth ) );
        if( sm == nullptr ) {
            neighbor_loaded = false;
            return -1;
        }
        if( depth + 2 > 6 ) {
            return -1;
        }
        auto [sm1, lp1] = submap_tile( mb, n_omt, boundary_local( -outward, across, depth + 1 ) );
        auto [sm2, lp2] = submap_tile( mb, n_omt, boundary_local( -outward, across, depth + 2 ) );
        if( sm1 == nullptr || sm2 == nullptr ) {
            neighbor_loaded = false;
            return -1;
        }
        const ter_id g0 = sm->get_ter( lp );
        if( !clearable_lot_curb( g0, sm->get_furn( lp ), depth ) ) {
            return -1;
        }
        const ter_id g1 = sm1->get_ter( lp1 );
        const ter_id g2 = sm2->get_ter( lp2 );
        const bool paved_match = is_paved_surface( g0 ) && is_paved_surface( g1 ) &&
                                 is_paved_surface( g2 );
        const bool dirt_match = allow_dirt && is_dirt_surface( g0 ) &&
                                is_dirt_surface( g1 ) && is_dirt_surface( g2 );
        if( ( paved_match || dirt_match ) &&
            clearable_lot_curb( g1, sm1->get_furn( lp1 ), depth + 1 ) &&
            clearable_lot_curb( g2, sm2->get_furn( lp2 ), depth + 2 ) ) {
            out_is_dirt = !paved_match;
            out_packed = !paved_match &&
                         ( g0 != ter_t_dirt || g1 != ter_t_dirt || g2 != ter_t_dirt );
            return depth + 2;
        }
    }
    return -1;
}

double resolve_neighbor_lot_height( mapbuffer *mb, const tripoint_abs_omt &n_omt, point outward,
                                    int across, int lot_entry_val, bool use_lot_apron,
                                    bool neighbor_loaded, bool dirt_apron, double default_h,
                                    int &out_l_depth_end )
{
    double lot_h = default_h;
    int l_depth_end = use_lot_apron ? lot_entry_val : -1;
    if( l_depth_end >= 0 ) {
        int ref_depth = l_depth_end;
        for( int d = l_depth_end + 1; d <= 6; ++d ) {
            auto [sm_d, lp_d] = submap_tile( mb, n_omt, boundary_local( -outward, across, d ) );
            if( sm_d == nullptr || !is_apron_surface( sm_d->get_ter( lp_d ), dirt_apron ) ) {
                break;
            }
            ref_depth = d;
        }
        auto [sm_in, lp_in] = submap_tile( mb, n_omt, boundary_local( -outward, across, ref_depth ) );
        if( sm_in != nullptr ) {
            if( const graded_surface *grade = sm_in->get_grade( lp_in ) ) {
                lot_h = grade->centimetres / 100.0;
            }
        }
        l_depth_end = ref_depth;
    } else if( neighbor_loaded ) {
        auto [sm_edge, lp_edge] = submap_tile( mb, n_omt, boundary_local( -outward, across, 0 ) );
        if( sm_edge != nullptr ) {
            if( const graded_surface *grade = sm_edge->get_grade( lp_edge ) ) {
                lot_h = grade->centimetres / 100.0;
            }
        }
    }
    out_l_depth_end = l_depth_end;
    return lot_h;
}

void carve_road_lot_col( mapgendata &dat, mapbuffer *mb, const tripoint_abs_omt &n_omt,
                         point outward, int across, int r_depth_end, int lot_entry_val,
                         bool use_lot_apron, bool dirt_apron, bool neighbor_loaded,
                         bool &modified_neighbor )
{
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    const point inside_road = boundary_local( outward, across, r_depth_end );
    const double road_h = altitude_at( dat.m, tripoint_bub_ms( inside_road.x, inside_road.y, 0 ) );
    int l_depth_end = -1;
    const double lot_h = resolve_neighbor_lot_height(
                             mb, n_omt, outward, across, lot_entry_val, use_lot_apron,
                             neighbor_loaded, dirt_apron, road_h, l_depth_end );
    const int total_span = r_depth_end + 1 + ( l_depth_end >= 0 ? l_depth_end + 1 : 0 );
    for( int depth = 0; depth <= r_depth_end; ++depth ) {
        const point_bub_ms p( boundary_local( outward, across, depth ) );
        if( !dirt_apron ) {
            dat.m.ter_set( p, ter_t_pavement.id() );
        } else if( !is_paved_surface( dat.m.ter( p ) ) ) {
            dat.m.ter_set( p, ter_t_dirt.id() );
        }
        if( dat.m.has_furn( p ) ) {
            dat.m.furn_set( p, furn_str_id::NULL_ID().id() );
        }
        if( elevation_active( world ) && total_span > 1 ) {
            const double fraction = static_cast<double>( r_depth_end - depth ) / total_span;
            dat.m.set_surface_grade( tripoint_bub_ms( p.x(), p.y(), 0 ), {
                static_cast<int>( std::lround( ( road_h + fraction * ( lot_h - road_h ) ) * 100 ) ), 0
            } );
        }
    }
    for( int depth = 0; depth <= l_depth_end; ++depth ) {
        auto [sm, lp] = submap_tile( mb, n_omt, boundary_local( -outward, across, depth ) );
        if( sm == nullptr ) {
            continue;
        }
        if( !dirt_apron ) {
            if( sm->get_ter( lp ) != ter_t_pavement.id() ) {
                sm->set_ter( lp, ter_t_pavement.id() );
                modified_neighbor = true;
            }
        } else if( !is_apron_surface( sm->get_ter( lp ), true ) ) {
            sm->set_ter( lp, ter_t_dirt.id() );
            modified_neighbor = true;
        }
        if( sm->get_furn( lp ) != furn_str_id::NULL_ID().id() ) {
            sm->set_furn( lp, furn_str_id::NULL_ID().id() );
            modified_neighbor = true;
        }
        if( elevation_active( world ) && total_span > 1 ) {
            const double fraction = static_cast<double>( r_depth_end + 1 + depth ) / total_span;
            sm->set_grade( lp, {
                static_cast<int>( std::lround( ( road_h + fraction * ( lot_h - road_h ) ) * 100 ) ), 0
            } );
        }
    }
}

void connect_road_side_direction( mapgendata &dat, overmapbuffer *omb, mapbuffer *mb,
                                  const oter_id &terrain, om_direction::type direction,
                                  bool &modified_neighbor )
{
    const point outward = om_direction::displace( direction ).raw();
    const tripoint_abs_omt n_omt( dat.pos().xy() + outward, 0 );
    const oter_id &neighbor = omb->ter_existing( n_omt );
    if( !neighbor || neighbor->is_road() || is_avenue_flank( neighbor ) ||
        neighbor->is_water() || neighbor->has_flag( oter_flags::bridge ) ) {
        return;
    }
    std::array<int, road_span> road_entry{};
    std::array<int, road_span> lot_entry{};
    std::array<bool, road_span> lot_is_dirt{};
    std::array<bool, road_span> lot_packed_dirt{};
    road_entry.fill( -1 );
    lot_entry.fill( -1 );
    const bool neighbor_is_dirt_road = is_dirt_road_omt( neighbor );
    const bool allow_dirt = neighbor_is_dirt_road || is_rural_driveway_lot( neighbor );
    bool neighbor_loaded = true;
    for( int across = 0; across < road_span; ++across ) {
        road_entry[across] = probe_road_apron( dat.m, terrain, outward, across );
        lot_entry[across] = probe_neighbor_lot_apron(
                                mb, n_omt, outward, across, allow_dirt, neighbor_loaded,
                                lot_is_dirt[across], lot_packed_dirt[across] );
    }
    const auto carve_band = [&]( int begin, int end, bool use_lot_apron, bool dirt_apron ) {
        for( int across = begin; across < end; ++across ) {
            if( road_entry[across] < 0 || ( use_lot_apron && lot_entry[across] < 0 ) ) {
                continue;
            }
            carve_road_lot_col( dat, mb, n_omt, outward, across, road_entry[across],
                                lot_entry[across], use_lot_apron, dirt_apron, neighbor_loaded,
                                modified_neighbor );
        }
    };
    const bool dirt_road_fallback = !neighbor_loaded && neighbor_is_dirt_road &&
                                    ( ( neighbor->is_linear() &&
                                        om_lines::has_segment( neighbor->get_line(),
                                                om_direction::opposite( direction ) ) ) ||
                                      neighbor->get_type_id().str() == "dirt_road_farm_parking" );
    if( neighbor_loaded ) {
        for( int first = 0; first < road_span; ) {
            if( lot_entry[first] < 0 || road_entry[first] < 0 ) {
                ++first;
                continue;
            }
            const bool is_dirt = lot_is_dirt[first];
            bool has_packed = lot_packed_dirt[first];
            int end = first;
            while( end < road_span && lot_entry[end] >= 0 && road_entry[end] >= 0 &&
                   lot_is_dirt[end] == is_dirt ) {
                has_packed = has_packed || lot_packed_dirt[end];
                ++end;
            }
            const int band_len = end - first;
            first = end;
            if( band_len < 3 ||
                ( is_dirt && !neighbor_is_dirt_road && !has_packed && band_len > 10 ) ) {
                continue;
            }
            const int width = std::min( 6, band_len );
            const int begin = ( end - band_len ) + ( band_len - width ) / 2;
            carve_band( begin, begin + width, true, is_dirt );
        }
    } else if( is_pure_lot_fallback( neighbor ) || dirt_road_fallback ) {
        constexpr int cut_begin = 9;
        constexpr int cut_end = 15;
        int hits = 0;
        for( int across = cut_begin; across < cut_end; ++across ) {
            if( road_entry[across] >= 0 ) {
                ++hits;
            }
        }
        if( hits >= 3 ) {
            carve_band( cut_begin, cut_end, false, dirt_road_fallback );
        }
    }
}

void connect_road_tile_driveways( mapgendata &dat, const oter_id &terrain,
                                  bool mapped, bool arterials )
{
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    mapbuffer *const mb = world != nullptr ? world->submaps() : nullptr;
    if( omb == nullptr ) {
        return;
    }
    if( ( mapped && controlled_highway_at( world, dat.pos().xy(), arterials ) ) ||
        is_highway_omt( terrain ) ) {
        return;
    }
    bool modified_neighbor = false;
    for( const om_direction::type direction : om_direction::all ) {
        connect_road_side_direction( dat, omb, mb, terrain, direction, modified_neighbor );
    }
    if( modified_neighbor ) {
        if( map *const bubble = world->primary_map() ) {
            bubble->invalidate_map_cache( 0 );
        }
    }
}

bool lot_has_driveway_surface( const map &m, bool allow_dirt_lot )
{
    for( int y = 0; y < road_span; ++y ) {
        for( int x = 0; x < road_span; ++x ) {
            if( is_apron_surface( m.ter( point_bub_ms( x, y ) ), allow_dirt_lot ) ) {
                return true;
            }
        }
    }
    return false;
}

int probe_self_lot_apron( const map &m, point outward, int across, bool allow_dirt_lot,
                          bool &out_is_dirt, bool &out_packed )
{
    for( int depth = 0; depth <= 6; ++depth ) {
        const point p0 = boundary_local( outward, across, depth );
        const tripoint_bub_ms t0( p0.x, p0.y, 0 );
        if( !clearable_lot_curb( m.ter( t0 ), m.furn( t0 ), depth ) || depth + 2 > 6 ) {
            return -1;
        }
        const point p1 = boundary_local( outward, across, depth + 1 );
        const point p2 = boundary_local( outward, across, depth + 2 );
        const tripoint_bub_ms t1( p1.x, p1.y, 0 );
        const tripoint_bub_ms t2( p2.x, p2.y, 0 );
        const ter_id g0 = m.ter( t0 );
        const ter_id g1 = m.ter( t1 );
        const ter_id g2 = m.ter( t2 );
        const bool paved_match = is_paved_surface( g0 ) && is_paved_surface( g1 ) &&
                                 is_paved_surface( g2 );
        const bool dirt_match = allow_dirt_lot && is_dirt_surface( g0 ) &&
                                is_dirt_surface( g1 ) && is_dirt_surface( g2 );
        if( ( paved_match || dirt_match ) &&
            clearable_lot_curb( g1, m.furn( t1 ), depth + 1 ) &&
            clearable_lot_curb( g2, m.furn( t2 ), depth + 2 ) ) {
            out_is_dirt = !paved_match;
            out_packed = !paved_match &&
                         ( g0 != ter_t_dirt || g1 != ter_t_dirt || g2 != ter_t_dirt );
            return depth + 2;
        }
    }
    return -1;
}

int probe_neighbor_road_apron( mapbuffer *mb, const tripoint_abs_omt &n_omt,
                               const oter_id &neighbor, point outward, int across )
{
    const int limit = driveway_road_probe_depth( neighbor );
    for( int rdepth = 0; rdepth <= limit; ++rdepth ) {
        auto [sm, lp] = submap_tile( mb, n_omt, boundary_local( -outward, across, rdepth ) );
        if( sm == nullptr ) {
            return -1;
        }
        const ter_id rg = sm->get_ter( lp );
        const furn_id rf = sm->get_furn( lp );
        if( is_paved_surface( rg ) && !rf ) {
            return rdepth;
        }
        if( !clearable_road_curb( neighbor, rg, rf ) ) {
            return -1;
        }
    }
    return -1;
}

void grade_lot_and_road_cut_col( mapgendata &dat, mapbuffer *mb, const tripoint_abs_omt &n_omt,
                                 point outward, int across, int interior, int road_apron,
                                 bool dirt_apron, double road_height, bool &modified_road )
{
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    int ramp_end = interior;
    for( int d = interior + 1; d <= 6; ++d ) {
        const point pd = boundary_local( outward, across, d );
        const tripoint_bub_ms td( pd.x, pd.y, 0 );
        if( !clearable_lot_curb( dat.m.ter( td ), dat.m.furn( td ), d ) ||
            !is_apron_surface( dat.m.ter( td ), dirt_apron ) ) {
            break;
        }
        ramp_end = d;
    }
    const point inside = boundary_local( outward, across, ramp_end );
    const double lot_height = altitude_at( dat.m, tripoint_bub_ms( inside.x, inside.y, 0 ) );
    const int ramp_pad = road_apron >= 0 ? road_apron + 1 : 4;
    const int total_span = ramp_end + ramp_pad;
    for( int depth = 0; depth <= interior; ++depth ) {
        const point_bub_ms bp( boundary_local( outward, across, depth ) );
        if( !dirt_apron ) {
            dat.m.ter_set( bp, ter_t_pavement.id() );
        } else if( !is_apron_surface( dat.m.ter( bp ), true ) ) {
            dat.m.ter_set( bp, ter_t_dirt.id() );
        }
        if( dat.m.has_furn( bp ) ) {
            dat.m.furn_set( bp, furn_str_id::NULL_ID().id() );
        }
    }
    double actual_road_h = road_height;
    if( road_apron >= 0 ) {
        auto [sm_in, lp_in] = submap_tile( mb, n_omt, boundary_local( -outward, across, road_apron ) );
        if( sm_in != nullptr ) {
            if( const graded_surface *grade = sm_in->get_grade( lp_in ) ) {
                actual_road_h = grade->centimetres / 100.0;
            }
        }
    }
    if( elevation_active( world ) && total_span > 0 ) {
        for( int depth = 0; depth <= ramp_end; ++depth ) {
            const point p = boundary_local( outward, across, depth );
            const double fraction = static_cast<double>( depth + ramp_pad ) / total_span;
            dat.m.set_surface_grade( tripoint_bub_ms( p.x, p.y, 0 ), {
                static_cast<int>( std::lround( ( actual_road_h + fraction *
                                                 ( lot_height - actual_road_h ) ) * 100 ) ), 0
            } );
        }
    }
    if( road_apron < 0 ) {
        return;
    }
    const ter_id road_fill = dirt_apron ? ter_t_dirt.id() : ter_t_pavement.id();
    for( int rdepth = 0; rdepth < road_apron; ++rdepth ) {
        auto [sm, lp] = submap_tile( mb, n_omt, boundary_local( -outward, across, rdepth ) );
        if( sm == nullptr ) {
            continue;
        }
        if( sm->get_ter( lp ) != road_fill ) {
            sm->set_ter( lp, road_fill );
            modified_road = true;
        }
        if( sm->get_furn( lp ) != furn_str_id::NULL_ID().id() ) {
            sm->set_furn( lp, furn_str_id::NULL_ID().id() );
            modified_road = true;
        }
        if( elevation_active( world ) && total_span > 0 ) {
            const double fraction = static_cast<double>( road_apron - 1 - rdepth ) / total_span;
            sm->set_grade( lp, {
                static_cast<int>( std::lround( ( actual_road_h + fraction *
                                                 ( lot_height - actual_road_h ) ) * 100 ) ), 0
            } );
        }
    }
}

void apply_lot_cut( mapgendata &dat, mapbuffer *mb, const tripoint_abs_omt &n_omt,
                    const oter_id &neighbor, point outward, const std::vector<wide_route> &streets,
                    const std::array<int, road_span> &entry, int begin, int end,
                    bool dirt_apron, bool mapped, bool arterials, bool &modified_road )
{
    const int width = end - begin;
    if( width < 3 ) {
        return;
    }
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    const point outside = origin.raw() + boundary_local( outward, begin + width / 2, 0 ) + outward * 4;
    const double road_height = road_elevation_near(
                                   dat.m.world(), streets, point_abs_ms( outside ), mapped, arterials );
    for( int across = begin; across < end; ++across ) {
        const int interior = entry[across];
        if( interior < 0 ) {
            continue;
        }
        const int road_apron = probe_neighbor_road_apron( mb, n_omt, neighbor, outward, across );
        grade_lot_and_road_cut_col( dat, mb, n_omt, outward, across, interior, road_apron,
                                    dirt_apron, road_height, modified_road );
    }
}

void connect_lot_side_direction( mapgendata &dat, overmapbuffer *omb, mapbuffer *mb,
                                 const std::vector<wide_route> &streets,
                                 point outward, bool this_dirt_road, bool allow_dirt_lot,
                                 bool pure_lot, bool mapped, bool arterials,
                                 bool &modified_road )
{
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    const tripoint_abs_omt n_omt( dat.pos().xy() + outward, 0 );
    const oter_id &neighbor = omb->ter_existing( n_omt );
    if( !neighbor || ( !neighbor->is_road() && !is_avenue_flank( neighbor ) ) ||
        neighbor->has_flag( oter_flags::bridge ) ||
        ( mapped && controlled_highway_at( world, n_omt.xy(), arterials ) ) ||
        is_highway_omt( neighbor ) ) {
        return;
    }
    std::array<int, road_span> entry{};
    std::array<bool, road_span> entry_dirt{};
    std::array<bool, road_span> entry_packed{};
    entry.fill( -1 );
    for( int across = 0; across < road_span; ++across ) {
        entry[across] = probe_self_lot_apron( dat.m, outward, across, allow_dirt_lot,
                                              entry_dirt[across], entry_packed[across] );
    }
    if( pure_lot && std::count_if( entry.begin() + 9, entry.begin() + 15, []( int v ) {
    return v >= 0;
} ) >= 4 ) {
        apply_lot_cut( dat, mb, n_omt, neighbor, outward, streets, entry, 9, 15,
                       false, mapped, arterials, modified_road );
        return;
    }
    for( int first = 0; first < road_span; ) {
        if( entry[first] < 0 ) {
            ++first;
            continue;
        }
        const bool is_dirt = entry_dirt[first];
        bool has_packed = entry_packed[first];
        int end = first;
        while( end < road_span && entry[end] >= 0 && entry_dirt[end] == is_dirt ) {
            has_packed = has_packed || entry_packed[end];
            ++end;
        }
        const int band_len = end - first;
        const int width = std::min( 6, band_len );
        const int begin = first + ( band_len - width ) / 2;
        first = end;
        if( width < 3 || ( is_dirt && !this_dirt_road && !has_packed && band_len > 10 ) ) {
            continue;
        }
        apply_lot_cut( dat, mb, n_omt, neighbor, outward, streets, entry, begin, begin + width,
                       is_dirt, mapped, arterials, modified_road );
    }
}

} // namespace

void connect_wide_road_driveways( mapgendata &dat )
{
    const oter_id terrain = dat.terrain_type();
    if( !active( dat.m.world() ) || dat.zlevel() != 0 ||
        terrain->has_flag( oter_flags::bridge ) ) {
        return;
    }
    if( connect_highway_service_mouths( dat ) ) {
        return;
    }
    const bool mapped = dat.region.place_roads || dat.region.overmap_highway.has_value();
    const bool arterials = dat.region.city_spec && dat.region.get_settings_city().city_size > 0;
    if( terrain->is_road() || is_avenue_flank( terrain ) ) {
        connect_road_tile_driveways( dat, terrain, mapped, arterials );
        return;
    }
    const bool this_dirt_road = is_dirt_road_omt( terrain );
    const bool allow_dirt_lot = this_dirt_road || is_rural_driveway_lot( terrain );
    if( !lot_has_driveway_surface( dat.m, allow_dirt_lot ) || ( !mapped && !arterials ) ) {
        return;
    }
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    mapbuffer *const mb = world != nullptr ? world->submaps() : nullptr;
    if( omb == nullptr ) {
        return;
    }
    const std::vector<wide_route> streets = load_driveway_streets( dat, mapped, arterials );
    const bool pure_lot = is_pure_lot_fallback( terrain );
    bool modified_road = false;
    for( const om_direction::type direction : om_direction::all ) {
        connect_lot_side_direction(
            dat, omb, mb, streets, om_direction::displace( direction ).raw(),
            this_dirt_road, allow_dirt_lot, pure_lot, mapped, arterials, modified_road );
    }
    if( modified_road ) {
        if( map *const bubble = world->primary_map() ) {
            bubble->invalidate_map_cache( 0 );
        }
    }
}

} // namespace north_america
