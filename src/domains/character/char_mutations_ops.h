#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHAR_MUTATIONS_OPS_H
#define CATA_SRC_DOMAINS_CHARACTER_CHAR_MUTATIONS_OPS_H

// Domain service declarations for Character mutation operations.

#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "core/character_fwd.h"
#include "domains/character/character_types.h"

class item;
struct mutation_variant;
struct trait_and_var;

namespace ccb::domains::character
{
void recalculate_size( Character &char_self );
void update_cached_mutations( Character &char_self );
int get_instability_per_category( const Character &char_self, const mutation_category_id &categ );
bool has_conflicting_trait( const Character &char_self, const trait_id &flag );
std::unordered_set<trait_id> get_conflicting_traits( const Character &char_self,
        const trait_id &flag );
bool has_lower_trait( const Character &char_self, const trait_id &flag );
std::unordered_set<trait_id> get_lower_traits( const Character &char_self, const trait_id &flag );
bool has_replacement_trait( const Character &char_self, const trait_id &flag );
std::unordered_set<trait_id> get_replacement_traits( const Character &char_self,
        const trait_id &flag );
bool has_addition_trait( const Character &char_self, const trait_id &flag );
std::unordered_set<trait_id> get_addition_traits( const Character &char_self,
        const trait_id &flag );
bool has_same_type_trait( const Character &char_self, const trait_id &flag );
std::unordered_set<trait_id> get_same_type_traits( const Character &char_self,
        const trait_id &flag );
bool handle_bio_mut_conflict( Character &char_self, const bionic_id &bio, const trait_id &mut );
std::string get_category_dream( const Character &char_self, const mutation_category_id &cat,
                                int strength );
bool has_trait_variant( const Character &char_self, const trait_and_var & );
bool has_trait_flag( const Character &char_self, const json_character_flag &b );
int count_trait_flag( const Character &char_self, const json_character_flag &b );
trait_id trait_by_invlet( const Character &char_self, int ch );
std::vector<trait_id> get_in_category( const Character &char_self,
                                       const mutation_category_id &categ, mut_count_type count_type );
void set_mutations( Character &char_self, const std::vector<trait_id> &traits );
void set_mutation_unsafe( Character &char_self, const trait_id &,
                          const mutation_variant * = nullptr );
void do_mutation_updates( Character &char_self );
void switch_mutations( Character &char_self, const trait_id &switched, const trait_id &target,
                       bool start_powered, bool safe = false );
void mutation_reflex_trigger( Character &char_self, const trait_id &mut );
void activate_cached_mutation( Character &char_self, const trait_id &mut );
bool has_min_manipulators( const Character &char_self );
bool has_two_arms_lifting( const Character &char_self );
std::set<matec_id> get_limb_techs( const Character &char_self );
bool enough_working_legs( const Character &char_self );
void mutation_effect( Character &char_self, const trait_id &mut, bool worn_destroyed_override );
void mutation_loss_effect( Character &char_self, const trait_id &mut );
void set_cost_timer( Character &char_self, const trait_id &mut, time_duration set );
void mod_cost_timer( Character &char_self, const trait_id &mut, time_duration mod );
bool mutation_ok( const Character &char_self, const trait_id &mutation, bool allow_good,
                  bool allow_bad, bool allow_neutral, const vitamin_id &mut_vit );
bool mutation_ok( const Character &char_self, const trait_id &mutation, bool allow_good,
                  bool allow_bad, bool allow_neutral );
bool roll_bad_mutation( const Character &char_self, const mutation_category_id &categ );
bool mutation_selector( Character &char_self, const std::vector<trait_id> &prospective_traits,
                        const mutation_category_id &cat, const bool &use_vitamins );
void remove_mutation( Character &char_self, const trait_id &mut, bool silent = false );
bool has_child_flag( const Character &char_self, const trait_id &flag );
void remove_child_flag( Character &char_self, const trait_id &flag );
void try_crossing_threshold( Character &char_self, const mutation_category_id &mutation_category );
void cross_threshold( Character &char_self, const mutation_category_id &mutation_category );
bool can_cross_threshold( Character &char_self, const mutation_category_id &mutation_category );
int mutation_height( const Character &char_self, const trait_id &mut );
void calc_mutation_levels( Character &char_self );
void drench_mut_calc( Character &char_self );
bool is_category_allowed( const Character &char_self,
                          const std::vector<mutation_category_id> &category );
bool is_category_allowed( const Character &char_self, const mutation_category_id &category );
bool can_use_heal_item( const Character &char_self, const item &med );
bool can_install_cbm_on_bp( const Character &char_self, const std::vector<bodypart_id> &bps );
void give_all_mutations( Character &char_self, const mutation_category_trait &category,
                         bool include_postthresh = false );
void unset_all_mutations( Character &char_self );
mutation_category_id get_threshold_category( const Character &char_self );
void on_mutation_gain( Character &char_self, const trait_id &mid );
void on_mutation_loss( Character &char_self, const trait_id &mid );
bool has_opposite_trait( const Character &char_self, const trait_id &flag );
std::unordered_set < trait_id > get_opposite_traits( const Character &char_self,
        const trait_id &flag );
void customize_appearance( Character &char_self, customize_appearance_choice choice );
void update_type_of_scent( Character &char_self, bool init = false );
void update_type_of_scent( Character &char_self, const trait_id &mut, bool gain = true );
void set_type_of_scent( Character &char_self, const scenttype_id &id );
scenttype_id get_type_of_scent( const Character &char_self );
void restore_scent( Character &char_self );
std::string visible_mutations( const Character &char_self, int visibility_cap );
bool has_permanent_trait( const Character &char_self, const trait_id &b );
void set_mut_variant( Character &char_self, const trait_id &mut, const mutation_variant *variant );
bool can_power_mutation( const Character &char_self, const trait_id &mut );
int get_working_arm_count( const Character &char_self );
int get_working_leg_count( const Character &char_self );
time_duration get_cost_timer( const Character &char_self, const trait_id &mut_id );
int get_total_in_category( const Character &char_self, const mutation_category_id &categ,
                           mut_count_type count_type );
int get_total_in_category_char_has( const Character &char_self, const mutation_category_id &categ,
                                    mut_count_type count_type );
void mutate_category( Character &char_self, const mutation_category_id &mut_cat, bool use_vitamins,
                      bool true_random = false );
void mutate_category( Character &char_self, const mutation_category_id &mut_cat );
std::vector<trait_and_var> get_mutations_variants( const Character &char_self,
        bool include_hidden = true, bool ignore_enchantment = false );
int get_mutation_visibility_cap( const Character &char_self, const Character *observed );
} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_CHAR_MUTATIONS_OPS_H
