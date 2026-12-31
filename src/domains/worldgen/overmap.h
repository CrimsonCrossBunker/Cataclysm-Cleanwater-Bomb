#pragma once
#ifndef CATA_SRC_OVERMAP_H
#define CATA_SRC_OVERMAP_H

#include <bitset>
#include <cstdlib>
#include <functional>
#include <iosfwd>

#include "domains/systems/cata_variant.h"
#include "domains/worldgen/city.h"
#include "domains/systems/colony.h"
#include "domains/map/cube_direction.h"
#include "domains/systems/flat_set.h"
#include "domains/creatures/horde_map.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/mongroup.h"
#include "domains/worldgen/overmap_display.h" // IWYU pragma: export
#include "domains/worldgen/overmap_structures.h" // IWYU pragma: export

struct overmap_gen_scratch;
struct overmap_speculative_ctx;

class overmap
{
    public:
        overmap( const overmap & ) = default;
        overmap( overmap && ) = default;
        explicit overmap( overmapbuffer &omb, const point_abs_om &p );
        explicit overmap( ccb::sim::WorldRuntime *wr, const region_settings_id &region,
                          const point_abs_om &p );
        ~overmap();

        overmap &operator=( const overmap & ) = default;

        // Create content in the overmap.
        void populate( overmap_special_batch &enabled_specials );
        void populate();
        void generate_speculative( overmap_speculative_ctx &ctx );

        const point_abs_om &pos() const {
            return loc;
        }
        int get_urbanity() const {
            return urbanity;
        }
        //will this OMT contain a lake before or after it is generated?
        static bool omt_lake_noise_threshold( const ccb::sim::WorldRuntime *rt,
                                              const point_abs_omt &origin, const point_om_omt &offset,
                                              double noise_threshold );
        //does the overmap have at least one lake OMT?
        //TODO: extend pre-determined lake generation so we know instead of guess
        static bool guess_has_lake( const ccb::sim::WorldRuntime *rt, const point_abs_om &p,
                                    double noise_threshold, int tile_count );

        void save( bool async_io = false ) const;

        // Return local OMT of a random matching terrain, or tripoint_om_omt::invalid.
        tripoint_om_omt find_random_omt( const std::pair<std::string, ot_match_type> &target,
                                         std::optional<city> target_city = std::nullopt ) const;
        bool is_far_from_city( const tripoint_om_omt &p ) const;
        tripoint_om_omt place_outskirts_shelter();
        std::vector<tripoint_om_omt> place_atlas_start_special( const overmap_special &special,
                const tripoint_om_omt &site, om_direction::type rotation );
        tripoint_om_omt find_random_omt( const std::string &omt_base_type,
                                         ot_match_type match_type = ot_match_type::type,
                                         std::optional<city> target_city = std::nullopt ) const {
            return find_random_omt( std::make_pair( omt_base_type, match_type ), std::move( target_city ) );
        }
        // Return absolute OMT coords of every matching terrain on zlevel.
        std::vector<point_abs_omt> find_terrain( std::string_view term, int zlevel ) const;

        void ter_set( const tripoint_om_omt &p, const oter_id &id );
        /** Reserve the local overmap state needed by a Platform terrain commit. */
        bool platform_terrain_set_preflight( const tripoint_om_omt &p,
                                             const oter_id &id, std::string &error );
        // ter has bounds checking, and returns ot_null when out of bounds.
        const oter_id &ter( const tripoint_om_omt &p ) const;
        // ter_unsafe is UB when out of bounds.
        const oter_id &ter_unsafe( const tripoint_om_omt &p ) const;
        std::optional<mapgen_arguments> *mapgen_args( const tripoint_om_omt & );
        // Persisted PP decisions for this OMT, or nullptr if this OMT is not part of
        // a special with any overmap_special-scoped sub-generators.
        std::vector<pp_resolved_generator> *pp_decisions( const tripoint_om_omt & );
        std::string *join_used_at( const om_pos_dir & );
        std::vector<oter_id> predecessors( const tripoint_om_omt & );
        void set_seen( const tripoint_om_omt &p, om_vision_level val, bool force = false );
        void reveal_all( om_vision_level val, bool force = false );
        om_vision_level seen( const tripoint_om_omt &p ) const;
        bool seen_more_than( const tripoint_om_omt &p, om_vision_level test ) const;
        bool &explored( const tripoint_om_omt &p );
        bool is_explored( const tripoint_om_omt &p ) const;

