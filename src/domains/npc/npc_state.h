#pragma once
#ifndef CATA_SRC_NPC_STATE_H
#define CATA_SRC_NPC_STATE_H

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/npc/npc_attack.h"
#include "domains/npc/npc_autonomy.h"
#include "domains/npc/npc_cache.h" // IWYU pragma: export
#include "domains/npc/npc_opinion.h"
#include "domains/npc/npc_types.h" // IWYU pragma: export
#include "domains/systems/calendar.h"
#include "domains/systems/compatibility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/sounds.h"
#include "domains/systems/type_id.h"
#include "item.h"

class Creature;
class monster;
class npc_template;
struct creature_ui;
struct npc_autonomy_test_access;

/**
 * Storage, AI cache accessors, and constant Character/Creature overrides for
 * npc. Separated into a thin base class to keep npc_entity.h concise while
 * preserving exact public/protected layout and virtual overrides.
 */
class npc_state_base : public Character
{
        friend struct creature_ui;
        friend struct npc_autonomy_test_access;

    protected:
        npc_state_base();
        npc_state_base( const npc_state_base & ) = delete;
        npc_state_base( npc_state_base && ) noexcept( map_is_noexcept );
        npc_state_base &operator=( const npc_state_base & ) = delete;
        npc_state_base &operator=( npc_state_base && );
        ~npc_state_base() override;

    public:
        using scored_item = npc_scored_item;
        using scored_water_source = npc_scored_water_source;
        using scored_shelter = npc_scored_shelter;
        using consume_filter = npc_short_term_cache::consume_filter;
        using need_candidate = npc_short_term_cache::need_candidate;
        using need_result = npc_short_term_cache::need_result;
        using need_plan = npc_short_term_cache::need_plan;
        using need_source = npc_short_term_cache::need_source;
        using need_goal_id = npc_short_term_cache::need_goal_id;

        bool is_npc() const override {
            return true;
        }
        std::string_view script_actor_kind() const override {
            return "npc";
        }
        bool can_converse_with_player() const override {
            return true;
        }
        bool matches_gun_targeting_mask( bool, bool npcs, bool ) const override {
            return npcs;
        }
        bool counts_for_kill_morale() const override {
            return hit_by_player;
        }
        bool was_hit_by_player() const override {
            return hit_by_player;
        }
        bool blocks_player_automove_npc() const override {
            return true;
        }
        bool uses_npc_chargen_tables() const override {
            return true;
        }
        bool can_manage_basecamp() const override {
            return true;
        }
        bool can_provide_npc_trade_services() const override {
            return true;
        }
        std::string_view trade_party_kind() const override {
            return "npc";
        }
        void update_cardio_acc() override {}

        bool is_hallucination() const override;
        bool is_electrical() const override;
        const std::string &autonomous_reason() const;
        bool has_identified( const itype_id &id ) const override;
        void identify( const item &book ) override;
        bool has_job() const;

        // Accessors to ai_cache and BT oracle state (defined in npc_inline.h)
        const std::shared_ptr<npc_attack> &get_current_attack() const;
        const npc_attack_rating &get_current_attack_evaluation() const;
        float get_ai_danger() const;
        /// Test-only danger injection; regen_ai_cache() overwrites danger every turn.
        void set_ai_danger( float d );
        weak_ptr_fast<Creature> get_ai_target() const;
        bool has_ai_sound_alerts() const;
        std::optional<tripoint_abs_ms> get_ai_guard_pos() const;
        const std::string &get_committed_goal() const;
        void set_committed_goal( const std::string &goal );
        const need_plan &get_food_plan() const;
        const need_plan &get_water_plan() const;
        const need_plan &get_warmth_plan() const;
        const need_plan &get_sleep_plan() const;
        int get_warmth_indoor_hold_turns() const;
        /// Persistent duty post from mission/dialogue assignment (excludes ephemeral sound anchors).
        std::optional<tripoint_abs_ms> get_guard_post() const;
        /// Effective guard position: ephemeral ai_cache anchor falling back to persistent guard_pos.
        std::optional<tripoint_abs_ms> get_effective_guard_pos() const;
        void clear_ai_guard_pos();
        /// Set ephemeral cache guard_pos without touching persistent guard_pos.
        void set_ai_guard_pos( const tripoint_abs_ms &p );
        void push_ai_sound_alert( const tripoint_abs_ms &pos, sounds::sound_t type, int vol );

