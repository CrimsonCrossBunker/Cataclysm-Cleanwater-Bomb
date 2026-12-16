#pragma once
#ifndef CATA_SRC_NPC_ENTITY_H
#define CATA_SRC_NPC_ENTITY_H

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

#include "domains/character/char_progression_social_ops.h"
#include "domains/dialogue/dialogue_tags.h"
#include "domains/map/line.h"
#include "domains/npc/npc_state.h" // IWYU pragma: export
#include "domains/systems/color.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/string_formatter.h"
#include "sim/world/world_runtime.h"

class JsonObject;
class JsonOut;
class cata_path;
class const_talker;
class faction;
class gun_mode;
class map;
class mission;
class talker;
class vehicle;
struct Target_attributes;
struct faction_price_rule;
struct pathfinding_settings;
namespace npc_factions
{
enum class relationship : int;
} // namespace npc_factions

/** Reserve a persisted NPC identity generation before the next allocation. */
void reserve_platform_npc_identity_generation( std::uint64_t id );

class npc : public npc_state_base
{
        friend struct creature_ui;
        friend struct npc_autonomy_test_access;

    public:
        npc();
        npc( const npc & ) = delete;
        npc( npc && ) noexcept( map_is_noexcept );
        npc &operator=( const npc & ) = delete;
        npc &operator=( npc && );
        ~npc() override;

        ccb::sim::ActorCapabilities capabilities() const override;
        std::unique_ptr<talker> make_talker() override;
        std::unique_ptr<const_talker> make_const_talker() const override;
        npc *as_npc() override {
            return this;
        }
        const npc *as_npc() const override {
            return this;
        }
        bool has_autonomous_ai() const;
        bool yields_stairs_passage() const override;
        bool ignores_projectile_attacker( const Creature &attacker ) const override;
        float threat_difficulty_rating() const override;
        void report_multi_projectile_hit( int count, const std::string &proj_name,
                                          const std::string &dam_desc ) const override;
        void on_gate_hit_message( const std::string &door_name ) const override;
        std::string describe_stairs_blocker() const override;
        Attitude attitude_perceived_by( const Character &observer ) const override;
        bool simulates_stamina_and_cardio() const override;
        bool respects_npc_needs_option() const override;
        bool tracks_activity_output_items() const override;
        bool uses_zone_npc_rules() const override;
        bool rejects_marloss_food() const override;
        bool allows_ai_molotov_fire_source() const override;
        void finalize_random_npc_setup() override;
        bool counts_as_npc_for_missions() const override;
        bool uses_npc_activity_catchup() const override;
        bool allows_unwitnessed_vehicle_theft() const override;
        bool triggers_grab_theft_prompt() const override;
        bool allows_local_disassembly_prep() const override;
        void on_sleep_activity_reset() override;
        void complain_if_autonomous( const std::string &issue, const time_duration &dur,
                                     const std::string &snippet, bool force = false ) override;
        void mark_hit_by_player_if_not_hostile() override;
        void on_camp_mutiny() override;
        void say_line( const std::string &line ) const override;
        void clear_npc_activity_id() override;
        std::string display_name_and_activity() const override;
        bool is_player_ally_character() const override;
        const faction_price_rule *find_trade_price_rules( const item &it,
                const Character *customer = nullptr ) const override;
        bool is_npc_dead_state() const override;
        std::string get_zeus_faction_id() const override;
        bool has_npc_class_title() const override;
        bool is_guaranteed_hostile_npc() const override {
            return guaranteed_hostile();
        }
        void suppress_corpse_and_death_message() override;
        uint64_t platform_identity_gen() const override;
        bool is_in_safe_space() const override;
        bool is_mp_player_proxy() const override;
        bool is_harvest_self_care_goal() const override;
        void configure_script_death_flags( std::optional<bool> remove_corpse,
                                           std::optional<bool> suppress_msg ) override;
        void load_npc_template( const string_id<npc_template> &ident );
        void npc_dismount();