        bool has_note( const tripoint_om_omt &p ) const;
        bool is_marked_dangerous( const tripoint_om_omt &p ) const;
        const std::string &note( const tripoint_om_omt &p ) const;
        void add_note( const tripoint_om_omt &p, std::string message );
        void delete_note( const tripoint_om_omt &p );
        void mark_note_dangerous( const tripoint_om_omt &p, int radius, bool is_dangerous );
        int note_danger_radius( const tripoint_om_omt &p ) const;

        bool has_extra( const tripoint_om_omt &p ) const;
        const map_extra_id &extra( const tripoint_om_omt &p ) const;
        void add_extra( const tripoint_om_omt &p, const map_extra_id &id );
        void add_extra_note( const tripoint_om_omt &p, bool force_add = false );
        void delete_extra( const tripoint_om_omt &p );

        // Access cache of map data for agents operating at overmap scale.
        bool passable( const tripoint_om_ms &p );
        std::shared_ptr<const map_data_summary> get_omt_summary( const tripoint_om_omt &p ) const;
        void set_passable( const tripoint_om_ms &p, bool new_passable );
        void set_passable( const tripoint_abs_omt &p, const std::bitset<24 * 24> &new_passable );
    private:
        void set_passable( const tripoint_abs_omt &p, std::shared_ptr<map_data_summary> new_passable );
        void set_passable( const tripoint_abs_omt &p, string_id<map_data_summary> new_passable );
        std::optional<tripoint_om_ms> find_open_space_in_submap( const tripoint_om_ms &submap_origin,
                point_rel_ms &cursor );
    public:
        // Spawn a monter at overmap scale.
        horde_entity &spawn_monster( const tripoint_abs_ms &p, mtype_id id );
        // Spawn a vector of monsters at overmap scale on a specified submap.
        void spawn_monsters( const tripoint_om_sm &p, std::vector<monster> &monsters );
        // Spawn monsters from a mongroup on a specified submap.
        void spawn_mongroup( const tripoint_om_sm &p, const mongroup_id &type, int count );
        horde_entity *entity_at( const tripoint_om_ms &p );
        std::vector<std::unordered_map<tripoint_abs_ms, horde_entity>*> hordes_at(
            const tripoint_om_omt &p, int filter );

        // Overmap scent getter and setter.
        const scent_trace &scent_at( const tripoint_abs_omt &loc ) const;
        void set_scent( const tripoint_abs_omt &loc, const scent_trace &new_scent );

        // Whether p is within overmap bounds with optional edge clearance.
        static bool inbounds( const tripoint_om_omt &p, int clearance = 0 );
        static bool inbounds( const point_om_omt &p, int clearance = 0 ) {
            return inbounds( tripoint_om_omt( p, 0 ), clearance );
        }
        bool inbounds( const tripoint_abs_ms &p );

        // Absolute OMT coords of matching notes/extras on z.
        std::vector<point_abs_omt> find_notes( int z, const std::string &text );
        std::vector<point_abs_omt> find_extras( int z, const std::string &text );

        // Whether mapgen has run for loc.
        bool is_omt_generated( const tripoint_om_omt &loc ) const;

        /* Returns true if position is an entry/exit position of a river node. */
        bool is_river_node( const point_om_omt &p ) const;

        /* Returns the overmap river node if the position is an entry/exit node of river. */
        const overmap_river_node *get_river_node_at( const point_om_omt &p ) const;

