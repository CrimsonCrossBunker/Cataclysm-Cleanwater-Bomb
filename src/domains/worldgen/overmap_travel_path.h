#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_TRAVEL_PATH_H
#define CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_TRAVEL_PATH_H

#include <vector>

#include "domains/systems/coordinates.h"

class Character;
class vehicle;

namespace ccb::domains::worldgen
{

bool is_overmap_travel_direct( const Character &who ) noexcept;
bool is_overmap_travel_driving( const Character &who ) noexcept;
bool is_overmap_travel_avoid_cities( const Character &who ) noexcept;
void set_overmap_travel_metadata( Character &who, bool direct, bool driving );
void set_overmap_travel_avoid_cities( Character &who, bool avoid_cities );

bool is_controlling_vehicle_for_overmap_travel( const Character &who ) noexcept;

/**
 * Resolve the effective starting OMT for overmap auto-travel or autodrive:
 * the driven vehicle's OMT when driving, otherwise who.pos_abs_omt().
 */
tripoint_abs_omt current_overmap_travel_origin( const Character &who, bool driving,
        const vehicle *explicit_veh = nullptr );

/**
 * Compute an overmap travel path from current_overmap_travel_origin(who, driving)
 * to dest stored in reverse order (front() == dest, back() == origin).
 */
std::vector<tripoint_abs_omt> build_overmap_travel_path(
    const Character &who, const tripoint_abs_omt &dest, bool driving,
    bool direct_travel = false, bool require_seen_dest = true,
    const vehicle *explicit_veh = nullptr );

enum class overmap_path_sync_result {
    no_path,
    already_at_destination,
    ready,
    unreachable
};

/**
 * Synchronize who.mind().omt_path against the character/vehicle's current OMT:
 * trims already-passed waypoints when still on the planned path, or replans from
 * the current OMT toward omt_path.front() when moved off-route after an interruption.
 */
overmap_path_sync_result sync_or_replan_overmap_travel_path(
    Character &who, bool driving, bool pop_current_origin,
    bool require_seen_dest = false, const vehicle *explicit_veh = nullptr );

/**
 * Refresh a saved overmap preview/resume route when opening the overmap UI so
 * it stays anchored at the player's current OMT instead of a previous interrupted OMT.
 */
void refresh_overmap_travel_preview_path( Character &who, bool driving );

} // namespace ccb::domains::worldgen

#endif // CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_TRAVEL_PATH_H
