#pragma once
#ifndef CATA_SRC_OVERMAP_CONNECTIONS_INTERNAL_H
#define CATA_SRC_OVERMAP_CONNECTIONS_INTERNAL_H

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "domains/map/cube_direction.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/coordinates.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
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
    mutable std::vector<signed char> freeway_cache;
    mutable std::vector<unsigned char> has_elevation;
    mutable std::vector<double> elevation_cache;

    atlas_road_cost_grid( const overmap &om_in, point_abs_omt origin_in, int z_in,
                          bool protect_highway_in, bool city_streets_in, bool use_elevation_in )
        : om( om_in )
        , origin( origin_in )
        , z( z_in )
        , protect_highway( protect_highway_in )
        , city_streets( city_streets_in )
        , use_elevation( use_elevation_in )
        , freeway_cache( protect_highway_in ? OMAPX * OMAPY : 0, -1 )
        , has_elevation( use_elevation_in ? OMAPX * OMAPY : 0, 0 )
        , elevation_cache( use_elevation_in ? OMAPX * OMAPY : 0, 0.0 ) {
    }

    bool is_freeway( point_om_omt p ) const {
        if( !protect_highway || !overmap::inbounds( p ) ) {
            return false;
        }
        const int idx = p.y() * OMAPX + p.x();
        if( freeway_cache[idx] < 0 ) {
            freeway_cache[idx] = north_america::controlled_highway_at(
                                     om.world(), origin + p.raw(), city_streets ) ? 1 : 0;
        }
        return freeway_cache[idx] != 0;
    }

    double center_elevation( point_om_omt p ) const {
        if( !use_elevation ) {
            return 0.0;
        }
        const auto compute_elev = [this]( point_om_omt pt ) {
            return north_america::surface_elevation(
                       om.world(), project_to<coords::ms>( origin + pt.raw() ) + point( SEEX, SEEY ) );
        };
        if( !overmap::inbounds( p ) ) {
            return compute_elev( p );
        }
        const int idx = p.y() * OMAPX + p.x();
        if( !has_elevation[idx] ) {
            has_elevation[idx] = 1;
            elevation_cache[idx] = compute_elev( p );
        }
        return elevation_cache[idx];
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

} // namespace ccb::internal::overmap_connections

#endif // CATA_SRC_OVERMAP_CONNECTIONS_INTERNAL_H
