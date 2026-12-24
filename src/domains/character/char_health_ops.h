#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHAR_HEALTH_OPS_H
#define CATA_SRC_DOMAINS_CHARACTER_CHAR_HEALTH_OPS_H

// Domain service declarations for Character health, metabolism, and needs operations.

#include <map>
#include <string>
#include <utility>

#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "core/character_fwd.h"
#include "domains/combat/damage.h"
#include "domains/character/character_types.h"
#include "domains/items/item_location.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/weighted_list.h"

class Creature;
class effect;
class item;
class map;
struct encumbrance_data;
struct islot_comestible;
enum class creature_size : int;

namespace ccb::domains::character
{
int get_sensitive( const Character &char_self );
int get_sensitive_mod( const Character &char_self );
int get_sensitive_mod_total( const Character &char_self );
double sensitive_pain_multiplier( const Character &char_self );
void mod_sensitive( Character &char_self, int mod );
void mod_sensitive_mod( Character &char_self, int nsensitive_mod );
void set_sensitive( Character &char_self, int nsensitive );
void set_sensitive_mod( Character &char_self, int nsensitive_mod );
void mod_stored_calories( Character &char_self, int ncal, bool ignore_weariness = false );
void set_stored_calories( Character &char_self, int cal );
int get_standard_stamina_cost( const Character &char_self, const item *thrown_item = nullptr );
int get_fat_to_hp( const Character &char_self );
void regen( Character &char_self, int rate_multiplier );
stat_mod get_weight_penalty( const Character &char_self );
stat_mod get_pain_penalty( const Character &char_self );
stat_mod read_pain_penalty( const Character &char_self );
int get_lift_str( const Character &char_self );
bool needs_food( const Character &char_self );
void update_needs( Character &char_self, int rate_multiplier );
void update_sensitive( Character &char_self );
void update_sensitive_per_effects( Character &char_self );
needs_rates calc_needs_rates( const Character &char_self );
void calc_sleep_recovery_rate( const Character &char_self, needs_rates &rates );
void check_needs_extremes( Character &char_self );
void get_sick( Character &char_self, bool is_flu = false );
bool is_hibernating( const Character &char_self );
int focus_equilibrium_sleepiness_cap( const Character &char_self, int equilibrium );
int calc_focus_equilibrium( const Character &char_self, bool ignore_pain = false );
int calc_focus_change( const Character &char_self );
void update_mental_focus( Character &char_self );
std::map<bodypart_id, int> get_wind_resistance( const Character &char_self );
void expose_to_disease( Character &char_self, const diseasetype_id &dis_type );
void recalc_hp( Character &char_self );
bool is_within_wound_limit_for_bp( const Character &char_self, bodypart_id bp,
                                   wound_type_id wound_id );
void apply_random_wound( Character &char_self, bodypart_id bp, const damage_instance &d );
int reduce_healing_effect( Character &char_self, const efftype_id &eff_id, int remove_med,
                           const bodypart_id &hurt );
void cough( Character &char_self, bool harmful = false, int loudness = 4 );
bool has_unfulfilled_pyromania( const Character &char_self );
void fulfill_pyromania( Character &char_self, int bonus = 15, int max_bonus = 15,
                        const time_duration &duration = 8_hours, const time_duration &decay_start = 6_hours );
void fulfill_pyromania_msg( Character &char_self, const std::string &message, int bonus = 15,
                            int max_bonus = 15, const time_duration &duration = 8_hours,
                            const time_duration &decay_start = 6_hours );
void fulfill_pyromania_msg_std( Character &char_self, const std::string &target_name = "",
                                int bonus = 15, int max_bonus = 15, const time_duration &duration = 8_hours,
                                const time_duration &decay_start = 6_hours );
bool fulfill_pyromania_sees( Character &char_self, const map &here, const Creature &target,
                             int bonus = 15, int max_bonus = 15, const time_duration &duration = 8_hours,
                             const time_duration &decay_start = 6_hours );
bool fulfill_pyromania_sees( Character &char_self, const map &here, const tripoint_bub_ms &target,
                             const std::string &target_str = "", bool std_msg = true, int bonus = 15, int max_bonus = 15,
                             const time_duration &duration = 8_hours, const time_duration &decay_start = 6_hours );
bool schizo_symptoms( const Character &char_self, int chance = 1 );
bool is_mute( const Character &char_self );
int hitall( Character &char_self, int dam, int vary, Creature *source );
void calc_discomfort( Character &char_self );
void apply_murder_penalties( Character &char_self, Creature *victim );
weighted_int_list<mutation_category_id> get_vitamin_weighted_categories(
    const Character &char_self );
trinary consume( Character &char_self, item_location loc, bool force = false,
                 bool ownership_confirmed = false );
trinary consume( Character &char_self, item &target, bool force = false,
                 bool ownership_confirmed = false );
bool immune_to( const Character &char_self, const bodypart_id &bp, damage_unit dam );
int get_lift_assist( const Character &char_self );
float rest_quality( const Character &char_self );
float healing_rate( const Character &char_self, float at_rest_quality );
void environmental_revert_effect( Character &char_self );
bool can_recover_oxygen( const Character &char_self );
bool has_addiction( const Character &char_self, const addiction_id &type );
int addiction_level( const Character &char_self, const addiction_id &type );
float metabolic_rate_base( const Character &char_self );
float metabolic_rate( const Character &char_self );
int get_max_healthy( const Character &char_self );
bool has_calorie_deficit( const Character &char_self );
int get_bmr( const Character &char_self );
units::mass bodyweight( const Character &char_self );
units::mass bodyweight_lean( const Character &char_self );
units::mass bodyweight_fat( const Character &char_self );
float fat_ratio( const Character &char_self );
void burn_move_stamina( Character &char_self, int moves );
void update_stamina( Character &char_self, int turns );
int get_cardiofit( const Character &char_self );
int get_cardio_acc( const Character &char_self );
void set_cardio_acc( Character &char_self, int ncardio_acc );
void reset_cardio_acc( Character &char_self );
int get_cardio_acc_base( const Character &char_self );
float adjust_for_focus( const Character &char_self, float amount );
void react_to_felt_pain( Character &char_self, int intensity );
void spores( Character &char_self );
void blossoms( Character &char_self );
void rooted_message( const Character &char_self );
void rooted( Character &char_self );
units::temperature temp_corrected_by_climate_control( const Character &char_self,
        units::temperature temperature, int heat_strength, int chill_strength );
void update_vitamins( Character &char_self, const vitamin_id &vit );
void vitamins_mod( Character &char_self, const std::map < vitamin_id, int > & );
void clear_vitamins( Character &char_self );
int nutrition_for( const Character &char_self, const item &comest );
ret_val < edible_rating > can_eat( const Character &char_self, const item &food );
ret_val < edible_rating > will_eat( const Character &char_self, const item &food,
                                    bool interactive = false );
void modify_stimulation( Character &char_self, const islot_comestible &comest );
void modify_sensitive( Character &char_self, const islot_comestible &comest );
void modify_sleepiness( Character &char_self, const islot_comestible &comest );
void modify_addiction( Character &char_self, const islot_comestible &comest );
void modify_health( Character &char_self, const islot_comestible &comest );
double compute_effective_food_volume_ratio( const Character &char_self, const item &food );
std::pair < units::volume, units::volume > masticated_volume( const Character &char_self,
        const item &food );
int compute_calories_per_effective_volume( const Character &char_self, const item &food,
        const nutrients *nutrient = nullptr );
bool consume_effects( Character &char_self, item &food );
bool can_consume_as_is( const Character &char_self, const item &it );
bool can_estimate_rot( const Character &char_self );
item &get_consumable_from( const Character &char_self, item &it );
std::pair < nutrients, nutrients > compute_nutrient_range( const Character &char_self, const item &,
        const recipe_id &, std::map < recipe_id, std::pair < nutrients, nutrients>> &rec_cache,
        const cata::flat_set < flag_id > &extra_flags = {} );
std::pair < nutrients, nutrients > compute_nutrient_range( const Character &char_self,
        const itype_id &, std::map < recipe_id, std::pair < nutrients, nutrients>> &rec_cache,
        const cata::flat_set < flag_id > &extra_flags = {} );
morale_type allergy_type( const Character &char_self, const item &food );
nutrients compute_effective_nutrients( const Character &char_self, const item & );
void modify_morale( Character &char_self, item &food, int nutr = 0 );
std::pair < int, int > fun_for( const Character &char_self, const item &comest,
                                bool ignore_already_ate = false );
bool suffer( Character &char_self );
bool irradiate( Character &char_self, float rads, bool bypass = false );
void mend( Character &char_self, int rate_multiplier );
float get_leak_level( const Character &char_self );
void calculate_leak_level( Character &char_self );
void invalidate_leak_level_cache( Character &char_self );
void drench( Character &char_self, int saturation, const body_part_set &flags,
             bool ignore_waterproof );
void apply_wetness_morale( Character &char_self, units::temperature temperature );
int heartrate_bpm( const Character &char_self );
bool can_hear( const Character &char_self, const tripoint_bub_ms &source, int volume );
int get_lowest_hp( const Character &char_self );
int get_highest_hp( const Character &char_self );
time_duration get_consume_time( const Character &char_self, const item &it );
std::pair < int, int > weariness_transition_progress( const Character &char_self );
int weariness_level( const Character &char_self );
int weariness_transition_level( const Character &char_self );
int weary_threshold( const Character &char_self );
int weariness( const Character &char_self );
float exertion_adjusted_move_multiplier( const Character &char_self, float level = -1.0f );
float maximum_exertion_level( const Character &char_self );
std::string debug_weary_info( const Character &char_self );
void add_pain_msg( const Character &char_self, int val, const bodypart_id &bp );
double vomit_mod( Character &char_self );
void hardcoded_effects( Character &char_self, effect &it, bodypart_id bp );
time_duration estimate_effect_dur( const Character &char_self, const skill_id &relevant_skill,
                                   const efftype_id &effect, const time_duration &error_magnitude, const time_duration &minimum_error,
                                   int threshold, const Creature &target );
int vitamin_RDA( const Character &char_self, const vitamin_id &vitamin, int amount );
std::map < bodypart_id, float > bodypart_exposure( Character &char_self );
int get_daily_health( const Character &char_self );
int get_health_tally( const Character &char_self );
void mod_livestyle( Character &char_self, int nhealthy );
void mod_health_tally( Character &char_self, int mod );
void set_lifestyle( Character &char_self, int nhealthy );
void set_daily_health( Character &char_self, int nhealthy_mod );
int kcal_speed_penalty( const Character &char_self );
time_duration get_daily_sleep( const Character &char_self );
void mod_daily_sleep( Character &char_self, time_duration mod );
void reset_daily_sleep( Character &char_self );
time_duration get_continuous_sleep( const Character &char_self );
void mod_continuous_sleep( Character &char_self, time_duration mod );
void reset_continuous_sleep( Character &char_self );
void mod_sleep_deprivation( Character &char_self, int nsleep_deprivation );
int thirst_speed_penalty( int thirst );
void apply_wound( Character &char_self, bodypart_id bp, wound_type_id wd );
std::pair<int, int> climate_control_strength( const Character &char_self );
void calc_all_parts_hp( Character &char_self, float hp_mod = 0.0, float hp_adjust = 0.0,
                        int str_max = 0, int dex_max = 0, int per_max = 0, int int_max = 0,
                        int healthy_mod = 0, int fat_to_max_hp = 0 );
void conduct_blood_analysis( Character &char_self );
float healing_rate_medicine( const Character &char_self, float at_rest_quality,
                             const bodypart_id &bp );
int get_oxygen_max( const Character &char_self );
void add_addiction( Character &char_self, const addiction_id &type, int strength );
void rem_addiction( Character &char_self, const addiction_id &type );
float get_bmi( const Character &char_self );
float get_bmi_lean( const Character &char_self );
int base_age( const Character &char_self );
void mod_base_age( Character &char_self, int mod );
int base_height( const Character &char_self );
void set_base_height( Character &char_self, int height );
int min_height();
int min_height( creature_size size_category );
int default_height();
int default_height( creature_size size_category );
int get_daily_vitamin( const Character &char_self, const vitamin_id &vit, bool actual = true );
void vitamin_set( Character &char_self, const vitamin_id &vit, int qty );
time_duration vitamin_rate( const Character &char_self, const vitamin_id &vit );
std::map<vitamin_id, int> effect_vitamin_mod( const Character &char_self,
        const std::map<vitamin_id, int> &vits );
void reset_daily_vitamin( Character &char_self, const vitamin_id &vit );
void calc_bmi_encumb( const Character &char_self, std::map<bodypart_id, encumbrance_data> &vals );
float hearing_ability( const Character &char_self );
void recalc_speed_bonus( Character &char_self );
int activity_level_index( const Character &char_self );
} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_CHAR_HEALTH_OPS_H