        // Generating stats, faction, and placement
        void randomize( const npc_class_id &type = npc_class_id::NULL_ID(),
                        const npc_template_id &tem_id = npc_template_id::NULL_ID() );
        void randomize_from_faction( faction *fac );
        void catchup_skills();
        void apply_ownership_to_inv();
        void clear_personality_traits();
        void generate_personality_traits();
        void randomize_personality();
        void learn_ma_styles_from_traits();
        int get_faction_ver() const;
        void set_faction_ver( int new_version );
        bool has_faction_relationship( const Character &you,
                                       npc_factions::relationship flag ) const;
        void set_fac( const faction_id &id );
        faction *get_faction() const override;
        faction_id get_fac_id() const;
        /// Spawns the NPC on a random square within the given OMT.
        void spawn_at_omt( const tripoint_abs_omt &p );
        /// Spawns the NPC on the specified map square.
        void spawn_at_precise( const tripoint_abs_ms &p );
        /// Places the NPC on the map, spiral-searching if the target square is occupied.
        void place_on_map( map *here );
        /// See @ref dialogue_chatbin::add_new_mission.
        void add_new_mission( ::mission *miss );
        /// Returns {best_skill_id, level} for the requested combat skill subset.
        std::pair<skill_id, int> best_combat_skill( combat_skills subset,
                bool randomize = false ) const;
        void starting_weapon( const npc_class_id &type );
        /// Adds items to a randomly generated NPC scaled by time passed.
        void starting_inv_passtime();
        void starting_inv_wear_item( npc *who, item &it );

        // Save & load
        void deserialize( const JsonObject &data ) override;
        void serialize( JsonOut &json ) const override;
        void export_to( const cata_path &path ) const;
        /// Read json and apply post-import cleanup.
        void import_and_clean( const cata_path &path );

    private:
        void import_and_clean( const JsonObject &data );

    public:
        // Display
        nc_color basic_symbol_color() const override;
        std::string opinion_text() const;
        std::string opinion_text( character_id who ) const;
        std::string describe_mission() const;
        std::string display_name( bool possessive = false,
                                  bool capitalize_first = false ) const override;
        std::string name_and_activity() const;
        std::string name_and_maybe_activity() const override;
        /// Returns current status (Sleeping, Guarding, In Combat, etc.), or current activity.
        std::string get_current_status() const;
        /// Returns current activity name or "nothing".
        std::string get_current_activity() const;

        // Interaction with the player (read-only opinion_of never creates entries)
        const npc_opinion &opinion_of( character_id who ) const;
        npc_opinion &opinion_of( character_id who );
        void form_opinion( const Character &you );
        npc_opinion get_opinion_values( const Character &you ) const;
        std::string pick_talk_topic( const Character &u );
        std::string get_specified_talk_topic( std::string const &topic_id );
        float character_danger( const Character &u ) const;
        float vehicle_danger( int radius ) const;
        void pretend_fire( const gun_mode &mode, int burst_rounds = 0 );
        bool turned_hostile() const;
        bool turned_hostile( character_id who ) const;
        int hostile_anger_level() const;
        int hostile_anger_level( character_id who ) const;
        void make_angry() override;
        void on_attacked( const Creature &attacker, bool intentional = true ) override;
        int assigned_missions_value() const;

        // State checks
        bool is_enemy() const;
        bool is_following() const;
        bool is_obeying( const Character &p ) const override;
        bool is_friendly( const Character &p ) const;
        bool is_leader() const;
        bool is_walking_with() const;
        bool can_follow_player_now() const;
        int desired_follow_radius() const;
        bool is_ally( const Character &p ) const override;
        bool is_player_ally() const;
        bool is_stationary( bool include_guards = true ) const;
        bool is_guarding() const;
        bool is_patrolling() const;
        bool has_player_activity() const;
        bool is_travelling() const;
        bool is_minion() const;
        bool guaranteed_hostile() const;
        Attitude attitude_to( const Creature &other ) const override;
        void mutiny();
        mfaction_id get_monster_faction() const override;
        int follow_distance() const;

        // Shopkeeper & schedule reconciliation
        void shop_restock();
        time_point restock_time() const;
        std::string get_restock_interval() const;
        bool is_shopkeeper() const;
        npc &get_trade_delegate();
        const npc &get_trade_delegate() const;
        void reconcile_schedule();
        void reconcile_schedule_on_load();

        // Use, autonomy, and assessment of items
        int minimum_item_value() const;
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
        double value( const item &it ) const;
        double value( const item &it, double market_price ) const;
        faction_price_rule const *get_price_rules( item const &it,
                const Character *customer = nullptr ) const;
        bool wear_if_wanted( const item &it, std::string &reason,
                             item_location *offered = nullptr );
        bool wield_offered_item( item_location &source, Character &donor );
        bool can_read( const item &book, std::vector<std::string> &fail_reasons );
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
        /// Non-recursive safety/trust check for accepting an item from the player.
        bool will_accept_from_player( const item &it ) const;
        bool will_accept_from_player( const item &it, const Character &donor ) const;
        bool wants_to_sell( const item_location &it ) const;
        ret_val<void> wants_to_sell( const item_location &it, int at_price ) const;
        ret_val<void> wants_to_sell( const item_location &it, int at_price,
                                     const Character &buyer ) const;
        bool wants_to_buy( const item &it ) const;
        ret_val<void> wants_to_buy( const item &/*it*/, int at_price ) const;
        ret_val<void> wants_to_buy( const item &it, int at_price,
                                    const Character &seller ) const;
        bool will_exchange_items_freely() const;
        int max_credit_extended() const;
        int max_credit_extended( const npc_opinion &opinion ) const;
        int max_willing_to_owe() const;
        int max_willing_to_owe( const npc_opinion &opinion ) const;

