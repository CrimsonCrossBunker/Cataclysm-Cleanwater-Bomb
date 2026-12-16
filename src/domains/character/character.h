#pragma once
#ifndef CATA_SRC_CHARACTER_H
#define CATA_SRC_CHARACTER_H
#include "domains/crafting/crafting_enums.h"
#include "domains/items/item_components.h"
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activities/activity_tracker.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/systems/compatibility.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/character/character_components.h"
#include "domains/character/character_types.h"
#include "domains/systems/enums.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/game_constants.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/combat/kill_statistics.h"
#include "domains/systems/memory_fast.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/combat/ranged.h"
#include "domains/systems/ret_val.h"
#include "domains/character/sleep.h"
#include "domains/character/stomach.h"
#include "domains/character/subbodypart.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/items/visitable.h"
#include "domains/combat/weakpoint.h"
#include "domains/systems/weighted_list.h"
class JsonObject;
class JsonOut;
class SkillLevel;
class activity_actor;
class effect;
class faction;
class gun_mode;
class ma_technique;
class map;
class mission;
struct color_grading_mask;
struct item_activation_choices;
struct monster_visible_info;
namespace debug_menu
{
class mission_debug;
} // namespace debug_menu
namespace Pickup
{
struct pick_info;
} // namespace Pickup
class profession;
class recipe;
class recipe_subset;
class spell;
struct character_ui;
struct faction_price_rule;
enum class recipe_filter_flags : int;
enum class steed_type : int;
enum npc_attitude : int;
struct bionic;
struct bionic_activation_choices;
struct construction;
struct dealt_projectile_attack;
struct item_comp;
struct itype;
struct mutation_branch;
struct mutation_variant;
struct pathfinding_settings;
struct trait_and_var;
struct trap;
template <typename E> struct enum_traits;
class Character : public Creature, public visitable
{
        friend struct character_ui;
        friend class debug_menu::mission_debug;
        friend class player_control_registry;
    public:
        using trait_data = ccb::domains::character::CharacterTraitData;
        using cached_moncam = ccb::domains::character::CharacterCachedMoncam;
        using moncam_cache_t = ccb::domains::character::CharacterMoncamCache;
        using trap_map = ccb::domains::character::CharacterTrapMap;
        using crafting_cache_type = ccb::domains::character::CharacterCraftingCache;
        using inv_search_cache = ccb::domains::character::CharacterInvSearchCache;
        using has_mission_item_filter = ccb::domains::character::CharacterHasMissionItemFilter;
        using item_tweaks = ccb::domains::character::CharacterItemTweaks;
        using pocket_with_constraints = ccb::domains::character::CharacterPocketWithConstraints;
        using smash_result = ccb::domains::character::CharacterSmashResult;
        using craft_roll_data = ccb::domains::character::CharacterCraftRollData;

