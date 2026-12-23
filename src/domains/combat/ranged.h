#pragma once
#ifndef CATA_SRC_RANGED_H
#define CATA_SRC_RANGED_H

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/combat/damage.h"
#include "domains/items/gun_mode.h"

class Character;
class Creature;
class aim_activity_actor;
class gun_mode;
class item;
class item_location;
class map;
class spell;
class turret_data;
class vehicle;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim
enum class creature_size : int;
struct vehicle_part;

// Recoil change less or equal to this value (in MoA) stops further aiming
constexpr double MIN_RECOIL_IMPROVEMENT = 0.01;

constexpr int min_firearm_burst_rounds = 2;
constexpr int max_firearm_burst_rounds = 30;
constexpr int short_firearm_burst_rounds = 3;

constexpr bool valid_firearm_burst_rounds( int rounds )
{
    return rounds >= min_firearm_burst_rounds && rounds <= max_firearm_burst_rounds;
}

/** Inclusive round count range before ammunition or weapon faults interrupt the burst. */
std::pair<int, int> firearm_burst_round_range( int rounds, float skill );
/** AP corresponding to rounds / RPM at the character's current moves per game second. */
int firearm_burst_move_cost( int rounds, int rpm, int moves_per_second );

/** A sweep follows the shorter horizontal arc between its two endpoints. */
struct firearm_sweep {
    tripoint_bub_ms start;
    tripoint_bub_ms end;
    int speed; // 1 = fast, 2 = medium, 3 = slow

    double duration( const tripoint_bub_ms &origin ) const;
    bool contains( const tripoint_bub_ms &origin, const tripoint_bub_ms &pos,
                   double padding = 0.0 ) const;
    int rounds( const tripoint_bub_ms &origin, int rpm ) const;
    std::vector<tripoint_bub_ms> shot_targets( const tripoint_bub_ms &origin, int rpm ) const;
};

std::optional<firearm_sweep> find_firearm_sweep( const Character &shooter, map &here,
        const tripoint_bub_ms &primary, int range, int rpm, int max_rounds );
bool select_full_auto_mode( item &gun );

/** Additional aim dispersion accumulated during one continuous trigger pull. */
class firearm_burst_recoil
{
    public:
        firearm_burst_recoil( int arm_strength, float skill, int rpm );
        /** Record a shot's kick and return the recoil that carries into the next shot. */
        double after_shot( int gun_recoil );

    private:
        double opening_scale;
        double steady_scale;
        double settling_rounds;
        double opening_recoil = 0.0;
        int shots_fired = 0;
};

namespace target_handler
{
// Trajectory to target. Empty if selection was aborted or player ran out of moves
using trajectory = std::vector<tripoint_bub_ms>;

/** Generic target select without fire something */
trajectory mode_select_only( Character &you, int range,
                             const std::optional<tripoint_abs_ms> &origin = std::nullopt );

/**
 * Firing ranged weapon. This mode allows spending moves on aiming.
 */
trajectory mode_fire( Character &you, aim_activity_actor &activity );

/** Throwing item */
trajectory mode_throw( Character &you, item &relevant,
                       const std::optional<tripoint_bub_ms> &blind_from = std::nullopt, int z_range = -1 );


/** Reach attacking */
trajectory mode_reach( Character &you, item_location weapon );

/** Unarmed reach attacking */
trajectory mode_unarmed_reach( Character &you );

/** Select a manual turret shot using an owned preview gun and resource view. */
trajectory mode_turret_manual( Character &you, turret_data &turret, item &preview,
                               std::optional<firearm_sweep> *sweep = nullptr, bool reaiming = false );

/** Selecting target for turrets (when using vehicle controls) */
trajectory mode_turrets( Character &you, vehicle &veh, const std::vector<vehicle_part *> &turrets );

/** Casting a spell */
trajectory mode_spell( Character &you, spell &casting, bool no_fail, bool no_mana );
} // namespace target_handler

void practice_archery_proficiency( Character &p, const item &relevant );

int range_with_even_chance_of_good_hit( int dispersion );

/**
 * Common checks for gunmode (when firing a weapon / manually firing turret)
 * @param messages Used to store messages describing failed checks
 * @return True if all conditions are true
 */
bool gunmode_checks_common( Character &you, const map &m, std::vector<std::string> &messages,
                            const gun_mode &gmode );

/**
 * Various checks for gunmode when firing a weapon
 * @param messages Used to store messages describing failed checks
 * @return True if all conditions are true
 */
bool gunmode_checks_weapon( Character &you, const map &m, std::vector<std::string> &messages,
                            const gun_mode &gmode );

int throw_cost( const Character &c, const item &to_throw );

// check for steadiness for a given pos
double calc_steadiness( const Character &you, const item &weapon, const tripoint_bub_ms &pos,
                        double predicted_recoil );

double calculate_aim_cap( const Character &you, const tripoint_bub_ms &target );

double occupied_tile_fraction( creature_size target_size );

double projectile_target_mobility_weight( const Creature &target, const map &here,
        const Creature *attacker );

void send_ranged_attack_event( Character &attacker, Creature &target,
                               const itype_id &weapon_id, const itype_id &ammo_id,
                               bool is_thrown );

struct Target_attributes {
    int range = 1;
    double size = 0.5;
    double size_in_moa = 10800.0;
    float light = 0.0f;
    bool visible = true;
    explicit Target_attributes() = default;
    explicit Target_attributes( const ccb::sim::WorldRuntime *world, tripoint_bub_ms src,
                                tripoint_bub_ms target );
    explicit Target_attributes( int rng, double size, float l, bool can_see );
};

// === CCB_WP43_ITEMS_BRIDGE_BEGIN ===
namespace ccb::domains::items
{
gun_mode gun_current_mode( const item &item_self );
damage_instance gun_damage( const item &item_self, bool with_ammo = true, bool shot = false );
damage_instance gun_damage( const item &item_self, itype_id ammo );
skill_id gun_skill( const item &item_self );
} // namespace ccb::domains::items
// === CCB_WP43_ITEMS_BRIDGE_END ===

#endif // CATA_SRC_RANGED_H
