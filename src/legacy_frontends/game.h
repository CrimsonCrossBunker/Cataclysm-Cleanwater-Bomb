#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_GAME_H
#define CATA_SRC_LEGACY_FRONTENDS_GAME_H

#include <chrono>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "core/character_fwd.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/game/game_types.h"
#include "domains/systems/enums.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/avatar.h"
#include "domains/systems/memory_fast.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_fwd.h"
#include "domains/game/view_action.h"

class game;
class mapbuffer;
class options_manager;
class overmapbuffer;
class worldfactory;
class zone_manager;
struct game_mid_step_render_state;
void delete_game_mid_step_render_state( game_mid_step_render_state *state ) noexcept;

input_context get_default_mode_input_context();
const input_context &get_default_mode_input_context_for_mode( bool driving );
bool is_hot_sim_only_gameplay_action( action_id act ) noexcept;
bool is_nonmodal_instant_gameplay_action( action_id act ) noexcept;
void observe_sim_frontier_position( game &g_inst );
void step_sim_idle_frontier_pregen( game &g_inst );
void step_sim_leading_frontier_pregen( game &g_inst );
bool is_sim_idle_frontier_complete( game &g_inst );
bool is_sim_leading_frontier_complete( game &g_inst );
bool is_valid_in_w_terrain( const point_rel_ms &p );
namespace turn_handler
{
bool cleanup_at_end();
} // namespace turn_handler

// Legacy main-loop and viewport shell; all authoritative simulation state lives
// inside ccb::sim::SimWorld owned by world_runtime_ptr.
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding)
class game
{
        friend struct game_tile_info_ui;
        friend class editmap_ui;
        friend class main_menu;
        friend class exosuit_interact;
        friend struct starting_vehicle_test_access;
        friend struct grabbed_vehicle_test_access;
        friend bool turn_handler::cleanup_at_end();
    public:
        using draw_callback_t = game_draw_callback_t;
        using debug_hour_timer_t = game_debug_hour_timer;
        using climb_maneuver = game_climb_maneuver;
        using monster_range = game_monster_range;
        using npc_range = game_npc_range;
        using Creature_range = game_creature_range;

        explicit game( mapbuffer *submaps = nullptr, overmapbuffer *overmaps = nullptr,
                       worldfactory *worlds = nullptr, zone_manager *zones = nullptr,
                       options_manager *opts = nullptr );
        ~game();

        ccb::sim::WorldRuntime &runtime();
        const ccb::sim::WorldRuntime &runtime() const;
        ccb::sim::SimWorld &sim_world();
        const ccb::sim::SimWorld &sim_world() const;

        cata_mp::world_session &multiplayer_session();
        npc_lifetime_registry &npc_lifetimes();
        player_control_registry &player_controls();
        player_control &local_player_controller();
        void bind_local_player_control();

        bool do_turn();
        bool step_headless_turn( bool process_avatar_activities = true );
        void render_mid_step( Character &u, map &m, tripoint_bub_ms &last_memorized_pos );
        bool should_skip_mid_step_render( const Character &u, const map &m ) const;
        void flush_throttled_render_snapshot_if_pending();
        void bump_render_state_revision() const noexcept {
            ++render_state_revision_;
        }
        std::uint64_t render_state_revision() const noexcept {
            return render_state_revision_;
        }
        void simulate_turn_prefix();
        bool do_avatar_action_loop();
        void simulate_turn_suffix();
        void present_turn();

        void load_static_data();
        void load_core_data();
        bool is_core_data_loaded() const;
        bool check_mod_data( const std::vector<mod_id> &opts );
        void load_world_modfiles();
        void load_packs( const std::string &msg, const std::vector<mod_id> &packs );
        void on_options_changed();
        bool setup();
        void reset_game_state();
        bool reload_active_save( const save_t &save_file );

        void serialize_json( std::ostream &fout );
        void unserialize( std::istream &fin, const cata_path &path );
        void unserialize( std::string fin );
        void unserialize_dimension_data( const cata_path &file_name, std::istream &fin );
        void unserialize_dimension_data( const JsonValue &jv );
        void unserialize_master( const cata_path &file_name, std::istream &fin );
        void unserialize_master( const JsonValue &jv );
        bool save();
        std::vector<std::string> list_active_saves();
        void write_memorial_file( std::string sLastWords );
        void start_calendar();