        const ccb::domains::character::CharacterIdentity &identity() const {
            return identity_;
        }
        ccb::domains::character::CharacterIdentity &identity() {
            return identity_;
        }
        const ccb::domains::character::CharacterBody &body_state() const {
            return body_state_;
        }
        ccb::domains::character::CharacterBody &body_state() {
            return body_state_;
        }
        const ccb::domains::character::CharacterMetabolism &metabolism() const {
            return metabolism_;
        }
        ccb::domains::character::CharacterMetabolism &metabolism() {
            return metabolism_;
        }
        const ccb::domains::character::CharacterInventoryAndWorn &inventory_state() const {
            return inventory_;
        }
        ccb::domains::character::CharacterInventoryAndWorn &inventory_state() {
            return inventory_;
        }
        const ccb::domains::character::CharacterProgression &progression() const {
            return progression_;
        }
        ccb::domains::character::CharacterProgression &progression() {
            return progression_;
        }
        const ccb::domains::character::CharacterMind &mind() const {
            return mind_;
        }
        ccb::domains::character::CharacterMind &mind() {
            return mind_;
        }
        Character() ;
        Character( Character && ) noexcept( map_is_noexcept );
        Character( const Character & ) = delete;
        Character &operator=( const Character & ) = delete;
        Character &operator=( Character && ) noexcept( list_is_noexcept );
        ~Character() override;
        void initialize( bool learn_recipes = true );
        Character *as_character() override {
            return this;
        }
        const Character *as_character() const override {
            return this;
        }
        bool is_npc() const override {
            return false;
        }
        std::string_view script_actor_kind() const override;
        std::optional<int> character_stable_id() const override;
        bool has_multi_part_anatomy() const override {
            return true;
        }
        void bind_monster_as_ally( monster &victim ) const override;
        void hurt_all_parts( int dam, Creature *source ) override;
        void claim_vehicle_ownership( vehicle &veh ) const override;
        void process_in_field( map &here ) override;
        void emit_ranged_attack_event( const Character &attacker, const itype_id &weapon_id,
                                       const itype_id &ammo_id, bool is_thrown ) const override;
        units::volume get_volume() const override;
        void populate_render_view( creature_render_view &view, FacingDirection facing ) const override;
        bool wields_gun_item() const override;
        float limb_block_score( const bodypart_id &bp ) const override;
        std::optional<bool> monster_ignores_this_attacker( const monster &mon ) const override;
        double ranged_stance_factor() const override;
        void on_triggered_trap( const trap &tr, const tripoint_bub_ms &pos ) override;
        int sum_character_part_hp() const override;
        bool is_hard_to_hit_character() const override;
        double modify_weakpoint_coverage( double base ) const override;
        float weakpoint_attack_skill( const weakpoint_attack &atk ) const override;
        float character_family_modifier( const weakpoint_families &fams ) const override;
        bool is_swap_character_priority() const override {
            return true;
        }
        virtual void revert_after_activity() {}
        virtual bool simulates_stamina_and_cardio() const {
            return true;
        }
        virtual bool respects_npc_needs_option() const {
            return false;
        }
        virtual bool tracks_activity_output_items() const {
            return false;
        }
        virtual bool uses_zone_npc_rules() const {
            return false;
        }
        virtual bool rejects_marloss_food() const {
            return false;
        }
        virtual bool allows_ai_molotov_fire_source() const {
            return false;
        }
        virtual bool uses_npc_chargen_tables() const {
            return false;
        }
        virtual void finalize_random_npc_setup() {}
        virtual bool counts_as_npc_for_missions() const {
            return false;
        }
        virtual bool uses_npc_activity_catchup() const {
            return false;
        }
        virtual bool allows_unwitnessed_vehicle_theft() const {
            return false;
        }
        virtual bool triggers_grab_theft_prompt() const;
        virtual bool allows_local_disassembly_prep() const;
        virtual bool can_manage_basecamp() const;
        void witness_thievery( item * ) override {}
        bool matches_gun_targeting_mask( bool players, bool, bool ) const override;
        void report_multi_projectile_hit( int count, const std::string &proj_name,
                                          const std::string &dam_desc ) const override;
        void on_gate_hit_message( const std::string &door_name ) const override;
        void on_grab_throw_pocket_spill( const monster &z ) override;
        virtual void on_sleep_activity_reset() {}
        virtual void complain_if_autonomous( const std::string &, const time_duration &,
                                             const std::string &, bool = false ) {}
        virtual void on_camp_mutiny() {}
        virtual void say_line( const std::string & ) const {}
        virtual void clear_npc_activity_id() {}
        virtual bool is_player_ally_character() const {
            return true;
        }
        virtual const faction_price_rule *find_trade_price_rules( const item &,
                const Character * = nullptr ) const {
            return nullptr;
        }
        virtual bool is_npc_dead_state() const;
        virtual std::string get_zeus_faction_id() const {
            return std::string();
        }
        virtual bool has_npc_class_title() const {
            return false;
        }
        virtual bool can_provide_npc_trade_services() const {
            return false;
        }
        virtual std::string_view trade_party_kind() const {
            return "character";
        }
        double eye_level_stance_multiplier( const map &here ) const override;
        bool bypasses_ground_traps() const override;
        void notify_spotted_trap( const tripoint_bub_ms &trap_pos, const trap &tr ) override;
        bool is_controlling_vehicle( const map &here, const vehicle &target ) const override;
        bool is_boarded_in_vehicle() const override;
        bool has_dimensional_anchor() const override;
        void apply_weather_turn( map &here, const weather_type_id &w ) override;
        void emit_spell_cast_event( const spell &sp ) const override;
        bool avoids_electric_melee_shock() const override;
        bool apply_blast_character_if_applicable( Creature *source, const tripoint_abs_ms &pt,
                float force ) override;
        bool check_open_door_schizo_hallucination() const override;
        bool allow_vehicle_door_open_theft( vehicle &veh ) const override;
        bool is_blocking_other_player_stairs( const Character &who ) const override;
        virtual uint64_t platform_identity_gen() const {
            return 0;
        }
        virtual bool is_in_safe_space() const {
            return true;
        }
        virtual bool is_mp_player_proxy() const {
            return false;
        }
        virtual bool is_harvest_self_care_goal() const {
            return false;
        }
        virtual void configure_script_death_flags( std::optional<bool>, std::optional<bool> ) {}
        virtual void deserialize( const JsonObject &jsobj );
        virtual void serialize( JsonOut &jsout ) const;
        using Creature::mod_speed_bonus;
        using Creature::add_msg_if_player;
        using Creature::add_msg_player_or_npc;
        using Creature::add_msg_player_or_say;
        using Creature::has_flag;
        static const std::vector<material_id> fleshy;
        character_id getID() const;
        field_type_id bloodType() const override;
        field_type_id gibType() const override;
        bool is_warm() const override;
        bool in_species( const species_id &spec ) const override;
        virtual void grab( object_type type, const tripoint_rel_ms &point = tripoint_rel_ms::zero );
        object_type get_grab_type() const;
        int get_str() const;
        int get_dex() const;
        int get_per() const;
        int get_int() const;
        int get_str_base() const;
        int get_dex_base() const;
        int get_per_base() const;
        int get_int_base() const;
        int get_str_bonus() const;
        int get_dex_bonus() const;
        int get_per_bonus() const;
        int get_int_bonus() const;
        int get_speed() const override;
        int get_eff_per() const override;
        void set_str_bonus( int nstr );
        void set_dex_bonus( int ndex );
        void set_per_bonus( int nper );
        void set_int_bonus( int nint );
        void set_str_base( int nstr );
        void set_dex_base( int ndex );
        void set_per_base( int nper );
        void set_int_base( int nint );
        void mod_speed_bonus( int nspeed, const std::string &desc );
        int get_lifestyle() const;
        int get_daily_health() const;
        int get_health_tally() const;
        void mod_livestyle( int nhealthy );
        void mod_daily_health( int nhealthy_mod, int cap );
        void mod_health_tally( int mod );
        void set_lifestyle( int nhealthy );
        void set_daily_health( int nhealthy_mod );
        int get_stored_kcal() const;
        int get_healthy_kcal() const;
        float get_kcal_percent() const;
        int kcal_speed_penalty() const;
        int get_hunger() const;
        int get_starvation() const;
        virtual int get_thirst() const;
        virtual int get_instant_thirst() const;
        time_duration get_daily_sleep() const;
        void mod_daily_sleep( time_duration mod );
        void reset_daily_sleep();
        time_duration get_continuous_sleep() const;
        void mod_continuous_sleep( time_duration mod );
        void reset_continuous_sleep();
        int get_sleepiness() const;
        int get_sleep_deprivation() const;
        void mod_stored_kcal( int nkcal, bool ignore_weariness = false );
        void mod_hunger( int nhunger );
        void mod_thirst( int nthirst );
        void mod_sleepiness( int nsleepiness );
        void mod_sleep_deprivation( int nsleep_deprivation );
        void set_stored_kcal( int kcal );
        void set_hunger( int nhunger );
        void set_thirst( int nthirst );
        void set_sleepiness( int nsleepiness );
        void set_sleepiness( sleepiness_levels nsleepiness );
        void set_sleep_deprivation( int nsleep_deprivation );
        void gravity_check() override;
        void gravity_check( map *here ) override;
        void mod_stat( const std::string &stat, float modifier ) override;
        creature_size get_size() const override;
        std::string disp_name( bool possessive = false, bool capitalize_first = false ) const override;
        virtual std::string name_and_maybe_activity() const;
        std::string skin_name() const override;
        void add_msg_if_player( const std::string &msg ) const override;
        void add_msg_if_player( const game_message_params &params, const std::string &msg ) const override;
        void add_msg_player_or_npc( const std::string &player_msg,
                                    const std::string &npc_str ) const override;
        void add_msg_player_or_npc( const game_message_params &params, const std::string &player_msg,
                                    const std::string &npc_msg ) const override;
        void add_msg_player_or_say( const std::string &player_msg,
                                    const std::string &npc_speech ) const override;
        void add_msg_player_or_say( const game_message_params &params, const std::string &player_msg,
                                    const std::string &npc_speech ) const override;
        virtual faction *get_faction() const;
        faction_id get_faction_id() const;
        void set_fac_id( const std::string &my_fac_id );
        virtual bool is_ally( const Character &p ) const;
        virtual bool is_obeying( const Character &p ) const;
        const profession *get_profession() const;
        std::set<const profession *> get_hobbies() const;
        int get_dodges_left() const;
        void mod_free_dodges( int added );
        void on_dodge( Creature *source, float difficulty, float training_level = 0.0f ) override;
        void on_try_dodge() override;
        float get_dodge_base() const override;
        float dodge_roll() const override;
        float get_dodge() const override;
        int get_spell_resist() const override;
        bool uncanny_dodge() override;
        bool check_avoid_friendly_fire() const override;
        float get_hit_base() const override;
        int sight_range( float light_level ) const override;
        int unimpaired_range() const;
        bool has_alarm_clock() const;
        bool has_watch() const;
        bool is_on_ground() const override;
        float get_melee() const override;
        ret_val<void> can_takeoff( const item &it, const std::list<item> *res = nullptr );
        void recalc_speed_bonus();
        bool is_hallucination() const override;
        bool is_electrical() const override;
        bool is_fae() const override;
        bool is_nether() const override;
        bool has_mind() const override;
        static int thirst_speed_penalty( int thirst );
        bool takeoff( item_location loc, std::list<item> *res = nullptr );
        bool takeoff( int pos );
        bool has_native_player_control() const;
        bool is_controlled_in( const player_control_registry &controls ) const override;
        ccb::sim::ActorCapabilities capabilities() const override;
        std::unique_ptr<talker> make_talker() override;
        std::unique_ptr<const_talker> make_const_talker() const override;
        void translocate( const std::set<tripoint_bub_ms> &targets ) override;
        mfaction_id get_monster_faction() const override;
        nc_color basic_symbol_color() const override;
        virtual std::string display_name( bool possessive = false, bool capitalize_first = false ) const;
        virtual void advance_daily_calories();
        virtual int get_daily_ingested_kcal( bool yesterday ) const;
        virtual int get_daily_spent_kcal( bool yesterday ) const;
        virtual int get_daily_calories( unsigned days_ago, const std::string &type ) const;
        virtual bool has_calorie_diary() const;
        virtual void invalidate_mood_face_cache() const;
        virtual void mark_aim_cache_dirty();
        virtual bool cant_see( const tripoint_bub_ms &p ) const;
        virtual void record_seen_snippet( const snippet_id &snippet );
        virtual bool is_map_memory_valid() const;
        virtual bool has_memory_at( const tripoint_abs_ms &p ) const;
        virtual bool is_tile_memorized( const tripoint_abs_ms &p ) const;
        virtual void register_follower( const character_id &id );
        virtual monster_visible_info *get_mon_visible_ptr();
        virtual const monster_visible_info *get_mon_visible_ptr() const;
        virtual ccb::domains::character::zone_sort_viewport_t *zone_sort_viewport_ptr();
        virtual const ccb::domains::character::zone_sort_viewport_t *zone_sort_viewport_ptr() const;
        virtual const std::string &get_preferred_aiming_mode() const;
        virtual void set_preferred_aiming_mode( const std::string &mode );
        virtual void reset_for_chargen();
        virtual void update_health();
        void update_body();
        void update_body( const time_point &from, const time_point &to );
        void apply_wound( bodypart_id bp, wound_type_id wd );
        void update_wounds( time_duration time_passed );
        void reset_bonuses() override;
        void reset_stats() override;
        void reset() override;
        units::mass get_weight() const override;
        std::pair<int, int> climate_control_strength() const;
        bool is_blind() const;
        bool is_invisible() const;
        bool move_effects( bool attacking ) override;
        move_mode_id current_movement_mode() const;
        bool is_running() const;
        bool is_crouching() const;
        bool is_prone() const;
        bool can_switch_to( const move_mode_id &mode ) const;
        int move_mode_switch_cost( const move_mode_id &old_mode, const move_mode_id &new_mode ) const;
        steed_type get_steed_type() const;
        virtual void set_movement_mode( const move_mode_id &mode );
        move_mode_id get_desired_move_mode() const;
        bool process_turn() override;
        bool is_quiet() const;
        bool block_hit( Creature *source, bodypart_id &bp_hit, damage_instance &dam ) override;
        std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id> pick_technique( Creature const &t,
                const item_location &weap, bool crit, bool dodge_counter, bool block_counter,
                const std::vector<matec_id> &blacklist = {} ) const;
        ret_val<void> active_technique_availability( const matec_id &technique ) const;
        void perform_technique( const ma_technique &technique, Creature &t, damage_instance &di,
                                int &move_cost, item_location &cur_weapon );
        bool melee_attack( Creature &t, bool allow_special, const matec_id &force_technique,
                           bool allow_unarmed = true, int forced_movecost = -1,
                           const std::optional<std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id>>
                           &validated_technique = std::nullopt );
        bool melee_attack( Creature &t, bool allow_special );
        float hit_roll() const override;
        int attack_speed( const item &weap ) const;
        bool can_attack_high() const override;
        bool is_dead_state() const override;
        void set_part_hp_cur( const bodypart_id &id, int set ) override;
        void mod_part_hp_cur( const bodypart_id &id, int set ) override;
        void calc_all_parts_hp( float hp_mod = 0.0, float hp_adjust = 0.0, int str_max = 0, int dex_max = 0,
                                int per_max = 0, int int_max = 0, int healthy_mod = 0, int fat_to_max_hp = 0 );
        bool is_stealthy() const;
        bool can_melee() const;
        float stability_roll() const override;
        bool practice( const skill_id &id, int amount, int cap = 99, bool suppress_warning = false,
                       bool allow_multilevel = false );
        ret_val<void> can_wield( const item &it ) const;
        void on_hit( map *here, Creature *source, bodypart_id bp_hit, float difficulty = INT_MIN,
                     dealt_projectile_attack const *proj = nullptr ) override;
        void apply_damage( Creature *source, bodypart_id hurt, int dam, bool bypass_med = false ) override;
        dealt_damage_instance deal_damage( Creature *source, bodypart_id bp, const damage_instance &d,
                                           const weakpoint_attack &attack = weakpoint_attack(), const weakpoint &wp = weakpoint() ) override;
        const weakpoint *absorb_hit( const weakpoint_attack &attack, const bodypart_id &bp,
                                     damage_instance &dam, const weakpoint &wp = weakpoint() ) override;
        const weakpoint *absorb_hit( const weakpoint_attack &attack, const bodypart_id &bp,
                                     damage_instance &dam, const weakpoint &wp, bool damage_armor );
        void absorb_hit( const sub_bodypart_id &sbp, damage_instance &dam, bool damage_armor = true );
        int mabuff_armor_bonus( const damage_type_id &type ) const;
        bool purifiable( const trait_id &flag ) const;
        bool has_trait( const trait_id &b ) const override;
        bool has_permanent_trait( const trait_id &b ) const;
        bool has_base_trait( const trait_id &b ) const;
        bool has_flag( const json_character_flag &flag ) const override;
        void toggle_trait( const trait_id &, const std::string & = "" );
        void set_mutation( const trait_id &, const mutation_variant * = nullptr );
        void set_mut_variant( const trait_id &, const mutation_variant * );
        void unset_mutation( const trait_id & );
        bool can_power_mutation( const trait_id &mut ) const;
        void activate_mutation( const trait_id &mut );
        void deactivate_mutation( const trait_id &mut );
        bool can_mount( const monster &critter ) const;
        bool is_mounted() const;
        bool is_deaf() const;
        float get_limb_score( const limb_score_id &score, const bp_type &bp = bp_type::num_types,
                              int override_encumb = -1, int override_wounds = -1 ) const;
        int get_working_arm_count() const;
        int get_working_leg_count() const;
        bool is_limb_broken( const bodypart_id &limb ) const override;
        void hurtall( int dam, Creature *source, bool disturb = true );
        void on_hurt( Creature *source, bool disturb = true );
        void heal_bp( bodypart_id bp, int dam ) override;
        void heal( const bodypart_id &healed, int dam );
        void healall( int dam );
        std::vector<skill_id> skills_offered_to( const Character *you ) const;
        std::vector<proficiency_id> proficiencies_offered_to( const Character *guy ) const;
        std::vector<matype_id> styles_offered_to( const Character *you ) const;
        std::vector<spell_id> spells_offered_to( const Character *you ) const;
        bool made_of( const material_id &m ) const override;
        bool made_of_any( const std::set<material_id> &ms ) const override;
        void calc_encumbrance();
        void calc_encumbrance( const item &new_item );
        void recalculate_bodyparts();
        void recalculate_enchantment_cache( bool update_body = true );
        bool has_mabuff( const mabuff_id &buff_id ) const;
        bool has_grab_break_tec() const override;
        float mabuff_tohit_bonus() const;
        float mabuff_critical_hit_chance_bonus() const;
        float mabuff_dodge_bonus() const;
        int mabuff_block_effectiveness_bonus() const;
        int mabuff_block_bonus() const;
        int mabuff_speed_bonus() const;
        int mabuff_arpen_bonus( const damage_type_id &type ) const;
        float mabuff_damage_mult( const damage_type_id &type ) const;
        int mabuff_damage_bonus( const damage_type_id &type ) const;
        int mabuff_attack_cost_penalty() const;
        float mabuff_attack_cost_mult() const;
        bool has_mabuff_flag( const json_character_flag &flag ) const;
        int count_mabuff_flag( const json_character_flag &flag ) const;
        bool has_active_mutation( const trait_id &b ) const;
        time_duration get_cost_timer( const trait_id &mut_id ) const;
        void mutate( const int &true_random_chance, bool use_vitamins );
        void mutate( );
        int get_total_in_category( const mutation_category_id &categ, mut_count_type count_type ) const;
        int get_total_in_category_char_has( const mutation_category_id &categ,
                                            mut_count_type count_type ) const;
        void mutate_category( const mutation_category_id &mut_cat, bool use_vitamins,
                              bool true_random = false );
        void mutate_category( const mutation_category_id &mut_cat );
        bool mutate_towards( std::vector<trait_id> muts, const mutation_category_id &mut_cat,
                             int num_tries = INT_MAX, bool use_vitamins = true, bool removed_base_trait = false );
        bool mutate_towards( const trait_id &mut, const mutation_category_id &mut_cat,
                             const mutation_variant *chosen_var = nullptr, bool use_vitamins = true,
                             bool removed_base_trait = false );
        bool mutate_towards( const trait_id &mut, const mutation_variant *chosen_var = nullptr );
        bool activate_bionic( bionic &bio, bool eff_only = false, bool *close_bionics_ui = nullptr,
                              const bionic_activation_choices *choices = nullptr );
        bool has_bionic( const bionic_id &b ) const;
        bionic_uid get_weapon_bionic_uid() const;
        void process_bionic( bionic &bio );
        ret_val<void> can_deactivate_bionic( bionic &bio, bool eff_only = false ) const;
        bool deactivate_bionic( bionic &bio, bool eff_only = false );
        int num_bionics() const;
        std::optional<bionic *> find_bionic_by_type( const bionic_id &b ) const;
        std::optional<bionic *> find_bionic_by_uid( bionic_uid bio_uid ) const;
        void remove_bionic( const bionic &bio );
        bionic_uid add_bionic( const bionic_id &b, bionic_uid parent_uid = 0, bool suppress_debug = false,
                               const std::optional<item> &source_item = std::nullopt );
        bool install_bionics( const itype &type, Character &installer, bool autodoc = false,
                              int skill_level = -1, const std::optional<item> &source_item = std::nullopt );
        void perform_install( const bionic_id &bid, bionic_uid upbio_uid, int difficulty, int success,
                              int pl_skill, const std::string &installer_name, const std::vector<trait_id> &trait_to_rem,
                              const tripoint_bub_ms &patient_pos, const std::optional<item> &source_item = std::nullopt );
        void use( int inventory_position );
        void use( item_location loc, int pre_obtain_moves = -1, std::string const &method = {} );
        std::optional<std::list<item>::iterator> wear( int pos, bool interactive = true );
        std::optional<std::list<item>::iterator> wear( item_location item_wear, bool interactive = true,
                std::optional<bool> theft_consent = std::nullopt, int quantity = 0 );
        void store( item &container, item &put, bool penalties = true,
                    int base_cost = INVENTORY_HANDLING_PENALTY, pocket_type pk_type = pocket_type::CONTAINER,
                    bool check_best_pkt = false );
        void store( item_pocket *pocket, item &put, bool penalties = true,
                    int base_cost = INVENTORY_HANDLING_PENALTY );
        bool list_ammo( const item_location &base, std::vector<item::reload_option> &ammo_list,
                        bool empty = true, bool per_well_targets = false ) const;
        virtual item::reload_option select_ammo( const item_location &base, bool prompt = false,
                bool empty = true );
        units::energy get_power_level() const;
        units::energy get_max_power_level() const;
        void set_power_level( const units::energy &npower );
        bool has_max_power() const;
        void disp_info( bool customize_character = false );
        void conduct_blood_analysis();
        static int worn_position_to_index( int position );
        bool is_worn( const item &thing ) const;
        virtual bool invoke_item( item *, const tripoint_bub_ms &pt, int pre_obtain_moves = -1 );
        virtual bool invoke_item( item *, const std::string &, const tripoint_bub_ms &pt,
                                  int pre_obtain_moves = -1 );
        bool invoke_item( item *, const std::string &, const tripoint_bub_ms &, int pre_obtain_moves,
                          const item_activation_choices *choices );
        virtual bool invoke_item( item * );
        virtual bool invoke_item( item *, const std::string & );
        virtual bool dispose_item( item_location &&obj, const std::string &prompt = std::string() );
        std::optional < std::list < item>::iterator > wear_item( const item &to_wear,
                bool interactive = true, bool do_calc_encumbrance = true, bool do_sort_items = true,
                bool quiet = false );
        int amount_worn( const itype_id &id ) const;
        bool has_software( const itype_id &software_id, int min_charges = 0,
                           const itype_id &device_id = itype_id::NULL_ID() ) const;
        std::vector < item_location > all_items_loc();
        item_location used_weapon() const;
        item_location used_weapon();
        item_location i_add( item it, bool should_stack = true, const item *avoid = nullptr,
                             const item *original_inventory_item = nullptr, bool allow_drop = true, bool allow_wield = true,
                             bool ignore_pkt_settings = false );
        item_location i_add( item it, int &copies_remaining, bool should_stack = true,
                             const item *avoid = nullptr, const item *original_inventory_item = nullptr, bool allow_drop = true,
                             bool allow_wield = true, bool ignore_pkt_settings = false );
        item_location try_add( item it, const item *avoid = nullptr,
                               const item *original_inventory_item = nullptr, bool allow_wield = true,
                               bool ignore_pkt_settings = false );
        item_location try_add( item it, int &copies_remaining, const item *avoid = nullptr,
                               const item *original_inventory_item = nullptr, bool allow_wield = true,
                               bool ignore_pkt_settings = false );
        bool can_add( const item &it, const item *avoid = nullptr, bool allow_wield = true,
                      bool ignore_pkt_settings = false );
        item i_rem( const item *it );
        bool i_add_or_drop( item &it, int qty = 1, const item *avoid = nullptr,
                            const item *original_inventory_item = nullptr );
        item remove_weapon();
        bool unarmed_attack() const;
        std::vector < item * > inv_dump();
        std::vector < const item * > inv_dump() const;
        units::volume get_total_volume() const;
        units::mass weight_carried() const;
        units::volume volume_carried() const;
        units::mass weight_capacity() const override;
        units::mass free_weight_capacity() const;
        virtual bool has_identified( const itype_id &item_id ) const;
        virtual void identify( const item &item );
        bool can_pickVolume( const item &it, bool safe = false, const item *avoid = nullptr,
                             bool ignore_pkt_settings = true ) const;
        bool can_use( const item &it, const item &context = item() ) const;
        ret_val < void > can_wear( const item &it, bool with_equip_change = false ) const;
        bool is_armed() const;
        bool has_wield_conflicts( const item &it ) const;
        bool wield( item_location loc, bool remove_old = true );
        bool wield( item &it, std::optional < int > obtain_cost = std::nullopt, bool combat = true );
        ret_val < void > can_unwield( const item &it ) const;
        ret_val < void > can_drop( const item &it ) const;
        void invalidate_inventory_validity_cache();
        void bind_world( ccb::sim::WorldRuntime *w ) noexcept override;
        bool get_gender() const;
        void set_gender( bool is_male, bool notify = true );
        /** Notify a net change after a batch of silent gender updates. */
        void notify_gender_change( bool previous_gender );
        void invalidate_weight_carried_cache();
        void drop( item_location loc, const tripoint_bub_ms &where );
        virtual void drop( const drop_locations &what, const tripoint_bub_ms &target, bool stash = false );
        void pick_up( const drop_locations &what );
        void pick_up( const drop_locations &what, Pickup::pick_info &info );
        bool is_wielding( const item &target ) const;
        bool is_wearing( const itype_id &it ) const;
        bool worn_with_flag( const flag_id &flag, const bodypart_id &bp ) const;
        bool worn_with_flag( const flag_id &flag ) const;
        std::vector < std::pair < std::string, std::string>> get_overlay_ids(
                    std::vector<std::optional<color_grading_mask>> *masks = nullptr ) const;
        std::vector < std::pair < std::string, std::string>> get_overlay_ids_when_override_look() const;
        float get_skill_level( const skill_id &ident ) const;
        float get_skill_level( const skill_id &ident, const item &context ) const;
        int get_knowledge_level( const skill_id &ident ) const;
        int get_knowledge_level( const skill_id &ident, const item &context ) const;
        SkillLevel &get_skill_level_object( const skill_id &ident );
        const SkillLevel &get_skill_level_object( const skill_id &ident ) const;
        void set_skill_level( const skill_id &ident, int level );
        void set_knowledge_level( const skill_id &ident, int level );
        bool meets_skill_requirements( const std::map < skill_id, int > &req,
                                       const item &context = item() ) const;
        bool meets_skill_requirements( const construction &con ) const;
        bool meets_requirements( const item &it, const item &context = item() ) const;
        std::string enumerate_unmet_requirements( const item &it, const item &context = item() ) const;
        int intimidation() const;
        bool has_proficiency( const proficiency_id &prof ) const;
        float get_proficiency_practice( const proficiency_id &prof ) const;
        time_duration get_proficiency_practiced_time( const proficiency_id &prof ) const;
        bool has_prof_prereqs( const proficiency_id &prof ) const;
        void add_proficiency( const proficiency_id &prof, bool ignore_requirements = false,
                              bool recursive = false );
        void lose_proficiency( const proficiency_id &prof, bool ignore_requirements = false );
        bool practice_proficiency( const proficiency_id &prof, const time_duration &amount,
                                   const std::optional < time_duration > &max = std::nullopt );
        time_duration proficiency_training_needed( const proficiency_id &prof ) const;
        void set_proficiency_practiced_time( const proficiency_id &prof, int turns );
        std::vector < proficiency_id > learning_proficiencies() const;
        bool cast_spell( spell &sp, bool fake_spell, const std::optional < tripoint_bub_ms > &target );
        bool avoid_trap( const tripoint_bub_ms &pos, const trap &tr ) const override;
        time_duration time_to_read( const item &book, const Character &reader,
                                    const Character *learner = nullptr ) const;
        void normalize() override;
        void die( map *here, Creature *nkiller ) override;
        virtual void prevent_death();
        std::string get_name() const override;
        std::vector < std::string > get_grammatical_genders() const override;
        virtual std::map < damage_type_id, int > smash_ability() const;
        bool check_immunity_data( const field_immunity_data &ft ) const override;
        bool is_immune_field( const field_type_id &fid ) const override;
        bool is_elec_immune() const override;
        bool is_immune_effect( const efftype_id & ) const override;
        bool is_immune_damage( const damage_type_id & ) const override;
        bool is_melee_bash_damage_cap_bonus() const;
        int get_pain() const override;
        int mod_pain( int npain, bodypart_id bp = bodypart_id() ) override;
        void set_pain( int npain ) override;
        int get_perceived_pain() const override;
        float fall_damage_mod() const override;
        int impact( int force, const tripoint_bub_ms &pos ) override;
        void knock_back_to( const tripoint_bub_ms &to ) override;
        int hp_percentage() const override;
        float healing_rate_medicine( float at_rest_quality, const bodypart_id &bp ) const;
        nc_color symbol_color() const override;
        const std::string &symbol() const override;
        std::vector < std::string > extended_description() const override;
        std::string mutation_name( const trait_id &mut ) const;
        std::string mutation_desc( const trait_id &mut ) const;
        std::vector < trait_id > get_mutations( bool include_hidden = true, bool ignore_enchantment = false,
                                                const std::function < bool( const mutation_branch & ) > &filter = nullptr ) const;
        std::vector < trait_and_var > get_mutations_variants( bool include_hidden = true,
                bool ignore_enchantment = false ) const;
        bool crossed_threshold() const;
        item_location get_wielded_item() const;
        item_location get_wielded_item();
        void set_wielded_item( const item &to_wield );
        std::vector < mission * > get_active_missions() const;
        std::vector < mission * > get_completed_missions() const;
        std::vector < mission * > get_failed_missions() const;
        mission *get_active_mission() const;
        virtual void set_active_mission( mission &cur_mission );
        void remove_active_mission( mission &cur_mission );
        void load_player_state( const JsonObject &snapshot );
        void store_turn_state( JsonOut &out ) const;
        void load_turn_state( const JsonObject &snapshot );
        std::vector < matype_id > known_styles( bool teachable_only ) const;
        bool has_martialart( const matype_id &m ) const;
        virtual void clear_nutrition();
        int get_oxygen_max() const;
        void randomize( bool random_scenario, bool play_now = false );
        int get_focus() const;
        int get_effective_focus() const;
        void mod_focus( int amount );
        void add_addiction( const addiction_id &type, int strength );
        void rem_addiction( const addiction_id &type );
        bool is_hauling() const;
        bool cache_has_item_with( const itype_id &type,
                                  const std::function < bool( const item & ) > &check_func = return_true < item > ) const;
        bool cache_has_item_with( const flag_id &type_flag,
                                  const std::function < bool( const item & ) > &check_func = return_true < item > ) const;
        bool cache_has_item_with( const std::string &key, bool( item::*filter_func )() const,
                                  const std::function < bool( const item & ) > &check_func = return_true < item > ) const;
        bool cache_has_item_with( const std::string &key, const itype_id &type, const flag_id &type_flag,
                                  bool( item::*filter_func )() const,
                                  const std::function < bool( const item & ) > &check_func = return_true < item > ) const;
        bool has_item_with_flag( const flag_id &flag, bool need_charges = false ) const;
        bool has_charges( const itype_id &it, int quantity,
                          const std::function < bool( const item & ) > &filter = return_true < item > ) const override;
        std::list < item > use_amount( const itype_id &it, int quantity,
                                       const std::function < bool( const item & ) > &filter = return_true < item >,
                                       bool select_ind = false );
        std::list < item > use_charges( const itype_id &what, int qty,
                                        const std::function < bool( const item & ) > &filter = return_true < item > );
        std::list < item > use_charges( const itype_id &what, int qty, int radius,
                                        const std::function < bool( const item & ) > &filter = return_true < item >,
                                        bool in_tools = false );
        void assign_activity( const activity_id &type, int moves = calendar::INDEFINITELY_LONG,
                              int index = -1, int pos = INT_MIN, const std::string &name = "" );
        void assign_activity( const player_activity &act );
        void assign_activity( const activity_actor &actor );
        bool has_activity( const activity_id &type ) const;
        bool has_activity( const std::vector < activity_id > &types ) const;
        void resume_backlog_activity();
        void cancel_activity();
        float get_bmi() const;
        float get_bmi_fat() const;
        float get_bmi_lean() const;
        virtual void add_spent_calories( int /* cal */ );
        virtual void add_gained_calories( int /* gained */ );
        virtual void log_activity_level( float /*level*/ );
        int base_age() const;
        void mod_base_age( int mod );
        int age() const;
        int age( time_point when ) const;
        int ugliness() const;
        int base_height() const;
        void set_base_height( int height );
        int height() const;
        int get_env_resist( bodypart_id bp ) const override;
        int get_armor_type( const damage_type_id &dt, bodypart_id bp ) const override;
        int get_stim() const;
        void set_stim( int new_stim );
        void mod_stim( int mod );
        int get_rad() const;
        void set_rad( int new_rad );
        void mod_rad( int mod );
        int get_stamina() const;
        int get_stamina_max() const;
        void set_stamina( int new_stamina );
        void mod_stamina( int mod );
        virtual void update_cardio_acc();
        int fire_gun( const tripoint_bub_ms &target, int shots = 1 );
        int fire_gun( map &here, const tripoint_bub_ms &target, const gun_mode &mode,
                      const item_location &ammo = item_location(), int burst_rounds = 0 );
        int fire_gun( map &here, const tripoint_bub_ms &target, int shots, item &gun,
                      item_location ammo = item_location() );
        dealt_projectile_attack throw_item( const tripoint_bub_ms &target, const item &to_throw,
                                            const std::optional < tripoint_bub_ms > &blind_throw_from_pos = std::nullopt );
        void on_effect_int_change( const efftype_id &eid, int intensity,
                                   const bodypart_id &bp = bodypart_str_id::NULL_ID() ) override;
        void on_stat_change( const std::string &stat, int value ) override;
        virtual void wake_up();
        void vomit();
        void mod_painkiller( int npkill );
        void set_painkiller( int npkill );
        int get_painkiller() const;
        void fall_asleep();
        void fall_asleep( const time_duration &duration );
        float power_rating() const override;
        float speed_rating() const override;
        const pathfinding_settings &get_pathfinding_settings() const override;
        std::function < bool( const tripoint_bub_ms & ) > get_path_avoid() const override;
        int get_mutation_visibility_cap( const Character *observed ) const;
        bool in_sleep_state() const override;
        int vitamin_get( const vitamin_id &vit ) const;
        int get_daily_vitamin( const vitamin_id &vit, bool actual = true ) const;
        void vitamin_set( const vitamin_id &vit, int qty );
        int vitamin_mod( const vitamin_id &vit, int qty );
        time_duration vitamin_rate( const vitamin_id &vit ) const;
        std::map < vitamin_id, int > effect_vitamin_mod( const std::map < vitamin_id, int > & );
        void reset_daily_vitamin( const vitamin_id &vit );
        int get_morale_level() const;
        void add_morale( const morale_type &type, int bonus, int max_bonus = 0,
                         const time_duration &duration = 1_hours, const time_duration &decay_start = 30_minutes,
                         bool capped = false, const itype *item_type = nullptr );
        int has_morale( const morale_type &type ) const;
        void rem_morale( const morale_type &type, const itype *item_type = nullptr );
        void clear_morale();
        bool has_morale_to_craft() const;
        const temp_crafting_inventory &crafting_inventory( bool clear_path ) const;
        const temp_crafting_inventory &crafting_inventory( const tripoint_bub_ms &src_pos =
                    tripoint_bub_ms::zero, int radius = pickup_range, bool clear_path = true ) const;
        const temp_crafting_inventory &crafting_inventory( map *here,
                const tripoint_bub_ms &src_pos = tripoint_bub_ms::zero, int radius = pickup_range,
                bool clear_path = true ) const;
        void invalidate_crafting_inventory();
        float fine_detail_vision_mod( const tripoint_bub_ms &p = tripoint_bub_ms::invalid,
                                      bool ignore_light = false ) const;
        bool has_recipe( const recipe *r ) const;
        bool knows_recipe( const recipe *rec ) const;
        void learn_recipe( const recipe *rec, bool override_never_learn = false );
        void forget_recipe( const recipe *rec );
        bool has_recipe_requirements( const recipe &rec ) const;
        const recipe_subset &get_learned_recipes() const;
        bool can_make( const recipe *r, int batch_size = 1 ) const;
        bool can_start_craft( const recipe *rec, recipe_filter_flags, int batch_size = 1 ) const;
        void make_craft( const recipe_id &id, int batch_size,
                         const std::optional < tripoint_bub_ms > &loc = std::nullopt );
        void make_all_craft( const recipe_id &id, int batch_size,
                             const std::optional < tripoint_bub_ms > &loc );
        std::list < item > consume_items( const comp_selection < item_comp > &is, int batch,
                                          const std::function < bool( const item & ) > &filter = return_true < item >,
                                          bool select_ind = false, bool disable_preference = false, bool preserve_contents = false );
        std::list < item > consume_items( map &m, const comp_selection < item_comp > &is, int batch,
                                          const std::function < bool( const item & ) > &filter = return_true < item >,
                                          const std::vector < tripoint_bub_ms > &reachable_pts = {}, bool select_ind = false,
                                          bool disable_preference = false, bool preserve_contents = false );
        std::list < item > consume_items( const std::vector < item_comp > &components, int batch = 1,
                                          const std::function < bool( const item & ) > &filter = return_true < item >,
                                          const std::function < bool( const itype_id & ) > &select_ind = return_false < itype_id >,
                                          bool can_cancel = false, bool disable_preference = false, bool preserve_contents = false );
        void check_and_recover_morale();
        bool is_driving() const;
        float hearing_ability() const;
        bool sees( const map &here, const tripoint_bub_ms &t, bool is_avatar = false,
                   int range_mod = 0 ) const override;
        bool sees( const map &here, const Creature &critter ) const override;
        Attitude attitude_to( const Creature &other ) const override;
        virtual npc_attitude get_attitude() const;
        bool has_weapon() const override;
        bool is_auto_moving() const;
        bool has_destination() const;
        bool has_destination_activity() const;
        int activity_level_index() const;
        bool process_effects() override;
        bool has_quality( const quality_id &qual, int level = 1, int qty = 1 ) const override;
        int max_quality( const quality_id &qual ) const override;
        int max_quality( const quality_id &qual, int radius ) const;
        VisitResponse visit_items( const std::function < VisitResponse( item *, item * ) > &func ) const
        override;
        std::list < item > remove_items_with( const std::function < bool( const item & ) > &filter,
                                              int count = INT_MAX ) override;
        int charges_of( const itype_id &what, int limit = INT_MAX,
                        const std::function < bool( const item & ) > &filter = return_true < item >,
                        const std::function < void( int ) > &visitor = nullptr, bool in_tools = false ) const override;
        int amount_of( const itype_id &what, bool pseudo = true, int limit = INT_MAX,
                       const std::function < bool( const item & ) > &filter = return_true < item > ) const override;
        static int min_height( creature_size size_category = creature_size::medium );
        static int default_height( creature_size size_category = creature_size::medium );
        static int max_height( creature_size size_category = creature_size::medium );
        void store( JsonOut &json ) const;
        void load( const JsonObject &data, const JsonObject *legacy_kills = nullptr );
        void process_one_effect( effect &it, bool is_new ) override;
        void on_effect_added_events( const efftype_id &eff_id, const bodypart_id &bp, int intensity,
                                     bool is_new ) const override;
        void on_effect_removed_events( const efftype_id &eff_id, const bodypart_id &bp,
                                       const effect_type &type ) const override;
        bool has_effect_removed_lua_hook() const override;
        void dispatch_effect_removed_lua_hook( const efftype_id &eff_id,
                                               const std::string &body_part ) const override;
        void send_effect_death_event( event_type event ) const override;
        float get_crit_factor( const bodypart_id &bp ) const override;
        void on_melee_hit_balance_check( int total_damage ) override;
        double apply_electric_pain_multiplier() override;
        int get_longpull_strength() const override;
        bool evaluate_damage_dodge( monster *z, bodypart_id bp, const damage_instance &dam_inst,
                                    float training_level ) override;
        void on_tangle_projectile_hit( Creature *source, const item &drop_item ) override;
        bool can_dodge_slow_projectile() const override;
        std::optional<character_id> summoner_character_id() const override;
        int emit_character_melee_attack_event( Character &attacker, const itype_id &weapon,
                                               bool hits ) override;
        void on_after_character_melee( map &here, Character &attacker ) override;
        void credit_monster_kill_event( monster &victim, int kill_xp ) override;
        int modify_overkill_damage( int current_hp ) const override;
        bool triggers_monster_character_aggro() const override;
        bool marks_monster_hit_by_player( const Character &observer ) const override;
        void on_monster_melee_outcome( const monster &attacker, const Character &observer, bool u_see_me,
                                       bool u_see_spot, bool u_see_target, bool missed, bool monster_missed, bool dealt_any,
                                       int total_dealt, const bodypart_id &bp_hit ) override;
        int cut_bleed_bonus_percent() const override;
        void practice_hit_proficiencies( const weakpoint_families &families ) override;
        void play_hurt_sfx( bool death ) override;
        void on_thin_ice_collapse( const ter_t &restored_ter ) override;
        void try_apply_tetanus_cut( int cut_dmg, int resist_chance, int normal_chance ) override;
        void on_tripwire_trap( map &here, const tripoint_bub_ms &p ) override;
        void on_crossbow_trap_hit( map &here, bool &add_bolt ) override;
        void on_shotgun_trap_hit( map &here, const tripoint_bub_ms &p, int &shots ) override;
        void on_pit_fall_trap( const tripoint_bub_ms &p, float eff ) override;
        void on_spiked_pit_fall_trap( const tripoint_bub_ms &p, float eff ) override;
        void on_glass_pit_fall_trap( const tripoint_bub_ms &p, float eff ) override;
        sinkhole_outcome on_sinkhole_trap_escape( map &here, const tripoint_bub_ms &p ) override;
        void on_glow_trap_effect( const tripoint_bub_ms &p ) override;
        bool on_map_regen_trap( map &here, const tripoint_bub_ms &p ) override;
        void apply_life_drain_trap() override;
        void swap_character( Character &other );