        // AI helpers & world assessment
        void regen_ai_cache();
        const Creature *current_target() const;
        Creature *current_target();
        const Creature *current_ally() const;
        Creature *current_ally();
        tripoint_bub_ms good_escape_direction( bool include_pos = true );
        float danger_assessment() const;
        float average_damage_dealt();
        bool bravery_check( int diff ) const;
        bool emergency() const;
        bool emergency( float danger ) const;
        bool is_active() const;
        template<typename ...Args>
        void say( const char *const line, Args &&... args ) const {
            return say( string_format( line, std::forward<Args>( args )... ) );
        }
        void say( const std::string &line,
                  sounds::sound_t spriority = sounds::sound_t::speech ) const;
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
        std::map<damage_type_id, int> smash_ability() const override;

        // CBM & combat item management
        void activate_combat_cbms();
        void deactivate_combat_cbms();
        bool recharge_cbm();
        bool wants_to_recharge_cbm();
        bool can_use_offensive_cbm() const;
        units::energy available_offensive_cbm_power() const;
        bool use_bionic_by_id( const bionic_id &cbm_id, bool eff_only = false );
        bool activate_bionic_by_id( const bionic_id &cbm_id, bool eff_only = false );
        bool deactivate_bionic_by_id( const bionic_id &cbm_id, bool eff_only = false );
        void discharge_cbm_weapon( bool fired = true, bool stow_real_weapon = false );
        void deactivate_or_discharge_bionic_weapon( bool stow_real_weapon = false );
        void check_or_use_weapon_cbm( const bionic_id &cbm_id );
        void activate_combat_items();
        void deactivate_combat_items();
        void prepare_for_combat();
        void cleanup_on_no_danger();

        // Complaints, sounds, theft, and map-window shift
        bool complain_about( const std::string &issue, const time_duration &dur,
                             const std::string &speech, bool force = false,
                             sounds::sound_t priority = sounds::sound_t::speech );
        void warn_about( const std::string &type, const time_duration &d = 10_minutes,
                         const std::string &name = "", int range = -1,
                         const tripoint_bub_ms &danger_pos = tripoint_bub_ms::zero );
        std::string distance_string( int range ) const;
        bool complain();
        void handle_sound( sounds::sound_t priority, const std::string &description,
                           int heard_volume, const tripoint_bub_ms &spos );
        void witness_thievery( item *it ) override;
        void shift( const point_rel_sm &s );
        void update_ai_map_origin( const map &terrain );

        // Movement, danger assessment, and needs (defined in npcmove*.cpp)
        void move();
        void execute_action( npc_action action );
        bool is_no_go_position( const tripoint_abs_ms &p ) const;
        bool is_valid_sleep_candidate( const tripoint_bub_ms &p ) const;
        bool process_turn() override;
        using Character::invoke_item;
        bool invoke_item( item *, const tripoint_bub_ms &pt, int pre_obtain_moves ) override;
        bool invoke_item( item *used, const std::string &method ) override;
        bool invoke_item( item * ) override;
        float evaluate_monster( const monster &target, int dist ) const;
        float evaluate_character( const Character &candidate, bool my_gun, bool enemy );
        float evaluate_self( bool my_gun );
        void assess_danger();
        void act_on_danger_assessment();
        bool is_safe() const;
        npc_action method_of_fleeing();
        npc_action method_of_attack();
        void evaluate_best_attack( const Creature *target );
        float estimate_armour( const Character &candidate ) const;

        static const std::array<std::pair<std::string, overmap_location_str_id>,
               npc_need::num_needs> need_data;
        static std::string get_need_str_id( const npc_need &need );
        static overmap_location_str_id get_location_for( const npc_need &need );