        shared_ptr_fast<ui_adaptor> create_or_get_main_ui_adaptor();
        void invalidate_main_ui_adaptor() const;
        void invalidate_main_ui_viewport_only() const;
        void mark_main_ui_adaptor_resize() const;
        void draw( ui_adaptor &ui );
        void draw_ter( bool draw_sounds = true );
        void draw_ter( const tripoint_bub_ms &center, bool looking = false, bool draw_sounds = true );
        void try_activate_zone_sort_viewport();
        void add_draw_callback( const shared_ptr_fast<draw_callback_t> &cb );

        void init_draw_async_anim_curses( const tripoint_bub_ms &p, const std::string &ncstr,
                                          const nc_color &nccol );
        void draw_async_anim_curses();
        bool void_async_anim_curses();
        bool has_async_anim_curses() const {
            return !async_anim_layer_curses.empty();
        }
        void init_draw_blink_curses( const tripoint_bub_ms &p, const std::string &ncstr,
                                     const nc_color &nccol );
        void draw_blink_curses();
        void void_blink_curses();
        bool has_blink_curses();
        void draw_panels( bool force_draw = false );
        void reset_panel_draw_cache();
        void publish_gameplay_render_snapshot( bool map_cache_ready = false,
                                               bool refresh_sidebar = true );
        std::optional<tripoint_rel_ms> get_veh_dir_indicator_location( bool next ) const;
        void draw_veh_dir_indicator( bool next );

        void vertical_move( int z, bool force, bool peeking = false );
        void vertical_move( Character &who, int z, bool force, bool peeking = false,
                            const vertical_move_choices *choices = nullptr );
        void start_hauling( const tripoint_bub_ms &pos );
        void start_hauling( Character &who, const tripoint_bub_ms &pos );
        bool travel_to_dimension( dimension_id dimension_destination,
                                  const std::vector<npc *> &npc_travellers,
                                  const std::vector<item_location> &item_travellers,
                                  std::optional<tripoint_bub_ms> item_travellers_location, vehicle *veh = nullptr );
        dimension_id get_dimension_prefix();
        std::optional<tripoint_bub_ms> find_stairs( const map &mp, int z_after,
                const tripoint_bub_ms &pos );
        std::optional<tripoint_bub_ms> find_or_make_stairs( map &mp, int z_after, bool &rope_ladder,
                bool peeking, const tripoint_bub_ms &pos );
        std::optional<tripoint_bub_ms> find_or_make_stairs( Character &who, map &mp, int z_after,
                bool &rope_ladder,
                bool peeking, const tripoint_bub_ms &pos, const vertical_move_choices *choices );
        std::optional<tripoint_bub_ms> point_selection_menu( const std::vector<tripoint_bub_ms> &pts,
                bool up = true );
        bool vertical_shift( int z_after );
        void vertical_notes( int z_before, int z_after );
        void use_computer( const tripoint_bub_ms &p );

        template<typename T = Creature> T * critter_by_id( const character_id &id );
        template<typename T = Creature> shared_ptr_fast<T> shared_from( const T &critter );