        /** Returns the (0, 0) corner of the overmap in the global coordinates. */
        point_abs_omt global_base_point() const;

        // TODO: Should depend on coordinates
        const region_settings &get_settings() const {
            return *settings;
        }

        void clear_mon_groups();
        void clear_overmap_special_placements();
        void release_special_tile( const tripoint_om_omt &p );
        void release_orphaned_special_metadata();
        void clear_cities();
        void clear_connections_out();
        void place_special_forced( const overmap_special_id &special_id, const tripoint_om_omt &p,
                                   om_direction::type dir );
        // Whether the tripoint's point is true in city_tiles
        bool is_in_city( const tripoint_om_omt &p ) const;
        // Returns the distance to the nearest city_tile within max_dist_to_check or std::nullopt if there isn't one
        std::optional<int> distance_to_city( const tripoint_om_omt &p,
                                             int max_dist_to_check = OMAPX ) const;
        // Returns the distance to the nearest city boundary within max_dist_to_check or std::nullopt if there isn't one
        // Returns 0 if within the bounds of any city.
        std::optional<int> approx_distance_to_city( const tripoint_om_omt &p,
                int max_dist_to_check = OMAPX ) const;
    private:
        // Any point that is part of or surrounded by a city
        std::unordered_set<point_om_omt> city_tiles;
        // Fill in any gaps in city_tiles that don't connect to the map edge
        void flood_fill_city_tiles();
        std::vector<bool> atlas_road_reservations; // NOLINT(cata-serialize)
        void build_atlas_neighborhoods( const overmap_connection &road,
                                        const std::vector<north_america::road_cell> &streets );
        std::multimap<tripoint_om_sm, mongroup> zg; // NOLINT(cata-serialize)
        std::map<point_abs_omt, basecamp> camps;
    public:
        /** Unit test enablers to check if a given mongroup is present. */
        bool mongroup_check( const mongroup &candidate ) const;

        // TODO: make private
        std::vector<radio_tower> radios;
        std::map<int, om_vehicle> vehicles;
        std::vector<city> cities;
        std::vector<overmap_river_node> rivers;
        std::map<string_id<overmap_connection>, std::vector<tripoint_om_omt >> connections_out;
        void add_camp( const point_abs_omt &p, const basecamp &camp );
        std::optional<basecamp *> find_camp( const point_abs_omt &p );
        void clear_camps();
        const std::map<point_abs_omt, basecamp> &get_camps() const {
            return camps;
        }
        void remove_camp( const point_abs_omt &p );
        /// Adds the npc to the contained list of npcs ( @ref npcs ).
        void insert_npc( const shared_ptr_fast<npc> &who );
        /// Removes the npc and returns it ( or returns nullptr if not found ).
        shared_ptr_fast<npc> erase_npc( const character_id &id );
        shared_ptr_fast<npc> find_npc( const character_id &id ) const;
        shared_ptr_fast<npc> find_npc_by_unique_id( const std::string &id ) const;
        const std::vector<shared_ptr_fast<npc>> &get_npcs() const {
            return npcs;
        }
        std::vector<shared_ptr_fast<npc>> get_npcs( const std::function<bool( const npc & )>
                                       &predicate )
                                       const;
        point_om_omt get_fallback_road_connection_point() const;
    private:
        friend class overmapbuffer;
        friend class overmap_test_helper;

        std::vector<shared_ptr_fast<npc>> npcs;

        // A fake boolean that's returned for out-of-bounds calls to
        // overmap::seen and overmap::explored
        bool nullbool = false; // NOLINT(cata-serialize)
        point_abs_om loc; // NOLINT(cata-serialize)
        // Random point used for special connections if there's no cities on the overmap, joins to all roads_out
        std::optional<point_om_omt> fallback_road_connection_point; // NOLINT(cata-serialize)

