#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <weighted_list.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/mapgen.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/worldgen/mapgen_patches_helpers.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "sim/world/world_runtime.h"

static const furn_str_id furn_f_street_light( "f_street_light" );

static const nested_mapgen_id
nested_mapgen_24x24_road_four_way_crossroad_vehicles_city(
    "24x24_road_four_way_crossroad_vehicles_city" );
static const nested_mapgen_id
nested_mapgen_24x24_road_straight_vehicles_city( "24x24_road_straight_vehicles_city" );
static const nested_mapgen_id
nested_mapgen_24x24_road_straight_vehicles_city_ew( "24x24_road_straight_vehicles_city_ew" );

static const oter_str_id oter_atlas_avenue_flank_ew( "atlas_avenue_flank_ew" );
static const oter_str_id oter_atlas_avenue_flank_ns( "atlas_avenue_flank_ns" );
static const oter_str_id oter_atlas_highway_east_west( "atlas_highway_east_west" );
static const oter_str_id oter_atlas_highway_north_south( "atlas_highway_north_south" );
static const oter_str_id oter_road_ew( "road_ew" );
static const oter_str_id oter_road_ns( "road_ns" );

static const oter_type_str_id oter_type_atlas_raised_bridge_deck( "atlas_raised_bridge_deck" );
static const oter_type_str_id oter_type_atlas_road_bridge( "atlas_road_bridge" );
static const oter_type_str_id oter_type_atlas_service_lane( "atlas_service_lane" );
static const oter_type_str_id oter_type_bridge( "bridge" );
static const oter_type_str_id oter_type_road( "road" );