        monster *place_critter_at( const mtype_id &id, const tripoint_bub_ms &p );
        monster *place_critter_at( const shared_ptr_fast<monster> &mon, const tripoint_bub_ms &p );
        monster *place_critter_around( const mtype_id &id, const tripoint_bub_ms &center, int radius );
        monster *place_critter_around( const shared_ptr_fast<monster> &mon, const tripoint_bub_ms &center,
                                       int radius, bool forced = false );
        monster *place_critter_within( const mtype_id &id, const tripoint_range<tripoint_bub_ms> &range );
        monster *place_critter_within( const shared_ptr_fast<monster> &mon,
                                       const tripoint_range<tripoint_bub_ms> &range );
        monster *place_critter_at_or_within( const shared_ptr_fast<monster> &mon, map *here,
                                             const tripoint_bub_ms &center, const tripoint_range<tripoint_bub_ms> &range );
        size_t num_creatures() const;
        bool update_zombie_pos( const monster &critter, const tripoint_abs_ms &old_pos,
                                const tripoint_abs_ms &new_pos );
        void remove_zombie( const monster &critter );
        void clear_zombies();
        bool spawn_hallucination( const tripoint_bub_ms &p );
        bool spawn_hallucination( const tripoint_bub_ms &p, const mtype_id &mt,
                                  std::optional<time_duration> lifespan );
        bool spawn_npc( const tripoint_bub_ms &p, const string_id<npc_template> &npc_class,
                        std::string &unique_id,
                        std::vector<trait_id> &traits, std::optional<time_duration> lifespan );
        bool find_nearby_spawn_point( const tripoint_bub_ms &target, const mtype_id &mt, int min_radius,
                                      int max_radius,
                                      tripoint_bub_ms &point, bool outdoor_only, bool indoor_only, bool open_air_allowed = false );
        bool find_nearby_spawn_point( const tripoint_bub_ms &target, int min_radius, int max_radius,
                                      tripoint_bub_ms &point,
                                      bool outdoor_only, bool indoor_only, bool open_air_allowed = false );
        bool swap_critters( Creature &, Creature & );

        Creature_range all_creatures();
        monster_range all_monsters();
        npc_range all_npcs();
        std::vector<Creature *> get_creatures_if( const std::function<bool( const Creature & )> &pred );
        std::vector<Character *> get_characters_if( const std::function<bool( const Character & )> &pred );
        std::vector<npc *> get_npcs_if( const std::function<bool( const npc & )> &pred );
        std::vector<vehicle *> get_vehicles_if( const std::function<bool( const vehicle & )> &pred );
        Creature *get_creature_if( const std::function<bool( const Creature & )> &pred );

        bool is_empty( const tripoint_bub_ms &p );
        bool is_empty( map *here, const tripoint_abs_ms &p );
        bool is_in_sunlight( const tripoint_bub_ms &p );
        bool is_in_sunlight( map *here, const tripoint_bub_ms &p );
        bool is_sheltered( const tripoint_bub_ms &p );
        bool is_sheltered( map *here, const tripoint_bub_ms &p );
        bool revive_corpse( const tripoint_bub_ms &p, item &it );
        bool revive_corpse( const tripoint_bub_ms &p, item &it, int radius );
        void assign_revive_form( item &it, tripoint_bub_ms p );
        void save_cyborg( item *cyborg, const tripoint_bub_ms &couch_pos, Character &installer );
        bool cancel_activity_query( const std::string &text );
        bool cancel_activity_or_ignore_query( distraction_type type, const std::string &text );
        bool portal_storm_query( distraction_type type, const std::string &text );
        void moving_vehicle_dismount( const tripoint_bub_ms &dest_loc );
        void moving_vehicle_dismount( Character &who, const tripoint_bub_ms &dest_loc );

        vehicle *remoteveh();
        void setremoteveh( vehicle *veh );
        int assign_mission_id();
        npc *find_npc( character_id id );
        npc *find_npc_by_unique_id( const std::string &unique_id );
        void load_npcs();
        void load_npcs( map *here );
        void unload_creatures_outside_resident_maps();
        void on_witness_theft( const item &target );
        void on_witness_theft( const item &target, Character &p );
        void reload_npcs();
        void remove_npc( character_id const &id );
        const kill_statistics &get_kill_tracker() const;
        stats_tracker &stats();
        achievements_tracker &achievements();
        void add_npc_follower( const character_id &id );
        void remove_npc_follower( const character_id &id );
        std::set<character_id> get_follower_list();
        void validate_npc_followers();
        void validate_mounted_npcs();
        void validate_linked_vehicles();
        void validate_camps();
        void catch_a_monster( monster *fish, const tripoint_bub_ms &pos, Character *p,
                              const time_duration &catch_duration );
        std::unordered_set<tripoint_abs_ms> get_fishable_locations_abs( int distance,
                const tripoint_bub_ms &fish_pos );
        std::unordered_set<tripoint_bub_ms> get_fishable_locations_bub( int distance,
                const tripoint_bub_ms &fish_pos );
        std::vector<monster *> get_fishable_monsters( std::unordered_set<tripoint_abs_ms>
                &fishable_locations );
        std::vector<monster *> get_fishable_monsters( std::unordered_set<tripoint_bub_ms>
                &fishable_locations );
        void water_affect_items( Character &ch ) const;
        bool fling_creature( Creature *c, const units::angle &dir, float flvel, bool controlled = false,
                             bool intentional = false );
        float natural_light_level( int zlev ) const;
        unsigned char light_level( int zlev ) const;
        void reset_light_level();
        character_id assign_npc_id();
        void observe_npc_id( character_id id );
        int64_t assign_item_uid();
        int64_t assign_monster_uid();
        void observe_monster_uid( int64_t uid );
        int64_t assign_vehicle_uid();
        void observe_vehicle_uid( int64_t uid );
        int64_t assign_construction_uid();
        void observe_construction_uid( int64_t uid );
        Creature *is_hostile_nearby();
        Creature *is_hostile_very_close( bool dangerous = false );
        field_entry *is_in_dangerous_field();
        point_rel_sm update_map( Character &p, bool z_level_changed = false );
        point_rel_sm update_map( int &x, int &y, bool z_level_changed = false );
        void update_overmap_seen();

