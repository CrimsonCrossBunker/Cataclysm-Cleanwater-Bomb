#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHAR_PROGRESSION_SOCIAL_OPS_H
#define CATA_SRC_DOMAINS_CHARACTER_CHAR_PROGRESSION_SOCIAL_OPS_H

// Domain service declarations for Character skills, missions, NPC, and state operations.

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "core/character_fwd.h"
#include "domains/character/character_types.h"
#include "domains/items/item_location.h"
#include "domains/combat/kill_statistics.h"
#include "domains/character/proficiency.h"
#include "sim/stats/modifier_stack.h"
#include "domains/character/skill.h"
#include "domains/systems/type_id.h"

class Creature;
class JsonObject;
class JsonOut;
class effect;
class item;
class map;
class mission;
class monster;
class profession;
class spell;
class vehicle;
struct color_grading_mask;
struct itype;
struct mutation_branch;
struct trap;
enum class hint_rating;

namespace ccb::domains::character
{
void setID( Character &char_self, character_id i, bool force = false );
const kill_statistics &get_kill_statistics( const Character &char_self );
kill_statistics &get_kill_statistics( Character &char_self );
void randomize_hobbies( Character &char_self );
void add_random_hobby( Character &char_self, std::vector<profession_id> &choices );
bool grab_matches( const Character &char_self, const map &here );
bool validate_grab( Character &char_self, map &here );
int grabbed_vehicle_part( const Character &char_self, const map &here );
void rebind_grab( Character &char_self, map &here, const tripoint_bub_ms &target );
void invalidate_grabbed_furniture( Character &char_self, const tripoint_abs_ms &position );
uint64_t grab_generation( const Character &char_self );
int count_threshold_substitute_traits( const Character &char_self );
const ccb::sim::ModifierStack &get_stat_modifiers( const Character &char_self );
std::string disp_profession( const Character &char_self );
void add_profession_items( Character &char_self, bool identify_books = true );
float get_modifier( const Character &char_self, const character_modifier_id &mod,
                    const skill_id &skill = skill_id::NULL_ID() );
bool has_gun_for_ammo( const Character &char_self, const ammotype &at );
bool has_magazine_for_ammo( const Character &char_self, const ammotype &at );
int  swim_speed( const Character &char_self );
std::pair<int, int> gunmod_installation_odds( const Character &char_self, const item_location &gun,
        const item &mod );
void wait_effects( Character &char_self, bool attacking = false );
bool try_remove_grab( Character &char_self, bool attacking = false );
void try_remove_downed( Character &char_self );
void try_remove_bear_trap( Character &char_self );
void try_remove_lightsnare( Character &char_self );
void try_remove_heavysnare( Character &char_self );
void try_remove_crushed( Character &char_self );
void try_remove_webs( Character &char_self );
void try_remove_impeding_effect( Character &char_self );
bool can_escape_trap( const Character &char_self, int difficulty, bool manip );
void handle_skill_warning( Character &char_self, const skill_id &id, bool force_warning = false );
float generic_weakpoint_skill( const Character &char_self, skill_id skill_1, skill_id skill_2,
                               limb_score_id limb_score_1, limb_score_id limb_score_2 );
float melee_weakpoint_skill( const Character &char_self, const item &weapon );
float ranged_weakpoint_skill( const Character &char_self, const item &weapon );
float throw_weakpoint_skill( const Character &char_self );
trait_id random_good_trait( Character &char_self );
trait_id random_bad_trait( Character &char_self );
trait_id get_random_trait( Character &char_self,
                           const std::function<bool( const mutation_branch & )> &func );
void randomize_cosmetic_trait( Character &char_self, const std::string &mutation_type );
void starting_inv_damage_worn( Character &char_self, int days );
bool empathizes_with_species( const Character &char_self, const species_id &species );
bool empathizes_with_monster( const Character &char_self, const mtype_id &monster );
float manipulator_score( const Character &char_self,
                         const std::map<bodypart_str_id, bodypart> &body, bp_type type, int override_encumb,
                         int override_wounds );
int calc_spell_training_cost( const Character &char_self, bool knows, int difficulty, int level );
void do_skill_rust( Character &char_self );
void record_mental_metric_guilt_kill( Character &char_self );
void record_mental_metric_human_dissection( Character &char_self );
void record_mental_metric_cannibalism( Character &char_self );
int insensitivity_score( const Character &char_self );
void maybe_gain_insensitivity( Character &char_self );
bool gunmod_remove( Character &char_self, item &gun, item &mod );
bool gunmod_remove( Character &char_self, item_location gun_loc, item &mod );
void gunmod_add( Character &char_self, item &gun, item &mod,
                 const std::optional<itype_id> &tool = std::nullopt );
void mend_item( Character &char_self, item_location &&obj, bool interactive = true );
void calc_morale_focus_breakdown( Character &char_self, int &out_equilibrium,
                                  int &out_pain_penalty, int &out_sleepiness_penalty );
bool disp_medical( Character &char_self );
bool pick_wound_fix( Character &char_self, const bodypart_id &bp_id );
bool is_worn_module( const Character &char_self, const item &thing );
std::vector < item_location > get_ammo( const Character &char_self, const ammotype &at );
std::vector < item_location > find_ammo( const Character &char_self, const item &obj,
        bool empty = true, int radius = 1, bool now = true );
std::vector < item_location > find_reloadables( Character &char_self );
int ammo_count_for( const Character &char_self, const item_location &gun );
bool can_reload( const Character &char_self, const item &it, const item *ammo = nullptr );
hint_rating rate_action_reload( const Character &char_self, const item &it );
hint_rating rate_action_unload( const Character &char_self, const item &it );
hint_rating rate_action_insert( const Character &char_self, const item_location &loc );
int item_reload_cost( const Character &char_self, const item &it, const item &ammo, int qty );
book_mastery get_book_mastery( const Character &char_self, const item &book );
void clear_identified( Character &char_self );
bool fun_to_read( const Character &char_self, const item &book );
int book_fun_for( const Character &char_self, const item &book, const Character &p );
void zero_all_skills( Character &char_self );
void set_all_skills( Character &char_self, int lvl );
float get_knowledge_plus_progress( const Character &char_self, const skill_id &ident );
float get_average_skill_level( const Character &char_self, const skill_id &ident );
float get_greater_skill_or_knowledge_level( const Character &char_self, const skill_id &ident );
SkillLevelMap get_all_skills( const Character &char_self );
void mod_skill_level( Character &char_self, const skill_id &ident, int delta );
void mod_knowledge_level( Character &char_self, const skill_id &ident, int delta );
int read_speed( const Character &char_self );
int lie_skill( const Character &char_self );
int persuade_skill( const Character &char_self );
void set_skills_from_hobbies( Character &char_self, bool no_override = false );
void set_bionics_from_hobbies( Character &char_self );
std::vector < display_proficiency > display_proficiencies( const Character &char_self );
std::vector < proficiency_id > known_proficiencies( const Character &char_self );
int get_proficiency_bonus( const Character &char_self, const std::string &category,
                           proficiency_bonus_type prof_bonus );
void add_default_background( Character &char_self );
void set_proficiencies_from_hobbies( Character &char_self );
void set_recipes_from_hobbies( Character &char_self );
void set_proficiency_practice( Character &char_self, const proficiency_id &id,
                               const time_duration &amount );
time_point get_time_died( const Character &char_self );
void set_time_died( Character &char_self, const time_point &time );
std::vector < spell > spells_known_of_class( const Character &char_self,
        const trait_id &spell_class );
bool add_faction_warning( const Character &char_self, const faction_id &id );
int current_warnings_fac( Character &char_self, const faction_id &id );
bool beyond_final_warning( Character &char_self, const faction_id &id );
const Character *get_book_reader( const Character &char_self, const item &book,
                                  std::vector < std::string > &reasons );
read_condition_result check_read_condition( const Character &char_self, const item &book );
social_modifiers get_mutation_bionic_social_mods( const Character &char_self );
void empty_skills( Character &char_self );
void pick_name( Character &char_self, bool bUseDefault = false );
std::vector < trait_id > get_base_traits( const Character &char_self );
std::vector < trait_id > get_functioning_mutations( const Character &char_self,
        bool include_hidden = true, bool ignore_enchantment = false,
        const std::function < bool( const mutation_branch & ) > &filter = nullptr );
const std::bitset < NUM_VISION_MODES > &get_vision_modes( const Character &char_self );
void clear_mutations( Character &char_self );
void toggle_trait_deps( Character &char_self, const trait_id &tr, const std::string &variant = "" );
void add_traits( Character &char_self );
bool can_lift( const Character &char_self, item &obj );
bool can_lift( const Character &char_self, vehicle &veh, map &here );
void load_grab_state( Character &char_self, const JsonObject &data );
void store_grab_state( const Character &char_self, JsonOut &out );
void reset_all_missions( Character &char_self );
void on_mission_assignment( Character &char_self, mission &new_mission );
void on_mission_finished( Character &char_self, mission &cur_mission );
bool has_mission_id( Character &char_self, const mission_type_id &miss_id );
void transfer_missions_to( Character &char_self, Character &successor );
void update_active_mission( Character &char_self );
void load_mission_state( Character &char_self, const JsonObject &data );
void store_mission_state( const Character &char_self, JsonOut &out );
void store_player_state( const Character &char_self, JsonOut &out );
void store_needs_state( const Character &char_self, JsonOut &json );
void load_needs_state( Character &char_self, const JsonObject &data );
void store_practice_state( const Character &char_self, JsonOut &json,
                           bool include_recipes = false );
void load_practice_state( Character &char_self, const JsonObject &data );
void randomize_blood( Character &char_self );
void randomize_heartrate( Character &char_self );
void randomize_cosmetics( Character &char_self );
int get_focus_pool( const Character &char_self );
void set_focus_pool( Character &char_self, int amount );
void set_focus( Character &char_self, int amount );
void queue_effect( Character &char_self, const std::string &name, const time_duration &delay,
                   const time_duration &duration );
int count_queued_effects( const Character &char_self, const std::string &effect );
void init_new_character( Character &char_self );
void init_existing_character( Character &char_self );
void notify_conditions_changed( Character &char_self );
void process_turn_tasks( Character &char_self );
void clear_turn_tasks( Character &char_self );
bool knows_creature_type( const Character &char_self, const Creature *c );
bool knows_creature_type( const Character &char_self, const mtype_id &c );
void set_knows_creature_type( Character &char_self, const Creature *c );
void set_knows_creature_type( Character &char_self, const mtype_id &c );
const std::set < mtype_id > &get_known_monsters( const Character &char_self );
bool use_charges_if_avail( Character &char_self, const itype_id &it, int quantity );
void initialize_stomach_contents( Character &char_self );
void reset_chargen_attributes( Character &char_self );
void set_base_age( Character &char_self, int age );
std::string age_string( const Character &char_self );
std::string age_string( const Character &char_self, time_point when );
void mod_base_height( Character &char_self, int mod );
std::string height_string( const Character &char_self );
void randomize_height( Character &char_self );
bool crush_frozen_liquid( Character &char_self, item_location loc );
std::vector < Creature * > get_hostile_creatures( const Character &char_self, int range );
std::vector < Creature * > get_visible_creatures( const Character &char_self, int range );
std::vector < Creature * > get_targetable_creatures( const Character &char_self, int range,
        bool melee );
std::vector < vehicle * > get_visible_vehicles( const Character &char_self, int range );
bool get_check_encumbrance( const Character &char_self );
void set_check_encumbrance( Character &char_self, bool new_check );
void update_morale( Character &char_self );
void apply_persistent_morale( Character &char_self );
void hoarder_morale_penalty( Character &char_self );
bool has_morale_to_read( const Character &char_self );
std::vector < std::string > short_description_parts( const Character &char_self );
std::string short_description( const Character &char_self );
bool knows_trap( const Character &char_self, const tripoint_bub_ms &pos );
void add_known_trap( Character &char_self, const tripoint_bub_ms &pos, const trap &t );
bool has_intrinsic_quality( const Character &char_self, const quality_id &qual, int level = 1,
                            int qty = 1 );
bool has_unreserved_quality( const Character &char_self, const quality_id &qual, int level = 1,
                             int qty = 1 );
std::pair < int, int > kcal_range( const Character &char_self, const itype_id &id,
                                   const std::function < bool( const item & ) > &filter, Character &player_character );
int base_bmr( const Character &char_self );
bool is_visible_in_range( const Character &char_self, const Creature &critter, int range );
void set_fac_id( Character &char_self, const std::string &my_fac_id );
const profession *get_profession( const Character &char_self );
std::set<const profession *> get_hobbies( const Character &char_self );
std::vector<skill_id> skills_offered_to( const Character &char_self, const Character *you );
std::vector<proficiency_id> proficiencies_offered_to( const Character &char_self,
        const Character *guy );
std::vector<matype_id> styles_offered_to( const Character &char_self, const Character *you );
std::vector<spell_id> spells_offered_to( const Character &char_self, const Character *you );
/** Notify a net change after a batch of silent gender updates. */
void notify_gender_change( Character &char_self, bool previous_gender );
std::vector<std::pair<std::string, std::string>> get_overlay_ids( const Character &char_self,
        std::vector<std::optional<color_grading_mask>> *masks = nullptr );
std::vector<std::pair<std::string, std::string>> get_overlay_ids_when_override_look(
            const Character &char_self );
int intimidation( const Character &char_self );
time_duration get_proficiency_practiced_time( const Character &char_self,
        const proficiency_id &prof );
bool has_prof_prereqs( const Character &char_self, const proficiency_id &prof );
void lose_proficiency( Character &char_self, const proficiency_id &prof,
                       bool ignore_requirements = false );
time_duration proficiency_training_needed( const Character &char_self,
        const proficiency_id &prof );
void set_proficiency_practiced_time( Character &char_self, const proficiency_id &prof,
                                     int turns );
std::vector<proficiency_id> learning_proficiencies( const Character &char_self );
time_duration time_to_read( const Character &char_self, const item &book, const Character &reader,
                            const Character *learner = nullptr );
std::vector<mission *> get_completed_missions( const Character &char_self );
std::vector<mission *> get_failed_missions( const Character &char_self );
mission *get_active_mission( const Character &char_self );
void remove_active_mission( Character &char_self, mission &cur_mission );
std::vector<matype_id> known_styles( const Character &char_self, bool teachable_only );
void rem_morale( Character &char_self, const morale_type &type, const itype *item_type = nullptr );
void check_and_recover_morale( Character &char_self );
void swap_character( Character &char_self, Character &other );
} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_CHAR_PROGRESSION_SOCIAL_OPS_H
