#pragma once
#ifndef CATA_SRC_MAP_H
#define CATA_SRC_MAP_H

#include "domains/map/map_deps.h" // IWYU pragma: export

/**
 * Manage and cache data about a part of the map.
 *
 * Despite the name, this class isn't actually responsible for managing the map as a whole. For that function,
 * see \ref mapbuffer. Instead, this class loads a part of the mapbuffer into a cache, and adds certain temporary
 * information such as lighting calculations to it.
 *
 * To understand the following descriptions better, you should also read \ref map_management
 *
 * The map coordinates always start at (0, 0) for the top-left and end at (map_width-1, map_height-1) for the bottom-right.
 *
 * The actual map data is stored in `submap` instances. These instances are managed by `mapbuffer`.
 * References to the currently active submaps are stored in `map::grid`:
 *     0 1 2
 *     3 4 5
 *     6 7 8
 * In this example, the top-right submap would be at `grid[2]`.
 *
 * When the player moves between submaps, the whole map is shifted, so that if the player moves one submap to the right,
 * (0, 0) now points to a tile one submap to the right from before
 *
 * The map's coverage is 11 * 11 submaps, corresponding to the current submap plus 5 submaps on every side of it,
 * covering all Z levels. 5 submaps means 5 * 12 = 60 map squares, which means the map covers the current reality bubble
 * in all directions for as long as you remain within the current submap (and when you leave the map shifts).
 * The natural relative reference system for the map is the tripoint_bub_ms, as the map covers 132 * 132 tiles
 * (11 * 11 submaps).
 */
class map
{
        friend class tinymap;
        friend class cata::lua_platform::script_mapgen_context;
        friend class teleport;
        friend class editmap_ui;
        friend struct map_draw_ui;
        friend std::list<item> map_cursor::remove_items_with( const std::function<bool( const item & )> &,
                int );

        //FIXME some field processor use private methods
        friend void field_processor_fd_fire( const tripoint_bub_ms &, field_entry &, field_proc_data & );
        friend void field_processor_spread_gas( const tripoint_bub_ms &, field_entry &, field_proc_data & );
        friend void field_processor_wandering_field( const tripoint_bub_ms &, field_entry &,
                field_proc_data & );
        friend void field_processor_fd_fire_vent( const tripoint_bub_ms &, field_entry &,
                field_proc_data & );
        friend void field_processor_fd_flame_burst( const tripoint_bub_ms &, field_entry &,
                field_proc_data & );
        friend void field_processor_fd_incendiary( const tripoint_bub_ms &, field_entry &,
                field_proc_data & );
        friend void field_processor_monster_spawn( const tripoint_bub_ms &, field_entry &,
                field_proc_data & );

        // add_spawn is private; these classes need it for data-driven spawning
        // (JSON mapgen and monster reproduction). Mapgen code should use place_spawns() instead.
        friend class jmapgen_monster;
        friend class monster;
        friend class monster_path_batch;
        friend class map_movement_query;

        // for testing
        friend class map_meddler;
        // Owner-only snapshot boundary. Workers receive values, never map/grid pointers.
        friend class ai_reachability::geometry_view;
        friend bool ai_reachability::capture_geometry( const map &, ai_reachability::snapshot & );
        friend bool ai_reachability::geometry_matches( const map &, const ai_reachability::snapshot & );

    protected:
        map( int mapsize, bool zlev );
    public:
        using apparent_light_info = ccb::domains::maps::apparent_light_info;
        enum class reconcile_scope : uint8_t {
            full_rebuild,
            additive
        };

        ccb::sim::SubmapGridView<submap> &grid_view() {
            return grid_view_;
        }
        const ccb::sim::SubmapGridView<submap> &grid_view() const {
            return grid_view_;
        }
        ccb::domains::maps::MapIndexState &indices() {
            return indices_;
        }
        const ccb::domains::maps::MapIndexState &indices() const {
            return indices_;
        }
        ccb::domains::maps::MapCacheState &cache_state() {
            return cache_state_;
        }
        const ccb::domains::maps::MapCacheState &cache_state() const {
            return cache_state_;
        }