        // Whether this overmap has a highway connection point at this direction (N/E/S/W)
        std::array<tripoint_om_omt, 4> highway_connections = {
            tripoint_om_omt::invalid, tripoint_om_omt::invalid,
            tripoint_om_omt::invalid, tripoint_om_omt::invalid
        };

        std::array<map_layer, OVERMAP_LAYERS> layer;
        std::unordered_set<tripoint_om_omt> riot_damage;
        std::unordered_map<tripoint_abs_omt, scent_trace> scents;

        // Records the locations where a given overmap special was placed, which
        // can be used after placement to lookup whether a given location was created
        // as part of a special.
    public:
        std::unordered_map<tripoint_om_omt, overmap_special_id> overmap_special_placements;
    private:
        // Records location where mongroups are not allowed to spawn during worldgen.
        // Reconstructed on load, so need not be serialized.
        std::unordered_set<tripoint_om_omt> safe_at_worldgen; // NOLINT(cata-serialize)

        // For oter_ts with the requires_predecessor flag, we need to store the
        // predecessor terrains so they can be used for mapgen later
        std::unordered_map<tripoint_om_omt, std::vector<oter_id>> predecessors_;

        // Records mapgen parameters required at the overmap special level
        // These are lazily evaluated; empty optional means that they have yet
        // to be evaluated.
        cata::colony<std::optional<mapgen_arguments>> mapgen_arg_storage;
        std::unordered_map<tripoint_om_omt, std::optional<mapgen_arguments> *> mapgen_args_index;
        // Records mapgen parameters required at the omt level, fixed at the same values vertically
        std::unordered_map<point_abs_omt, mapgen_arguments> omt_stack_arguments_map;

        // Persisted post-process decisions at overmap_special scope.
        // Colony provides stable pointers so all OMTs of a special share one allocation.
        cata::colony<std::vector<pp_resolved_generator>> pp_decision_storage;
        std::unordered_map<tripoint_om_omt, std::vector<pp_resolved_generator> * > pp_decisions_index;

        // Records the joins that were chosen during placement of a mutable
        // special, so that it can be queried later by mapgen
        std::unordered_map<om_pos_dir, std::string> joins_used;

        region_settings_id settings;

        oter_id get_default_terrain( int z ) const;

        // Initialize
        void init_layers();
        // open existing overmap, or generate a new one
        void open( overmap_special_batch &enabled_specials );
    public:
        // Get all values from omt_stack_arguments_map at the given point or nullopt if not set yet
        std::optional<mapgen_arguments> get_existing_omt_stack_arguments(
            const point_abs_omt &p ) const;
        // Get value from omt_stack_arguments_map or nullopt if not set yet
        std::optional<cata_variant> get_existing_omt_stack_argument( const point_abs_omt &p,
                const std::string &param_name ) const;
        // Set a value in omt_stack_arguments_map
        void add_omt_stack_argument( const point_abs_omt &p, const std::string &param_name,
                                     const cata_variant &value );
        // Overmap-scale monster entries, stored per submap.
        horde_map hordes;