    protected:
        struct no_player_session_tag {};
        explicit Character( no_player_session_tag );
        void on_move( const tripoint_abs_ms &old_pos ) override;
        void calc_bmi_encumb( std::map<bodypart_id, encumbrance_data> &vals ) const;
        void calc_bmi_encumb() const;
        void on_damage_of_type( const effect_source &source, int adjusted_damage, const damage_type_id &dt,
                                const bodypart_id &bp ) override;
        ccb::domains::character::CharacterIdentity identity_;
        ccb::domains::character::CharacterBody body_state_;
        ccb::domains::character::CharacterMetabolism metabolism_;
        ccb::domains::character::CharacterInventoryAndWorn inventory_;
        ccb::domains::character::CharacterProgression progression_;
        ccb::domains::character::CharacterMind mind_;
    private:
        struct bionic_fuels;
        bionic_fuels bionic_fuel_check( bionic &bio, bool start );
        void burn_fuel( bionic &bio );
        void process_one_effect( effect &it, bool is_new, bodypart_id bp );
        bool process_onfire_effect_group(
            const std::map<bodypart_id, effect> &parts,
            const safe_reference<Creature> &lifetime,
            const std::function<void( const effect &, bodypart_id, bool )> &queue_lua_tick );
};
#endif // CATA_SRC_CHARACTER_H
