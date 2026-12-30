#pragma once
#ifndef CATA_SRC_OVERMAP_CONNECTIONS_INTERNAL_H
#define CATA_SRC_OVERMAP_CONNECTIONS_INTERNAL_H

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "domains/map/cube_direction.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/rng.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/omdata_oter.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_connection.h"

namespace ccb::internal::overmap_connections
{

struct atlas_road_cost_grid {
    const overmap &om;
    point_abs_omt origin;
    int z = 0;
    bool protect_highway = false;
    bool city_streets = false;
    bool use_elevation = false;

    atlas_road_cost_grid( const overmap &om_in, point_abs_omt origin_in, int z_in,
                          bool protect_highway_in, bool city_streets_in, bool use_elevation_in )
        : om( om_in )
        , origin( origin_in )
        , z( z_in )
        , protect_highway( protect_highway_in )
        , city_streets( city_streets_in )
        , use_elevation( use_elevation_in ) {
    }

    bool is_freeway( point_om_omt p ) const {
        return protect_highway && overmap::inbounds( p ) &&
               om.cached_controlled_highway( origin + p.raw(), city_streets );
    }

    double center_elevation( point_om_omt p ) const {
        if( !use_elevation ) {
            return 0.0;
        }
        if( overmap::inbounds( p ) ) {
            return om.cached_surface_elevation_center( p );
        }
        return north_america::surface_elevation(
                   om.world(), project_to<coords::ms>( origin + p.raw() ) + point( SEEX, SEEY ) );
    }

    float weight( point_om_omt a, point_om_omt b ) const {
        float score = trig_dist( a, b );
        double prev_z = use_elevation ? center_elevation( a ) : 0.0;
        for( const point_om_omt &p : line_to( a, b ) ) {
            if( !overmap::inbounds( p ) ) {
                continue;
            }
            const oter_id id = om.ter( tripoint_om_omt( p, z ) );
            if( id->is_water() || id->is_river() ) {
                score += 35.0f;
            } else if( is_freeway( p ) ) {
                score += 80.0f;
            }
            if( use_elevation ) {
                const double cur_z = center_elevation( p );
                const double dz = std::abs( cur_z - prev_z );
                if( dz > 0.8 ) {
                    score += static_cast<float>( dz * dz * 6.0 );
                }
                prev_z = cur_z;
            }
        }
        return score;
    }
};

struct road_cell_info {
    std::uint8_t state = 0;
    bool existing_connection = false;
    bool is_water = false;
    bool is_bridge = false;
    const overmap_connection::subtype *subtype = nullptr;
    oter_id id;
};

struct connection_pass_params {
    const overmap &om;
    const overmap_connection &connection;
    point_abs_omt origin;
    point_om_omt source;
    point_om_omt dest;
    int z = 0;
    bool must_be_unexplored = false;
    bool protect_highway = false;
    bool city_streets = false;
    bool is_road_connection = false;
    bool grade_roads = false;
    bool avoid_wet_shore = false;
    double max_grade = 10.0;
    bool enforce_grade = false;
};

bool road_dest_reachable_bfs(
    const connection_pass_params &params, std::vector<road_cell_info> &road_cells );

pf::directed_path<point_om_omt> lay_out_connection_pass(
    const connection_pass_params &params, bool &grade_blocked,
    std::vector<road_cell_info> &road_cells );

bool connect_atlas_urban_special(
    overmap &om, const tripoint_om_omt &entrance, const overmap_connection &connection,
    bool must_be_unexplored, cube_direction initial_dir );

inline bool is_road_rail_crossing_subtype(
    const overmap_connection &connection, const overmap_connection::subtype &subtype )
{
    static const overmap_connection_id local_railroad( "local_railroad" );
    static const oter_type_str_id level_crossing( "railroad_level_crossing" );
    return connection.id != local_railroad && subtype.terrain == level_crossing;
}

inline bool is_road_rail_crossing_tile(
    const overmap_connection &connection, const oter_id &id )
{
    static const overmap_connection_id local_railroad( "local_railroad" );
    static const oter_type_str_id level_crossing( "railroad_level_crossing" );
    return connection.id != local_railroad && id->type_is( level_crossing );
}

inline bool allows_perpendicular_crossing(
    const oter_id &id, const om_direction::type cur_dir, const bool existing_connection )
{
    if( existing_connection ) {
        return true;
    }
    if( id->is_rotatable() ) {
        return !om_direction::are_parallel( cur_dir, id->get_dir() );
    }
    if( id->is_linear() ) {
        const std::size_t line = id->get_line();
        return cur_dir != om_direction::type::invalid && om_lines::is_straight( line ) &&
               !om_lines::has_segment( line, cur_dir );
    }
    return true;
}

inline bool rotatable_connection_dir_matches(
    const overmap_connection &connection, const oter_id &id, const om_direction::type dir )
{
    const bool need_perp = is_road_rail_crossing_tile( connection, id );
    const bool parallel = om_direction::are_parallel( dir, id->get_dir() );
    return need_perp ? !parallel : parallel;
}

inline point_om_omt pick_city_railroad_point(
    ccb::sim::WorldRuntime *wr, const overmap &om, const city &elem,
    const std::vector<city> &cities )
{
    const auto candidates =
        points_in_radius( tripoint_om_omt( elem.pos, 0 ), elem.size * 4 );
    std::vector<point_om_omt> filtered;
    for( const tripoint_om_omt &pt : candidates ) {
        const point_om_omt xy = pt.xy();
        if( !overmap::inbounds( xy ) ) {
            continue;
        }
        bool is_center = false;
        for( const city &cit : cities ) {
            if( cit.pos == xy ) {
                is_center = true;
                break;
            }
        }
        if( is_center ) {
            continue;
        }
        const oter_id tid = om.ter( pt );
        if( tid->is_linear() && !om_lines::is_straight( tid->get_line() ) ) {
            continue;
        }
        filtered.push_back( xy );
    }
    if( !filtered.empty() ) {
        return random_entry( wr, filtered );
    }
    return random_entry( wr, candidates ).xy();
}

} // namespace ccb::internal::overmap_connections

#endif // CATA_SRC_OVERMAP_CONNECTIONS_INTERNAL_H