        void unserialize_from_string( std::string payload );
        void unserialize( const cata_path &file_name, std::istream &fin );
        void unserialize( std::istream &fin );
        void unserialize( const JsonObject &jsobj );
        // parse data in an opened omap file
        void unserialize_omap( const JsonValue &jsin, const cata_path &json_path );
        // Parse per-player overmap view data.
        void unserialize_view( const cata_path &file_name, std::istream &fin );
        void unserialize_view( std::istream &fin );
        void unserialize_view( const JsonObject &jsobj );
        // Save data in an opened overmap file.
        // Read-only contract: serialize_to_string() and serialize_view_to_string() must not
        // mutate shared overmap/world state when called on parallel-safe overmaps (no NPCs,
        // no live monster_data in hordes/mongroups).
        void serialize( std::ostream &fout ) const;
        void serialize_to_string( std::string &out ) const;
        int collect_dirty_static_cache_tasks( std::array<int, 8> &out_tasks ) const noexcept;
        void run_dirty_static_cache_task( int task ) const;
        void prebuild_dynamic_section_caches() const;
        void compute_dynamic_digest( std::uint64_t &hash_out, std::size_t &size_out ) const;
        // Save per-player overmap view data.
        void serialize_view( std::ostream &fout ) const;
        void serialize_view_to_string( std::string &out ) const;
    private:
        void serialize_view_body( JsonOut &json ) const;
        void generate( const std::vector<const overmap *> &neighbor_overmaps,
                       overmap_special_batch &enabled_specials );
        bool generate_sub( int z );
        bool generate_over( int z );
        // Check and put bridgeheads
        void generate_bridgeheads( const std::vector<point_om_omt> &bridge_points,
                                   oter_type_str_id bridge_type,
                                   const std::string &bridgehead_ground,
                                   const std::string &bridgehead_ramp );

    public:
        const city &get_nearest_city( const tripoint_om_omt &p ) const;
    private:
        const city &get_invalid_city() const;

        void signal_hordes( const tripoint_abs_ms &p, int sig_power );
        void alert_entity( const tripoint_om_ms &location, const tripoint_abs_ms &destination,
                           int intensity );
        void process_mongroups();
        void move_hordes();

        //nemesis movement for "hunted" trait
        void signal_nemesis( const tripoint_abs_sm &, character_id who );
        void move_nemesis();
        void place_nemesis( const tripoint_abs_omt &, int mission_id = -1 );
        bool remove_nemesis( character_id who ); // removes this player's groups

        // code deduplication - calc ocean gradient
        float calculate_ocean_gradient( const point_om_omt &p, point_abs_om this_omt );
        /*
        * places an individual river; see place_rivers()
        * @param temp_node precalculated points for river; should NOT be stored in overmap
        */
    public:
        void place_river( const std::vector<const overmap *> &neighbor_overmaps,
                          const overmap_river_node &initial_points, int river_scale = 1.0, bool major_river = false );
    private:
        void place_forests();
        bool place_north_american_water( std::vector<north_america::terrain> &tiles );
        void place_lakes( const std::vector<const overmap *> &neighbor_overmaps );
        void place_oceans( const std::vector<const overmap *> &neighbor_overmaps );
        void place_rivers( const std::vector<const overmap *> &neighbor_overmaps );

        void place_swamps();
        void place_forest_trails();
        void place_forest_trailheads();

