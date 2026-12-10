#pragma once
#ifndef CATA_SRC_NPC_HDR_CLASS_H
#define CATA_SRC_NPC_HDR_CLASS_H

#include <array>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/compatibility.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/dialogue/dialogue_tags.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/map/line.h"
#include "domains/systems/memory_fast.h"
#include "domains/npc/npc_attack.h"
#include "domains/npc/npc_autonomy.h"
#include "domains/npc/npc_hdr_cache.h" // IWYU pragma: export
#include "domains/npc/npc_hdr_types.h" // IWYU pragma: export
#include "domains/npc/npc_opinion.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"

class Creature;
class JsonObject;
class JsonOut;
class cata_path;
class const_talker;
class faction;
class gun_mode;
class map;
class mission;
class monster;
class npc_template;
class talker;
class vehicle;
struct Target_attributes;
struct creature_ui;
struct faction_price_rule;
struct pathfinding_settings;
namespace npc_factions
{
enum class relationship : int;
} // namespace npc_factions

/** Reserve a persisted NPC identity generation before the next allocation. */
void reserve_platform_npc_identity_generation( std::uint64_t id );

struct creature_ui;
class npc : public Character
{
        friend struct creature_ui;
    public:

        npc();
        npc( const npc & ) = delete;
        npc( npc && ) noexcept( map_is_noexcept );
        npc &operator=( const npc & ) = delete;
        npc &operator=( npc && ) noexcept( list_is_noexcept );
        ~npc() override;

        ccb::sim::ActorCapabilities capabilities() const override;
        std::unique_ptr<talker> make_talker() override;
        std::unique_ptr<const_talker> make_const_talker() const override;
        bool is_npc() const override {
            return true;
        }
        npc *as_npc() override {
            return this;
        }
        const npc *as_npc() const override {
            return this;
        }
        bool has_autonomous_ai() const;
        std::string_view script_actor_kind() const override { return "npc"; }
        bool can_converse_with_player() const override { return true; }
        bool yields_stairs_passage() const override;
        bool matches_gun_targeting_mask( bool, bool npcs, bool ) const override { return npcs; }
        bool counts_for_kill_morale() const override { return hit_by_player; }
        bool was_hit_by_player() const override { return hit_by_player; }
        bool ignores_projectile_attacker( const Creature &attacker ) const override;
        float threat_difficulty_rating() const override;
        void report_multi_projectile_hit( int count, const std::string &proj_name, const std::string &dam_desc ) const override;
        void on_gate_hit_message( const std::string &door_name ) const override;
        std::string describe_stairs_blocker() const override;
        bool blocks_player_automove_npc() const override { return true; }
        Attitude attitude_perceived_by( const Character &observer ) const override;
        bool simulates_stamina_and_cardio() const override;
        bool respects_npc_needs_option() const override;
        bool tracks_activity_output_items() const override;
        bool uses_zone_npc_rules() const override;
        bool rejects_marloss_food() const override;
        bool allows_ai_molotov_fire_source() const override;
        bool uses_npc_chargen_tables() const override { return true; }
        void finalize_random_npc_setup() override;
        bool counts_as_npc_for_missions() const override;
        bool uses_npc_activity_catchup() const override;
        bool allows_unwitnessed_vehicle_theft() const override;
        bool triggers_grab_theft_prompt() const override;
        bool allows_local_disassembly_prep() const override;
        bool can_manage_basecamp() const override { return true; }
        void on_sleep_activity_reset() override;
        void complain_if_autonomous( const std::string &issue, const time_duration &dur, const std::string &snippet, bool force = false ) override;
        void mark_hit_by_player_if_not_hostile() override;
        void on_camp_mutiny() override;
        void say_line( const std::string &line ) const override;
        void clear_npc_activity_id() override;
        std::string display_name_and_activity() const override;
        bool is_player_ally_character() const override;
        const faction_price_rule *find_trade_price_rules( const item &it, const Character *customer = nullptr ) const override;
        bool is_npc_dead_state() const override;
        std::string get_zeus_faction_id() const override;
        bool has_npc_class_title() const override;
        bool can_provide_npc_trade_services() const override { return true; }
        std::string_view trade_party_kind() const override { return "npc"; }
        bool is_guaranteed_hostile_npc() const override { return guaranteed_hostile(); }
        void suppress_corpse_and_death_message() override;
        uint64_t platform_identity_gen() const override;
        bool is_in_safe_space() const override;
        bool is_mp_player_proxy() const override;
        bool is_harvest_self_care_goal() const override;
        void configure_script_death_flags( std::optional<bool> remove_corpse, std::optional<bool> suppress_msg ) override;
        void load_npc_template( const string_id < npc_template > &ident );
        void npc_dismount();
        weak_ptr_fast < monster > chosen_mount;
        // Generating our stats, etc.
        void randomize( const npc_class_id &type = npc_class_id::NULL_ID(),
                        const npc_template_id &tem_id = npc_template_id::NULL_ID() );
        void randomize_from_faction( faction *fac );
        void catchup_skills();
        void apply_ownership_to_inv();
        void clear_personality_traits();
        void generate_personality_traits();
        void randomize_personality();
        void learn_ma_styles_from_traits();
        // Faction version number
        int get_faction_ver() const;
        void set_faction_ver( int new_version );
        bool has_faction_relationship( const Character &you,
                                       npc_factions::relationship flag ) const;
        void set_fac( const faction_id &id );
        faction *get_faction() const override;
        faction_id get_fac_id() const;
        /**
         * Spawns the NPC on a random square within the given OMT.
         * @param p global omt coordinates.
         */
        void spawn_at_omt( const tripoint_abs_omt &p );
        /**
         * Spawns the NPC on the specified map square.
         */
        void spawn_at_precise( const tripoint_abs_ms &p );
        /**
         * Places the NPC on the @ref map. This update its
         * pos values to fit the current offset of
         * map (g->levx, g->levy).
         * If the square on the map where the NPC would go is not empty
         * a spiral search for an empty square around it is performed.
         */
        void place_on_map( map *here );
        /**
         * See @ref dialogue_chatbin::add_new_mission
         */
        void add_new_mission( mission *miss );
        /**
        @param subset - whether "combat skill" includes all combat skills, no "general" (dodge, melee, marksman) skills, or only weapons you would expect NPCs to wield
        @param randomize - if more than one skill is tied for top, pick randomly
        @return a pair with the skill_id (first) of the best skill, and the level (int) of that skill. If subset skills are all the same level, defaults to stabbing.
        */
        std::pair < skill_id, int > best_combat_skill( combat_skills subset, bool randomize = false ) const;
        void starting_weapon( const npc_class_id &type );
        /**
        * Adds items to a randomly generated NPC (i.e. not having a defined npc_class)
        * As time passes, NPCs have a greater chance to get better equipment
        * See NC_NONE_*.json and NC_NONE_HARDENED_*.json for item selection
        */
        void starting_inv_passtime();
        //helper function for equipping NPCs
        void starting_inv_wear_item( npc *who, item &it );

