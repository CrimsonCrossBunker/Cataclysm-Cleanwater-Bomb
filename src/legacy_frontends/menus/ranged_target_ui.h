#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_RANGED_TARGET_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_RANGED_TARGET_UI_H

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/memory_fast.h"
#include "domains/combat/ranged.h"

class Character;
class Creature;
class aim_activity_actor;
class item;
class item_location;
class ui_adaptor;
class spell;
class turret_data;
class vehicle;
struct aim_type;
struct firearm_sweep;
struct itype;
struct vehicle_part;

namespace ccb::internal::combat_split
{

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

        Character *you = nullptr;
        TargetMode mode = TargetMode::Fire;
        item *relevant = nullptr;
        bool defer_target_effects = false;
        bool abort_if_no_targets = false;
        int range = 0;
        std::optional<tripoint_abs_ms> origin;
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
        tripoint_bub_ms preview_initial_target( map &here );
        aim_type get_selected_aim_type() const;
        int get_sight_dispersion() const;
        double get_predicted_recoil() const;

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
        void init_window_layout();
        void position_ui_window( ui_adaptor &ui );
        std::shared_ptr<void> create_ui_session();

        bool handle_cursor_movement( const std::string &action, bool &skip_redraw );
        bool set_cursor_pos( const tripoint_bub_ms &new_pos );
        bool compute_target_z_and_trajectory(
            const tripoint_bub_ms &new_pos, tripoint_bub_ms &valid_pos,
            std::vector<tripoint_bub_ms> &new_traj );
        void update_cursor_facing_and_cache();
        void update_spell_aoe_for_cursor();
        void set_initial_source( map &here );
        bool prepare_run_initial_aim(
            std::string &action, bool &attack_was_confirmed );
        bool handle_fire_or_aim_action(
            const std::string &action, const Character &player_character,
            bool attack_was_confirmed, int requested_burst,
            ExitCode &loop_exit_code, std::string &timed_out_action );
        ExitCode run_target_event_loop(
            std::string &action, bool &attack_was_confirmed,
            std::string &timed_out_action, int &requested_burst );
        void finalize_run_exit(
            ExitCode loop_exit_code, const std::string &timed_out_action,
            int requested_burst );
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

} // namespace ccb::internal::combat_split

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_RANGED_TARGET_UI_H
