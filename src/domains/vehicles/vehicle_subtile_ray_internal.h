#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_SUBTILE_RAY_INTERNAL_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_SUBTILE_RAY_INTERNAL_H

#include <array>
#include <cstdint>
#include <utility>
#include <vector>

#include "domains/vehicles/vehicle_subtile.h"

namespace ccb::internal::vehicle_subtile
{

constexpr double subtile_walk_clearance = 0.05;
constexpr double subtile_furniture_clearance = 0.025;
constexpr double subtile_tangent_seal_units = 0.55;

enum class segment_query_mode : std::uint8_t {
    movement = 0,
    melee = 1,
    opaque = 2
};

struct segment_hit_result {
    ccb::domains::vehicles::subtile::step_verdict verdict =
        ccb::domains::vehicles::subtile::step_verdict::clear;
    int blocker_idx = -1;
    double hit_t = 1e9;
};

std::pair<double, double> world_dir_to_local( const units::angle &dir,
        const point_rel_ms &world_dir );

bool segment_hits_subtile_box( double ax, double ay, double bx, double by,
                               double cx, double cy, double hx, double hy,
                               double &t_hit, double min_t = 0.05, double max_t = 0.95 );

double interior_walk_clearance( double fx, double fy, double tx, double ty,
                                double ox, double oy, double hx, double hy,
                                double max_clear = subtile_walk_clearance );

bool mount_has_door_local( const vehicle &veh, const point_rel_ms &mount, int level );
bool mount_has_open_door_local( const vehicle &veh, const point_rel_ms &mount, int level );
bool is_intact_closed_window( const vehicle &veh, const vehicle_part &vp );

std::pair<double, double> world_tile_to_local_m( const vehicle &veh, const map &here,
        const tripoint_bub_ms &tile, bool apply_fringe_nudge );
std::pair<double, double> part_local_m( const vehicle &veh, int part_idx );

segment_hit_result trace_segment_obstacles( const vehicle &veh, int level,
        double fx, double fy, double tx, double ty,
        int skip_from, int skip_to, segment_query_mode mode );

int find_best_standing_part_at_tile( const vehicle &veh, const tripoint_rel_ms &tile_rel,
                                     int level );
int find_open_door_at_tile( const vehicle &veh, const tripoint_rel_ms &tile_rel, int level );
int find_closed_door_at_tile( const vehicle &veh, const tripoint_rel_ms &tile_rel, int level );

std::vector<const vehicle *> collect_nearby_subtile_vehicles( const map &here,
        const tripoint_bub_ms &a, const tripoint_bub_ms &b );

bool is_exterior_door_reachable( const vehicle &veh, int level,
                                 double from_lx, double from_ly, int door_idx );

std::array<point_rel_ms, 2> side_45_dirs( const point_rel_ms &dir );

} // namespace ccb::internal::vehicle_subtile

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_SUBTILE_RAY_INTERNAL_H
