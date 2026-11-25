#pragma once
#ifndef CATA_SRC_DOMAINS_COMBAT_COMBAT_INTERNAL_H
#define CATA_SRC_DOMAINS_COMBAT_COMBAT_INTERNAL_H

#include <array>
#include <chrono>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "action.h"
#include "character.h"
#include "color.h"
#include "coordinates.h"
#include "input_context.h"
#include "memory_fast.h"
#include "options.h"
#include "ranged.h"
#include "type_id.h"

class avatar;
class Creature;
class creature_tracker;
class game;
class item;
class item_location;
class itype;
class ma_technique;
class map;
class optional_vpart_position;
class spell;
class turret_data;
class ui_adaptor;
class vehicle;
struct Target_attributes;
struct dealt_damage_instance;
struct projectile;
struct vehicle_part;

namespace ccb::core
{
struct ui_prompt_option;
} // namespace ccb::core

namespace ccb::internal::combat_split
{

// ---------------------------------------------------------------------------
// Shared melee helpers
// ---------------------------------------------------------------------------
std::array<std::pair<damage_type_id, proficiency_id>, 3> mounted_damage_proficiencies();
double mounted_damage_total( const item &weapon );
double learned_mounted_damage_fraction( const Character &character, const item &weapon );
void practice_mounted_melee( Character &character, const item &weapon );
int stumble( Character &u, const item_location &weap );
std::string melee_message( const ma_technique &tec, Character &p,
                           const dealt_damage_instance &ddi );
void player_hit_message( Character *attacker, const std::string &message,
                         Creature &t, int dam, bool crit = false, bool technique = false,
                         const std::string &wp_hit = {} );

// ---------------------------------------------------------------------------
// Shared ranged helpers & target_ui
// ---------------------------------------------------------------------------
struct target_ui_curses_state;

struct confidence_rating {
    double aim_level;
    char symbol;
    std::string color;
    std::string label;
};

struct aim_type_prediction {
    struct aim_confidence {
        std::string label;
        std::string color;
        int chance;
    };

    std::string name;
    std::string hotkey;
    std::vector<confidence_rating> ratings;
    std::vector<aim_confidence> chances;
    bool is_default;
    int moves;
    int chance_to_hit;
    double confidence;
    double steadiness;
};

using rating_vector = std::vector<std::tuple<double, char, std::string>>;

class target_ui
{
    public:
        enum class TargetMode : int {
            Fire,
            Throw,
            ThrowBlind,
            Turrets,
            TurretManual,
            Reach,
            Spell,
            SelectOnly
        };

        avatar *you = nullptr;
        TargetMode mode = TargetMode::Fire;
        item *relevant = nullptr;
        bool defer_target_effects = false;
        bool abort_if_no_targets = false;
        int range = 0;
        int sling_moves = 0;
        const itype *ammo = nullptr;
        turret_data *turret = nullptr;
        const std::vector<vehicle_part *> *vturrets = nullptr;
        vehicle *veh = nullptr;
        spell *casting = nullptr;
        bool no_fail = false;
        bool no_mana = false;
        aim_activity_actor *activity = nullptr;
        bool sweeping = false;
        std::optional<firearm_sweep> selected_sweep;

        enum class ExitCode : int {
            Abort,
            Fire,
            Timeout,
            Reload
        };

        enum class LegalTargets : int {
            Creatures,
            Vehicles,
            Both
        };
        LegalTargets targeting_Mode = LegalTargets::Creatures;

        enum class Status : int {
            Good,
            BadTarget,
            OutOfAmmo,
            OutOfRange
        };

        target_ui();
        ~target_ui();
        target_ui( const target_ui & ) = delete;
        target_ui &operator=( const target_ui & ) = delete;

        target_handler::trajectory run();
        aim_type get_selected_aim_type() const;
        int get_sight_dispersion() const;
        double get_predicted_recoil() const;

        // Accessors used by ranged aiming/UI formatting helpers
        Status get_status() const {
            return status;
        }
        const tripoint_bub_ms &get_src() const {
            return src;
        }
        const tripoint_bub_ms &get_dst() const {
            return dst;
        }
        int get_dist( const tripoint_bub_ms &p ) const;
        const std::vector<tripoint_bub_ms> &get_targets() const {
            return targets;
        }
        const input_context &get_ctxt() const {
            return ctxt;
        }
        bool is_shifting_view() const {
            return shifting_view;
        }
        bool is_unload_RAS_weapon() const {
            return unload_RAS_weapon;
        }
        bool is_draw_turret_lines() const {
            return draw_turret_lines;
        }
        const std::vector<aim_type> &get_aim_types() const {
            return aim_types;
        }

    private:
        Status status = Status::Good;
        std::vector<tripoint_bub_ms> traj;
        tripoint_bub_ms src;
        tripoint_bub_ms dst;
        Creature *dst_critter = nullptr;
        vehicle *dst_veh = nullptr;
        std::vector<tripoint_bub_ms> targets;