        // Save & load
        void deserialize( const JsonObject &data ) override;
        void serialize( JsonOut &json ) const override;
        void export_to( const cata_path &path ) const;
        /// Read json and apply post-import cleanup
        void import_and_clean( const cata_path &path );

    private:
        void import_and_clean( const JsonObject &data );

    public:
        // Display
        nc_color basic_symbol_color() const override;
        std::string opinion_text() const;
        std::string opinion_text( character_id who ) const;
        std::string describe_mission() const;
        std::string display_name( bool possessive = false, bool capitalize_first = false ) const override;
        std::string name_and_activity() const;
        std::string name_and_maybe_activity() const override;
        /// Returns current status (Sleeping, Guarding, In Combat, etc.), or current activity
        std::string get_current_status() const;
        /// Returns the current activity name (reading, disassembling, etc.), or "nothing"
        std::string get_current_activity() const;

        // Interaction with the player
        // The legacy op_of_u slot belongs to its saved owner; other Characters
        // have independent relationships. Read-only queries never create entries.
        const npc_opinion &opinion_of( character_id who ) const;
        npc_opinion &opinion_of( character_id who );
        void form_opinion( const Character &you );
        npc_opinion get_opinion_values( const Character &you ) const;
        std::string pick_talk_topic( const Character &u );
        std::string get_specified_talk_topic( std::string const &topic_id );
        float character_danger( const Character &u ) const;
        float vehicle_danger( int radius ) const;
        void pretend_fire( const gun_mode &mode, int burst_rounds = 0 );
        // True if our anger is at least equal to...
        bool turned_hostile() const;
        bool turned_hostile( character_id who ) const;
        // ... this value!
        int hostile_anger_level() const;
        int hostile_anger_level( character_id who ) const;
        // Called if the player attacks us
        void make_angry() override;
        /*
        * Angers and makes the NPC consider the creature an attacker
        * if the creature is a player and the NPC is not already hostile
        * towards the player.
        */
        void on_attacked( const Creature &attacker, bool intentional = true ) override;
        int assigned_missions_value() const;
        // State checks
        // We want to kill/mug/etc the player
        bool is_enemy() const;
        // Traveling w/ player (whether as a friend or a slave)
        bool is_following() const;
        bool is_obeying( const Character &p ) const override;

        // true if the NPC isn't actually real
        bool is_hallucination() const override;

        // true if the NPC produces electrical radiation
        // TODO: make this way less hard coded
        bool is_electrical() const override;

        // Ally of or traveling with p
        bool is_friendly( const Character &p ) const;
        // Leading the player
        bool is_leader() const;
        // Leading, following, or waiting for the player
        bool is_walking_with() const;
        // FOLLOW/WAIT (not LEAD), mobile, vehicle-compatible with player.
        bool can_follow_player_now() const;
        // Spacing preference: follow_close on -> follow_distance(), off -> 6.
        int desired_follow_radius() const;
        // In the same faction
        bool is_ally( const Character &p ) const override;
        // Is an ally of the player
        bool is_player_ally() const;
        // Isn't moving
        bool is_stationary( bool include_guards = true ) const;
        // Has a guard mission
        bool is_guarding() const;
        // Has a guard patrol mission
        bool is_patrolling() const;
        /** is performing a player_activity */
        bool has_player_activity() const;
        bool is_travelling() const;
        /** Trusts you a lot. */
        bool is_minion() const;
        /** Is enemy or will turn into one (can't be convinced not to attack). */
        bool guaranteed_hostile() const;
        Attitude attitude_to( const Creature &other ) const override;
        /* player allies that become guaranteed hostile should mutiny first */
        void mutiny();

