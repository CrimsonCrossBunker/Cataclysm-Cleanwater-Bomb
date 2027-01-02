#include "domains/worldgen/overmap_internal.h"

#include <algorithm>
#include <cstddef>
#include <vector>

#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap_connection.h"

static const oter_str_id oter_atlas_avenue_flank_ew( "atlas_avenue_flank_ew" );
static const oter_str_id oter_atlas_avenue_flank_ns( "atlas_avenue_flank_ns" );
static const oter_str_id oter_atlas_highway_east_west( "atlas_highway_east_west" );
static const oter_str_id oter_atlas_highway_north_south( "atlas_highway_north_south" );

static const oter_type_str_id oter_type_atlas_road_bridge( "atlas_road_bridge" );
static const oter_type_str_id oter_type_atlas_service_lane( "atlas_service_lane" );
static const oter_type_str_id oter_type_bridge( "bridge" );
static const oter_type_str_id oter_type_bridgehead_ground( "bridgehead_ground" );
static const oter_type_str_id oter_type_bridgehead_ramp( "bridgehead_ramp" );
static const oter_type_str_id oter_type_railroad( "railroad" );
static const oter_type_str_id oter_type_railroad_bridge( "railroad_bridge" );
static const oter_type_str_id oter_type_railroad_level_crossing( "railroad_level_crossing" );
static const oter_type_str_id oter_type_road( "road" );

namespace
{

bool is_protected_road_tile( const oter_id &id )
{
    if( id == oter_atlas_highway_north_south || id == oter_atlas_highway_east_west ||
        id == oter_atlas_avenue_flank_ns || id == oter_atlas_avenue_flank_ew ) {
        return true;
    }
    const oter_type_str_id type = id->get_type_id();
    return type == oter_type_atlas_road_bridge || type == oter_type_atlas_service_lane ||
           type == oter_type_bridge || type == oter_type_bridgehead_ground ||
           type == oter_type_bridgehead_ramp;
}

om_direction::type pick_rail_bridge_dir( const std::size_t links,
        const std::vector<std::size_t> &halo, const int x, const int y )
{
    const bool ns = om_lines::has_segment( links, om_direction::type::north ) ||
                    om_lines::has_segment( links, om_direction::type::south );
    const bool ew = om_lines::has_segment( links, om_direction::type::east ) ||
                    om_lines::has_segment( links, om_direction::type::west );
    if( ns && !ew ) {
        return om_direction::type::north;
    }
    if( ew && !ns ) {
        return om_direction::type::east;
    }
    constexpr int stride = OMAPX + 2;
    const int hx = x + 1;
    const int hy = y + 1;
    const int ns_score = ( halo[( hy - 1 ) * stride + hx] != 0 ? 1 : 0 ) +
                         ( halo[( hy + 1 ) * stride + hx] != 0 ? 1 : 0 );
    const int ew_score = ( halo[hy * stride + ( hx - 1 )] != 0 ? 1 : 0 ) +
                         ( halo[hy * stride + ( hx + 1 )] != 0 ? 1 : 0 );
    return ns_score >= ew_score ? om_direction::type::north : om_direction::type::east;
}

void record_rail_edge_links( std::vector<tripoint_om_omt> &out, const tripoint_om_omt &p,
                             const std::size_t links )
{
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( links, dir ) &&
            !overmap::inbounds( p + om_direction::displace( dir ) ) &&
            std::find( out.begin(), out.end(), p ) == out.end() ) {
            out.push_back( p );
        }
    }
}

bool is_water_rail_site( const std::vector<north_america::terrain> &coast,
                         const int x, const int y, const oter_id &existing )
{
    if( existing->is_water() || existing->is_river() ) {
        return true;
    }
    if( coast.size() == static_cast<std::size_t>( ( OMAPX + 2 ) * ( OMAPY + 2 ) ) ) {
        return coast[( y + 1 ) * ( OMAPX + 2 ) + ( x + 1 )] != north_america::terrain::land;
    }
    return false;
}

} // namespace

void overmap::place_atlas_railroads( const std::vector<north_america::terrain> &coast )
{
    if( !north_america::active( world() ) || !settings->place_railroads ) {
        return;
    }
    const overmap_connection_id &rail_connection = settings->overmap_connection.rail_connection;
    if( !rail_connection.is_valid() ) {
        return;
    }
    const point_abs_omt origin = global_base_point();
    const std::vector<std::size_t> rail_halo = north_america::rail_network(
                origin - point::south_east, OMAPX + 2, OMAPY + 2 );
    if( std::all_of( rail_halo.begin(), rail_halo.end(),
    []( const std::size_t links ) {
    return links == 0;
} ) ) {
        return;
    }
    constexpr int stride = OMAPX + 2;
    const bool city_streets = settings->city_spec && settings->get_settings_city().city_size > 0;
    std::vector<tripoint_om_omt> &out = connections_out[rail_connection];
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const std::size_t links = rail_halo[( y + 1 ) * stride + ( x + 1 )];
            if( links == 0 ) {
                continue;
            }
            const tripoint_om_omt p( x, y, 0 );
            if( overmap_special_placements.count( p ) ) {
                continue;
            }
            const oter_id existing = ter( p );
            if( is_protected_road_tile( existing ) ) {
                continue;
            }
            if( is_water_rail_site( coast, x, y, existing ) ) {
                const om_direction::type dir = pick_rail_bridge_dir( links, rail_halo, x, y );
                ter_set( p, oter_type_railroad_bridge->get_rotated( dir ) );
                record_rail_edge_links( out, p, links );
                continue;
            }
            if( existing->get_type_id() == oter_type_road ) {
                if( cached_controlled_highway( origin + p.xy().raw(), city_streets ) ) {
                    continue;
                }
                const std::size_t road_links = existing->get_line();
                if( om_lines::is_straight( road_links ) && om_lines::is_straight( links ) &&
                    ( road_links & links ) == 0 ) {
                    const om_direction::type rail_dir =
                        om_lines::has_segment( links, om_direction::type::north ) ?
                        om_direction::type::north : om_direction::type::east;
                    ter_set( p, oter_type_railroad_level_crossing->get_rotated( rail_dir ) );
                    record_rail_edge_links( out, p, links );
                }
                continue;
            }
            ter_set( p, oter_type_railroad->get_linear( links ) );
            record_rail_edge_links( out, p, links );
        }
    }
}