        void place_roads( const std::vector<const overmap *> &neighbor_overmaps,
                          const std::vector<north_america::road_cell> &atlas_streets );
        // Draws highway paths, reserved terrain, and non-segment specials (up to 4 paths).
        std::vector<Highway_path> place_highways( const std::vector<const overmap *>
                &neighbor_overmaps );
        // Sub-function: single line segment of highway with slants from sp1 to sp2.
        Highway_path place_highway_line(
            const tripoint_om_omt &sp1, const tripoint_om_omt &sp2,
            const om_direction::type &draw_direction, int base_z );
        // Sub-function: multiple highway segments connected by bends.
        void place_highway_lines_with_bends( Highway_path &highway_path,
                                             const std::vector<std::pair<tripoint_om_omt, om_direction::type>> &bend_points,
                                             const tripoint_om_omt &start_point, const tripoint_om_omt &end_point,
                                             om_direction::type direction, int base_z );
        // Sub-function: lay out reserved OMTs for highway segments and non-segment specials.
        Highway_path place_highway_reserved_path( const tripoint_om_omt &p1,
                const tripoint_om_omt &p2,
                int dir1, int dir2, int base_z );
        // Places guaranteed interchange specials on the path if possible.
        void place_highway_interchanges( std::vector<Highway_path> &highway_path );
        // Find non-water placement point for an intersection special, or invalid.
        tripoint_om_omt find_highway_intersection_point( const overmap_special_id &special,
                const tripoint_om_omt &center, const om_direction::type &dir, int border ) const;
        // Whether the intersection is far enough (using border) from the map edge.
        bool check_intersection_inbounds( const overmap_special_id &special,
                                          const tripoint_om_omt &center, int border ) const;
        // Segments adjacent to specials inherit the special's z-value for ramp handling.
        void highway_handle_special_z( Highway_path &highway_path, int base_z );
        // Returns { abort highway generation, adjacent ocean overmaps }.
        std::pair<bool, std::bitset<HIGHWAY_MAX_CONNECTIONS>> highway_handle_oceans();
        // Select highway end points given neighboring overmaps/oceans.
        bool highway_select_end_points( const std::vector<const overmap *> &neighbor_overmaps,
                                        std::array<tripoint_om_omt, HIGHWAY_MAX_CONNECTIONS> &end_points,
                                        std::bitset<HIGHWAY_MAX_CONNECTIONS> &neighbor_connections,
                                        const std::bitset<HIGHWAY_MAX_CONNECTIONS> &ocean_neighbors, int base_z );
        // Remove small gaps of land in raised highway segments.
        void highway_handle_ramps( Highway_path &path, int base_z );
        // Place highway special with mutable downward supports.
        void place_highway_supported_special( const overmap_special_id &special,
                                              const tripoint_om_omt &placement,
                                              const om_direction::type &dir );
        // Replace reserved OMTs with concrete highway specials.
        void finalize_highways( std::vector<Highway_path> &paths );
        bool highway_intersection_exists( const point_abs_om &intersection_om ) const;
        // Adjacent N/E/S/W overmaps containing highways, if this overmap has one.
        std::optional<std::bitset<4>> is_highway_overmap() const;
        // Points drawn for one highway segment special and its offset direction.
        std::pair<std::vector<tripoint_om_omt>, om_direction::type >
        get_highway_segment_points( const pf::directed_node<tripoint_om_omt> &node ) const;

        void place_railroads( const std::vector<const overmap *> &neighbor_overmaps );

        void populate_connections_out_from_neighbors( const std::vector<const overmap *>
                &neighbor_overmaps );

        void log_unique_special( const overmap_special_id &id );
        bool contains_unique_special( const overmap_special_id &id ) const;

        // Check adjacent overmap for bordering river terrain without generating it.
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
    public:
        void build_connection(
            const overmap_connection &connection, const pf::directed_path<point_om_omt> &path, int z,
            cube_direction initial_dir = cube_direction::last );
        void build_connection( const point_om_omt &source, const point_om_omt &dest, int z,
                               const overmap_connection &connection, bool must_be_unexplored,
                               cube_direction initial_dir = cube_direction::last );
        // Rail entrances join the existing network rather than the city centre.
        void build_special_connection( const point_om_omt &target, const tripoint_om_omt &entrance,
                                       const overmap_connection &connection, bool must_be_unexplored,
                                       cube_direction initial_dir );
        void connect_closest_points( const std::vector<point_om_omt> &points, int z,
                                     const overmap_connection &connection );
        // Polishing
        bool check_ot( const std::string &otype, ot_match_type match_type,
                       const tripoint_om_omt &p ) const;
        bool check_overmap_special_type( const overmap_special_id &id,
                                         const tripoint_om_omt &location ) const;
        std::optional<overmap_special_id> overmap_special_at( const tripoint_om_omt &p ) const;
        bool is_atlas_road_reserved( const tripoint_om_omt &p ) const;

        //gets border OMT points of this overmap in cardinal direction
        std::vector<tripoint_om_omt> get_border( const point_rel_om &direction, int z,
                int distance_corner );
        std::vector<tripoint_om_omt> get_border( om_direction::type direction, int z,
                int distance_corner );
        //gets border OMT points of the neighboring overmap in cardinal direction
        std::vector<tripoint_om_omt> get_neighbor_border( const point_rel_om &direction, int z,
                int distance_corner );
        void polish_river( const std::vector<const overmap *> &neighbor_overmaps );
        void build_river_shores( const std::vector<const overmap *> &neighbor_overmaps,
                                 const tripoint_om_omt &p );
        void river_meander( const point_om_omt &river_end, tripoint_om_omt &current_point,
                            int river_scale );