        /** For mutant NPCs. Returns how monsters perceive said NPC. Doesn't imply NPC sees them the same. */
        mfaction_id get_monster_faction() const override;
        // What happens when the player makes a request
        // How closely do we follow the player?
        int follow_distance() const;

        // Re-roll the inventory of a shopkeeper
        void shop_restock();
        time_point restock_time() const;
        std::string get_restock_interval() const;
        bool is_shopkeeper() const;
        // Return the NPC who should actually handle trade for this NPC.
        // Default: self. Intercom operators delegate to the supply clerk.
        npc &get_trade_delegate();
        const npc &get_trade_delegate() const;
        // Reconcile shift-based schedule state. Wakes sleeping NPCs at
        // shift start, floors sleepiness off-shift for !needs_food() NPCs.
        // Called from npc_update_body() (in-bubble) and on_load() (off-bubble).
        void reconcile_schedule();
        // reconcile_schedule() plus coarse sleepiness correction for
        // !needs_food() NPCs based on shift position. For on_load() only.
        void reconcile_schedule_on_load();
        // Use and assessment of items
        // The minimum value to want to pick up an item
        int minimum_item_value() const;
        // Find the worst value in our inventory
        void update_worst_item_value();
        void refresh_autonomous_inventory( bool force = false );
        int autonomous_pickup_quantity( const item &it );
        double autonomous_item_score( const item &it );
        double autonomous_armor_score( const item &it ) const;
        bool autonomous_equipment_step();
        bool autonomous_weapon_step();
        bool autonomous_reload_step();
        bool autonomous_carried_weapon_step();
        item::reload_option autonomous_reload_option( const item_location &base, bool combat );
        bool autonomous_gun_readiness( const item_location &gun, item &prepared, int &move_cost,
                                       bool combat );
        bool autonomous_continue_plan();
        bool autonomous_supply_step();
        bool autonomous_organize_step();
        bool autonomous_tactical_step();
        double autonomous_decision_score( const std::string &action, double urgency,
                                          int move_cost = 100, double risk = 0.0 ) const;
        void autonomous_decision_result( const std::string &action, bool succeeded );
        int autonomous_reserved_damage( const Creature &target ) const;
        void autonomous_reserve_attack( const Creature &target, int damage );
        bool autonomous_position_reserved( const tripoint_abs_ms &position, bool seat ) const;
        bool autonomous_plan_equipment( item_location candidate, item_location previous );
        double autonomous_outfit_penalty( const item &candidate, const item *previous );
        bool autonomous_follow_maintenance();
        bool autonomous_maintenance_allowed() const;
        bool autonomous_announce( const std::string &action, const std::string &line,
                                  bool urgent = false );
        bool autonomous_target_reserved( const item &it ) const;
        bool autonomous_patient_reserved( const Character &patient ) const;
        bool autonomous_patient_route( const Character &patient );
        tripoint_bub_ms autonomous_follow_position();
        npc_action autonomous_combat_action();
        npc_action autonomous_needs_action();
        Character *autonomous_triage_patient();
        int autonomous_care_priority( const Character &patient );
        bool autonomous_action_window( int move_cost, int approach_tiles = 0 ) const;
        const std::string &autonomous_reason() const;
        npc_autonomy_state autonomy; // NOLINT(cata-serialize)
        double value( const item &it ) const;
        double value( const item &it, double market_price ) const;
        faction_price_rule const *get_price_rules( item const &it,
                const Character *customer = nullptr ) const;
        bool wear_if_wanted( const item &it, std::string &reason, item_location *offered = nullptr );
        bool wield_offered_item( item_location &source, Character &donor );
        bool can_read( const item &book, std::vector < std::string > &fail_reasons );
        time_duration time_to_read( const item &book, const Character &reader ) const;
        void do_npc_read( bool ebook = false );
        void stow_item( item &it );
        bool wield( item &it );
        bool wield( item_location loc, bool remove_old = true );
        void drop( const drop_locations &what, const tripoint_bub_ms &target,
                   bool stash ) override;
        bool adjust_worn();
        bool has_healing_item( healing_options try_to_fix );
        healing_options patient_assessment( const Character &c );
        healing_options has_healing_options();
        healing_options has_healing_options( healing_options try_to_fix );
        item &get_healing_item( healing_options try_to_fix, bool first_best = false );
        bool has_painkiller();
        bool took_painkiller() const;
        void use_painkiller();
        void activate_item( item &it );
        bool has_identified( const itype_id &id ) const override;
        void identify( const item &book ) override;
        /**
         * Is the item safe or does the NPC trust you enough?
         * Is not recursive, only checks the item that is the parameter.
         * to check contents, call this on the items inside the item.
         */
        bool will_accept_from_player( const item &it ) const;
        bool will_accept_from_player( const item &it, const Character &donor ) const;