        void peek();
        void peek( const tripoint_bub_ms &p );
        look_around_result look_from( const tripoint_bub_ms &p, bool standing = false, int z_range = -1 );
        bool apply_view_action( const view_action &selection );
        std::optional<tripoint_bub_ms> look_debug();
        bool check_zone( const zone_type_id &type, const tripoint_bub_ms &where ) const;
        bool check_near_zone( const zone_type_id &type, const tripoint_bub_ms &where ) const;
        bool is_zones_manager_open() const;
        void set_zones_manager_open( bool zm_open ) {
            zones_manager_open = zm_open;
        }
        std::optional<std::vector<tripoint_bub_ms>> safe_route_to( Character &who,
                const tripoint_bub_ms &target,
                int threshold, const std::function<void( const std::string &msg )> &report,
                bool observed_destination = false ) const;
        std::optional<tripoint_bub_ms> look_around();
        look_around_result look_around( bool show_window, tripoint_bub_ms &center,
                                        const tripoint_bub_ms &start_point,
                                        bool has_first_point, bool select_zone, bool peeking, bool is_moving_zone = false,
                                        const tripoint_bub_ms &end_point = tripoint_bub_ms::zero, bool change_lv = true );
        look_around_result look_around( look_around_params );
        void draw_look_around_cursor( const tripoint_bub_ms &lp, const visibility_variables &cache,
                                      std::optional<point> subtile = std::nullopt );
        void draw_trail_to_square( const tripoint_rel_ms &t, bool bDrawX );

        enum inventory_item_menu_position { RIGHT_TERMINAL_EDGE, LEFT_OF_INFO, RIGHT_OF_INFO, LEFT_TERMINAL_EDGE };
        int inventory_item_menu( item_location locThisItem,
        const std::function<int()> &startx = []() {
            return 0;
        },
        const std::function<int()> &width = []() {
            return 50;
        },
        inventory_item_menu_position position = RIGHT_OF_INFO );
        item_location inv_map_splice( const item_filter &filter, const std::string &title, int radius = 0,
                                      const std::string &none_message = "" );
        item_location inv_map_splice( const inventory_selector_preset &preset, const std::string &title,
                                      int radius = 0, const std::string &none_message = "" );
        item_location inv_map_splice( const item_location_filter &filter, const std::string &title,
                                      int radius = 0, const std::string &none_message = "" );

        bool has_gametype() const;
        special_game_type gametype() const;
        void toggle_fullscreen();
        void toggle_pixel_minimap() const;
        void toggle_language_to_en();
        bool is_tileset_isometric() const;
        void reload_tileset();
        void temp_exit_fullscreen();
        void reenter_fullscreen();
        void zoom_in_overmap();
        void zoom_out_overmap();
        void set_overmap_zoom( int level );
        void zoom_in();
        void zoom_out();
        void reset_zoom();
        void set_zoom( int level );
        int get_zoom() const;
        int get_moves_since_last_save() const;
        int get_user_action_counter() const;
        void handle_progress_ui();
        bool take_screenshot( std::string_view file_path ) const;
        bool take_screenshot() const;
        void load_map( const tripoint_abs_sm &pos_sm, bool pump_events = false );
        static void legacy_migrate_npctalk_var_prefix( global_variables::impl_t &map_of_vars );
        overmap &get_cur_om() const;
        std::vector<npc *> allies();
        void set_driving_view_offset( const point_rel_ms &p );
        void calc_driving_offset( vehicle *veh = nullptr );
        void open_gate( const tripoint_bub_ms &p );
        void knockback( const tripoint_bub_ms &s, const tripoint_bub_ms &t, int force, int stun,
                        int dam_mult );
        void knockback( std::vector<tripoint_bub_ms> &traj, int stun, int dam_mult );