        std::unique_ptr<target_ui_curses_state> curses_state;
        input_context ctxt;
        input_context burst_ctxt{ "TARGET" };
        int burst_rounds = 0;
        std::optional<tripoint_bub_ms> sweep_start;
        bool selecting_sweep_speed = false;

        int sight_dispersion = 0;
        std::vector<aim_type> aim_types;
        std::vector<aim_type>::iterator aim_mode{ aim_types.begin() };
        double predicted_recoil = 0;
        std::optional<tripoint_bub_ms> last_aim_pos;

        std::set<tripoint_bub_ms> spell_aoe;

        struct turret_with_lof {
            vehicle_part *turret;
            std::vector<tripoint_bub_ms> line;
        };
        std::vector<turret_with_lof> turrets_in_range;

        bool draw_turret_lines = false;
        bool snap_to_target = false;
        bool unload_RAS_weapon = true;
        bool shifting_view = false;

        bool compact = false;
        bool tiny = false;
        bool narrow = false;

        void init_window_and_input();
        // Implemented in src/ranged.cpp (touches catacurses::window / TERMX / TERMY).
        void init_window_layout();
        void position_ui_window( ui_adaptor &ui );

        bool handle_cursor_movement( const std::string &action, bool &skip_redraw );
        bool set_cursor_pos( const tripoint_bub_ms &new_pos );
        void on_range_ammo_changed();
        void update_target_list();
        tripoint_bub_ms choose_initial_target();
        bool try_reacquire_target( bool critter, tripoint_bub_ms &new_dst );
        void update_status();
        int dist_fn( const tripoint_bub_ms &p ) const;
        bool reach_z_in_range( const tripoint_bub_ms &p );
        void set_last_target();
        bool confirm_non_enemy_target();
        bool prompt_friendlies_in_lof();
        std::vector<weak_ptr_fast<Creature>> list_friendlies_in_lof();
        void toggle_snap_to_target();
        void cycle_targets( int direction );
        void set_view_offset( const tripoint_rel_ms &new_offset ) const;
        void update_turrets_in_range();
        void recalc_aim_turning_penalty();
        void apply_aim_turning_penalty() const;
        void update_ammo_range_from_gun_mode();

        bool action_switch_mode();
        bool action_switch_ammo();
        bool action_aim();
        bool action_drop_aim();
        bool action_aim_and_shoot( const std::string &action );
        int select_burst_rounds();
        bool select_sweep();

        // Implemented in src/ranged.cpp (touches catacurses / TILES drawing).
        void panel_sweep_selection( int text_y );
        void panel_burst_selection( int text_y );
        void draw_terrain_overlay();
        void draw_ui_window();
        std::string uitext_title() const;
        std::string uitext_fire() const;
        void draw_window_title();
        void draw_help_notice();
        void draw_controls_list( int text_y );
        void panel_cursor_info( int &text_y );
        void panel_gun_info( int &text_y );
        void panel_recoil( int &text_y );
        void panel_spell_info( int &text_y );
        void panel_target_info( int &text_y, bool fill_with_blank_if_no_target );
        void panel_turret_list( int &text_y );

        void on_target_accepted( bool harmful ) const;
};

struct control_line_entry {
    size_t order;
    std::string str;
};

struct gun_info_line {
    nc_color color;
    std::string text;
};

inline constexpr std::array<std::pair<const char *, int>, 3> burst_presets = {{
        { "AIMED_SHOT", 3 }, { "CAREFUL_SHOT", 7 }, { "PRECISE_SHOT", 11 }
    }
};

bool pl_sees( const Creature &cr );
bool pl_sees( const optional_vpart_position &ovp );
aim_type get_default_aim_type();
int action_time( const Character &p, const itype &firing );
int get_action_penalty( const map &here, const Character &guy, const item &gun );
int roll_firearm_burst_rounds( const Character &shooter, const item &gun, int estimate );
void do_aim( Character &you, const item &relevant, const Target_attributes &target,
             double min_recoil );
int sweep_move_cost( double seconds, int moves_per_second );
int time_to_attack( const Character &p, const itype &firing );
void make_gun_sound_effect( const Character &p, bool burst, item *weapon );
projectile make_gun_projectile( const item &gun, Character &guy );
void cycle_action( item &weap, const itype_id &ammo, map *here, const tripoint_bub_ms &pos );
void make_gun_flash_effect( const Character &p, const tripoint_bub_ms &target, item &gun );
std::string get_colored_bar( double val, int width, const std::string &label,
                             rating_vector::iterator begin, rating_vector::iterator end );
std::vector<aim_type_prediction> calculate_gun_aim_chances(
    const target_ui &ui, const Character &you, const input_context &ctxt,
    const item &weapon, const tripoint_bub_ms &pos, const item_location &load_loc );
std::vector<aim_type_prediction> calculate_throw_aim_chances(
    const target_ui &ui, const Character &you, const input_context &ctxt,
    const item &weapon, const tripoint_bub_ms &target_pos, bool is_blind_throw );
std::vector<control_line_entry> build_target_ui_controls_lines( const target_ui &ui );
std::vector<gun_info_line> build_target_ui_gun_info_lines( const target_ui &ui );
std::string build_target_ui_recoil_line( const target_ui &ui );
std::vector<std::string> build_target_ui_cursor_labels( const target_ui &ui );
std::vector<std::string> build_hidden_critter_info_lines( Character &you, Creature &dst_critter );

// ---------------------------------------------------------------------------
// Shared handle_action helpers
// ---------------------------------------------------------------------------
class user_turn
{
    private:
        std::chrono::time_point<std::chrono::steady_clock> user_turn_start;
    public:
        user_turn() {
            user_turn_start = std::chrono::steady_clock::now();
        }