        bool wants_to_sell( const item_location &it ) const;
        ret_val < void > wants_to_sell( const item_location &it, int at_price ) const;
        ret_val < void > wants_to_sell( const item_location &it, int at_price,
                                        const Character &buyer ) const;
        bool wants_to_buy( const item &it ) const;
        ret_val < void > wants_to_buy( const item &/*it*/, int at_price ) const;
        ret_val < void > wants_to_buy( const item &it, int at_price,
                                       const Character &seller ) const;

        bool will_exchange_items_freely() const;
        int max_credit_extended() const;
        int max_credit_extended( const npc_opinion &opinion ) const;
        int max_willing_to_owe() const;
        int max_willing_to_owe( const npc_opinion &opinion ) const;

        // AI helpers
        void regen_ai_cache();
        const Creature *current_target() const;
        Creature *current_target();
        const Creature *current_ally() const;
        Creature *current_ally();
        tripoint_bub_ms good_escape_direction( bool include_pos = true );

        // Interaction and assessment of the world around us
        float danger_assessment() const;
        // Our guess at how much damage we can deal
        float average_damage_dealt();
        bool bravery_check( int diff ) const;
        bool emergency() const;
        bool emergency( float danger ) const;
        bool is_active() const;
        template < typename ...Args >
        void say( const char *const line, Args &&... args ) const {
            return say( string_format( line, std::forward < Args > ( args )... ) );
        }
        void say( const std::string &line, sounds::sound_t spriority = sounds::sound_t::speech ) const;
        int indoor_voice() const;
        void decide_needs();
        void reboot();
        void die( map *here, Creature *killer ) override;
        bool is_dead() const;
        bool is_alive_in_range() const override;
        int attack_air_move_cost() override;
        bool is_turret_hostile_target( const Character &owner ) const override;
        void on_missed_technique_attack( Character &attacker ) override;
        void prevent_death() override;
        // How well we smash terrain (not corpses!)
        std::map < damage_type_id, int > smash_ability() const override;

        /*
         *  CBM management functions
         */
        void activate_combat_cbms();
        void deactivate_combat_cbms();
        // returns true if fuel resources are consumed
        bool recharge_cbm();
        // power is below the requested levels
        bool wants_to_recharge_cbm();
        // has power available to use offensive CBMs
        bool can_use_offensive_cbm() const;
        units::energy available_offensive_cbm_power() const;
        // return false if not present or can't be activated; true if present and already active
        // or if the call activates it
        bool use_bionic_by_id( const bionic_id &cbm_id, bool eff_only = false );
        // return false if not present, can't be activated, or is already active; returns true if
        // present and the call activates it
        bool activate_bionic_by_id( const bionic_id &cbm_id, bool eff_only = false );
        bool deactivate_bionic_by_id( const bionic_id &cbm_id, bool eff_only = false );
        // in bionics.cpp
        // can't use bionics::activate because it calls plfire directly
        void discharge_cbm_weapon( bool fired = true, bool stow_real_weapon = false );
        // deactivate or discharge the fake bionic weapon that NPC wielded
        void deactivate_or_discharge_bionic_weapon( bool stow_real_weapon = false );
        // check if an NPC has a bionic weapon and activate it if possible
        void check_or_use_weapon_cbm( const bionic_id &cbm_id );

        /*
         * Item management functions. These are meant for during and after combat/danger.
         */
        void activate_combat_items();
        void deactivate_combat_items();

        /*
         * Prepare for combat, such as enabling combat items or CBMs.
         */
        void prepare_for_combat();

        /*
         * Perform any cleanup upon no more present danger, such as disabling combat CBMs or items.
         */
        void cleanup_on_no_danger();

        // complain about a specific issue if enough time has passed
        // @param issue string identifier of the issue
        // @param dur time duration between complaints
        // @param force true if the complaint should happen even if not enough time has elapsed since last complaint
        // @param speech words of this complaint
        bool complain_about( const std::string &issue, const time_duration &dur,
                             const std::string &speech, bool force = false,
                             sounds::sound_t priority = sounds::sound_t::speech );
        // wrapper for complain_about that warns about a specific type of threat, with
        // different warnings for hostile or friendly NPCs and hostile NPCs always complaining
        void warn_about( const std::string &type, const time_duration &d = 10_minutes,
                         const std::string &name = "", int range = -1,
                         const tripoint_bub_ms &danger_pos = tripoint_bub_ms::zero );
        // return snippet strings by given range
        std::string distance_string( int range ) const;

        // Finds something to complain about and complains. Returns if complained.
        bool complain();

        void handle_sound( sounds::sound_t priority, const std::string &description,
                           int heard_volume, const tripoint_bub_ms &spos );

        void witness_thievery( item *it ) override;