        npc_action address_needs();
        npc_action address_needs( float danger );
        bool wear_warmest_item();
        bool take_shelter_nearby();
        std::vector<scored_water_source> find_nearby_water_sources() const;
        std::vector<need_candidate> find_food_candidates();
        std::vector<need_candidate> find_water_candidates();
        std::vector<need_candidate> find_warmth_candidates();
        std::vector<scored_item> find_nearby_food( consume_filter filter = consume_filter::any );
        std::vector<scored_item> find_nearby_warm_clothing();
        std::vector<scored_shelter> find_nearby_shelters() const;
        std::vector<scored_water_source> find_nearby_harvestable( bool food_only = false ) const;
        bool drink_from_water_source( const tripoint_bub_ms &water_pos );
        bool consume_food_at( item_location loc );
        bool wear_item_at( item_location loc );
        bool move_to_and_verify( const tripoint_bub_ms &target, bool no_bashing = false );
        npc_action address_player();
        npc_action long_term_goal_action();
        int evaluate_sleep_spot( tripoint_bub_ms p );
        bool scan_new_items();
        item *evaluate_best_weapon() const;
        bool wield_better_weapon();

        // Ranged combat helpers
        double confidence_mult() const;
        int confident_shoot_range( const item &it, int at_recoil ) const;
        int confident_gun_mode_range( const gun_mode &gun, int at_recoil ) const;
        int confident_throw_range( const item &, Creature * ) const;
        void invalidate_range_cache();
        bool wont_hit_friend( const tripoint_bub_ms &tar, const item &it, bool throwing ) const;
        bool enough_time_to_reload( const item &gun ) const;
        bool can_reload_current();
        item_location find_reloadable();
        item_location find_usable_ammo( const item_location &weap );
        item_location find_usable_ammo( const item_location &weap ) const;
        item::reload_option select_ammo( const item_location &base, bool prompt = false,
                                         bool empty = true ) override;
        bool dispose_item( item_location &&obj, const std::string &prompt = std::string() ) override;
        void aim( const Target_attributes &target_attributes );
        void do_reload( const item_location &it );

        // Physical movement & pathfinding
        bool update_path( const tripoint_bub_ms &p, bool no_bashing = false, bool force = true );
        void set_guard_pos( const tripoint_abs_ms &p );
        bool can_open_door( const tripoint_bub_ms &p, bool inside ) const;
        bool can_move_to( const tripoint_bub_ms &p, bool no_bashing = false ) const;
        void move_to( const tripoint_bub_ms &p, bool no_bashing = false,
                      std::set<tripoint_bub_ms> *nomove = nullptr );
        void move_to_next();
        void avoid_friendly_fire();
        void escape_explosion();
        void move_away_from( const tripoint_bub_ms &p, bool no_bash_atk = false,
                             std::set<tripoint_bub_ms> *nomove = nullptr );
        void move_away_from( const std::vector<sphere> &spheres, bool no_bashing = false );
        void worker_downtime();
        bool find_job_to_perform();
        void move_pause();
        void set_movement_mode( const move_mode_id &mode ) override;
        const pathfinding_settings &get_pathfinding_settings() const override;
        const pathfinding_settings &get_pathfinding_settings( bool no_bashing ) const;
        std::function<bool( const tripoint_bub_ms & )> get_path_avoid() const override;

        // Item discovery, fetching, combat, and overmap movement
        void see_item_say_smth( const itype_id &object, const std::string &smth );
        bool can_take_that( const item &it );
        bool wants_take_that( const item &it );
        bool would_take_that( const item &it, const tripoint_bub_ms &p );
        void find_item();
        void pick_up_item();
        std::list<item> pick_up_item_map( const tripoint_bub_ms &where );
        std::list<item> pick_up_item_vehicle( vehicle &veh, int part_index );
        bool has_item_whitelist() const;
        bool item_name_whitelisted( const std::string &to_match );
        bool item_whitelisted( const item &it );
        bool find_corpse_to_pulp();
        bool can_do_pulp();
        bool do_player_activity();
        bool alt_attack();
        void heal_player( Character &patient );
        void heal_self();
        void pretend_heal( Character &patient, item &used );
        void mug_player( Character &mark );
        void look_for_player( const Character &sought );
        bool saw_player_recently() const;
        bool consume_food( consume_filter filter = consume_filter::any );
        bool consume_food_from_camp( consume_filter filter = consume_filter::any );
        int get_thirst() const override;
        bool has_omt_destination() const;
        void set_omt_destination();
        void go_to_omt_destination();
        void reach_omt_destination();
        void guard_current_pos();