        om_direction::type random_special_rotation( const overmap_special &special,
                const tripoint_om_omt &p, bool must_be_unexplored ) const;

        static bool is_amongst_locations( const oter_id &oter,
                                          const cata::flat_set<string_id<overmap_location>> &locations );
        bool is_amongst_locations_at( const tripoint_om_omt &p,
                                      const cata::flat_set<string_id<overmap_location>> &locations ) const;

        bool can_place_special( const overmap_special &special, const tripoint_om_omt &p,
                                om_direction::type dir, bool must_be_unexplored, int margin = 1 ) const;

        std::vector<tripoint_om_omt> place_special(
            const overmap_special &special, const tripoint_om_omt &p, om_direction::type dir,
            const city &cit, bool must_be_unexplored, bool force, int margin = 1 );

        bool has_riot_damage( const tripoint_om_omt &p ) const {
            return riot_damage.count( p ) > 0;
        }
        void set_riot_damage( const tripoint_om_omt &p ) {
            if( inbounds( p ) ) {
                riot_damage.insert( p );
                mark_riot_damage_dirty();
            }
        }
        void mark_layer_terrain_dirty( int z_idx ) noexcept {
            save_cache_.mark_layer_terrain_dirty( z_idx );
        }
        void mark_map_data_dirty() noexcept {
            save_cache_.mark_ter_flag_dirty( save_cache_.map_data_dirty );
        }
        void mark_mongroups_dirty() noexcept {
            save_cache_.mark_ter_flag_dirty( save_cache_.mongroups_dirty );
        }
        void mark_city_tiles_dirty() noexcept {
            save_cache_.mark_ter_flag_dirty( save_cache_.city_tiles_dirty );
        }
        void mark_specials_dirty() noexcept {
            save_cache_.mark_ter_flag_dirty( save_cache_.specials_dirty );
        }
        void mark_mapgen_args_dirty() noexcept {
            save_cache_.mark_ter_flag_dirty( save_cache_.mapgen_args_dirty );
        }
        void mark_pp_decisions_dirty() noexcept {
            save_cache_.mark_ter_flag_dirty( save_cache_.pp_decisions_dirty );
        }
        void mark_predecessors_dirty() noexcept {
            save_cache_.mark_ter_flag_dirty( save_cache_.predecessors_dirty );
        }
        void mark_riot_damage_dirty() noexcept {
            save_cache_.mark_ter_flag_dirty( save_cache_.riot_damage_dirty );
        }
        void mark_static_meta_dirty() noexcept {
            save_cache_.mark_static_meta_dirty();
        }
        void mark_view_dirty() noexcept {
            save_cache_.mark_view_dirty();
        }
        void invalidate_save_caches() {
            save_cache_.invalidate_all();
        }
        overmap_save_cache &save_cache() const noexcept {
            return save_cache_;
        }