        // Rebase bubble-local AI state when the active map window moves.
        void shift( const point_rel_sm &s );
        void update_ai_map_origin( const map &terrain );
// Movement; the following are defined in npcmove.cpp
void move(); // Picks an action & a target and calls execute_action
void execute_action( npc_action action ); // Performs action
// Returns true if p is in an NPC_NO_GO zone for this NPC's faction.
bool is_no_go_position( const tripoint_abs_ms &p ) const;
// Returns true if p is a valid sleep target: not in NPC_NO_GO and
// reachable without bashing. Does not check occupancy.
bool is_valid_sleep_candidate( const tripoint_bub_ms &p ) const;
void process_turn() override;

using Character::invoke_item;
bool invoke_item( item *, const tripoint_bub_ms &pt, int pre_obtain_moves ) override;
bool invoke_item( item *used, const std::string &method ) override;
bool invoke_item( item * ) override;

/** rates how dangerous a target is */
float evaluate_monster( const monster &target, int dist ) const;
float evaluate_character( const Character &candidate, bool my_gun, bool enemy );
float evaluate_self( bool my_gun );

void assess_danger();
void act_on_danger_assessment();
bool is_safe() const;
// Functions which choose an action for a particular goal
npc_action method_of_fleeing();
npc_action method_of_attack();
// among the different attack methods the npc has available, what's the best one in the current situation?
// picks among melee, guns, spells, etc.
// updates the ai_cache
void evaluate_best_attack( const Creature *target );
float estimate_armour( const Character &candidate ) const;

static const std::array < std::pair < std::string, overmap_location_str_id>,
       npc_need::num_needs > need_data;

static std::string get_need_str_id( const npc_need &need );

static overmap_location_str_id get_location_for( const npc_need &need );

npc_action address_needs();
npc_action address_needs( float danger );
bool wear_warmest_item();
bool take_shelter_nearby();
// Local resource acquisition: find helpers return scored candidates
// for callers to iterate best-first, skipping unpathable targets.
using scored_item = npc_scored_item;
using scored_water_source = npc_scored_water_source;
using scored_shelter = npc_scored_shelter;
std::vector < scored_water_source > find_nearby_water_sources() const;
using consume_filter = npc_short_term_cache::consume_filter;
using need_candidate = npc_short_term_cache::need_candidate;
// Shared query layer: both BT predicates and executor target
// acquisition use these, so policy (visibility, locks, zones,
// will_eat, rate_food) is defined in one place. Non-const because
// the underlying will_eat/rate_food calls are not const-qualified.
std::vector < need_candidate > find_food_candidates();
std::vector < need_candidate > find_water_candidates();
std::vector < need_candidate > find_warmth_candidates();
std::vector < scored_item > find_nearby_food( consume_filter filter = consume_filter::any );
std::vector < scored_item > find_nearby_warm_clothing();
std::vector < scored_shelter > find_nearby_shelters() const;
std::vector < scored_water_source > find_nearby_harvestable( bool food_only = false ) const;
bool drink_from_water_source( const tripoint_bub_ms &water_pos );
bool consume_food_at( item_location loc );
bool wear_item_at( item_location loc );
bool move_to_and_verify( const tripoint_bub_ms &target, bool no_bashing = false );
npc_action address_player();
npc_action long_term_goal_action();
int evaluate_sleep_spot( tripoint_bub_ms p );
// Returns true if did something and we should end turn
bool scan_new_items();
// Returns best weapon. Can return null (fists)
item *evaluate_best_weapon() const;
// Returns true if did wield it
bool wield_better_weapon();

// Helper functions for ranged combat
// Multiplier for acceptable angle of inaccuracy
double confidence_mult() const;
int confident_shoot_range( const item &it, int at_recoil ) const;
int confident_gun_mode_range( const gun_mode &gun, int at_recoil ) const;
int confident_throw_range( const item &, Creature * ) const;
void invalidate_range_cache();
bool wont_hit_friend( const tripoint_bub_ms &tar, const item &it, bool throwing ) const;
bool enough_time_to_reload( const item &gun ) const;
/** Can reload currently wielded gun? */
bool can_reload_current();
/** Has a gun or magazine that can be reloaded */
item_location find_reloadable();
/** Finds ammo the NPC could use to reload a given object */
item_location find_usable_ammo( const item_location &weap );
item_location find_usable_ammo( const item_location &weap ) const;
item::reload_option select_ammo( const item_location &base, bool prompt = false,
                                 bool empty = true ) override;

bool dispose_item( item_location &&obj, const std::string &prompt = std::string() ) override;

void update_cardio_acc() override {};

void aim( const Target_attributes &target_attributes );
void do_reload( const item_location &it );

// Physical movement from one tile to the next
/**
 * Tries to find path to p. If it can, updates path to it.
 * @param p Destination of pathing
 * @param no_bashing Don't allow pathing through tiles that require bashing.
 * @param force If there is no valid path, empty the current path.
 * @returns If it updated the path.
 */
bool update_path( const tripoint_bub_ms &p, bool no_bashing = false, bool force = true );
void set_guard_pos( const tripoint_abs_ms &p );
bool can_open_door( const tripoint_bub_ms &p, bool inside ) const;
bool can_move_to( const tripoint_bub_ms &p, bool no_bashing = false ) const;

// nomove is used to resolve recursive invocation
void move_to( const tripoint_bub_ms &p, bool no_bashing = false,
              std::set < tripoint_bub_ms > *nomove = nullptr );
// Next in <path>
void move_to_next();
// Maneuver so we won't shoot u
void avoid_friendly_fire();
void escape_explosion();
// nomove is used to resolve recursive invocation
void move_away_from( const tripoint_bub_ms &p, bool no_bash_atk = false,
                     std::set < tripoint_bub_ms > *nomove = nullptr );
void move_away_from( const std::vector < sphere > &spheres, bool no_bashing = false );
// workers at camp relaxing/wandering
void worker_downtime();
bool find_job_to_perform();
// Same as if the player pressed '.'
void move_pause();

void set_movement_mode( const move_mode_id &mode ) override;

const pathfinding_settings &get_pathfinding_settings() const override;
const pathfinding_settings &get_pathfinding_settings( bool no_bashing ) const;
std::function < bool( const tripoint_bub_ms & ) > get_path_avoid() const override;

// Item discovery and fetching

// Comment on item seen
void see_item_say_smth( const itype_id &object, const std::string &smth );
// Consider available storage
bool can_take_that( const item &it );
// Consider hoarding
bool wants_take_that( const item &it );
// Consider a life of crime
bool would_take_that( const item &it, const tripoint_bub_ms &p );
// Look around and pick an item
void find_item();
// Move to, or grab, our targeted item
void pick_up_item();
/** Picks up items and returns a list of them. */
std::list < item > pick_up_item_map( const tripoint_bub_ms &where );
std::list < item > pick_up_item_vehicle( vehicle &veh, int part_index );

bool has_item_whitelist() const;
bool item_name_whitelisted( const std::string &to_match );
bool item_whitelisted( const item &it );

/** Returns true if it finds one. */
bool find_corpse_to_pulp();
/** Returns true if NPC can do pulp in this turn. */
bool can_do_pulp();
/** perform a player activity, returning true if it took up the turn */
bool do_player_activity();

// Combat functions and player interaction functions
// Returns true if did something
bool alt_attack();
void heal_player( Character &patient );
void heal_self();
void pretend_heal( Character &patient, item &used ); // healing action of hallucinations
void mug_player( Character &mark );
void look_for_player( const Character &sought );
// Do we have an idea of where u are?
bool saw_player_recently() const;
/** Returns true if food was consumed, false otherwise. */
bool consume_food( consume_filter filter = consume_filter::any );
bool consume_food_from_camp( consume_filter filter = consume_filter::any );
int get_thirst() const override;

// Movement on the overmap scale
// Do we have a long-term destination?
bool has_omt_destination() const;
// Pick a place to go
void set_omt_destination();
// Move there; on the micro scale
void go_to_omt_destination();
// We made it!
void reach_omt_destination();

void guard_current_pos();

// Message related stuff
using Character::add_msg_if_npc;
void add_msg_if_npc( const std::string &msg ) const override;
void add_msg_if_npc( const game_message_params &params, const std::string &msg ) const override;
using Character::add_msg_player_or_npc;
void add_msg_player_or_npc( const std::string &player_msg,
                            const std::string &npc_msg ) const override;
void add_msg_player_or_npc( const game_message_params &params, const std::string &player_msg,
                            const std::string &npc_msg ) const override;
using Character::add_msg_if_player;
void add_msg_if_player( const std::string &msg ) const override;
void add_msg_if_player( const game_message_params &params,
                        const std::string &msg ) const override;
using Character::add_msg_player_or_say;
void add_msg_player_or_say( const std::string &player_msg,
                            const std::string &npc_speech ) const override;
void add_msg_player_or_say( const game_message_params &params, const std::string &player_msg,
                            const std::string &npc_speech ) const override;

// The preceding are in npcmove.cpp

std::vector < std::string > extended_description() const override;
std::string get_epilogue() const;

std::pair < std::string, nc_color > hp_description() const;

// Note: NPCs use a different speed rating than players
// Because they can't run yet
float speed_rating() const override;
/**
 * Note: this places NPC on a given position in CURRENT MAP coordinates.
 * Do not use when placing an NPC in mapgen.
 */
void travel_overmap( const tripoint_abs_omt &pos );
character_id follower_leader_id() const;
Character *follower_leader() const;
void set_follower_leader( character_id leader );
bool is_autonomy_teammate( const Character &other ) const;
npc_attitude get_attitude() const override;
void set_attitude( npc_attitude new_attitude );
void set_mission( npc_mission new_mission );
bool has_activity() const;
bool has_job() const;
npc_attitude get_previous_attitude();
npc_mission get_previous_mission() const;
void revert_after_activity() override;
// Craft related stuff
void do_npc_craft( const std::optional < tripoint_bub_ms > &loc = std::nullopt,
                   const recipe_id &goto_recipe = recipe_id() );
item_location get_item_to_craft();

// #############   VALUES   ################
activity_id current_activity_id = activity_id::NULL_ID();
npc_class_id myclass; // What's our archetype?
string_id < npc_template > idz; // actual npc template used
// A temp variable used to link to the correct mission
std::vector < mission_type_id > miss_ids;
std::optional < tripoint_abs_omt > assigned_camp = std::nullopt;
// AI throttle for camp job scanning. Transient, not serialized.
time_point last_job_scan = calendar::turn_zero;

// accessors to ai_cache functions
const std::vector < weak_ptr_fast < Creature>> &get_cached_friends() const;
std::optional < int > closest_enemy_to_friendly_distance() const;

const dialogue_chatbin_snippets &chat_snippets() const;

private:
npc_attitude attitude = NPCATT_NULL; // What we want to do to the player
npc_attitude previous_attitude = NPCATT_NULL;
bool known_to_u = false; // Does the player know this NPC?
// Type of complaint->last time we complained about this type
std::map < std::string, time_point > complaints;

friend struct npc_autonomy_test_access;
npc_short_term_cache ai_cache;

std::map < npc_need, npc_need_goal_cache > goal_cache;
public:
const std::shared_ptr < npc_attack > &get_current_attack() const;

const npc_attack_rating &get_current_attack_evaluation() const;

// Accessors for BT oracle predicates (character_oracle_t)
float get_ai_danger() const;
// Test-only: inject danger for executor-level tests that bypass move().
// Not for general use -- regen_ai_cache() overwrites danger every turn.
void set_ai_danger( float d );
weak_ptr_fast < Creature > get_ai_target() const;
bool has_ai_sound_alerts() const;
std::optional < tripoint_abs_ms > get_ai_guard_pos() const;
const std::string &get_committed_goal() const;
void set_committed_goal( const std::string &goal );
// Clear the committed goal and any associated executor state
// (plan + failed_targets + side effects like effect_lying_down).
// Also cancels self-care activities (forage/harvest/fire) that
// bypass BT re-evaluation in move().  Use this instead of
// set_committed_goal("") to avoid stale state across transitions.
void clear_committed_goal();
using need_result = npc_short_term_cache::need_result;
using need_plan = npc_short_term_cache::need_plan;
using need_source = npc_short_term_cache::need_source;
using need_goal_id = npc_short_term_cache::need_goal_id;

// Map goal string to typed ID.  Returns nullopt for non-executor goals.
static std::optional < need_goal_id > goal_id_for( std::string_view goal );
// Convenience: true if goal_id_for returns a value.
static bool is_executor_goal( std::string_view goal );

// Accessors keyed by typed ID.
need_plan &plan_for( need_goal_id id );
std::set < tripoint_abs_ms > &failed_targets_for( need_goal_id id );
// Clear both plan and failed_targets for the given goal.
void clear_need_state( need_goal_id id );
// Recompute the urgency score for an executor need using the
// same oracle functions the BT's score predicates use.
float current_need_urgency( need_goal_id id ) const;

// Execute the concrete action for a needs-category goal.
// Owns target selection and progress tracking.
need_result execute_need_goal( std::string_view goal );
need_result execute_eat_food();
need_result execute_drink_water();
need_result execute_seek_warmth();
need_result execute_go_to_sleep();
std::vector < npc_short_term_cache::need_candidate > find_sleep_candidates();
std::optional < tripoint_bub_ms > find_fire_spot();
bool has_adjacent_fire() const;
const need_plan &get_food_plan() const;
const need_plan &get_water_plan() const;
const need_plan &get_warmth_plan() const;
const need_plan &get_sleep_plan() const;
int get_warmth_indoor_hold_turns() const;
// Persistent duty post from mission/dialogue assignment.
// Used by BT duty predicates. Does NOT include ephemeral
// sound-investigation anchors from ai_cache.
std::optional < tripoint_abs_ms > get_guard_post() const;
// Effective guard position: ai_cache (ephemeral, from sound investigation)
// falls back to persistent guard_pos (from mission/dialogue assignment).
std::optional < tripoint_abs_ms > get_effective_guard_pos() const;
void clear_ai_guard_pos();
// Set cache guard_pos without touching persistent guard_pos.
// Used for temporary anchors like sound investigation targets.
void set_ai_guard_pos( const tripoint_abs_ms &p );
void push_ai_sound_alert( const tripoint_abs_ms &pos, sounds::sound_t type, int vol );
        // Where we last saw the player
        std::optional < tripoint_abs_ms > last_player_seen_pos;
        // Player orders a friendly NPC to move to this position
        std::optional < tripoint_abs_ms > goto_to_this_pos;
        int last_seen_player_turn = 0; // Timeout to forgetting