        // Message routing overrides
        using Character::add_msg_if_npc;
        void add_msg_if_npc( const std::string &msg ) const override;
        void add_msg_if_npc( const game_message_params &params,
                             const std::string &msg ) const override;
        using Character::add_msg_player_or_npc;
        void add_msg_player_or_npc( const std::string &player_msg,
                                    const std::string &npc_msg ) const override;
        void add_msg_player_or_npc( const game_message_params &params,
                                    const std::string &player_msg,
                                    const std::string &npc_msg ) const override;
        using Character::add_msg_if_player;
        void add_msg_if_player( const std::string &msg ) const override;
        void add_msg_if_player( const game_message_params &params,
                                const std::string &msg ) const override;
        using Character::add_msg_player_or_say;
        void add_msg_player_or_say( const std::string &player_msg,
                                    const std::string &npc_speech ) const override;
        void add_msg_player_or_say( const game_message_params &params,
                                    const std::string &player_msg,
                                    const std::string &npc_speech ) const override;

        // Description, followers, crafting, and BT goal execution
        std::vector<std::string> extended_description() const override;
        std::string get_epilogue() const;
        std::pair<std::string, nc_color> hp_description() const;
        float speed_rating() const override;
        void travel_overmap( const tripoint_abs_omt &pos );
        character_id follower_leader_id() const;
        Character *follower_leader() const;
        void set_follower_leader( character_id leader );
        bool is_autonomy_teammate( const Character &other ) const;
        npc_attitude get_attitude() const override;
        void set_attitude( npc_attitude new_attitude );
        void set_mission( npc_mission new_mission );
        bool has_activity() const;
        npc_attitude get_previous_attitude();
        npc_mission get_previous_mission() const;
        void revert_after_activity() override;
        void do_npc_craft( const std::optional<tripoint_bub_ms> &loc = std::nullopt,
                           const recipe_id &goto_recipe = recipe_id() );
        item_location get_item_to_craft();
        const std::vector<weak_ptr_fast<Creature>> &get_cached_friends() const;
        std::optional<int> closest_enemy_to_friendly_distance() const;
        const dialogue_chatbin_snippets &chat_snippets() const;
        /// Clear committed goal, executor state, and self-care activities.
        void clear_committed_goal();
        static std::optional<need_goal_id> goal_id_for( std::string_view goal );
        static bool is_executor_goal( std::string_view goal );
        need_plan &plan_for( need_goal_id id );
        std::set<tripoint_abs_ms> &failed_targets_for( need_goal_id id );
        void clear_need_state( need_goal_id id );
        float current_need_urgency( need_goal_id id ) const;
        need_result execute_need_goal( std::string_view goal );
        need_result execute_eat_food();
        need_result execute_drink_water();
        need_result execute_seek_warmth();
        need_result execute_go_to_sleep();
        std::vector<npc_short_term_cache::need_candidate> find_sleep_candidates();
        std::optional<tripoint_bub_ms> find_fire_spot();
        bool has_adjacent_fire() const;

        // Lifecycle, companion missions, and identity
        void on_unload();
        void on_load( map *here );
        bool is_activating() const {
            return activating;
        }
        bool is_replaying_effects_on_load() const {
            return replaying_effects_on_load;
        }
        void clear_bodytemp_target_environment() {
            bodytemp_target_environment.reset();
        }
        /**
         * Advance temperature and drying once per active turn; throttle needs and schedule updates.
         * Returns false if a burn reaction invalidates this NPC.
         */
        bool npc_update_body();
        bool get_known_to_u() const;
        void set_known_to_u( bool known );
        static bool theft_witness_compare( const npc *lhs, const npc *rhs );
        void set_companion_mission( npc &p, const mission_id &miss_id );
        void set_companion_mission( const tripoint_abs_omt &omt_pos, const std::string &role_id,
                                    const mission_id &miss_id );
        void set_companion_mission( const tripoint_abs_omt &omt_pos, const std::string &role_id,
                                    const mission_id &miss_id,
                                    const tripoint_abs_omt &destination );
        void reset_companion_mission();
        std::optional<tripoint_abs_omt> get_mission_destination() const;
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
        character_id opinion_owner() const;
        bool sees_dangerous_field( const tripoint_bub_ms &p ) const;
        bool could_move_onto( const tripoint_bub_ms &p ) const;
        std::vector<sphere> find_dangerous_explosives() const;
        bool activating = false; // NOLINT(cata-serialize)
        bool replaying_effects_on_load = false; // NOLINT(cata-serialize)
        time_point last_live_environment_update = calendar::before_time_starts;
        struct bodytemp_environment_sample {
            tripoint_abs_ms pos;
            units::temperature temperature;
        };
        std::optional<bodytemp_environment_sample> bodytemp_target_environment; // NOLINT(cata-serialize)

        bool update_live_bodytemp( bool body_tick, bool consecutive_turn );
};

#endif // CATA_SRC_NPC_ENTITY_H