        void draw_bullet( const tripoint_bub_ms &t, int i, const std::vector<tripoint_bub_ms> &trajectory,
                          char bullet, std::string_view custom_sprite = {} );
        void draw_bullet_line( const std::vector<tripoint_bub_ms> &trajectory, char bullet,
                               std::string_view custom_sprite = {} );
        void draw_bullet_async( const std::vector<tripoint_bub_ms> &trajectory, char bullet, bool as_line,
                                std::string_view custom_sprite = {} );
        void draw_hit_mon( const tripoint_bub_ms &p, const monster &m, bool dead = false, int dam = -1,
                           const Creature *source = nullptr );
        void draw_hit_player( const Character &p, int dam, float damage_fraction = 1.0f,
                              const Creature *source = nullptr ) const;
        void draw_creature_attack( const Creature &attacker, const Creature &target );
        void draw_line( const tripoint_bub_ms &p, const tripoint_bub_ms &center_point,
                        const std::vector<tripoint_bub_ms> &points, bool noreveal = false );
        void draw_line( const tripoint_bub_ms &p, const std::vector<tripoint_bub_ms> &points );
        void draw_weather( const weather_printable &wPrint ) const;
        void draw_sct() const;
        void draw_zones( const tripoint_bub_ms &start, const tripoint_bub_ms &end,
                         const tripoint_rel_ms &offset ) const;
        void draw_critter( const Creature &critter, const tripoint_bub_ms &center );
        void draw_cursor( const tripoint_bub_ms &p,
                          std::optional<point> subtile = std::nullopt ) const;
        void draw_cursor_unobscuring( const tripoint_bub_ms &p ) const;
        void draw_highlight( const tripoint_bub_ms &p );
        void vehicle_turning_assist();
        void draw_vehicle_guidance();
        void draw_async_anim( const tripoint_bub_ms &p, std::string_view tile_id,
                              const std::string &ncstr = "", const nc_color &nccol = c_black );
        void draw_radiation_override( const tripoint_bub_ms &p, int rad );
        void draw_terrain_override( const tripoint_bub_ms &p, const ter_id &id );
        void draw_furniture_override( const tripoint_bub_ms &p, const furn_id &id );
        void draw_graffiti_override( const tripoint_bub_ms &p, bool has );
        void draw_trap_override( const tripoint_bub_ms &p, const trap_id &id );
        void draw_field_override( const tripoint_bub_ms &p, const field_type_id &id );
        void draw_item_override( const tripoint_bub_ms &p, const itype_id &id, const mtype_id &mid,
                                 bool hilite );
        void draw_vpart_override( const tripoint_bub_ms &p, const vpart_id &id, int part_mod,
                                  const units::angle &veh_dir, bool hilite, const point_rel_ms &mount );
        void draw_monster_override( const tripoint_bub_ms &p, const mtype_id &id, int count, bool more,
                                    Creature::Attitude att );