static const ter_str_id ter_t_atlas_pavement_white( "t_atlas_pavement_white" );
static const ter_str_id ter_t_concrete( "t_concrete" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_guardrail( "t_guardrail" );
static const ter_str_id ter_t_pavement( "t_pavement" );
static const ter_str_id ter_t_pavement_y( "t_pavement_y" );
static const ter_str_id ter_t_sidewalk( "t_sidewalk" );
static const ter_str_id ter_t_zebra( "t_zebra" );

namespace north_america
{
namespace transport_detail
{
TransportWorldCache *get_transport_cache( const ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    std::shared_ptr<void> slot = world->get_or_init_cache_slot(
                                     ccb::sim::WorldDomainSlot::na_transport,
    []() -> std::shared_ptr<void> {
        return std::make_shared<TransportWorldCache>();
    } );
    return static_cast<TransportWorldCache *>( slot.get() );
}

// Street axis, urban link, road_network, and chart_roads live in north_america_transport_streets.cpp.

const oter_id &road_neighbor( const mapgendata &dat, om_direction::type direction )
{
    return dat.neighbor_at( static_cast<om_direction::type>(
                                modulo( static_cast<int>( direction ) -
                                        dat.terrain_type()->get_rotation(), 4 ) ) );
}

point boundary_local( point outward, int across, int depth )
{
    return outward.x != 0 ?
           point( outward.x < 0 ? depth : road_span - 1 - depth, across ) :
           point( across, outward.y < 0 ? depth : road_span - 1 - depth );
}

bool is_paved_surface( ter_id ground )
{
    return ground == ter_t_pavement || ground == ter_t_pavement_y ||
           ground == ter_t_atlas_pavement_white || ground == ter_t_zebra;
}

std::size_t service_lane_links( const mapgendata &dat )
{
    const oter_id &road = dat.terrain_type();
    if( road->get_type_id() != oter_type_road ) {
        return 0;
    }
    const std::size_t links = road->get_line();
    std::size_t lanes = 0;
    for( const om_direction::type dir : om_direction::all ) {
        if( !om_lines::has_segment( links, dir ) ) {
            continue;
        }
        const oter_id &neighbor = road_neighbor( dat, dir );
        if( neighbor->get_type_id() == oter_type_atlas_service_lane &&
            neighbor->get_rotation() % 2 == static_cast<int>( dir ) % 2 ) {
            lanes = om_lines::set_segment( lanes, dir );
        }
    }
    return ( links & ~lanes ) != 0 ? lanes : 0;
}

namespace
{

// The central six squares match the atlas_service_lane mapgen.
constexpr int service_lane_half_width = 3;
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
        return next->get_rotation() % 2 == static_cast<int>( dir ) % 2;
    }
    return next->get_type_id() == oter_type_road &&
           om_lines::has_segment( next->get_line(), om_direction::opposite( dir ) );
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
        if( ground == ter_t_pavement || ground == ter_t_pavement_y ||
            ground == ter_t_atlas_pavement_white || ground == ter_t_zebra ) {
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
        const int length = service_lane_approach_depth( dat, outward, across, sidewalk );
        for( int depth = 0; depth < length; ++depth ) {
            const point_bub_ms pos = service_lane_mouth_cell( outward, across, depth );
            dat.m.ter_set( pos, ( sidewalk ? ter_t_sidewalk : ter_t_pavement ).id() );
            if( !sidewalk && dat.m.has_furn( pos ) ) {
                dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
            }
        }
    }
}

int taper_width( int edge, int interior, int distance, int length )
{
    const double t = std::clamp( static_cast<double>( distance ) / length, 0.0, 1.0 );
    return static_cast<int>( std::lround( edge + ( interior - edge ) * t * t * ( 3 - 2 * t ) ) );
}

void spawn_atlas_street_vehicles( mapgendata &dat, bool north_south, bool east_west )
{
    if( !( north_south || east_west ) || !ccb::sim::random::ratio( dat.m.world(), 67, 100 ) ) {
        return;
    }
    const nested_mapgen_id &pattern = north_south && east_west ?
                                      nested_mapgen_24x24_road_four_way_crossroad_vehicles_city :
                                      north_south ? nested_mapgen_24x24_road_straight_vehicles_city :
                                      nested_mapgen_24x24_road_straight_vehicles_city_ew;
    const auto it = nested_mapgens.find( pattern );
    if( it != nested_mapgens.end() ) {
        if( const auto *recipe = it->second.funcs().pick( ccb::sim::random::bits( dat.m.world() ) ) ) {
            ( *recipe )->nest( dat, tripoint_rel_ms::zero, "atlas street vehicles" );
        }
    }
}

std::array<int, 2> avenue_cross_section( overmapbuffer *const omb,
        const tripoint_abs_omt &p, const oter_id &spine, const oter_id &side,
        const point &across_step )
{
    std::array<int, 2> limits{};
    if( omb == nullptr || omb->ter_existing( p ) != spine ) {
        return limits;
    }
    for( int i = 0; i < 2; ++i ) {
        const int direction = i == 0 ? -1 : 1;
        while( std::abs( limits[i] ) < max_road_flanks &&
               omb->ter_existing( p + across_step * ( limits[i] + direction ) ) == side ) {
            limits[i] += direction;
        }
    }
    return limits;
}

std::pair<tripoint_abs_omt, int> resolve_avenue_spine( overmapbuffer *const omb,
        const tripoint_abs_omt &pos, const oter_id &spine, const oter_id &side,
        const point &across_step )
{
    if( omb == nullptr ) {
        return { pos, 0 };
    }
    for( const int direction : {
             -1, 1
             } ) {
        for( int distance = 1; distance <= max_road_flanks; ++distance ) {
            const int from_flank = direction * distance;
            const tripoint_abs_omt candidate = pos + across_step * from_flank;
            const oter_id terrain_at = omb->ter_existing( candidate );
            if( terrain_at == spine ) {
                return { candidate, -from_flank };
            }
            if( terrain_at != side ) {
                break;
            }
        }
    }
    return { pos, 0 };
}

ter_id avenue_tile_surface( int position, int middle, int half_width, int lane_width,
                            int lanes_per_direction, int along, bool highway, bool sidewalks )
{
    const int pavement_start = middle - half_width;
    const int pavement_end = middle + half_width;
    if( position >= pavement_start && position < pavement_end ) {
        if( position == middle - 1 || ( highway && position == middle ) ) {
            return ter_t_pavement_y.id();
        }
        const int from_middle = std::abs( position - middle );
        if( from_middle > 0 && from_middle <= lane_width * ( lanes_per_direction - 1 ) &&
            from_middle < half_width - 1 && from_middle % lane_width == 0 && along % 6 < 3 ) {
            return ter_t_atlas_pavement_white.id();
        }
        return ter_t_pavement.id();
    }
    if( sidewalks && position >= pavement_start - 3 && position < pavement_end + 3 ) {
        return ter_t_sidewalk.id();
    }
    return ter_t_grass.id();
}

bool draw_wide_avenue( mapgendata &dat )
{
    const oter_id terrain = dat.terrain_type();
    const bool flank = is_avenue_flank( terrain );
    const bool vertical = terrain == oter_road_ns || terrain == avenue_flank( true );
    if( !flank && terrain != oter_road_ns && terrain != oter_road_ew ) {
        return false;
    }
    overmapbuffer *const omb = dat.m.world() != nullptr ? dat.m.world()->overmaps() : nullptr;
    const oter_id side = avenue_flank( vertical );
    const oter_id spine = vertical ? oter_road_ns : oter_road_ew;
    const point across_step = vertical ? point::east : point::south;
    const point along_step = vertical ? point::south : point::east;
    const auto [base, offset] = flank ?
                                resolve_avenue_spine( omb, dat.pos(), spine, side, across_step ) :
                                std::make_pair( dat.pos(), 0 );
    const auto limits = avenue_cross_section( omb, base, spine, side, across_step );
    const int columns = limits[1] - limits[0] + 1;
    if( columns == 1 ) {
        if( flank ) {
            ccb::domains::maps::draw_fill_background( dat.m, ter_t_grass.id() );
        }
        return flank;
    }
    const bool highway = columns >= 3;
    const bool sidewalks = !highway || in_urban_footprint( dat.pos().xy() );
    const bool grade_surface = elevation_active( dat.m.world() );
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    const bool continues_before =
        avenue_cross_section( omb, base + along_step * -1, spine, side, across_step ) == limits;
    const bool continues_after =
        avenue_cross_section( omb, base + along_step, spine, side, across_step ) == limits;
    constexpr int span = SEEX * 2;
    constexpr int taper = span / 2 - 1;
    const int full_middle = ( limits[0] + limits[1] + 1 ) * span / 2;
    const int full_half_width = highway ? columns * span / 2 - 2 : 17;
    const int lanes_per_direction = ( highway ? columns : 2 ) * 2;
    const bool alternating = ( vertical ? base.y() : base.x() ) % 2 == 0;
    std::array<north_america::terrain, span *span> shore_kinds{};
    const bool near_shore = shoreline_water_tiles( dat.m.world(), dat.pos().xy(), shore_kinds );
    for( int along = 0; along < span; ++along ) {
        const int before = continues_before ? taper : along;
        const int after = continues_after ? taper : span - 1 - along;
        const int expansion = std::min( { taper, before, after } );
        const int middle = taper_width( SEEX, full_middle, expansion, taper );
        const int half_width = taper_width( 8, full_half_width, expansion, taper );
        const int lane_width = std::max( 2,
                                         ( full_half_width - ( highway ? 2 : 0 ) ) / lanes_per_direction );
        const point_abs_ms centerline = origin + across_step * ( middle - offset * span ) +
                                        along_step * along;
        const int altitude = grade_surface ?
                             static_cast<int>( std::lround( surface_elevation( dat.m.world(), centerline ) *
                                               100.0 ) ) : 0;
        for( int across = 0; across < span; ++across ) {
            const point_bub_ms tile = vertical ? point_bub_ms( across, along ) :
                                      point_bub_ms( along, across );
            if( near_shore && shore_kinds[tile.y() * span + tile.x()] != terrain::land ) {
                dat.m.ter_set( tile, ter_t_grass.id() );
                continue;
            }
            const ter_id ground = avenue_tile_surface( across + offset * span, middle, half_width,
                                  lane_width, lanes_per_direction, along, highway, sidewalks );
            dat.m.ter_set( tile, ground );
            if( grade_surface && ground != ter_t_grass ) {
                dat.m.set_surface_grade( tripoint_bub_ms( tile, 0 ), { altitude, 0 } );
            }
        }
        const int curb = ( alternating ? middle - half_width - 1 : middle + half_width ) - offset * span;
        if( expansion == taper && along == ( alternating ? 11 : 12 ) && curb >= 0 && curb < span ) {
            const point_bub_ms lamp = vertical ? point_bub_ms( curb, along ) : point_bub_ms( along, curb );
            if( ( !near_shore || shore_kinds[lamp.y() * span + lamp.x()] == terrain::land ) &&
                !dat.m.has_furn( lamp ) ) {
                dat.m.furn_set( lamp, furn_f_street_light.id() );
            }
        }
    }
    if( !flank && !highway ) {
        spawn_atlas_street_vehicles( dat, vertical, !vertical );
    }
    return true;
}

bool draw_atlas_road_bridge( mapgendata &dat )
{
    const auto neighbors = road_network( dat.m.world(), dat.pos().xy() - point::south_east, 3, 3 );
    const road_cell &cell = neighbors[4];
    const std::size_t links = dat.terrain_type()->get_line();
    draw_bridge_water( dat );

    const auto width_for = []( const road_cell & c ) {
        if( c.street == urban_road::arterial && c.lanes <= 4 ) {
            return 9;
        }
        if( c.lanes < 4 ) {
            return 8;
        }
        return static_cast<int>( c.lanes ) * ( c.lanes == 12 ? 2 : 3 ) / 2;
    };
    const bool north = om_lines::has_segment( links, om_direction::type::north );
    const bool east = om_lines::has_segment( links, om_direction::type::east );
    const bool south = om_lines::has_segment( links, om_direction::type::south );
    const bool west = om_lines::has_segment( links, om_direction::type::west );
    constexpr int center = SEEX;
    const int half_width = std::min( width_for( cell ), center - 3 );
    const int lanes_per_dir = std::max( 2, static_cast<int>( std::max( cell.lanes, 2U ) ) );
    const int lane_width = std::max( 2, half_width / lanes_per_dir );
    constexpr int sidewalk_width = 2;
    std::array<int, 4> edge_width{};
    for( const auto dir : om_direction::all ) {
        const point delta = om_direction::displace( dir ).raw();
        const road_cell &other = neighbors[4 + delta.y * 3 + delta.x];
        const oter_id &adjacent = transport_detail::road_neighbor( dat, dir );
        int width = 8;
        if( adjacent->get_type_id() == oter_type_atlas_road_bridge ) {
            width = std::min( half_width, width_for( other ) );
        }
        edge_width[static_cast<int>( dir )] = width;
    }
    const bool junction = static_cast<int>( north ) + east + south + west >= 3;
    const auto surface = [&]( int across, int along, int width ) {
        if( junction &&
            ( along == 2 || along == 2 * center - 3 ) && across % 2 == 0 ) {
            return ter_t_zebra.id();
        }
        if( across == center - 1 ) {
            return ter_t_pavement_y.id();
        }
        if( across > center - width && across < center + width - 1 && across != center &&
            ( across - center ) % lane_width == 0 && along % 6 < 3 ) {
            return ter_t_atlas_pavement_white.id();
        }
        return ter_t_pavement.id();
    };
    const auto in_arm = []( int across, int along, int width, bool negative, bool positive ) {
        return across >= center - width && across < center + width &&
               ( ( negative && along < center + width ) || ( positive && along >= center - width ) );
    };
    std::array<int, 2 * SEEY> vertical_width{};
    std::array<int, 2 * SEEX> horizontal_width{};
    for( int i = 0; i < center; ++i ) {
        vertical_width[i] = taper_width( edge_width[0], half_width, i, center - 1 );
        vertical_width[2 * center - 1 - i] = taper_width( edge_width[2], half_width, i, center - 1 );
        horizontal_width[i] = taper_width( edge_width[3], half_width, i, center - 1 );
        horizontal_width[2 * center - 1 - i] = taper_width( edge_width[1], half_width, i, center - 1 );
    }
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            const int vy = vertical_width[y];
            const int hx = horizontal_width[x];
            const bool vertical = in_arm( x, y, vy, north, south );
            const bool horizontal = in_arm( y, x, hx, west, east );
            const bool has_sidewalk = in_arm( x, y, vy + sidewalk_width, north, south ) ||
                                      in_arm( y, x, hx + sidewalk_width, west, east );
            const int barrier = sidewalk_width + 1;
            const bool has_rail = in_arm( x, y, vy + barrier, north, south ) ||
                                  in_arm( y, x, hx + barrier, west, east );
            if( vertical || horizontal || has_sidewalk || has_rail ) {
                const ter_id ground = vertical && horizontal ? ter_t_pavement.id() :
                                      vertical ? surface( x, y, vy ) :
                                      horizontal ? surface( y, x, hx ) :
                                      has_sidewalk ? ter_t_sidewalk.id() : ter_t_guardrail.id();
                dat.m.ter_set( point_bub_ms( x, y ), ground );
            }
        }
    }
    return true;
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

namespace
{

bool has_residential_frontage( const oter_id &omt )
{
    return omt && ( omt->get_type_id().str().rfind( "house", 0 ) == 0 ||
                    omt->get_land_use_code().str().rfind( "residential_", 0 ) == 0 );
}

struct frontage_edge {
    point outward;
    map *local = nullptr;
    std::array<submap *, 2> saved{};

    void load( mapbuffer &submaps, const tripoint_abs_omt &omt ) {
        for( int i = 0; i < static_cast<int>( saved.size() ); ++i ) {
            const point p = boundary_local( outward, i * SEEX, 0 );
            saved[i] = submaps.lookup_submap( project_to<coords::sm>( omt ) +
                                             point( p.x / SEEX, p.y / SEEY ) );
        }
    }

    ter_id unobstructed_terrain( int across, int depth ) const {
        const point p = boundary_local( outward, across, depth );
        if( local ) {
            const point_bub_ms bp( p );
            return local->furn( bp ) ? ter_id() : local->ter( bp );
        }
        const submap *const sm = saved[across / SEEX];
        const point_sm_ms lp( p.x % SEEX, p.y % SEEY );
        return sm && !sm->get_furn( lp ) ? sm->get_ter( lp ) : ter_id();
    }

    void pave_walk( int across, int length ) const {
        for( int depth = 0; depth < length; ++depth ) {
            const point p = boundary_local( outward, across, depth );
            if( local ) {
                local->ter_set( point_bub_ms( p ), ter_t_sidewalk.id() );
            } else {
                saved[across / SEEX]->set_ter( point_sm_ms( p.x % SEEX, p.y % SEEY ),
                                               ter_t_sidewalk.id() );
            }
        }
    }
};

bool has_front_walk( const frontage_edge &lot, int across )
{
    for( int depth = 0; depth < 3; ++depth ) {
        const ter_id ground = lot.unobstructed_terrain( across, depth );
        if( ground != ter_t_concrete && ground != ter_t_sidewalk ) {
            return false;
        }
    }
    return true;
}

int walk_length( const frontage_edge &lane, int across )
{
    for( int depth = 0; depth <= SEEX - service_lane_half_width; ++depth ) {
        const ter_id ground = lane.unobstructed_terrain( across, depth );
        if( ground == ter_t_sidewalk || is_paved_surface( ground ) ) {
            return depth;
        }
        if( !ground || ground->movecost <= 0 ||
            !ground->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ||
            ground->has_flag( ter_furn_flag::TFLAG_TREE ) ||
            ground->has_flag( ter_furn_flag::TFLAG_SHRUB ) ) {
            break;
        }
    }
    return -1;
}

bool join_front_walks( const frontage_edge &lot, const frontage_edge &lane )
{
    bool changed = false;
    for( int begin = 0; begin < road_span; ) {
        if( !has_front_walk( lot, begin ) ) {
            ++begin;
            continue;
        }
        int end = begin + 1;
        while( end < road_span && has_front_walk( lot, end ) ) {
            ++end;
        }
        // Preserve actual entrance paths while leaving broad paved yards alone.
        constexpr int max_width = 3;
        if( end - begin <= max_width ) {
            std::array<int, max_width> lengths{};
            for( int across = begin; across < end; ++across ) {
                lengths[across - begin] = walk_length( lane, across );
            }
            if( std::all_of( lengths.begin(), lengths.end(), []( int length ) {
            return length >= 0;
            } ) ) {
                for( int across = begin; across < end; ++across ) {
                    const int length = lengths[across - begin];
                    lane.pave_walk( across, length );
                    changed = changed || length > 0;
                }
            }
        }
        begin = end;
    }
    return changed;
}

} // namespace

void connect_service_lane_walkways( mapgendata &dat )
{
    const oter_id here = dat.terrain_type();
    const bool on_lane = here->get_type_id() == oter_type_atlas_service_lane;
    if( !on_lane && !has_residential_frontage( here ) ) {
        return;
    }
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    mapbuffer *const submaps = world->submaps();
    if( submaps == nullptr ) {
        return;
    }
    bool changed_neighbor_lane = false;
    for( const om_direction::type dir : om_direction::all ) {
        const oter_id &other = road_neighbor( dat, dir );
        const oter_id &lane = on_lane ? here : other;
        if( lane->get_type_id() != oter_type_atlas_service_lane ||
            lane->get_rotation() % 2 == static_cast<int>( dir ) % 2 ||
            !has_residential_frontage( on_lane ? other : here ) ) {
            continue;
        }
        const point outward = om_direction::displace( dir ).raw();
        const frontage_edge local{ outward, &dat.m };
        frontage_edge neighbor{ -outward };
        neighbor.load( *submaps, dat.pos() + outward );
        if( on_lane ) {
            join_front_walks( neighbor, local );
        } else {
            changed_neighbor_lane |= join_front_walks( local, neighbor );
        }
    }
    if( changed_neighbor_lane ) {
        if( map *const bubble = world->primary_map() ) {
            bubble->invalidate_map_cache( 0 );
        }
    }
}

int driveway_road_probe_depth( const oter_id &terrain )
{
    return terrain->get_type_id() == oter_type_atlas_service_lane ? SEEX - service_lane_half_width : 6;
}

} // namespace transport_detail