        // #############   VALUES   ################
        weak_ptr_fast<monster> chosen_mount;
        npc_autonomy_state autonomy; // NOLINT(cata-serialize)
        activity_id current_activity_id = activity_id::NULL_ID();
        npc_class_id myclass; // What's our archetype?
        string_id<npc_template> idz; // actual npc template used
        // A temp variable used to link to the correct mission
        std::vector<mission_type_id> miss_ids;
        std::optional<tripoint_abs_omt> assigned_camp = std::nullopt;
        // AI throttle for camp job scanning. Transient, not serialized.
        time_point last_job_scan = calendar::turn_zero;

        // Where we last saw the player
        std::optional<tripoint_abs_ms> last_player_seen_pos;
        // Player orders a friendly NPC to move to this position
        std::optional<tripoint_abs_ms> goto_to_this_pos;
        int last_seen_player_turn = 0; // Timeout to forgetting

        // Safe reference to an item at a specific location in case it gets deleted before pickup
        item_location wanted_item;

        tripoint_bub_ms wanted_item_pos; // The square containing an item we want
        // Coordinates that a guard will return to inside of their goal tripoint
        std::optional<tripoint_abs_ms> guard_pos;
        // Spot the NPC wants to move to sit and relax.
        std::optional<tripoint_abs_ms> chair_pos;
        std::optional<tripoint_abs_omt> base_location; // our faction base location in OMT coords.
        /// Global overmap terrain coordinate where we want to get to (no_goal_point if none).
        tripoint_abs_omt goal;
        // Spot to wander off to when idle.
        std::optional<tripoint_abs_ms> wander_pos;
        item *known_stolen_item = nullptr; // item the NPC wants the player to drop or barter for.
        // Location of the corpse we'd like to pulp (if any).
        std::optional<tripoint_abs_ms> pulp_location;
        time_point restock;
        bool fetching_item = false;
        bool has_new_items = false; // If true, we have something new and should re-equip
        int worst_item_value = 0; // The value of our least-wanted item

        std::vector<tripoint_bub_ms> path; // Our movement plans
        std::optional<point_abs_sm> ai_map_origin; // NOLINT(cata-serialize)

        // Mission source or squad leader for a patrol
        std::string companion_mission_role_id;
        // Mission leader item sorting / patrol waypoints
        std::vector<tripoint_abs_omt> companion_mission_points;
        // Ongoing/repeating mission departure and expected return timestamps
        time_point companion_mission_time;
        time_point companion_mission_time_ret;
        float companion_mission_exertion = 1.0f;
        time_duration companion_mission_travel_time = 0_hours;
        // Inventory added and dropped on mission
        inventory companion_mission_inv;
        npc_mission mission = NPC_MISSION_NULL;
        npc_mission previous_mission = NPC_MISSION_NULL;
        // Personality & other defining characteristics
        npc_personality personality;
        // Compatibility slot for the original world owner; new code must use opinion_of( who.getID() ).
        npc_opinion op_of_u;
        npc_combat_memory_cache mem_combat;

        dialogue_chatbin chatbin;
        int patience = 0; // Used when we expect the player to leave the area
        npc_follower_rules rules;
        bool marked_for_death = false; // If true, we die as soon as we respawn!
        bool hit_by_player = false;
        // Representative of their faction (reachable via radio)
        bool faction_representative = false;
        // Times opinion has increased from chatting; upper bounds forgiveness
        int opinion_values_raised = 0;
        bool hallucination = false; // If true, NPC is a hallucination
        bool spawn_corpse = true;
        bool quiet_death = false; // suppress messages about death
        std::vector<npc_need> needs;
        std::optional<int> confident_range_cache;
        // Dummy point that indicates that the goal is invalid.
        static constexpr const tripoint_abs_omt &no_goal_point = tripoint_abs_omt::invalid;
        job_data job;

    protected:
        npc_attitude attitude = NPCATT_NULL; // What we want to do to the player
        npc_attitude previous_attitude = NPCATT_NULL;
        bool known_to_u = false; // Does the player know this NPC?
        // Type of complaint -> last time we complained about this type
        std::map<std::string, time_point> complaints;

        npc_short_term_cache ai_cache;
        std::map<npc_need, npc_need_goal_cache> goal_cache;

        // Weapon actually held when using bionic fake guns
        item real_weapon;
        character_id legacy_opinion_owner;
        character_id follower_leader_;
        std::map<character_id, npc_opinion> opinions;
        // Index of the bionics for the fake gun
        int cbm_weapon_index = -1;

        bool dead = false; // If true, we need to be cleaned up
        // Temporary variable for preventing death
        bool prevent_death_reminder = false; // NOLINT(cata-serialize)

        npc_companion_mission comp_mission;

        std::string unique_id;
        std::uint64_t platform_identity_generation_ = 0; // NOLINT(cata-serialize)
};

#endif // CATA_SRC_NPC_STATE_H