        bool is_in_viewport( const tripoint_bub_ms &p, int margin = 0 ) const;
        bool check_safe_mode_allowed( bool repeat_safe_mode_warnings = true );
        void set_safe_mode( safe_mode_type mode );
        void exam_appliance( vehicle &veh, const point_rel_ms &cp = point_rel_ms::zero );
        void exam_vehicle( vehicle &veh, const point_rel_ms &cp = point_rel_ms::zero, int deck = -1 );
        bool load( const std::string &world );
        bool npc_menu( npc &who );
        bool phasing_move( const tripoint_bub_ms &dest, bool via_ramp = false );
        bool phasing_move( Character &who, const tripoint_bub_ms &dest, bool via_ramp = false );
        bool phasing_move_enchant( const tripoint_bub_ms &dest, int phase_distance = 0 );
        bool phasing_move_enchant( Character &who, const tripoint_bub_ms &dest, int phase_distance );
        bool can_move_furniture( tripoint_bub_ms fdest, const tripoint_rel_ms &dp );
        bool can_move_furniture( Character &who, tripoint_bub_ms fdest, const tripoint_rel_ms &dp );
        bool walk_move( const tripoint_bub_ms &dest, bool via_ramp = false, bool furniture_move = false );
        bool walk_move( Character &who, const tripoint_bub_ms &dest, bool via_ramp = false,
                        bool furniture_move = false, const walk_move_choices *choices = nullptr );
        void on_move_effects();
        void on_move_effects( Character &who );
        bool warn_player_maybe_anger_local_faction( bool really_bad_offense = false,
                bool asking_for_public_goods = false ) const;
        std::string local_faction_action_warning( Character &who, bool public_goods = false ) const;
        bool warn_character_maybe_anger_local_faction( Character &who, bool really_bad_offense,
                bool public_goods, std::optional<bool> consent ) const;
        int grabbed_furn_move_time( const tripoint_rel_ms &dp );
        int grabbed_furn_move_time( Character &who, const tripoint_rel_ms &dp );
        bool grabbed_furn_move( const tripoint_rel_ms &dp );
        bool grabbed_furn_move( Character &who, const tripoint_rel_ms &dp );
        void reload_item();
        void reload_wielded( bool prompt = false );
        void reload_weapon( bool try_everything = true );
        void insert_item();
        void insert_item( drop_locations &targets );
        point_rel_sm place_player( const tripoint_bub_ms &dest, bool quick = false );
        point_rel_sm place_character( Character &who, const tripoint_bub_ms &dest, bool quick = false );
        void place_player_overmap( const tripoint_abs_omt &om_dest, bool move_player = true,
                                   bool debug_landing = false );
        void perhaps_add_random_npc( bool ignore_spawn_timers_and_rates );
        static void display_om_pathfinding_progress( size_t open_set, size_t known_size );
        unsigned int get_seed() const;
        void set_seed( unsigned int s );
        void set_npcs_dirty();
        void set_critter_died();
        void mon_info_update();
        void cleanup_dead();
        bool is_dangerous_tile( const tripoint_bub_ms &dest_loc ) const;
        std::vector<std::string> get_dangerous_tile( const tripoint_bub_ms &dest_loc,
                size_t max = 0 ) const;
        std::vector<std::string> get_dangerous_tile( const Character &who, const tripoint_bub_ms &dest_loc,
                size_t max = 0 ) const;
        bool prompt_dangerous_tile( Character &who, const tripoint_bub_ms &dest_loc,
                                    std::vector<std::string> *harmful_stuff = nullptr ) const;
        bool prompt_dangerous_tile( const tripoint_bub_ms &dest_loc,
                                    std::vector<std::string> *harmful_stuff = nullptr ) const;
        bool queue_contextual_actions( const tripoint_bub_ms &target,
                                       const std::vector<action_id> &actions );
        void execute_contextual_action( action_id action, const tripoint_bub_ms &target );
        void pickup( const tripoint_bub_ms &p );
        void chat( const std::optional<tripoint_bub_ms> &p = std::nullopt );
        void despawn_monster( monster &critter );
        void despawn_nonlocal_monsters();
        bool disable_robot( const tripoint_bub_ms &p );
        void quicksave( bool automatic = false );
        void save_pending_dimension_checkpoint();
        void ensure_dimension_rollback_snapshot();
        void discard_dimension_rollback_snapshot();
        void quickload();
        void snapshot_menu();
        void quit_to_last_snapshot();
        void disp_NPCs();
        void list_missions();
        void display_scent();
        void display_visibility();
        void display_lighting();
        void update_unique_npc_location( const std::string &id, point_abs_om loc );
        point_abs_om get_unique_npc_location( const std::string &id );
        bool unique_npc_exists( const std::string &id );
        void unique_npc_despawn( const std::string &id );
        spell_events &spell_events_subscriber();
        power_network_manager &power_networks();
        game_frontend_windows *frontend_windows() const {
            return frontend_windows_.get();
        }
        void display_toggle_overlay( action_id );
        bool display_overlay_state( action_id );
        void toggle_debug_hour_timer();
        void wait_popup_reset();
        tripoint_rel_ms mouse_edge_scrolling_terrain( input_context &ctxt );
        tripoint_rel_omt mouse_edge_scrolling_overmap( input_context &ctxt );
        void shift_destination_preview( const point_rel_ms &delta );