        bool has_timeout_elapsed() {
            return moves_elapsed() > 100;
        }

        int moves_elapsed() {
            const float turn_duration = get_option<float>( "TURN_DURATION" );
            // Magic number 0.005 chosen due to option menu's 2 digit precision and
            // the option menu UI rounding <= 0.005 down to "0.00" in the display.
            // This conditional will catch values (e.g. 0.003) that the options menu
            // would round down to "0.00" in the options menu display. This prevents
            // the user from being surprised by floating point rounding near zero.
            if( turn_duration <= 0.005 ) {
                return 0;
            }
            std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            std::chrono::milliseconds elapsed_ms =
                std::chrono::duration_cast<std::chrono::milliseconds>( now - user_turn_start );
            return elapsed_ms.count() / ( 10.0 * turn_duration );
        }

        bool async_anim_timeout() {
            std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            std::chrono::milliseconds elapsed_ms =
                std::chrono::duration_cast<std::chrono::milliseconds>( now - user_turn_start );
            return elapsed_ms.count() > get_option<int>( "ANIMATION_DELAY" );
        }

        std::chrono::steady_clock::time_point last_blink_transition = std::chrono::steady_clock::now();
        bool blink_timeout() {
            std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            std::chrono::milliseconds elapsed_ms =
                std::chrono::duration_cast<std::chrono::milliseconds>( now - last_blink_transition );
            if( elapsed_ms.count() > get_option<int>( "BLINK_SPEED" ) ) {
                last_blink_transition = now;
                return true;
            }
            return false;
        }
};

int resolve_headless_choice( const std::optional<int> &chosen,
                             const std::vector<ccb::core::ui_prompt_option> &options );
bool has_vehicle_control( avatar &player_character );
bool is_host_ui_action( action_id act );
const std::map<action_id, std::string> &actions_disabled_in_shell();
const std::set<action_id> &actions_disabled_in_incorporeal();
const std::map<action_id, std::string> &actions_disabled_in_handless_temporary_shapeshift();
const std::map<action_id, std::string> &actions_disabled_mounted();
const std::vector<action_id> &actions_move_mode();

void do_deathcam_action( const action_id &act, avatar &player_character );
void register_deathcam_actions( input_context &ctxt );
void advance_sct_animations( map &here, creature_tracker &creatures, avatar &u );

#if defined(__ANDROID__)
    void handle_android_extra_buttons_action();
#endif

void action_pldrive( const tripoint_rel_ms &p );
void action_pldrive( point_rel_ms d );
void action_close( const std::optional<tripoint_bub_ms> &p = std::nullopt );
void action_set_next_option( const std::string &option );
void action_auto_features_warn();
void action_grab( const std::optional<tripoint_bub_ms> &p = std::nullopt );
void action_haul();
void action_haul_toggle();
void action_smash( const std::optional<tripoint_bub_ms> &p = std::nullopt );
void action_wait();
void action_sleep();
void action_wear();
void action_takeoff();
void action_read();
void action_fire( bool sweeping = false );
void action_open_movement_mode_menu();
void action_cast_spell( bool recast_spell = false );
void action_handle_debug_mode();
void log_unknown_command( input_context &ctxt );

// Returns std::nullopt if not handled by the MP non-private helper.
std::optional<bool> do_regular_action_client_mp_common( game &g_inst, action_id &act,
        avatar &player_character );
// Returns std::nullopt if not handled by combat/inventory helper.
std::optional<bool> do_regular_action_items_and_combat( game &g_inst, action_id &act,
        avatar &player_character, const item_location &weapon, map &here );
// Returns std::nullopt if not handled by toggles/misc helper.
std::optional<bool> do_regular_action_toggles_and_system( game &g_inst, action_id &act,
        avatar &player_character, map &here );
// Returns true if the caller (do_regular_action) should return true early due to guard invalidation.
bool run_avatar_walk_action( action_id &act, avatar &player_character, map &here,
                             int desired_move_mode_cost, const item_location &weapon,
                             bool auto_travel_mode,
                             std::vector<tripoint_bub_ms> &destination_preview );

} // namespace ccb::internal::combat_split

#endif // CATA_SRC_DOMAINS_COMBAT_COMBAT_INTERNAL_H
