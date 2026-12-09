#pragma once
#ifndef CATA_SRC_NPC_HDR_AI_MEMBERS_H
#define CATA_SRC_NPC_HDR_AI_MEMBERS_H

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

#endif // CATA_SRC_NPC_HDR_AI_MEMBERS_H
