#pragma once
#ifndef CATA_SRC_OVERMAP_HDR_GEN_MEMBERS_H
#define CATA_SRC_OVERMAP_HDR_GEN_MEMBERS_H

        bool place_north_american_water( std::vector<north_america::terrain> &tiles );
        void place_lakes( const std::vector<const overmap *> &neighbor_overmaps );
        void place_oceans( const std::vector<const overmap *> &neighbor_overmaps );
        void place_rivers( const std::vector<const overmap *> &neighbor_overmaps );

        void place_swamps();
        void place_forest_trails();
        void place_forest_trailheads();

        void place_roads( const std::vector<const overmap *> &neighbor_overmaps,
                          const std::vector<north_america::road_cell> &atlas_streets );
        /**
        * Draws paths for highways, placing reserved highway terrain and non-highway-segment specials
        * @return all highway paths from edges of overmaps to intersections or other overmap edges (up to 4 paths)
        */
        std::vector<Highway_path> place_highways( const std::vector<const overmap *>
                &neighbor_overmaps );
        /**
        * sub-function for place_highway_reserved_path
        * draws a single line segment of highway, placing slants
        * draw_direction is from sp1 to sp2
        */
        Highway_path place_highway_line(
            const tripoint_om_omt &sp1, const tripoint_om_omt &sp2,
            const om_direction::type &draw_direction, int base_z );
        /**
        * sub-function for place_highway_reserved_path
        * draws multiple line segments of highway, connected by bends
        * draw_direction is from sp1 to sp2
        */
        void place_highway_lines_with_bends( Highway_path &highway_path,
                                             const std::vector<std::pair<tripoint_om_omt, om_direction::type>> &bend_points,
                                             const tripoint_om_omt &start_point, const tripoint_om_omt &end_point,
                                             om_direction::type direction, int base_z );
        /**
        * sub-function for place_highways
        * lays out reserved OMTs for highway segments, and places non-segment specials
        */
        Highway_path place_highway_reserved_path( const tripoint_om_omt &p1,
                const tripoint_om_omt &p2,
                int dir1, int dir2, int base_z );
        /**
        * Places some guaranteed interchange specials on the given path if possible
        */
        void place_highway_interchanges( std::vector<Highway_path> &highway_path );
        /*
        * tries to find a point to place an intersection special where it isn't on water
        * @return point in radius of center without water; invalid if none found
        */
        tripoint_om_omt find_highway_intersection_point( const overmap_special_id &special,
                const tripoint_om_omt &center, const om_direction::type &dir, int border ) const;
        /* @return whether the intersection is far enough away (using border) to the edge of the map */
        bool check_intersection_inbounds( const overmap_special_id &special,
                                          const tripoint_om_omt &center, int border ) const;
        //segments adjacent to specials must have the special's z-value for correct ramp handling
        void highway_handle_special_z( Highway_path &highway_path, int base_z );
        // determine which overmaps have adjacent oceans (if applicable)
        // @return { abort highway generation, adjacent ocean overmaps }
        std::pair<bool, std::bitset<HIGHWAY_MAX_CONNECTIONS>> highway_handle_oceans();
        // determine end points for a highway in this overmap, given existing neighboring overmaps/oceans
        // @return success, selected end points in corresponding parameter
        bool highway_select_end_points( const std::vector<const overmap *> &neighbor_overmaps,
                                        std::array<tripoint_om_omt, HIGHWAY_MAX_CONNECTIONS> &end_points,
                                        std::bitset<HIGHWAY_MAX_CONNECTIONS> &neighbor_connections,
                                        const std::bitset<HIGHWAY_MAX_CONNECTIONS> &ocean_neighbors, int base_z );
        //given a path of highway nodes, remove small gaps of land in raised segments
        void highway_handle_ramps( Highway_path &path, int base_z );
        //places highway special, replacing fallback supports with mutable supports that extend downwards
        void place_highway_supported_special( const overmap_special_id &special,
                                              const tripoint_om_omt &placement,
                                              const om_direction::type &dir );
        // Replace reserved OMTs with necessary specials given what has drawn over them since place_highways()
        void finalize_highways( std::vector<Highway_path> &paths );
        bool highway_intersection_exists( const point_abs_om &intersection_om ) const;
        /**
        * is this an overmap containing a highway?
        * @return adjacent N/E/S/W overmaps containing highways, if applicable
        */
        std::optional<std::bitset<4>> is_highway_overmap() const;
        /*
        * gets all points drawn for exactly one highway segment special, given a highway path node
        * @return { set of points, offset direction from initial node point }
        */
        std::pair<std::vector<tripoint_om_omt>, om_direction::type >
        get_highway_segment_points( const pf::directed_node<tripoint_om_omt> &node ) const;

        void place_railroads( const std::vector<const overmap *> &neighbor_overmaps );

        void populate_connections_out_from_neighbors( const std::vector<const overmap *>
                &neighbor_overmaps );

        void log_unique_special( const overmap_special_id &id );
        bool contains_unique_special( const overmap_special_id &id ) const;

        /*
        * checks adjacent overmap in direction for river terrain bordering this overmap
        * will not generate the adjacent overmap!
        * @param border -- don't check this much from the corners
        * @param is_river_node -- additionally check if the river is a river node
        * @return { list of points on *calling* overmap that border rivers,
        list of points on *neighbor* overmap that contain river nodes }
        */
        overmap_river_border setup_adjacent_river( const point_rel_om &adjacent_om, int border );

        // City Building
        overmap_special_id pick_random_building_to_place( int town_dist, int town_size,
                const std::unordered_set<overmap_special_id> &placed_unique_buildings,
                const tripoint_om_omt &building_pos, bool try_regional_house ) const;

        // urbanity and forestosity are biome stats that can be used to trigger changes in biome.
        // NOLINTNEXTLINE(cata-serialize)
        int urbanity = 0;
        // forest_size_adjust is basically the same as forestosity, but forestosity is
        // scaled to be comparable to urbanity and other biome stats.
        // NOLINTNEXTLINE(cata-serialize)
        float forest_size_adjust = 0.0f;
        // NOLINTNEXTLINE(cata-serialize)
        float forestosity = 0.0f;
        void calculate_urbanity();
        void calculate_forestosity();

        // place city centers
        void place_cities();
        // build cities using placed centers
        void build_cities();
        void place_building( const tripoint_om_omt &p, om_direction::type dir, const city &town,
                             std::unordered_set<overmap_special_id> &placed_unique_buildings );

        void build_city_street( const overmap_connection &connection, const point_om_omt &p, int cs,
                                om_direction::type dir, const city &town,
                                std::unordered_set<overmap_special_id> &placed_unique_buildings, int block_width = 2 );
        void place_ravines();

        // Connection laying
    public:
        pf::directed_path<point_om_omt> lay_out_connection(
            const overmap_connection &connection, const point_om_omt &source,
            const point_om_omt &dest, int z, bool must_be_unexplored ) const;
    private:
        pf::directed_path<point_om_omt> lay_out_street(
            const overmap_connection &connection, const point_om_omt &source,
            om_direction::type dir, size_t len, bool bounded_urban );

#endif // CATA_SRC_OVERMAP_HDR_GEN_MEMBERS_H
