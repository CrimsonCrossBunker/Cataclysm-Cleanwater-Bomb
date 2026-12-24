#pragma once
#ifndef CATA_SRC_DOMAINS_COMBAT_RANGED_TARGET_MODES_H
#define CATA_SRC_DOMAINS_COMBAT_RANGED_TARGET_MODES_H

#include <optional>
#include <vector>

#include "domains/systems/coordinates.h"

class Character;
class aim_activity_actor;
class item;
class spell;
class turret_data;
class vehicle;
struct firearm_sweep;
struct vehicle_part;

namespace ccb::domains::combat
{

/**
 * Pure L1 transient context exposed via WorldRuntime::active_choice_context()
 * during target_handler::mode_* queries so an interactive L3 presenter can
 * open the full mode-specific target_ui and hand back the full 3D / offset
 * trajectory without introducing any L1 -> L3 dependency.
 */
struct ActiveTargetUiContext {
    Character *you = nullptr;
    aim_activity_actor *aim_activity = nullptr;
    item *relevant = nullptr;
    turret_data *turret = nullptr;
    std::optional<firearm_sweep> *sweep_out = nullptr;
    vehicle *veh = nullptr;
    const std::vector<vehicle_part *> *vturrets = nullptr;
    spell *casting = nullptr;
    int range = 0;
    std::optional<tripoint_abs_ms> origin;
    int sling_moves = 0;
    bool blind_throw = false;
    bool no_fail = false;
    bool no_mana = false;
    bool reaiming = false;
    bool has_trajectory = false;
    std::vector<tripoint_bub_ms> trajectory;
};

} // namespace ccb::domains::combat

namespace target_handler
{
// Internal target mode for trajectories starting at a held creature's cell.
std::vector<tripoint_bub_ms> mode_select_only( Character &you, int range,
        const tripoint_abs_ms &origin );
}

#endif // CATA_SRC_DOMAINS_COMBAT_RANGED_TARGET_MODES_H
