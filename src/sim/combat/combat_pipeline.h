#pragma once
#ifndef CATA_SRC_SIM_COMBAT_COMBAT_PIPELINE_H
#define CATA_SRC_SIM_COMBAT_COMBAT_PIPELINE_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "protocol/handles.h"
#include "protocol/world_view.h"

namespace ccb::sim::combat
{

enum class CombatKind : std::uint8_t {
    melee = 0,
    ranged,
    thrown,
    explosion,
    emp
};

struct BallisticsTrace {
    protocol::world_coord source;
    protocol::world_coord aimed_target;
    protocol::world_coord resolved_target;
    std::vector<protocol::world_coord> path;
    std::size_t stop_index = 0;
    double range = 0.0;
    double extend_to_range = 0.0;
    double spread_per_tile = 0.0;
    bool no_overshoot = false;
    bool is_bullet = false;
    bool is_stream = false;

    static double effective_missed_by( double base_missed_by, double spread_per_tile,
                                       int distance ) noexcept;
    static double excess_penetration_scale( int creature_size_value ) noexcept;
    static std::size_t blood_trail_length( int total_damage ) noexcept;
    static std::size_t clipped_draw_length( std::size_t traj_len, std::size_t stop_idx ) noexcept;
    static int clamped_miss_range_offset( double range, double missed_by_tiles ) noexcept;
};

struct HitRoll {
    CombatKind kind = CombatKind::melee;
    bool hit = false;
    bool critical = false;
    bool grazing = false;
    int hit_spread = 0;
    double missed_by = 1.0;
    double missed_by_tiles = 0.0;
    double dispersion_arcmin = 0.0;
    double target_size = 1.0;

    static HitRoll from_melee( int hit_spread, bool critical ) noexcept;
    static HitRoll from_ballistics( double missed_by, double missed_by_tiles,
                                    double dispersion_arcmin, double target_size,
                                    bool is_thrown = false ) noexcept;
    static double apply_hard_to_hit_reroll( double primary_missed_by,
                                            double lucky_missed_by ) noexcept;
};

struct BlastCellPlan {
    protocol::world_coord pos;
    float force = 0.0f;
    float bash_force = 0.0f;
    int fire_intensity = 0;
    int color_tier = 0; // 0 = white (<10), 1 = yellow (<30), 2 = red (>=30)
};

struct DamagePlan {
    CombatKind kind = CombatKind::melee;
    double stance_multiplier = 1.0;
    int move_cost = 0;
    int stamina_cost = 0;
    bool can_train = false;

    static double melee_stance_multiplier( bool polearm_adjacent, bool on_ground,
                                           bool crouching, bool natural_stance,
                                           bool unarmed, bool pseudopod_grasp ) noexcept;
    static int melee_miss_move_cost( int base_move_cost, int stumble_penalty,
                                     bool has_miss_recovery ) noexcept;
    static float blast_force( float power, float distance_factor, float distance ) noexcept;
    static float blast_bash_force( float force, int empty_neighbors, bool is_fire ) noexcept;
    static double blast_non_character_damage_base( float force, double armor_bash ) noexcept;
    static int blast_fire_intensity( float force, bool random_ignite ) noexcept;
    static int blast_color_tier( float force ) noexcept;
    static int emp_deactivation_chance( int size_bucket ) noexcept;
};

struct DamageCommit {
    CombatKind kind = CombatKind::melee;
    protocol::entity_ref attacker;
    protocol::entity_ref target;
    protocol::world_coord origin;
    protocol::world_coord impact_pos;
    std::string body_part_id;
    std::string weapon_id;
    std::string ammo_id;
    std::string technique_id;
    int raw_damage = 0;
    int dealt_damage = 0;
    int moves_spent = 0;
    int noise_volume = 0;
    bool critical = false;
    bool headshot = false;
    bool target_killed = false;
    bool quiet = false;
};

enum class CombatEventKind : std::uint8_t {
    attack_missed = 0,
    attack_hit,
    projectile_impact,
    explosion_blast,
    emp_pulse,
    target_killed
};

struct CombatEvent {
    CombatEventKind kind = CombatEventKind::attack_hit;
    HitRoll hit;
    DamageCommit commit;
    std::string sound_variant;
    bool intentional = true;
};

class ICombatEventSubscriber
{
    public:
        virtual ~ICombatEventSubscriber() = default;
        virtual void on_combat_event( const CombatEvent &event ) = 0;
};

class CombatEventBus
{
    public:
        void subscribe( ICombatEventSubscriber *subscriber );
        void unsubscribe( ICombatEventSubscriber *subscriber );
        void publish( const CombatEvent &event ) const;
        std::size_t subscriber_count() const noexcept {
            return subscribers_.size();
        }
        void clear() noexcept {
            subscribers_.clear();
        }

    private:
        std::vector<ICombatEventSubscriber *> subscribers_;
};

class ScopedCombatEventSubscriber
{
    public:
        ScopedCombatEventSubscriber( CombatEventBus &bus, ICombatEventSubscriber *subscriber );
        ~ScopedCombatEventSubscriber();

        ScopedCombatEventSubscriber( const ScopedCombatEventSubscriber & ) = delete;
        ScopedCombatEventSubscriber &operator=( const ScopedCombatEventSubscriber & ) = delete;

    private:
        CombatEventBus &bus_;
        ICombatEventSubscriber *subscriber_ = nullptr;
};

CombatEventBus &default_combat_event_bus() noexcept;

} // namespace ccb::sim::combat

#endif // CATA_SRC_SIM_COMBAT_COMBAT_PIPELINE_H
