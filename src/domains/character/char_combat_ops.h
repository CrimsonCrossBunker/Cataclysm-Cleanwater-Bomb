#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHAR_COMBAT_OPS_H
#define CATA_SRC_DOMAINS_CHARACTER_CHAR_COMBAT_OPS_H

// Domain service declarations for Character combat operations.

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "core/character_fwd.h"
#include "domains/combat/damage.h"
#include "domains/character/character_types.h"
#include "domains/systems/game_constants.h"
#include "domains/items/item_location.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "domains/systems/ret_val.h"
#include "sim/stats/modifier_stack.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/units.h"
#include "domains/combat/weakpoint.h"

class Creature;
class dispersion_sources;
class gun_mode;
class item;
class ma_technique;
class map;
enum scaling_stat : int;

namespace ccb::domains::character
{
int get_primary_stat_value( const Character &char_self, scaling_stat stat );
std::vector<speed_bonus_effect> get_speed_bonus_effects( const Character &char_self );
int get_enchantment_speed_bonus( const Character &char_self );
int get_arm_str( const Character &char_self );
int ranged_dex_mod( const Character &char_self );
int ranged_per_mod( const Character &char_self );
void mod_str_bonus( Character &char_self, int nstr );
void mod_dex_bonus( Character &char_self, int ndex );
void mod_per_bonus( Character &char_self, int nper );
void mod_int_bonus( Character &char_self, int nint );
void set_stat_modifier( Character &char_self, ccb::sim::StatId stat, std::string_view source_id,
                        std::string_view label, double value, int priority = 0 );
void add_stat_modifier( Character &char_self, ccb::sim::StatId stat, std::string_view source_id,
                        std::string_view label, double delta, int priority = 0 );
void clear_hardcoded_effect_stat_modifiers( Character &char_self );
int effective_dispersion( const Character &char_self, int dispersion, bool zoom = false );
double dispersion_variance( const Character &char_self );
dispersion_sources total_gun_dispersion( const Character &char_self, const item &gun, double recoil,
        int spread );
int get_character_parallax( const Character &char_self, bool zoom = false );
std::vector<aim_type> get_aim_types( const Character &char_self, const item &gun );
int point_shooting_limit( const Character &char_self, const item &gun );
double fastest_aiming_method_speed( const Character &char_self, const item &gun, double recoil,
                                    const Target_attributes &target_attributes, const parallax_cache &parallaxes );
int most_accurate_aiming_method_limit( const Character &char_self, const item &gun );
double aim_factor_from_volume( const Character &char_self, const item &gun );
double aim_factor_from_length( const Character &char_self, const item &gun );
aim_mods_cache gen_aim_mods_cache( const Character &char_self, const item &gun );
double aim_per_move( const Character &char_self, const item &gun, double recoil,
                     const Target_attributes &target_attributes, const aim_mods_cache &aim_cache );
void set_dodges_left( Character &char_self, int dodges );
void mod_dodges_left( Character &char_self, int mod );
int get_free_dodges_left( const Character &char_self );
void set_free_dodges_left( Character &char_self, int dodges );
void mod_free_dodges_left( Character &char_self, int mod );
void consume_dodge_attempts( Character &char_self );
ret_val<void> can_try_dodge( const Character &char_self, bool ignore_dodges_left = false );
float get_stamina_dodge_modifier( const Character &char_self );
void tally_organic_size( Character &char_self );
float get_cached_organic_size( const Character &char_self );
void add_miss_reason( Character &char_self, const std::string &reason, unsigned int weight );
void clear_miss_reasons( Character &char_self );
std::string get_miss_reason( Character &char_self );
int encumb( const Character &char_self, const bodypart_id &bp );
int avg_encumb_of_limb_type( const Character &char_self, bp_type part_type );
units::mass bodyweight_with_bionic( const Character &char_self );
item_location best_shield( Character &char_self );
bool handle_melee_wear( Character &char_self, item_location shield, float wear_multiplier = 1.0f );
std::optional<std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id>> evaluate_technique(
            const Character &char_self, const matec_id &tec_id, Creature const &t, const item_location &weap,
            bool crit = false, bool dodge_counter = false, bool block_counter = false,
            bool manual_activation = false );
std::vector<matec_id> active_techniques( const Character &char_self,
        bool include_unavailable = false );
std::string active_technique_cooldowns_text( const Character &char_self );
int active_technique_range( const Character &char_self, const matec_id &technique );
bool use_active_technique( Character &char_self, Creature &target, const matec_id &technique );
bool can_use_active_technique_at( const Character &char_self, const tripoint_bub_ms &position,
                                  const matec_id &technique );
bool use_active_technique( Character &char_self, const tripoint_bub_ms &position,
                           const matec_id &technique );
time_duration technique_cooldown_remaining( const Character &char_self, const matec_id &technique );
void start_technique_cooldown( Character &char_self, const matec_id &technique );
std::vector<std::pair<matec_id, time_duration>> active_technique_cooldowns(
            const Character &char_self );
bool melee_attack_abstract( Character &char_self, Creature &t, bool allow_special,
                            const matec_id &force_technique, bool allow_unarmed = true, int forced_movecost = -1,
                            const std::optional<std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id>>
                            &validated_technique = std::nullopt );
void reduce_moves_from_attack( Character &char_self, int forced_movecost, int move_cost );
bool try_break_relax_gas( Character &char_self, const std::string &msg_success,
                          const std::string &msg_failure );
bool can_reach_attack( const Character &char_self, const Creature &target );
std::vector<tripoint_bub_ms> find_reach_attack_path(
    const Character &char_self, const map &here, const tripoint_bub_ms &source,
    const tripoint_bub_ms &p, bool *out_unblocked = nullptr );
// Capture the impact before knockback, death or a map shift can change it.
// A committed blind swing or obstacle bash has a location but no victim.
struct melee_impact {
    tripoint_abs_ms position;
    std::optional<int> target_character_id;
};

std::optional<melee_impact> reach_attack( Character &char_self, const tripoint_bub_ms &p,
        int forced_movecost = -1, std::optional<bool> allow_collateral = std::nullopt );
std::string melee_special_effects( Character &char_self, Creature &t, damage_instance &d,
                                   item &weap );
void perform_special_attacks( Character &char_self, Creature &t, dealt_damage_instance &dealt_dam );
std::vector<special_attack> mutation_attacks( const Character &char_self, Creature &t );
float bonus_damage( const Character &char_self, bool random );
float get_melee_hit_base( const Character &char_self );
double crit_chance( const Character &char_self, float roll_hit, float target_dodge,
                    const item &weap );
bool scored_crit( const Character &char_self, float target_dodge, const item &weap );
int get_base_melee_stamina_cost( const Character &char_self, const item *weap = nullptr );
int get_total_melee_stamina_cost( const Character &char_self, const item *weap = nullptr );
float get_hit_weapon( const Character &char_self, const item &weap );
double evaluate_weapon( const Character &char_self, const item &maybe_weapon,
                        bool pretend_have_ammo = false );
double gun_value( const Character &char_self, const item &weap, int ammo = 10 );
double melee_value( const Character &char_self, const item &weap );
double unarmed_value( const Character &char_self );
dispersion_sources get_weapon_dispersion( const Character &char_self, const item &obj );
void roll_all_damage( const Character &char_self, bool crit, damage_instance &di, bool average,
                      const item &weap, const attack_vector_id &attack_vector, const sub_bodypart_str_id &contact,
                      const Creature *target, const bodypart_id &bp );
void set_mounted_charge_damage_multiplier( Character &char_self, const damage_type_id &damage_type,
        float multiplier );
void set_mounted_charge_stab_multiplier( Character &char_self, float multiplier );
void clear_mounted_charge_stab_multiplier( Character &char_self );
void roll_damage( const Character &char_self, const damage_type_id &dt, bool crit,
                  damage_instance &di, bool average, const item &weap, const attack_vector_id &attack_vector,
                  const sub_bodypart_str_id &contact, float crit_mod, float target_cut_armor );
double evaluate_weapon_internal( const Character &char_self, const item &maybe_weapon,
                                 bool can_use_gun, bool use_silent, int pretend_ammo = 0 );
bool can_autolearn( const Character &char_self, const matype_id &ma_id );
bool valid_aoe_technique( const Character &char_self, Creature const &t,
                          const ma_technique &technique );
bool valid_aoe_technique( const Character &char_self, Creature const &t,
                          const ma_technique &technique, std::vector<Creature *> &targets );
void did_hit( Character &char_self, Creature &target );
void passive_absorb_hit( const Character &char_self, const bodypart_id &bp, damage_unit &du );
void mut_cbm_encumb( const Character &char_self, std::map<bodypart_id, encumbrance_data> &vals );
void apply_mut_encumbrance( const Character &char_self,
                            std::map<bodypart_id, encumbrance_data> &vals );
projectile thrown_item_projectile( const Character &char_self, const item &thrown );
int thrown_item_adjusted_damage( const Character &char_self, const item &thrown );
int thrown_item_total_damage_raw( const Character &char_self, const item &thrown );
int throw_range( const Character &char_self, const item & );
int throwing_dispersion( const Character &char_self, const item &to_throw,
                         Creature *critter = nullptr, bool is_blind_throw = false );
int throw_dispersion_per_dodge( const Character &char_self, bool add_encumbrance = true );
float throw_damage_multiplier( const Character &char_self, const item &thrown );
float throw_range_multiplier( const Character &char_self, const item &thrown );
float throw_stamina_multiplier( const Character &char_self, const item &thrown );
float throw_dispersion_multiplier( const Character &char_self, const item &thrown );
float throw_speed_multiplier( const Character &char_self, const item &thrown );
float throw_weight_multiplier( const Character &char_self, const item &thrown,
                               bool for_damage = false );
bool is_fcl_railgun_throw( const Character &char_self, const item &thrown );
units::mass best_nearby_lifting_assist( const Character &char_self );
units::mass best_nearby_lifting_assist( const Character &char_self,
                                        const tripoint_bub_ms &world_pos );
units::volume get_base_volume( const Character &char_self );
units::mass max_pickup_capacity( const Character &char_self );
std::pair < bodypart_id, int > best_part_to_smash( const Character &char_self );
CharacterSmashResult smash( Character &char_self, map &here, tripoint_bub_ms &target,
                            std::optional<bool> vehicle_theft = std::nullopt );
std::pair < float, item > get_best_weapon_by_damage_type( const Character &char_self,
        damage_type_id dmg_type );
void set_activity_level( Character &char_self, float new_level );
void reset_activity_level( Character &char_self );
std::string activity_level_str( const Character &char_self );
bool handle_gun_damage( Character &char_self, item &it );
bool handle_gun_overheat( Character &char_self, item &it );
double recoil_vehicle( const Character &char_self );
double recoil_total( const Character &char_self );
int gun_engagement_moves( const Character &char_self, const item &gun, int target = 0,
                          int start = MAX_RECOIL, const Target_attributes &attributes = Target_attributes() );
int fire_gun_sweep( Character &char_self, map &here, const firearm_sweep &sweep,
                    const gun_mode &mode, int round_limit, bool protect_friendlies );
int fire_gun_impl( Character &char_self, map &here, const tripoint_bub_ms &target, int shots,
                   item &gun, item_location ammo, bool spend_attack_moves, int firing_rpm = 0,
                   bool spend_burst_moves = false, const std::vector<tripoint_bub_ms> *sweep_targets = nullptr,
                   bool protect_friendlies = false );
float activity_level( const Character &char_self );
float instantaneous_activity_level( const Character &char_self );
std::string activity_level_str( const Character &char_self, float level );
void reset_bonuses_preserving_hardcoded( Character &char_self );
std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id> pick_technique(
    const Character &char_self, Creature const &t, const item_location &weap, bool crit,
    bool dodge_counter, bool block_counter, const std::vector<matec_id> &blacklist = {} );
ret_val<void> active_technique_availability( const Character &char_self,
        const matec_id &technique );
void perform_technique( Character &char_self, const ma_technique &technique, Creature &t,
                        damage_instance &di, int &move_cost, item_location &cur_weapon );
bool can_melee( const Character &char_self );
int mabuff_armor_bonus( const Character &char_self, const damage_type_id &type );
bool has_mabuff( const Character &char_self, const mabuff_id &buff_id );
float mabuff_tohit_bonus( const Character &char_self );
float mabuff_critical_hit_chance_bonus( const Character &char_self );
float mabuff_dodge_bonus( const Character &char_self );
int mabuff_block_effectiveness_bonus( const Character &char_self );
int mabuff_block_bonus( const Character &char_self );
int mabuff_speed_bonus( const Character &char_self );
int mabuff_arpen_bonus( const Character &char_self, const damage_type_id &type );
float mabuff_damage_mult( const Character &char_self, const damage_type_id &type );
int mabuff_damage_bonus( const Character &char_self, const damage_type_id &type );
int mabuff_attack_cost_penalty( const Character &char_self );
float mabuff_attack_cost_mult( const Character &char_self );
bool has_mabuff_flag( const Character &char_self, const json_character_flag &flag );
int count_mabuff_flag( const Character &char_self, const json_character_flag &flag );
bool is_melee_bash_damage_cap_bonus( const Character &char_self );
int get_dodges_left( const Character &char_self );
} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_CHAR_COMBAT_OPS_H
