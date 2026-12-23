#pragma once
#ifndef CATA_SRC_NPC_CACHE_H
#define CATA_SRC_NPC_CACHE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "domains/items/auto_pickup.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/map/line.h"
#include "domains/systems/lru_cache.h"
#include "domains/systems/memory_fast.h"
#include "domains/npc/npc_attack.h"
#include "domains/npc/npc_types.h" // IWYU pragma: export
#include "domains/character/pimpl.h"
#include "domains/systems/sounds.h"

class Character;
class Creature;
class JsonObject;
class JsonOut;

struct npc_follower_rules {
    combat_engagement engagement;
    aim_rule aim = aim_rule::WHEN_CONVENIENT;
    burst_rule burst = burst_rule::ADAPTIVE;
    bool allow_sweep = false;
    cbm_recharge_rule cbm_recharge = cbm_recharge_rule::CBM_RECHARGE_AUTO;
    cbm_reserve_rule cbm_reserve = cbm_reserve_rule::CBM_RESERVE_AUTO;
    ally_rule flags = ally_rule::DEFAULT; // NOLINT(cata-serialize)
    ally_rule override_enable = ally_rule::DEFAULT; // NOLINT(cata-serialize)
    ally_rule overrides = ally_rule::DEFAULT; // NOLINT(cata-serialize)

    pimpl<auto_pickup::npc_settings> pickup_whitelist;

    npc_follower_rules();

    void serialize( JsonOut &json ) const;
    void deserialize( const JsonObject &data );

    bool has_flag( ally_rule test, bool check_override = true ) const;
    void set_flag( ally_rule setit );
    void clear_flag( ally_rule clearit );
    void toggle_flag( ally_rule toggle );
    void set_specific_override_state( ally_rule, bool state );
    void toggle_specific_override_state( ally_rule rule, bool state );
    bool has_override_enable( ally_rule test ) const;
    void enable_override( ally_rule setit );
    void disable_override( ally_rule clearit );
    bool has_override( ally_rule test ) const;
    void set_override( ally_rule setit );
    void clear_override( ally_rule clearit );

    void set_danger_overrides();
    void clear_flags();
    void clear_overrides();
};

struct dangerous_sound {
    tripoint_abs_ms abs_pos;
    sounds::sound_t type = sounds::sound_t::LAST;
    int volume = 0;
};

constexpr std::array<direction, 8> npc_threat_dir = {
    direction::NORTHWEST, direction::NORTH, direction::NORTHEAST, direction::EAST,
    direction::SOUTHEAST, direction::SOUTH, direction::SOUTHWEST, direction::WEST
};

struct npc_threat_map {
    std::array<float, static_cast<std::size_t>( direction::last )> values{};

    float &operator[]( const direction d ) noexcept {
        const std::size_t idx = static_cast<std::size_t>( d );
        return values[idx < values.size() ? idx : 0];
    }

    float operator[]( const direction d ) const noexcept {
        const std::size_t idx = static_cast<std::size_t>( d );
        return idx < values.size() ? values[idx] : 0.0f;
    }

    void clear() noexcept {
        values.fill( 0.0f );
    }

    bool all_zero() const noexcept {
        for( const float v : values ) {
            if( v != 0.0f ) {
                return false;
            }
        }
        return true;
    }
};

struct healing_options {
    bool bandage = false;
    bool disinfect = false;
    bool bleed = false;
    bool bite = false;
    bool infect = false;
    void clear_all();
    void set_all();
    bool any_true() const;
    bool all_false() const;
};

struct npc_danger_eval_cache {
    bool valid = false;
    bool was_calm = false;
    bool had_friendly_monsters = false;
    bool had_active_explosives = false;
    tripoint_bub_ms cached_at_pos;
    tripoint_abs_sm map_abs_sub;
    npc_attitude attitude = NPCATT_NULL;
    faction_id fac_id;
    bool is_enemy = false;
    bool guaranteed_hostile = false;
    bool clairvoyant = false;
    bool self_defense_only = false;
    bool no_fighting = false;
    bool npc_ranged = false;
    int confident_range = 0;
    int def_radius = 0;
    int sight_max = 0;
    unsigned long long vision_mode_bits = 0;
    int per_cur = 0;
    const Character *leader_ptr = nullptr;
    tripoint_bub_ms leader_pos;
    bool sees_leader = false;
    tripoint_bub_ms player_pos;
    bool is_player_friendly = false;
    bool sees_player = false;
    std::uint64_t npc_roster_hash = 0;
    std::uint64_t faction_relations_hash = 0;
    std::uint64_t friendliness_revision = 0;
    std::uint64_t faction_revision = 0;
    std::uint64_t monster_revision = 0;
    std::uint64_t skew_mutation_count = 0;
    std::uint64_t lightmap_revision = 0;
    bool who_has_true_seeing = false;
    bool who_is_invisible = false;
    bool player_is_invisible = false;
    bool leader_is_invisible = false;

    void reset() noexcept {
        *this = npc_danger_eval_cache{};
    }
};