        //Safe reference to an item at a specific location in case it gets deleted before pickup
        item_location wanted_item;

        tripoint_bub_ms wanted_item_pos; // The square containing an item we want
        // These are the coordinates that a guard will return to inside of their goal tripoint
        std::optional < tripoint_abs_ms > guard_pos;
        // This is the spot the NPC wants to move to sit and relax.
        std::optional < tripoint_abs_ms > chair_pos;
        std::optional < tripoint_abs_omt > base_location; // our faction base location in OMT coords.
        /**
         * Global overmap terrain coordinate, where we want to get to
         * if no goal exist, this is no_goal_point.
         */
        tripoint_abs_omt goal;
        // Spot to wander off to when idle.
        std::optional < tripoint_abs_ms > wander_pos;
        item *known_stolen_item = nullptr; // the item that the NPC wants the player to drop or barter for.
        // Location of the corpse we'd like to pulp (if any).
        std::optional < tripoint_abs_ms > pulp_location;
        time_point restock;
        bool fetching_item = false;
        bool has_new_items = false; // If true, we have something new and should re-equip
        int  worst_item_value = 0; // The value of our least-wanted item

        std::vector < tripoint_bub_ms > path; // Our movement plans
        std::optional<point_abs_sm> ai_map_origin; // NOLINT(cata-serialize)