        tripoint_abs_sm abs_sub;
        point_abs_ms abs_ms;
        std::set<tripoint_bub_ms> support_cache_dirty;
        std::set<vehicle *> dirty_vehicle_list;
        std::map<tripoint_bub_ms, std::pair<vehicle *, int> > cached_veh_ladders;

        map() : map( MAPSIZE, true ) { }
        virtual ~map();
        map( const map & ) = delete;
        map &operator=( const map & ) = delete;
        // NOLINTNEXTLINE(performance-noexcept-move-constructor)
        map( map && );
        // NOLINTNEXTLINE(performance-noexcept-move-constructor)
        map &operator=( map && );
        void set_transparency_cache_dirty( int zlev );
        void set_transparency_cache_dirty( const tripoint_bub_ms &p, bool field = false );
        void set_seen_cache_dirty( const tripoint_bub_ms &change_location );
        void set_seen_cache_dirty( int zlevel );
        void set_outside_cache_dirty( int zlev );
        void set_floor_cache_dirty( int zlev );
        void set_pathfinding_cache_dirty( int zlev );
        void set_pathfinding_cache_dirty( const tripoint_bub_ms &p );
        void set_draw_points_cache_dirty();
        uint64_t draw_cache_revision() const {
            return cache_state_.draw_cache_revision_;
        }
        uint64_t pathfinding_cache_revision() const {
            return cache_state_.pathfinding_cache_revision_;
        }
        void invalidate_map_cache( int zlev );
        void save( const map_simulation_regions *regions = nullptr );
        void load( const tripoint_abs_sm &w, bool update_vehicles,
                   bool pump_events = false, const map_simulation_regions *regions = nullptr,
                   std::optional<int> z_origin_override = std::nullopt );
        void shift( const point_rel_sm &s, const map_simulation_regions *regions = nullptr );
        const_maptile maptile_at( const tripoint_bub_ms &p ) const;
        maptile maptile_at( const tripoint_bub_ms &p );
        int move_cost( const tripoint_bub_ms &p, const vehicle *ignored_vehicle = nullptr,
                       bool ignore_fields = false ) const;
        int move_cost( const point_bub_ms &p, const vehicle *ignored_vehicle = nullptr,
                       bool ignore_fields = false ) const {
            return move_cost( tripoint_bub_ms( p, abs_sub.z() ), ignored_vehicle, ignore_fields );
        }
        bool impassable( const tripoint_bub_ms &p ) const;
        bool impassable( const point_bub_ms &p ) const {
            return !passable( p );
        }
        bool passable( const tripoint_bub_ms &p ) const;
        bool passable( const point_bub_ms &p ) const {
            return passable( tripoint_bub_ms( p, abs_sub.z() ) );
        }
        bool passable_through( const tripoint_bub_ms &p ) const;
        bool passable_ter_furn( const tripoint_bub_ms &p ) const;
        double ranged_target_size( const tripoint_bub_ms &p ) const;
        bool sees( const tripoint_bub_ms &F, const tripoint_bub_ms &T, int range,
                   bool with_fields = true ) const;
        bool sees( const tripoint_bub_ms &F, const tripoint_bub_ms &T, int range, int &bresenham_slope,
                   bool with_fields = true, bool allow_cached = true ) const;
        bool clear_path( const tripoint_bub_ms &f, const tripoint_bub_ms &t, int range,
                         int cost_min, int cost_max ) const;
        VehicleList get_vehicles();
        bool place_vehicle( std::unique_ptr<vehicle> &&new_vehicle );
        void destroy_vehicle( vehicle *veh );
        VehicleList get_vehicles( const tripoint_bub_ms &start, const tripoint_bub_ms &end );
        optional_vpart_position veh_at( const tripoint_abs_ms &p ) const;
        optional_vpart_position veh_at( const tripoint_bub_ms &p ) const;
        std::optional<vpart_reference> vehicle_ladder_at( const tripoint_bub_ms &pt ) const;
        void set( const tripoint_bub_ms &p, const ter_id &new_terrain, const furn_id &new_furniture );
        void set( const point_bub_ms &p, const ter_id &new_terrain, const furn_id &new_furniture ) {
            furn_set( p, new_furniture );
            ter_set( p, new_terrain );
        }
        std::string name( const tripoint_bub_ms &p );
        std::string name( const point_bub_ms &p ) {
            return name( tripoint_bub_ms( p, abs_sub.z() ) );
        }
        std::string disp_name( const tripoint_bub_ms &p );
        bool has_furn( const tripoint_bub_ms &p ) const;
        bool has_furn( const point_bub_ms &p ) const {
            return has_furn( tripoint_bub_ms( p, abs_sub.z() ) );
        }
        furn_id furn( tripoint_bub_ms p ) const;
        furn_id furn( const point_bub_ms &p ) const {
            return furn( tripoint_bub_ms( p, abs_sub.z() ) );
        }
        bool furn_set( const tripoint_bub_ms &p, const furn_id &new_furniture,
                       bool furn_reset = false, bool avoid_creatures = false, bool allow_on_open_air = false );
        bool furn_set( const point_bub_ms &p, const furn_id &new_furniture, bool avoid_creatures = false,
                       bool allow_on_open_air = false ) {
            return furn_set( tripoint_bub_ms( p, abs_sub.z() ), new_furniture, false, avoid_creatures,
                             allow_on_open_air );
        }
        void furn_clear( const tripoint_bub_ms &p ) {
            furn_set( p, furn_str_id( "f_clear" ) );
        }
        void furn_clear( const point_bub_ms &p ) {
            furn_clear( tripoint_bub_ms( p, abs_sub.z() ) );
        }
        std::string furnname( const tripoint_bub_ms &p );
        ter_id ter( const tripoint_bub_ms &p ) const;
        ter_id ter( const point_bub_ms &p ) const {
            return ter( tripoint_bub_ms( p, abs_sub.z() ) );
        }
        bool ter_set( const tripoint_bub_ms &, const ter_id &new_terrain, bool avoid_creatures = false );
        bool ter_set( const point_bub_ms &p, const ter_id &new_terrain, bool avoid_creatures = false ) {
            return ter_set( tripoint_bub_ms( p, abs_sub.z() ), new_terrain, avoid_creatures );
        }
        std::string tername( const tripoint_bub_ms &p ) const;
        bool has_items( const tripoint_bub_ms &p ) const;
        bool has_flag( const std::string &flag, const tripoint_bub_ms &p ) const;
        bool can_put_items( const tripoint_bub_ms &p ) const;
        bool can_put_items_ter_furn( const tripoint_bub_ms &p ) const;
        bool has_flag_ter( const std::string &flag, const tripoint_bub_ms &p ) const;
        bool has_flag_ter( const std::string &flag, const point_bub_ms &p ) const {
            return has_flag_ter( flag, tripoint_bub_ms( p, abs_sub.z() ) );
        }
        bool has_flag_furn( const std::string &flag, const tripoint_bub_ms &p ) const;
        bool has_flag_furn( const std::string &flag, const point_bub_ms &p ) const {
            return has_flag_furn( flag, tripoint_bub_ms( p, abs_sub.z() ) );
        }
        bool has_flag_ter_or_furn( const std::string &flag, const tripoint_bub_ms &p ) const;
        bool has_flag_ter_or_furn( const std::string &flag, const point_bub_ms &p ) const {
            return has_flag_ter_or_furn( flag, tripoint_bub_ms( p, abs_sub.z() ) );
        }
        bool has_flag( ter_furn_flag flag, const tripoint_bub_ms &p ) const;
        bool has_flag( ter_furn_flag flag, const point_bub_ms &p ) const {
            return has_flag( flag, tripoint_bub_ms( p, abs_sub.z() ) );
        }
        bool has_flag_ter( ter_furn_flag flag, const tripoint_bub_ms &p ) const;
        bool has_flag_ter( ter_furn_flag flag, const point_bub_ms &p ) const {
            return has_flag_ter( flag, tripoint_bub_ms( p, abs_sub.z() ) );
        }
        bool has_flag_furn( ter_furn_flag flag, const tripoint_bub_ms &p ) const;
        bool has_flag_ter_or_furn( ter_furn_flag flag, const tripoint_bub_ms &p ) const;
        bool on_matching_stairs( const tripoint_bub_ms &a, const tripoint_bub_ms &b ) const;
        bool is_bashable_ter_furn( const tripoint_bub_ms &p, bool allow_floor = false ) const;
        int bash_strength( const tripoint_bub_ms &p, bool allow_floor = false ) const;
        int bash_resistance( const tripoint_bub_ms &p, bool allow_floor = false ) const;
        void make_rubble( const tripoint_bub_ms &p, const furn_id &rubble_type, bool items,
                          const ter_id &floor_type, bool overwrite = false );
        void make_rubble( const tripoint_bub_ms &p, const furn_id &rubble_type, bool items ) {
            make_rubble( p, rubble_type, items, ter_str_id( "t_dirt" ).id(), false );
        }
        void make_rubble( const tripoint_bub_ms &p ) {
            make_rubble( p, furn_str_id( "f_rubble" ), false, ter_str_id( "t_dirt" ).id(), false );
        }
        bool is_outside( const tripoint_bub_ms &p ) const;
        bool is_divable( const tripoint_bub_ms &p ) const;
        void transform_radius( const ter_furn_transform_id &transform, int radi,
                               const tripoint_abs_ms &p );
        void transform_line( const ter_furn_transform_id &transform, const tripoint_abs_ms &first,
                             const tripoint_abs_ms &second );
        bool close_door( const tripoint_bub_ms &p, bool inside, bool check_only );
        bool open_door( Creature const &u, const tripoint_bub_ms &p, bool inside, bool check_only = false );
        void destroy_vehicle( const tripoint_bub_ms &, bool silent = false );
        void board_vehicle_part( vehicle &veh, int part_idx, Character *pl );
        vehicle *move_vehicle( vehicle &veh, const tripoint_rel_ms &dp, const tileray &facing,
                               bool cleared_flight_path = false );
        const graded_surface *get_surface_grade( const tripoint_bub_ms &p ) const;
        void set_surface_grade( const tripoint_bub_ms &p, graded_surface grade );
        void process_indoor_crops( const map_simulation_regions *regions = nullptr );
        void generate_atlas_tower_floor( const tripoint_abs_omt &p );
        std::string get_signage( const tripoint_bub_ms &p ) const;
        void set_signage( const tripoint_bub_ms &p, const std::string &message );
        void check_submap_active_item_consistency();
        std::unordered_set<item_location> all_items( Character &who,
                accessor_flags flags = Access_EVERYTHING );
        std::unordered_set<item_location> all_items( const std::function<bool( const item & )> &filter,
                Character &who, accessor_flags flags = Access_EVERYTHING );
        map_stack i_at( const tripoint_bub_ms &p );
        map_stack i_at( const point_bub_ms &p ) {
            return i_at( tripoint_bub_ms( p, abs_sub.z() ) );
        }
        void i_clear( const tripoint_bub_ms &p );
        void i_clear( const point_bub_ms &p ) {
            i_clear( tripoint_bub_ms( p, abs_sub.z() ) );
        }
        map_stack::iterator i_rem( const tripoint_bub_ms &p, const map_stack::const_iterator &it );
        void i_rem( const tripoint_bub_ms &p, item *it );
        std::optional<item> prepare_spawn_item( const tripoint_bub_ms &p, const itype_id &type_id,
                                                int charges = 0,
                                                const time_point &birthday = calendar::before_time_starts,
                                                int damlevel = 0, const std::set<flag_id> &flags = {},
                                                const std::string &variant = "", const std::string &faction = "" ) const;
        void spawn_item( const tripoint_bub_ms &p, const itype_id &type_id,
                         unsigned quantity = 1, int charges = 0,
                         const time_point &birthday = calendar::before_time_starts, int damlevel = 0,
                         const std::set<flag_id> &flags = {}, const std::string &variant = "",
                         const std::string &faction = "" );
        void spawn_item( const point_bub_ms &p, const itype_id &type_id,
                         unsigned quantity = 1, int charges = 0,
                         const time_point &birthday = calendar::before_time_starts, int damlevel = 0,
                         const std::set<flag_id> &flags = {}, const std::string &variant = "",
                         const std::string &faction = "" ) {
            spawn_item( tripoint_bub_ms( p, abs_sub.z() ), type_id, quantity, charges, birthday, damlevel,
                        flags,
                        variant, faction );
        }
        item_location add_item_or_charges_ret_loc( const tripoint_bub_ms &pos, item obj,
                bool overflow = true, Character *dropper = nullptr );
        item &add_item_or_charges( const tripoint_bub_ms &pos, item obj, bool overflow = true,
                                   Character *dropper = nullptr );
        item &add_item_or_charges( const tripoint_bub_ms &pos, item obj, int &copies_remaining,
                                   bool overflow = true );
        item &add_item( const tripoint_bub_ms &p, item new_item, int copies );
        item &add_item( const tripoint_bub_ms &p, item new_item );
        std::list<item> use_amount_square( const tripoint_bub_ms &p, const itype_id &type, int &quantity,
                                           const std::function<bool( const item & )> &filter = return_true<item> );
        std::list<item> use_amount( const tripoint_bub_ms &origin, int range, const itype_id &type,
                                    int &quantity,
                                    const std::function<bool( const item & )> &filter = return_true<item>, bool select_ind = false );
        std::list<item> use_amount( const std::vector<tripoint_bub_ms> &reachable_pts, const itype_id &type,
                                    int &quantity,
                                    const std::function<bool( const item & )> &filter = return_true<item>, bool select_ind = false );
        std::list<item> use_charges( const tripoint_bub_ms &origin, int range, const itype_id &type,
                                     int &quantity, const std::function<bool( const item & )> &filter = return_true<item>,
                                     basecamp *bcp = nullptr, bool in_tools = false );
        std::list<item> use_charges( const std::vector<tripoint_bub_ms> &reachable_pts,
                                     const itype_id &type,
                                     int &quantity,
                                     const std::function<bool( const item & )> &filter = return_true<item>,
                                     basecamp *bcp = nullptr, bool in_tools = false );
        std::list<item_location> items_with( const tripoint_bub_ms &p,
                                             const std::function<bool( const item & )> &filter );
        std::vector<item *> place_items(
            const item_group_id &group_id, int chance,
            const tripoint_bub_ms &p1, const tripoint_bub_ms &p2,
            bool ongrass, const time_point &turn, int magazine = 0, int ammo = 0,
            const std::string &faction = "" );
        std::vector<item *> place_items(
            const item_group_id &group_id, int chance, const point_bub_ms &p1, const point_bub_ms &p2,
            const int z_level,
            bool ongrass, const time_point &turn, int magazine = 0, int ammo = 0,
            const std::string &faction = "" ) {
            return place_items( group_id, chance, tripoint_bub_ms( p1, z_level ),
                                tripoint_bub_ms( p2, z_level ), ongrass, turn, magazine, ammo, faction );
        }
        std::vector<item *> spawn_items( const tripoint_bub_ms &p,
                                         const std::vector<item> &new_items );
        void trap_set( const tripoint_bub_ms &p, const trap_id &type );
        const trap &tr_at( const tripoint_abs_ms &p ) const;
        const trap &tr_at( const tripoint_bub_ms &p ) const;
        bool can_see_trap_at( const tripoint_bub_ms &p, const Character &c ) const;
        void remove_trap( const tripoint_bub_ms &p );
        const field &field_at( const tripoint_bub_ms &p ) const;
        field &field_at( const tripoint_bub_ms &p );
        time_duration get_field_age( const tripoint_bub_ms &p, const field_type_id &type ) const;
        int get_field_intensity( const tripoint_bub_ms &p, const field_type_id &type ) const;
        field_entry *get_field( const tripoint_bub_ms &p, const field_type_id &type );
        const field_entry *get_field( const tripoint_bub_ms &p, const field_type_id &type ) const;
        bool dangerous_field_at( const tripoint_bub_ms &p );
        bool add_field(
            const tripoint_bub_ms &p, const field_type_id &type_id, int intensity = INT_MAX,
            const time_duration &age = 0_turns, bool hit_player = true,
            effect_source source = effect_source() );
        void remove_field( const tripoint_bub_ms &p, const field_type_id &field_to_remove );
        void delete_field( const tripoint_bub_ms &p, const field_type_id &field_to_remove );
        void clear_fields( const tripoint_bub_ms &p );
        void emit_field( const tripoint_bub_ms &pos, const emit_id &src, float mul = 1.0f );
        computer *computer_at( const tripoint_bub_ms &p );
        computer *add_computer( const tripoint_bub_ms &p, const std::string &name, int security );
        void add_camp( const tripoint_abs_omt &omt_pos, const std::string &name,
                       bool need_validate = true );
        void set_graffiti( const tripoint_bub_ms &p, const std::string &contents );
        void delete_graffiti( const tripoint_bub_ms &p );
        void generate( const tripoint_abs_omt &p, const time_point &when, bool save_results,
                       bool run_post_process = true,
                       std::optional<int> lazy_focus_z = std::nullopt,
                       std::vector<std::unique_ptr<submap>> *replaced_deferred_out = nullptr );
        void delete_unmerged_submaps();
        void place_spawns( const mongroup_id &group, int chance,
                           const point_bub_ms &p1, const point_bub_ms &p2, int z_level, float density,
                           bool individual = false, bool friendly = false,
                           const std::optional<std::string> &name = std::nullopt,
                           int mission_id = -1 );
        void place_gas_pump( const tripoint_bub_ms &p, int charges, const itype_id &fuel_type );
        void place_gas_pump( const tripoint_bub_ms &p, int charges );
        void place_toilet( const tripoint_bub_ms &p, int charges = 6 * 4 );
        void place_vending( const tripoint_bub_ms &p, const item_group_id &type, bool reinforced = false,
                            bool lootable = false, bool powered = false, bool networked = false );
        character_id place_npc( const point_bub_ms &p, const string_id<npc_template> &type );
        void apply_faction_ownership( const point_bub_ms &p1, const point_bub_ms &p2,
                                      const faction_id &id );
        vehicle *add_vehicle( const vproto_id &type, const tripoint_bub_ms &p, const units::angle &dir,
                              int init_veh_fuel = -1, veh_spawn_status init_veh_status = veh_spawn_status::DEFAULT_LIGHT_DMG,
                              bool merge_wrecks = true,
                              bool force_status = false );
        void try_place_paired_key_for_vehicle( vehicle &veh );
        void try_place_keys_for_house_area( const tripoint_abs_omt &omt_pos );
        void try_attach_paired_key_to_monster( monster &mon );
        lit_level light_at( const tripoint_bub_ms &p ) const;
        float ambient_light_at( const tripoint_bub_ms &p ) const;
        bool pl_sees( const tripoint_bub_ms &t, int max_range ) const;
        tripoint_abs_sm get_abs_sub() const noexcept {
            return abs_sub;
        }
        safe_reference<map> get_context_reference();
        tripoint_abs_ms get_abs( const tripoint_bub_ms &p ) const noexcept {
            return tripoint_abs_ms{ p.x() + abs_ms.x(), p.y() + abs_ms.y(), p.z() };
        }
        tripoint_bub_ms get_bub( const tripoint_abs_ms &p ) const noexcept {
            return tripoint_bub_ms{ p.x() - abs_ms.x(), p.y() - abs_ms.y(), p.z() };
        }
        point_bub_ms get_bub( const point_abs_ms &p ) const {
            return get_bub( tripoint_abs_ms( p, abs_sub.z() ) ).xy();
        }
        bool inbounds( const tripoint_bub_ms &p ) const noexcept {
            return grid_view_.inbounds_tile( p.x(), p.y(), p.z() );
        }
        bool has_loaded_submap( const tripoint_bub_ms &p ) const;
        bool has_loaded_submap( const tripoint_abs_sm &p ) const;
        bool inbounds( const tripoint_abs_ms &p ) const noexcept {
            return inbounds( get_bub( p ) );
        }
        bool inbounds( const tripoint_abs_sm &p ) const {
            return inbounds( project_to<coords::omt>( p ) );
        }
        bool inbounds( const tripoint_abs_omt &p ) const;
        bool inbounds( const point_bub_ms &p ) const {
            return inbounds( tripoint_bub_ms( p, abs_sub.z() ) );
        }
        bool ensure_z_in_window( const tripoint_bub_ms &destination );
        bool ensure_z_in_window( const tripoint_abs_ms &destination );
        void ensure_z_in_window( int z );
        int z_range() const;
        int min_z() const noexcept {
            return ccb::domains::maps::altitude_window::min_z_for_origin( cache_state_.vertical_origin );
        }
        int max_z() const noexcept {
            return ccb::domains::maps::altitude_window::max_z_for_origin( cache_state_.vertical_origin );
        }
        int layer_for_z( int z ) const noexcept {
            return ccb::domains::maps::altitude_window::layer_for_z( cache_state_.vertical_origin, z );
        }
        int z_origin() const noexcept {
            return cache_state_.vertical_origin;
        }
        bool inbounds_z( int z ) const noexcept {
            return ccb::domains::maps::altitude_window::inbounds_z( cache_state_.vertical_origin, z );
        }
        int getmapsize() const {
            return grid_view_.mapsize();
        }
        void spawn_monsters( bool ignore_sight, bool spawn_nonlocal = false,
                             const map_simulation_regions *regions = nullptr );
        void add_spawn( const mtype_id &type, int count, const tripoint_bub_ms &p,
                        bool friendly = false, int faction_id = -1, int mission_id = -1,
                        const std::optional<std::string> &name = std::nullopt );
        void add_spawn( const mtype_id &type, int count, const tripoint_bub_ms &p, bool friendly,
                        int faction_id, int mission_id, const std::optional<std::string> &name,
                        const spawn_data &data );
        void add_spawn( const MonsterGroupResult &spawn_details, const tripoint_bub_ms &p );
        void saven( const tripoint_bub_sm &grid );
        void loadn( const point_bub_sm &grid, bool update_vehicles,
                    const map_simulation_regions *regions );
        void reconcile_loaded_items( reconcile_scope scope );
        void actualize( const tripoint_rel_sm &grid, const map_simulation_regions *regions = nullptr );
        void index_submap_location( const submap &sm, const point_sm_ms &local,
                                    const tripoint_bub_ms &p );
        void on_unload( const tripoint_rel_sm &loc );
        void copy_grid( const tripoint_rel_sm &to, const tripoint_rel_sm &from );
        item &add_item_impl( const tripoint_bub_ms &p, item new_item, int copies,
                             bool allow_liquid_on_swimmable, bool process_item = true );
        void set_abs_sub( const tripoint_abs_sm &p );
        field &get_field( const tripoint_bub_ms &p );
        submap *getsubmap( size_t grididx );
        const submap *getsubmap( size_t grididx ) const;
        submap *unsafe_get_submap_at( const tripoint_bub_ms &p ) noexcept {
            return inbounds( p ) ? grid_view_.submap_at_grid( p.x() / SEEX, p.y() / SEEY, p.z() ) : nullptr;
        }
        const submap *unsafe_get_submap_at( const tripoint_bub_ms &p ) const noexcept {
            return inbounds( p ) ? grid_view_.submap_at_grid( p.x() / SEEX, p.y() / SEEY, p.z() ) : nullptr;
        }
        submap *get_submap_at( const tripoint_bub_ms &p );
        const submap *get_submap_at( const tripoint_bub_ms &p ) const;
        submap *unsafe_get_submap_at( const tripoint_bub_ms p, point_sm_ms &offset_p ) noexcept {
            if( !inbounds( p ) ) {
                offset_p = project_remain<coords::sm>( p ).remainder;
                return nullptr;
            }
            const int gx = p.x() / SEEX;
            const int gy = p.y() / SEEY;
            offset_p = point_sm_ms( p.x() - gx * SEEX, p.y() - gy * SEEY );
            return grid_view_.submap_at_grid( gx, gy, p.z() );
        }
        const submap *unsafe_get_submap_at(
            const tripoint_bub_ms p, point_sm_ms &offset_p ) const noexcept {
            if( !inbounds( p ) ) {
                offset_p = project_remain<coords::sm>( p ).remainder;
                return nullptr;
            }
            const int gx = p.x() / SEEX;
            const int gy = p.y() / SEEY;
            offset_p = point_sm_ms( p.x() - gx * SEEX, p.y() - gy * SEEY );
            return grid_view_.submap_at_grid( gx, gy, p.z() );
        }
        submap *get_submap_at( const tripoint_bub_ms &p, point_sm_ms &offset_p ) {
            offset_p.x() = p.x() % SEEX;
            offset_p.y() = p.y() % SEEY;
            return get_submap_at( p );
        }
        const submap *get_submap_at( const tripoint_bub_ms &p, point_sm_ms &offset_p ) const {
            offset_p.x() = p.x() % SEEX;
            offset_p.y() = p.y() % SEEY;
            return get_submap_at( p );
        }
        submap *get_submap_at_grid( const point_rel_sm &gridp ) {
            return getsubmap( get_nonant( gridp ) );
        }
        submap *get_submap_at_grid( const tripoint_rel_sm &gridp );
        const submap *get_submap_at_grid( const tripoint_rel_sm &gridp ) const;
        size_t get_nonant( const tripoint_rel_sm &gridp ) const;
        size_t get_nonant( const point_rel_sm &gridp ) const {
            return get_nonant( tripoint_rel_sm{ gridp.x(), gridp.y(), abs_sub.z()} );
        }
        void setsubmap( size_t grididx, submap *smap );
        const map_viewpoint *viewpoint_for( const Creature &observer ) const;
        level_cache &get_cache( int zlev ) const {
            auto &cache = cache_state_.caches[layer_for_z( zlev )];
            if( !cache ) {
                cache = ccb::domains::maps::MapCacheState::alloc_cache();
            }
            return *cache;
        }
        level_cache *get_cache_lazy( int zlev ) const {
            return cache_state_.caches[layer_for_z( zlev )].get();
        }
        pathfinding_cache &get_pathfinding_cache( int zlev ) const;
        int supports_zlevels() const {
            return grid_view_.zlevels();
        }
        void queue_main_cleanup();
        bool is_main_cleanup_queued() const;
        void main_cleanup_override( bool over );
        const level_cache &get_cache_ref( int zlev ) const {
            return get_cache( zlev );
        }
        const pathfinding_cache &get_pathfinding_cache_ref( int zlev ) const;
        void update_visibility_cache( int zlev );
        void invalidate_visibility_cache();
        const visibility_variables &get_visibility_variables_cache() const;
        uint64_t seen_generation() const {
            return cache_state_.seen_cache_generation;
        }
        // A floor-blocked tile can still expose a wall's vertical face. These
        // queries do not change the whole-cell visibility or lighting rules.
        bool has_wall_surface( const tripoint_bub_ms &p ) const;
        lit_level apparent_light_on_wall_at( const tripoint_bub_ms &p,
                                             const visibility_variables &cache ) const;
        const std::set<tripoint_abs_sm> &get_submaps_with_active_items() const {
            return indices_.submaps_with_active_items;
        }
        tripoint_range < tripoint_bub_ms > points_in_rectangle(
            const tripoint_bub_ms &from, const tripoint_bub_ms &to ) const;
        tripoint_range < tripoint_bub_ms > points_in_radius(
            const tripoint_bub_ms &center, size_t radius, size_t radiusz = 0 ) const;
        tripoint_range < tripoint_bub_ms > points_on_zlevel() const;
        tripoint_range < tripoint_bub_ms > points_on_zlevel( int z ) const;
        level_cache &access_cache( int zlev );
        const level_cache &access_cache( int zlev ) const;

        void bind_world( ccb::sim::WorldRuntime *w ) noexcept {
            world_.bind( w );
        }
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }
        map &bubble_map() const;
        bool is_reality_bubble() const;
        mapbuffer &submaps() const;
        overmapbuffer &overmaps() const;
        creature_tracker &creatures() const;
        weather_manager &weather() const;
        event_bus &events() const;
        zone_manager &zones() const;

    private:
        ccb::sim::SubmapGridView<submap> grid_view_;
        ccb::domains::maps::MapIndexState indices_;
        ccb::domains::maps::MapCacheState cache_state_;
        ccb::sim::WorldBinding world_; // NOLINT(cata-serialize)
};

template < int SIZE, int MULTIPLIER >
void shift_bitset_cache( std::bitset < SIZE *SIZE > &cache, const point_rel_sm &s );

bool ter_furn_has_flag( const ter_t &ter, const furn_t &furn, ter_furn_flag flag );

#include "domains/map/tinymap.h"

#endif // CATA_SRC_MAP_H
