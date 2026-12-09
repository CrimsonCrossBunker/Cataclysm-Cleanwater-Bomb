#pragma once
#ifndef CATA_SRC_OVERMAPBUFFER_HDR_MEMBERS_H
#define CATA_SRC_OVERMAPBUFFER_HDR_MEMBERS_H

        /**
         * adds a nemesis horde into the hordes list of the overmap where the kill_nemesis mision is targeted
         */
        void add_nemesis( const tripoint_abs_omt &p, int mission_id = -1 );
        /**
         * moves 'nemesis' horde spawned by the "hunted" trait across every overmap
         * regardless of distance from player
         */
        void move_nemesis();
        /**
         * removes 'nemesis' horde spawned by the "hunted" on player death
         */
        void remove_nemesis( character_id who );
        // hordes -- this uses overmap terrain coordinates!
        std::vector<mongroup *> monsters_at( const tripoint_abs_omt &p );
        /**
         * Monster groups at p - absolute submap coordinates.
         * Groups with no population are not included.
         */
        std::vector<mongroup *> groups_at( const tripoint_abs_sm &p );
        /**
         * Add or remove one legacy monster group without generating an
         * overmap.  The returned pointer is for short-lived native callers
         * only; external scripting APIs must wrap it in a checked token.
         */
        mongroup *add_mongroup_existing( const mongroup &group );
        bool remove_mongroup_existing( const tripoint_abs_sm &p,
                                       const mongroup *expected );

        /**
         * Spawn monsters from the overmap onto the main map (game::m).
         * p is an absolute *submap* coordinate.
         */
        void spawn_monster( const tripoint_abs_sm &p, bool spawn_nonlocal = false );
        /**
         * Spawn a specified monster type at a specified location on an overmap.
         */
        horde_entity &spawn_monster( const tripoint_abs_ms &p, mtype_id id );
        /**
         * Despawn the monster back onto the overmap. The monsters position
         * (monster::pos()) is interpreted as relative to the main map.
         */
        void despawn_monster( const monster &critter );
        void spawn_mongroup( const tripoint_abs_sm &p, const mongroup_id &type, int count );
        horde_entity *entity_at( const tripoint_abs_ms &p );
        std::vector<std::unordered_map<tripoint_abs_ms, horde_entity>*> hordes_at(
            const tripoint_abs_omt &p, int filter = horde_map_flavors::active | horde_map_flavors::idle |
                    horde_map_flavors::dormant | horde_map_flavors::immobile );
        /**
         * Find radio station with given frequency, search an unspecified area around
         * the current player location.
         * If no matching tower has been found, it returns an object with the tower pointer set
         * to null.
         */
        radio_tower_reference find_radio_station( int frequency );
        /**
         * Find all radio stations that can be received around the current player location.
         * All entries in the returned vector are valid (have a valid tower pointer).
         */
        std::vector<radio_tower_reference> find_all_radio_stations();
        std::vector<camp_reference> get_camps_near( const tripoint_abs_sm &location, int radius );
        /**
         * Find all cities within the specified @ref radius.
         * Result is sorted by proximity to @ref location in ascending order.
         */
        std::vector<city_reference> get_cities_near( const tripoint_abs_sm &location, int radius );
        /**
         * Find the closest city. If no city is close, returns an object with city set to nullptr.
         * @param center The center of the search, the distance for determining the closest city is
         * calculated as distance to this point. In global submap coordinates!
         */
        city_reference closest_city( const tripoint_abs_sm &center );

        city_reference closest_known_city( const tripoint_abs_sm &center );

        bool has_riot_damage( const tripoint_abs_omt &p );
        void set_riot_damage( const tripoint_abs_omt &p );

        //TODO: use display_description_at when converting UIs to ImGui
        std::string get_description_at( const tripoint_abs_sm &where, bool draw_origin = true );

        void display_description_at( const tripoint_abs_sm &where, bool draw_origin = true );

        /**
         * Place the specified overmap special directly on the map using the provided location and rotation.
         * Intended to be used when you have a special in hand, the desired location and rotation are known
         * and the special should be directly placed rather than using the overmap's placement algorithm.
         * @param special The overmap special to place.
         * @param p The location to place the overmap special. Absolute overmap terrain coordinates.
         * @param dir The direction to rotate the overmap special before placement.
         * @param must_be_unexplored If true, will require that all of the terrains where the special would be
         * placed are unexplored.
         * @param force If true, placement will bypass the checks for valid placement.
         * @returns If the special was placed, a vector of the points used, else nullopt.
         */
        std::optional<std::vector<tripoint_abs_omt>> place_special(
                    const overmap_special &special, const tripoint_abs_omt &origin,
                    om_direction::type dir, bool must_be_unexplored, bool force );
        /**
         * Place the specified overmap special using the overmap's placement algorithm. Intended to be used
         * when you have a special that you want placed but it should be placed similarly to as if it were
         * created during overmap generation.
         * @param special_id The id of overmap special to place.
         * @param center Used in conjunction with radius to search the specified and adjacent overmaps for
         * a valid placement location. Absolute overmap terrain coordinates.
         * @param radius Used in conjunction with center. Absolute overmap terrain units.
         * @returns True if the special was placed, else false.
         */
        bool place_special( const overmap_special_id &special_id, const tripoint_abs_omt &center,
                            int radius );

        int get_unique_special_count( const overmap_special_id &id );
        int get_overmap_count() const;

        // Get or lazily initialize deck state; resets if constraints changed.
        unique_special_deck_state &get_deck_state(
            const overmap_special_id &id, int successes, int deck_size );
        // Decrement to_place after placement. Only called from place_special_attempt().
        void consume_deck_placement( const overmap_special_id &id );
        int get_major_river_count() const;
        void inc_major_river_count();

#endif // CATA_SRC_OVERMAPBUFFER_HDR_MEMBERS_H