        //Set mission source or squad leader for a patrol
        std::string companion_mission_role_id;
        //Mission leader use to determine item sorting, patrols use for points
        std::vector < tripoint_abs_omt > companion_mission_points;
        //When you left for ongoing/repeating missions
        time_point companion_mission_time;
        //When you are expected to return for calculated/variable mission returns
        time_point companion_mission_time_ret;
        //Work exertion level of current mission
        float companion_mission_exertion = 1.0f;
        //Travel time for the current mission
        time_duration companion_mission_travel_time = 0_hours;
        //Inventory that is added and dropped on mission
        inventory companion_mission_inv;
        npc_mission mission = NPC_MISSION_NULL;
        npc_mission previous_mission = NPC_MISSION_NULL;
        // Personality & other defining characteristics
        npc_personality personality;
        // Compatibility slot for the original world owner. New interactions
        // with an explicit Character must use opinion_of( who.getID() ).
        npc_opinion op_of_u;
        npc_combat_memory_cache mem_combat;

        dialogue_chatbin chatbin;
        int patience = 0; // Used when we expect the player to leave the area
        npc_follower_rules rules;
        bool marked_for_death = false; // If true, we die as soon as we respawn!
        bool hit_by_player = false;
        // if true, this NPC is a representative of their faction and, given radio, you can radio them
        bool faction_representative = false;
        // times their opinion has increased from chatting, upper bounds on 'forgiveness'
        int opinion_values_raised = 0;
        bool hallucination = false; // If true, NPC is an hallucination
        bool spawn_corpse = true;
        bool quiet_death = false; // supress messages about death
        std::vector < npc_need > needs;
        std::optional < int > confident_range_cache;
        // Dummy point that indicates that the goal is invalid.
        static constexpr const tripoint_abs_omt &no_goal_point = tripoint_abs_omt::invalid;
        job_data job;
        /**
         * Do some cleanup and caching as npc is being unloaded from map.
         */
        void on_unload();
        /**
         * Retroactively update npc.
         */
        void on_load( map *here );
        /**
         * Update body, but throttled.
         */
        void npc_update_body();
        /**
         * Recompute body temperature and wetness from current weather.
         * Shared between npc_update_body() and on_load() catch-up.
         */
        void update_bodytemp_and_wetness();