oter_id avenue_flank( bool north_south )
{
    return ( north_south ? oter_atlas_avenue_flank_ns : oter_atlas_avenue_flank_ew ).id();
}

bool is_avenue_flank( const oter_id &terrain )
{
    return terrain == avenue_flank( true ) || terrain == avenue_flank( false );
}

oter_id wide_highway_flank( bool north_south )
{
    return ( north_south ? oter_atlas_highway_north_south : oter_atlas_highway_east_west ).id();
}

bool draw_mapped_road( mapgendata &dat )
{
    if( !active( dat.m.world() ) ) {
        return false;
    }
    const oter_type_str_id type = dat.terrain_type()->get_type_id();
    if( transport_detail::draw_wide_bridge( dat ) ) {
        return true;
    }
    if( dat.zlevel() == 1 && type == oter_type_atlas_raised_bridge_deck ) {
        transport_detail::draw_raised_deck( dat );
        return true;
    }
    overmapbuffer *const omb = dat.m.world() != nullptr ? dat.m.world()->overmaps() : nullptr;
    if( dat.zlevel() <= 0 && type == oter_type_bridge && omb != nullptr ) {
        const oter_id deck = omb->ter_existing( tripoint_abs_omt( dat.pos().xy(), 1 ) );
        if( deck->get_type_id() == oter_type_atlas_raised_bridge_deck ) {
            transport_detail::draw_curve_support( dat, deck );
            return true;
        }
    }
    if( dat.zlevel() != 0 ) {
        return false;
    }
    if( dat.terrain_type() == oter_atlas_highway_north_south ||
        dat.terrain_type() == oter_atlas_highway_east_west ) {
        ccb::domains::maps::draw_fill_background( dat.m, ter_t_grass.id() );
        return true;
    }
    if( transport_detail::draw_wide_avenue( dat ) ) {
        return true;
    }
    const std::size_t lane_links = transport_detail::service_lane_links( dat );
    if( lane_links != 0 ) {
        // Keep the overmap link for routing while drawing the through street's base template.
        const std::size_t street_links = dat.terrain_type()->get_line() & ~lane_links;
        const oter_id street = oter_type_road->get_linear( street_links );
        mapgendata through_street( dat, street );
        return run_mapgen_func( street->get_mapgen_id(), through_street );
    }
    if( type != oter_type_atlas_road_bridge ) {
        return false;
    }
    return transport_detail::draw_atlas_road_bridge( dat );
}

} // namespace north_america
