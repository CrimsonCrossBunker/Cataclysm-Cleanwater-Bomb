#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHAR_MOVEMENT_OPS_H
#define CATA_SRC_DOMAINS_CHARACTER_CHAR_MOVEMENT_OPS_H

// Domain service declarations for Character movement, map, and mount operations.

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "core/character_fwd.h"
#include "domains/character/character_types.h"
#include "activities/player_activity.h"
#include "domains/character/sleep.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/units.h"

class Creature;
class map;
class monster;
struct w_point;
enum class steed_type : int;

namespace ccb::domains::character
{
void stagger( Character &char_self );
bool overmap_los( const Character &char_self, const tripoint_abs_omt &omt, int sight_points );
int  overmap_sight_range( const Character &char_self, float light_level );
int overmap_modified_sight_range( const Character &char_self, float light_level );
int  clairvoyance( const Character &char_self );
bool sight_impaired( const Character &char_self );
void action_taken( Character &char_self );
void set_underwater( Character &char_self, bool );
void update_stomach( Character &char_self, const time_point &from, const time_point &to );
bool update_bodytemp( Character &char_self, bool sample_heat_exposure = false );
void update_frostbite( Character &char_self, const bodypart_id &bp, int FBwindPower,
                       const std::map<bodypart_id, int> &warmth_per_bp );
void temp_equalizer( Character &char_self, const bodypart_id &bp1, const bodypart_id &bp2 );
int visibility( const Character &char_self, bool check_color = false, int stillness = 0 );
float active_light( const Character &char_self );
bool sees_with_specials( const Character &char_self, const Creature &critter );
// Broken legs require a wielded walking aid to support an upright stance.
bool has_leg_support( const Character &char_self );
bool movement_mode_is( const Character &char_self, const move_mode_id &mode );
bool is_walking( const Character &char_self );
int footstep_sound( const Character &char_self );
int clatter_sound( const Character &char_self );
void make_footstep_noise( const Character &char_self );
void make_clatter_sound( const Character &char_self );
void set_player_movement_mode( Character &char_self, const move_mode_id &mode );
void reset_move_mode( Character &char_self );
void activate_crouch_mode( Character &char_self );
bool is_waiting_to_change_mode_mode( const Character &char_self );
void set_desired_movement_mode( Character &char_self, const move_mode_id &mode );
void update_body_wetness( Character &char_self, const w_point &weather );
void recalc_sight_limits( Character &char_self );
float get_vision_threshold( const Character &char_self, float light_level );
bool practice_combat( Character &char_self, const skill_id &id, int amount, double training_level );
void mount_creature( Character &char_self, monster &z );
bool try_mount_creature( Character &char_self, monster &z );
bool cant_do_mounted( const Character &char_self, bool msg = true );
double mount_speed( const Character &char_self );
bool check_mount_will_move( Character &char_self, const tripoint_bub_ms &dest_loc );
double mount_move_refusal_chance( const Character &char_self, const monster &critter );
double mount_spook_chance( const Character &char_self, const monster &critter );
bool check_mount_is_spooked( Character &char_self );
void check_mounted_balance( Character &char_self, int damage );
void dismount( Character &char_self );
void forced_dismount( Character &char_self );
bool can_run( const Character &char_self );
bodypart_id body_window( const Character &char_self, const std::string &menu_header, bool show_all,
                         bool precise, int normal_bonus, int head_bonus, int torso_bonus, int bleed, float bite,
                         float infect, float bandage_power, float disinfectant_power );
bool can_glide( const Character &char_self );
bool can_fly( Character &char_self );
bool has_nv_goggles( Character &char_self );
int climbing_cost( const Character &char_self, const tripoint_bub_ms &from,
                   const tripoint_bub_ms &to );
void pause( Character &char_self );
void assign_stashed_activity( Character &char_self );
bool check_outbounds_activity( Character &char_self, const player_activity &act,
                               bool check_only = false );
void process_activity( Character &char_self );
bool has_sub_bodypart( const Character &char_self, const sub_bodypart_id &sbp );
void cancel_stashed_activity( Character &char_self );
player_activity get_stashed_activity( const Character &char_self );
void set_stashed_activity( Character &char_self, const player_activity &act,
                           const player_activity &act_back = player_activity() );
bool has_stashed_activity( const Character &char_self );
float get_heartrate_index( const Character &char_self );
void set_heartrate_effect_mod( Character &char_self, int  mod );
void modify_heartrate_effect_mod( Character &char_self, int mod );
int get_heartrate_effect_mod( const Character &char_self );
void update_heartrate_index( Character &char_self );
float get_bloodvol_index( const Character &char_self );
void update_bloodvol_index( Character &char_self );
float get_circulation_resistance( const Character &char_self );
void set_bp_effect_mod( Character &char_self, int mod );
void modify_bp_effect_mod( Character &char_self, int mod );
int get_bp_effect_mod( const Character &char_self );
void update_circulation_resistance( Character &char_self );
float get_respiration_rate( const Character &char_self );
void set_respiration_effect_mod( Character &char_self, int mod );
int get_respiration_effect_mod( const Character &char_self );
void modify_respiration_effect_mod( Character &char_self, int mod );
void update_respiration_rate( Character &char_self );
void update_circulation( Character &char_self );
tripoint_bub_ms adjacent_tile( const Character &char_self );
int get_shout_volume( const Character &char_self );
void shout( Character &char_self, std::string msg = "", bool order = false );
void signal_nemesis( Character &char_self );
std::vector < run_cost_effect > run_cost_effects( const Character &char_self, float &movecost,
        const std::optional<tripoint_bub_ms> &destination = std::nullopt );
int run_cost( const Character &char_self, int base_cost, bool diag = false,
              const std::optional<tripoint_bub_ms> &destination = std::nullopt );
player_activity get_destination_activity( const Character &char_self );
const player_activity &peek_destination_activity( const Character &char_self );
void set_destination_activity( Character &char_self,
                               const player_activity &new_destination_activity );
void clear_destination_activity( Character &char_self );
std::map < bodypart_id, int > bonus_item_warmth( const Character &char_self );
bool can_use_floor_warmth( const Character &char_self );
units::temperature_delta floor_bedding_warmth( map &here, const tripoint_bub_ms &pos );
units::temperature_delta floor_item_warmth( map &here, const tripoint_bub_ms &pos );
units::temperature_delta floor_warmth( const Character &char_self, const tripoint_bub_ms &pos );
units::temperature_delta bodytemp_modifier_traits( const Character &char_self, bool overheated );
void shift_destination( Character &char_self, const point_rel_ms &shift );
void set_destination( Character &char_self, const std::vector < tripoint_bub_ms > &route,
                      const player_activity &new_destination_activity = player_activity() );
void clear_destination( Character &char_self );
uint64_t destination_generation( const Character &char_self );
void abort_automove( Character &char_self );
bool has_distant_destination( const Character &char_self );
void start_destination_activity( Character &char_self );
std::vector < tripoint_bub_ms > &get_auto_move_route( Character &char_self );
action_id get_next_auto_move_direction( Character &char_self );
bool defer_move( Character &char_self, const tripoint_bub_ms &next );
bool can_sleep( Character &char_self );
const comfort_data &get_comfort_data_for( const Character &char_self, const tripoint_bub_ms &p );
const comfort_data::response &get_comfort_at( Character &char_self, const tripoint_bub_ms &p );
int unimpaired_range( const Character &char_self );
bool is_invisible( const Character &char_self );
bool can_switch_to( const Character &char_self, const move_mode_id &mode );
int move_mode_switch_cost( const Character &char_self, const move_mode_id &old_mode,
                           const move_mode_id &new_mode );
steed_type get_steed_type( const Character &char_self );
move_mode_id get_desired_move_mode( const Character &char_self );
bool is_quiet( const Character &char_self );
bool is_stealthy( const Character &char_self );
void resume_backlog_activity( Character &char_self );
bool is_driving( const Character &char_self );
bool has_destination_activity( const Character &char_self );
} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_CHAR_MOVEMENT_OPS_H