        bool get_known_to_u() const;

        void set_known_to_u( bool known );

        // Comparator between two NPCs as to who is a better person to respond
        // to a theft being witnessed
        static bool theft_witness_compare( const npc *lhs, const npc *rhs );

        /// Set up (start) a companion mission.
        void set_companion_mission( npc &p, const mission_id &miss_id );
        void set_companion_mission( const tripoint_abs_omt &omt_pos, const std::string &role_id,
                                    const mission_id &miss_id );
        void set_companion_mission(
            const tripoint_abs_omt &omt_pos, const std::string &role_id,
            const mission_id &miss_id, const tripoint_abs_omt &destination );
        /// Unset a companion mission. Precondition: `!has_companion_mission()`
        void reset_companion_mission();
        std::optional < tripoint_abs_omt > get_mission_destination() const;
        bool has_companion_mission() const;
        npc_companion_mission get_companion_mission() const;
        attitude_group get_attitude_group( npc_attitude att ) const;
        void set_unique_id( const std::string &id );
        std::string get_unique_id() const;
        /** Stable persisted identity generation for Platform task ownership. */
        std::uint64_t platform_identity_generation() const noexcept;
    protected:
        void store( JsonOut &json ) const;
        void load( const JsonObject &data );

        void on_move( const tripoint_abs_ms &old_pos ) override;
    private:
        void migrate_death_effects();

        // the weapon we're actually holding when using bionic fake guns
        item real_weapon;
        character_id legacy_opinion_owner;
        character_id follower_leader_;
        std::map < character_id, npc_opinion > opinions;
        character_id opinion_owner() const;
        // the index of the bionics for the fake gun;
        int cbm_weapon_index = -1;

        bool dead = false;  // If true, we need to be cleaned up
        // Temporary variable for preventing from death (used by EoC event)
        bool prevent_death_reminder = false; // NOLINT(cata-serialize)

        bool sees_dangerous_field( const tripoint_bub_ms &p ) const;
        bool could_move_onto( const tripoint_bub_ms &p ) const;

        std::vector < sphere > find_dangerous_explosives() const;

        npc_companion_mission comp_mission;

        std::string unique_id;
        std::uint64_t platform_identity_generation_ = 0; // NOLINT(cata-serialize)
};

#endif // CATA_SRC_NPC_HDR_CLASS_H