        bool slip_down( climb_maneuver maneuver, climbing_aid_id aid = climbing_aid_id::NULL_ID(),
                        bool show_chance_messages = true );
        bool slip_down( Character &who, climb_maneuver maneuver,
                        climbing_aid_id aid = climbing_aid_id::NULL_ID(), bool show_chance_messages = true );
        float slip_down_chance( climb_maneuver maneuver, climbing_aid_id aid = climbing_aid_id::NULL_ID(),
                                bool show_chance_messages = true );
        float slip_down_chance( const Character &who, climb_maneuver maneuver,
                                climbing_aid_id aid = climbing_aid_id::NULL_ID(), bool show_chance_messages = true );
        void climb_down( const tripoint_bub_ms &examp );
        bool climb_down_menu_pick( const tripoint_bub_ms &examp, int retval );
        void climb_down_using( const tripoint_bub_ms &examp, climbing_aid_id aid,
                               bool deploy_affordance = false );
        bool can_climb_down_using( Character &who, const tripoint_bub_ms &examp, climbing_aid_id aid );
        std::optional<std::string> climb_down_prompt( Character &you, const tripoint_bub_ms &examp,
                climbing_aid_id aid );
        void climb_down_using( Character &you, const tripoint_bub_ms &examp, climbing_aid_id aid,
                               bool deploy_affordance, bool confirmed );

        pulp_data calculate_character_ability_to_pulp( const Character &you );
        pulp_data calculate_pulpability( const Character &you, const mtype &corpse_mtype );
        pulp_data calculate_pulpability( const Character &you, const mtype &corpse_mtype, pulp_data pd );
        bool can_pulp_corpse( const Character &you, const mtype &corpse_mtype );
        bool can_pulp_corpse( const pulp_data &pd );
        bool can_pulp_acid_corpse( const Character &you, const mtype &corpse_mtype );
        bool start_game();
        void reload( item_location &loc, bool prompt = false, bool empty = true );
        void drop_in_direction( const tripoint_bub_ms &pnt );
        void unload_container( const std::optional<tripoint_bub_ms> &p = std::nullopt );
        void pickup();
        void pickup_all();
        void butcher( const std::optional<tripoint_bub_ms> &p = std::nullopt );
        void examine( const tripoint_bub_ms &p, bool with_pickup = false );
        void examine( bool with_pickup = true );
        std::string get_fire_fuel_string( const tripoint_bub_ms &examp ) const;
        void control_vehicle( const std::optional<tripoint_bub_ms> &p = std::nullopt );
        bool grabbed_veh_move( const tripoint_rel_ms &dp );
        bool grabbed_veh_move( Character &who, const tripoint_rel_ms &dp );
        bool grabbed_veh_move_stairs( const tripoint_rel_ms &dp );
        bool grabbed_veh_move_stairs( Character &who, const tripoint_rel_ms &dp );
        bool grabbed_veh_move_helper( const tripoint_rel_ms &dp, bool stairs_move );
        bool grabbed_veh_move_helper( Character &who, const tripoint_rel_ms &dp, bool stairs_move );
        bool grabbed_move( const tripoint_rel_ms &dp, bool via_ramp, bool stairs_move = false );
        bool grabbed_move( Character &who, const tripoint_rel_ms &dp, bool via_ramp,
                           bool stairs_move = false, const walk_move_choices *choices = nullptr );
        bool save_maps();
        bool save_factions_missions_npcs();
        bool save_achievements();
        void move_save_to_graveyard();
        bool save_dimension_data();
        bool load_dimension_data();
        bool load( const save_t &name );
        void load_master();
#if defined(__ANDROID__)
        void load_shortcuts( const cata_path &path );
        void save_shortcuts( std::ostream &fout );
#endif

