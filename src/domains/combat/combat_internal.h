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
#include "memory_fast.h"
#include "options.h"
#include "ranged.h"
#include "type_id.h"
#include "game.h"
#include "sim/world/world_runtime.h"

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
// Shared ranged helpers
// ---------------------------------------------------------------------------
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

// ---------------------------------------------------------------------------
// Shared handle_action helpers
// ---------------------------------------------------------------------------
class user_turn
{
    private:
        std::chrono::time_point<std::chrono::steady_clock> user_turn_start;
        const ccb::sim::WorldRuntime *world_ = nullptr;
    public:
        user_turn(); // STEP3-LEGACY-WRAPPER (LF-ONLY)
        explicit user_turn( const ccb::sim::WorldRuntime *world )
            : user_turn_start( std::chrono::steady_clock::now() ), world_( world ) {
        }

        bool has_timeout_elapsed() {
            return moves_elapsed() > 100;
        }

        int moves_elapsed() {
            const float turn_duration = options_manager::get_option<float>(
                                            world_ != nullptr ? world_->options() : nullptr, "TURN_DURATION" );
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
            return elapsed_ms.count() > options_manager::get_option<int>(
                       world_ != nullptr ? world_->options() : nullptr, "ANIMATION_DELAY" );
        }

        std::chrono::steady_clock::time_point last_blink_transition = std::chrono::steady_clock::now();
        bool blink_timeout() {
            std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            std::chrono::milliseconds elapsed_ms =
                std::chrono::duration_cast<std::chrono::milliseconds>( now - last_blink_transition );
            if( elapsed_ms.count() > options_manager::get_option<int>(
                    world_ != nullptr ? world_->options() : nullptr, "BLINK_SPEED" ) ) {
                last_blink_transition = now;
                return true;
            }
            return false;
        }
};

bool has_vehicle_control( avatar &player_character );
bool is_host_ui_action( action_id act );
const std::map<action_id, std::string> &actions_disabled_in_shell();
const std::set<action_id> &actions_disabled_in_incorporeal();
const std::map<action_id, std::string> &actions_disabled_in_handless_temporary_shapeshift();
const std::map<action_id, std::string> &actions_disabled_mounted();
const std::vector<action_id> &actions_move_mode();

void do_deathcam_action( const action_id &act, avatar &player_character );
void advance_sct_animations( map &here, creature_tracker &creatures, avatar &u );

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

// Returns std::nullopt if not handled by the MP non-private helper.
std::optional<bool> do_regular_action_client_mp_common( game &g_inst, action_id &act,
        avatar &player_character );
// Returns std::nullopt if not handled by combat/inventory helper.
std::optional<bool> do_regular_action_items_and_combat( game &g_inst, action_id &act,
        avatar &player_character, item_location weapon, map &here );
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
