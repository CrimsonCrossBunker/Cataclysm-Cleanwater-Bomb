#pragma once
#ifndef CATA_SRC_OVERMAP_ATLAS_OPS_H
#define CATA_SRC_OVERMAP_ATLAS_OPS_H

        // Atlas road, campus, and road-link reconciliation declarations.
        void reconcile_road_links( const std::vector<north_america::road_cell>
                                   *precomputed_streets = nullptr );
        void place_atlas_campuses( const std::vector<north_america::road_cell> &network,
                                   const std::vector<north_america::terrain> &coast );
        void place_atlas_roads( const std::vector<north_america::road_cell> &network,
                                const std::vector<north_america::terrain> &coast );
        void place_atlas_intercity_roads( const std::vector<north_america::road_cell> &atlas_streets );
        bool build_atlas_rural_special_connection( const tripoint_om_omt &entrance,
                const overmap_connection &connection, bool must_be_unexplored,
                cube_direction initial_dir );
        void connect_atlas_closest_points( const std::vector<point_om_omt> &points, int z,
                                           const overmap_connection &connection );

#endif // CATA_SRC_OVERMAP_ATLAS_OPS_H