        input_context get_player_input( std::string &action );
    private:
        void open_consume_item_menu();
        bool do_regular_action( action_id &act, Character &player_character,
                                const std::optional<tripoint_bub_ms> &mouse_target );
        bool handle_action();
    public:
        bool try_get_right_click_action( action_id &act, tripoint_bub_ms &mouse_target );
        bool try_get_left_click_action( action_id &act, const tripoint_bub_ms &mouse_target );
        void item_action_menu( item_location loc = item_location() );
    private:
        bool is_game_over();
        void bury_screen() const;
        void death_screen();
    public:
        bool handle_mouseview( input_context &ctxt, std::string &action );
    private:
        static std::string timestamp_now();
        event_bus &events();
        memorial_logger &memorial();
        std::pair<tripoint_rel_ms, tripoint_rel_ms> mouse_edge_scrolling( input_context &ctxt, int speed,
                const tripoint_rel_ms &last, bool iso );
        std::pair<tripoint_rel_omt, tripoint_rel_omt> mouse_edge_scrolling( input_context &ctxt, int speed,
                const tripoint_rel_omt &last, bool iso );

        // Simulation runtime container (declared first so it outlives shell/UI fields).
        std::unique_ptr<ccb::sim::WorldRuntime> world_runtime_ptr; // NOLINT(cata-serialize)

        // References into SimWorld mirrors + legacy viewport / frontend shell state.
    protected:
        bool &is_looking;
        std::map<tripoint_bub_ms, std::pair<std::string, nc_color>> &async_anim_layer_curses;
        std::map<tripoint_bub_ms, std::pair<std::string, nc_color>> &blink_layer_curses;
    public:
        bool &blink_active_phase;
        bool &vehicle_guidance;
        std::optional<action_id> &displaying_overlays;
        bool &should_draw;
        tripoint_bub_ms &ter_view_p;
        overmap_ui::overmap_draw_data_t overmap_data; // NOLINT(cata-serialize)
        point_rel_ms &driving_view_offset;
        bool &debug_pathfinding;
        npc *&follower_path_to_show;
        Creature *&displaying_visibility_creature;
        int &displaying_lighting_condition;
        bool &show_panel_adm;
        bool &fullscreen;
        bool &was_fullscreen;
        bool &queue_screenshot;
    private:
        game_debug_hour_timer &debug_hour_timer;
        std::string sFilter; // NOLINT(cata-serialize)
        std::string list_item_upvote; // NOLINT(cata-serialize)
        std::string list_item_downvote; // NOLINT(cata-serialize)
        bool &bVMonsterLookFire;
        bool &first_redraw_since_waiting_started;
        bool &skip_mid_step_render;
        bool &zones_manager_open;
    public:
        std::vector<tripoint_bub_ms> &destination_preview;
    private:
        std::vector<weak_ptr_fast<draw_callback_t>> draw_callbacks; // NOLINT(cata-serialize)
        std::chrono::time_point<std::chrono::steady_clock> last_mouse_edge_scroll; // NOLINT(cata-serialize)
        tripoint_rel_ms last_mouse_edge_scroll_vector_terrain; // NOLINT(cata-serialize)
        tripoint_rel_omt last_mouse_edge_scroll_vector_overmap; // NOLINT(cata-serialize)
        weak_ptr_fast<ui_adaptor> main_ui_adaptor; // NOLINT(cata-serialize)
        mutable bool viewport_only_redraw_pending_ = false; // NOLINT(cata-serialize)
        mutable std::uint64_t render_state_revision_ = 1; // NOLINT(cata-serialize)
        bool snapshot_throttled_pending_ = false; // NOLINT(cata-serialize)
        std::chrono::steady_clock::time_point last_mid_step_snapshot_pub_{}; // NOLINT(cata-serialize)
        std::unique_ptr<game_mid_step_render_state, void ( * )( game_mid_step_render_state * )>
        mid_step_render_state_; // NOLINT(cata-serialize)
        std::unique_ptr<render_backend> render_backend_ptr; // NOLINT(cata-serialize)
        std::unique_ptr<game_frontend_windows, void ( * )( game_frontend_windows * )>
        frontend_windows_; // NOLINT(cata-serialize)
};

#endif // CATA_SRC_LEGACY_FRONTENDS_GAME_H