// Data relevant only for this action
struct npc_short_term_cache {
    float danger = 0.0f;
    float total_danger = 0.0f;
    float danger_assessment = 0.0f;
    // Use weak_ptr to avoid circular references between Creatures
    weak_ptr_fast<Creature> target;
    // target is hostile, ally is for aiding actions
    weak_ptr_fast<Creature> ally;
    healing_options can_heal;
    // map of positions / type / volume of suspicious sounds
    std::vector<dangerous_sound> sound_alerts;
    // current sound position being investigated
    tripoint_abs_ms s_abs_pos;
    // number of times we haven't moved when investigating a sound
    int stuck = 0;
    // Position to return to guarding
    std::optional<tripoint_abs_ms> guard_pos;
    double my_weapon_value = 0;

    npc_attack_rating current_attack_evaluation;
    std::shared_ptr<npc_attack> current_attack;


    // Use weak_ptr to avoid circular references between Creatures
    // attitude of creatures the npc can see
    std::vector<weak_ptr_fast<Creature>> hostile_guys;
    std::vector<weak_ptr_fast<Creature>> friends;
    std::vector<sphere> dangerous_explosives;
    npc_threat_map threat_map;
    npc_danger_eval_cache danger_cache;
    // BT goal commitment: persists across turns until completed or
    // overridden by a higher-priority goal. Empty = no commitment.
    std::string committed_goal;

    // Result of the last execute_need_goal call.
    enum class need_result : int {
        idle,        // no plan active
        progressed,  // moved toward target or started activity
        satisfied,   // need fulfilled (ate, drank, etc.)
        holding,     // deliberate positional wait (e.g., indoors warming up)
        blocked,     // transient failure, worth retrying
        deferred,    // blocked by policy (danger), don't count as no-progress
        impossible   // target gone or unreachable, clear/retarget
    };

    // Typed identifiers for executorized need goals.
    enum class need_goal_id : int { eat_food, drink_water, seek_warmth, go_to_sleep };

    // Per-goal executor state. Tracks a concrete target so the executor
    // does not rescan and dither every turn.
    enum class need_source : int {
        none, ground_item, harvestable, water_terrain,
        ground_clothing, shelter,
        camp_food, camp_water, // predicate-only, never sticky plan targets
        sleep_spot, fire_spot
    };

    struct need_plan {
        std::string goal;
        need_source source_kind = need_source::none;
        tripoint_abs_ms target;
        need_result last_result = need_result::idle;
        int no_progress_turns = 0;

        bool active() const {
            return !goal.empty();
        }
        void clear() {
            *this = need_plan{};
        }
    };
    need_plan food_plan;
    need_plan water_plan;
    // Targets that hit the no-progress timeout. Managed explicitly by
    // the executor (populated on timeout, cleared on satisfaction or
    // goal change). Separate from need_plan so plan.clear() does not
    // interact with failure history.
    std::set < tripoint_abs_ms > food_failed_targets;
    std::set < tripoint_abs_ms > water_failed_targets;
    need_plan warmth_plan;
    std::set < tripoint_abs_ms > warmth_failed_targets;
    need_plan sleep_plan;
    std::set < tripoint_abs_ms > sleep_failed_targets;

    // Counts turns spent in the planless indoor warmth hold fallback.
    // Persists across commitment cycles so the predicate can stop
    // returning running after the threshold is reached.
    // Reset when a real warmth plan is acquired or warmth resolves.
    int warmth_indoor_hold_turns = 0;

    // Filter for consume_food / find_nearby_food / consume_food_from_camp.
    enum class consume_filter : int { any, food_only, drink_only };

    // Shared candidate between BT predicates and executor target acquisition.
    struct need_candidate {
        need_source source_kind = need_source::none;
        tripoint_abs_ms target;
        float score = 0.0f;
    };

    // Cache of locations the NPC has searched recently in npc::find_item()
    lru_cache < tripoint_abs_ms, int > searched_tiles;
    // returns the value of the distance between a friendly creature and the closest enemy to that
    // friendly creature.
    // returns nullopt if not applicable
    std::optional < int > closest_enemy_to_friendly_distance() const;
};

// npc_combat_memory should store short-term trackers that don't really need to be saved if
// the player exits the game. Minor logic behaviour changes might occur, but nothing serious.
struct npc_combat_memory_cache {
    float assess_ally = 0.0f;
    float assess_enemy = 0.0f;
    float my_defence_assess = 0.0f;
    int panic = 0;
    int swarm_count = 0; //so you can tell if you're getting away over multiple turns
    int failing_to_reposition = 0; // Inc. when tries to flee/move and doesn't change assess
    int reposition_countdown = 0; // set when repos fails so that we don't keep trying.
    int assessment_before_repos = 0; // assessment of enemy threat level at the start of repos
    float my_health = 1.0f; // saved when we evaluate_self.  Health 1.0 means 100% unhurt.
    bool repositioning = false; // is NPC running away or just moving around / kiting.
    int turns_next_to_leader = 0;
    int formation_distance = -1; // dist to nearest ally with a gun, or to player
    int engagement_distance = 6; // applies to melee NPCs in formation with ranged ones or the player.
};

struct npc_need_goal_cache {
    tripoint_abs_omt goal;
    tripoint_abs_omt omt_loc;
};

struct npc_scored_item {
    item_location loc;
    float score;
};
struct npc_scored_water_source {
    tripoint_bub_ms pos;
    int dist;
};
struct npc_scored_shelter {
    tripoint_bub_ms pos;
    int dist;
};

#endif // CATA_SRC_NPC_CACHE_H