        // DEBUG ONLY!
        void debug_force_add_group( const mongroup &group );
        std::vector<std::reference_wrapper<mongroup>> debug_unsafe_get_groups_at( tripoint_abs_omt &loc );
    private:
        // Iterate over the overmap and place the quota of specials.
        void place_specials( overmap_special_batch &enabled_specials );
        // Atlas road, campus, and road-link reconciliation declarations.
        void reconcile_road_links( const std::vector<north_america::road_cell>
                                   *precomputed_streets = nullptr );
        void place_atlas_campuses( const std::vector<north_america::road_cell> &network,
                                   const std::vector<north_america::terrain> &coast );
        void place_atlas_roads( const std::vector<north_america::road_cell> &network,
                                const std::vector<north_america::terrain> &coast );
        void place_atlas_railroads( const std::vector<north_america::terrain> &coast );
        void place_atlas_intercity_roads( const std::vector<north_america::road_cell> &atlas_streets );
        bool build_atlas_rural_special_connection( const tripoint_om_omt &entrance,
                const overmap_connection &connection, bool must_be_unexplored,
                cube_direction initial_dir );
        void connect_atlas_closest_points( const std::vector<point_om_omt> &points, int z,
                                           const overmap_connection &connection );
        void place_atlas_field_access();
        /**
         * Walk over the overmap and attempt to place specials.
         * @param enabled_specials vector of objects that track specials being placed.
         * @param sectors sectors in which to attempt placement.
         * @param place_optional restricts attempting to place specials that have met their minimum count in the first pass.
         */
        void place_specials_pass( overmap_special_batch &enabled_specials,
                                  om_special_sectors &sectors, bool place_optional, bool must_be_unexplored );
        // Attempt to place specials within one sector.
        bool place_special_attempt(
            overmap_special_batch &enabled_specials, const point_om_omt &sector, int sector_width,
            bool place_optional, bool must_be_unexplored );

        void place_mongroups();
        void place_radios();
        void load_pregenerated_overmap_if_configured();
        void filter_specials_by_region( overmap_special_batch &enabled_specials ) const;
        void finalize_generated_layers_and_spawns( bool atlas );

        void add_mon_group( const mongroup &group );
        void add_mon_group( const mongroup &group, int radius );
        // Spawns a new mongroup (to be called by worldgen code)
        void spawn_mon_group( const mongroup &group, int radius );

        void load_monster_groups( const JsonArray &jsin );
        void load_legacy_monstergroups( const JsonArray &jsin );
        void save_monster_groups( JsonOut &jo ) const;
    public:
        static void load_oter_id_camp_migration( const JsonObject &jo );
        static void load_oter_id_migration( const JsonObject &jo );
        static void reset_oter_id_camp_migrations();
        static void reset_oter_id_migrations();
        static bool oter_id_should_have_camp( const oter_type_str_id &oter );
        static bool is_oter_id_obsolete( const std::string &oterid );
        void migrate_camps( const std::vector<tripoint_abs_omt> &points ) const;
        void migrate_oter_ids( const std::unordered_map<tripoint_om_omt, std::string> &points );
        oter_id get_or_migrate_oter( const std::string &oterid );
        void bind_world( ccb::sim::WorldRuntime *w ) noexcept {
            world_.bind( w );
        }
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }
        bool cached_controlled_highway( point_abs_omt abs_tile, bool city_streets ) const;
        bool cached_building_blocked_road( point_abs_omt abs_tile, bool mapped,
                                           bool city_streets ) const;
        std::shared_ptr<const std::vector<unsigned char>> cached_building_blocked_road_grid(
                    bool mapped, bool city_streets ) const;
        double cached_surface_elevation_center( point_om_omt local_pt ) const;
        double cached_cardinal_edge_grade( point_om_omt from, point_om_omt to ) const;
        overmap_gen_scratch *gen_scratch() const noexcept {
            return gen_scratch_;
        }
        overmap_speculative_ctx *speculative_ctx() const noexcept {
            return spec_ctx_;
        }
        const std::unordered_set<tripoint_om_omt> &safe_worldgen_tiles() const noexcept {
            return safe_at_worldgen;
        }
    private:
        ccb::sim::WorldBinding world_; // NOLINT(cata-serialize)
        mutable overmap_save_cache save_cache_; // NOLINT(cata-serialize)
        mutable overmap_gen_scratch *gen_scratch_ = nullptr; // NOLINT(cata-serialize)
        overmap_speculative_ctx *spec_ctx_ = nullptr; // NOLINT(cata-serialize)
};

#endif // CATA_SRC_OVERMAP_H
