#pragma once
#ifndef CATA_SRC_DOMAINS_MOVEMENT_MOVEMENT_WALK_SUBTILE_H
#define CATA_SRC_DOMAINS_MOVEMENT_MOVEMENT_WALK_SUBTILE_H

#include <cstdint>
#include <optional>

#include "domains/systems/coordinates.h"
#include "domains/vehicles/vehicle_subtile.h"

class Character;
class map;
class vehicle;
struct walk_move_choices;

namespace ccb::sim
{
class WorldMutationLog;
} // namespace ccb::sim

namespace ccb::domains::movement::detail
{

struct SubtileWalkBoardState {
    bool has_clear_subtile = false;
    bool is_same_tile_slide = false;
    int64_t target_veh_uid = 0;
    int target_part_idx = -1;
    bool had_ctrl = false;
    int64_t old_veh_uid = 0;
    int old_part_idx = -1;
    bool old_veh_was_moving = false;
    bool pre_unboarded_old = false;
};

bool is_clear_subtile_plan( const ccb::domains::vehicles::subtile::subtile_step_plan *plan );

const ccb::domains::vehicles::subtile::subtile_step_plan *resolve_active_subtile_walk_plan(
    const Character &who, const map &here, const tripoint_bub_ms &pos,
    const tripoint_bub_ms &dest_loc, bool furniture_move,
    const ccb::domains::vehicles::subtile::subtile_step_plan *provided_plan,
    std::optional<ccb::domains::vehicles::subtile::subtile_step_plan> &fallback_plan );

bool can_share_subtile_vehicle_tile(
    map &here, const Character &who, const Character &occupant,
    const ccb::domains::vehicles::subtile::subtile_step_plan *plan );

bool check_subtile_seat_unoccupied(
    Character &who, map &here, const walk_move_choices *choices,
    const ccb::domains::vehicles::subtile::subtile_step_plan *plan );

bool subtile_destination_floor_ok(
    const map &here, const tripoint_bub_ms &dest_loc,
    const ccb::domains::vehicles::subtile::subtile_step_plan *plan );

int compute_subtile_fallback_movecost(
    const map &here, const tripoint_bub_ms &pos, const tripoint_bub_ms &dest_loc,
    const vehicle *ignored_vehicle, int modifier, bool ignore_fields,
    const ccb::domains::vehicles::subtile::subtile_step_plan &plan );

SubtileWalkBoardState prepare_subtile_walk_board_state(
    Character &who, map &here, const tripoint_bub_ms &pos,
    const ccb::domains::vehicles::subtile::subtile_step_plan *subtile_plan );

void restore_subtile_walk_on_abort(
    Character &who, map &here, const SubtileWalkBoardState &st );

void finalize_subtile_walk_board_state(
    Character &who, map &here, const SubtileWalkBoardState &st,
    const ccb::domains::vehicles::subtile::subtile_step_plan *subtile_plan,
    ccb::sim::WorldMutationLog *log );

} // namespace ccb::domains::movement::detail

#endif // CATA_SRC_DOMAINS_MOVEMENT_MOVEMENT_WALK_SUBTILE_H
