#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_SUBTILE_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_SUBTILE_H

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/map/line.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/units.h"

class Character;
class Creature;
class map;
class vehicle;
class vpart_info;
struct vehicle_part;
struct vehicle_part_sprite;
class vpart_display;
struct veh_collision;

namespace ccb::domains::vehicles::subtile
{

struct collision_probe {
    int part_idx = -1;
    tripoint_abs_ms target_tile;
};

struct part_subtile_box {
    double min_x = 0.0;
    double max_x = 0.0;
    double min_y = 0.0;
    double max_y = 0.0;
};

struct obb_2d {
    double cx = 0.0;
    double cy = 0.0;
    double ux = 1.0;
    double uy = 0.0;
    double vx = 0.0;
    double vy = 1.0;
    double hx = 0.5;
    double hy = 0.5;
};

enum class tile_occupancy_tier : std::uint8_t {
    empty = 0,
    fringe = 1, // Low-coverage outer grazing tile; excluded from map::veh_cached_parts.
    core = 2    // Substantial occupancy or standable/door anchor; registered in veh_cached_parts.
};

struct subtile_world_tile_cell {
    std::vector<int> part_indices;      // Real part indices anchored to this world tile.
    std::uint64_t solid_mask       = 0; // 8x8 bitmap: solid obstacles (excluding open doors).
    std::uint64_t closed_door_mask = 0; // 8x8 bitmap: closed openable doors.
    std::uint64_t walkable_mask    = 0; // 8x8 bitmap: standable surfaces.
    std::uint64_t opaque_mask      = 0; // 8x8 bitmap: closed opaque geometry.
    std::uint64_t roof_mask        = 0; // 8x8 bitmap: roof / enclosed shell.
    tile_occupancy_tier tier       = tile_occupancy_tier::empty;
    std::uint8_t blocked_dirs      = 0; // 8-way edge obstruction bitmask.
    bool has_open_door             = false;
    bool has_closed_door           = false;
    bool has_standing_part         = false;
    // 4-connected supercover vision seal (broken by open doors).
    bool opaque_sealed             = false;
    // Roof/interior coverage (>=50% or covered standing floor).
    bool roof_covered              = false;
    // Free sub-cell centroid nudge X/Y in 0.01-tile units, clamped [-28, 28].
    std::int8_t nudge_x_100        = 0;
    std::int8_t nudge_y_100        = 0;
};

enum class step_verdict : std::uint8_t {
    clear = 0,
    blocked_door = 1,
    blocked_window = 2,
    blocked_solid = 3
};

struct subtile_step_plan {
    step_verdict verdict = step_verdict::clear;
    const vehicle *target_vehicle = nullptr;
    // >= 0 means stand/board on this part; -1 means exterior ground.
    int target_part_idx = -1;
    // Blocking door/window/wall part index.
    int blocker_part_idx = -1;
    // Final landing tile (may be dest + step_dir for narrow threshold).
    tripoint_bub_ms landing_tile;
    bool is_same_tile_slide = false; // Interior same-world-tile seat slide.
    bool is_vehicle_entry = false;   // Exterior -> vehicle boarding.
    bool is_vehicle_exit = false;    // Vehicle -> exterior disembark.
    bool is_threshold_step = false;  // Single-step crossing through a standalone narrow door.
};

struct step_actor_ctx {
    // Non-null for avatar/NPC; nullptr for monsters or abstract pathing.
    const Character *ch = nullptr;
    bool allow_interior_slide = true;
    bool allow_threshold_step = true;
    // Allows pathing/monsters to infer interior state without Character.
    bool assume_inside_if_on_boardable = false;
};

bool is_openable_door_part( const vpart_info &vpi );

point_rel_ms rotate_mount_to_tile( int grid_scale, const units::angle &dir,
                                   const point_rel_ms &pivot, const point_rel_ms &p );
rl_vec2d coord_translate_exact( const vehicle &veh, const units::angle &dir,
                                const point_rel_ms &pivot, const point_rel_ms &p );
point effective_sub_size( const vehicle &veh, const point_rel_ms &mount,
                          const vpart_info &vpi, const std::string &variant,
                          int mount_level = 0 );
part_subtile_box local_part_box( const vehicle &veh, const vehicle_part &vp );
obb_2d part_world_obb( const vehicle &veh, const map &here, const vehicle_part &vp,
                       const tripoint_rel_ms &dp_veh );
bool obbs_overlap( const obb_2d &a, const obb_2d &b );
bool obb_overlaps_tile( const obb_2d &box, const tripoint_abs_ms &tile );

void rebuild_world_tile_parts( vehicle &veh );
void refresh_subtile_tile_cells( vehicle &veh );
std::vector<vehicle_part_sprite> build_subtile_sprites( const vehicle &veh,
        const tripoint_rel_ms &world_rel, bool include_roof );
vpart_display get_display_of_world_tile( const vehicle &veh, const tripoint_rel_ms &precalc_pos,
        bool rotate, bool include_fake, bool below_roof, bool roof );
int part_displayed_at_world_tile( const vehicle &veh, const tripoint_rel_ms &precalc_pos,
                                  bool include_fake, bool below_roof, bool roof );

subtile_step_plan evaluate_vehicle_step(
    const map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to,
    const step_actor_ctx &ctx );
bool has_subtile_melee_barrier(
    const map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to,
    const Character *attacker_ch = nullptr, const Character *target_ch = nullptr );
bool has_subtile_opaque_barrier(
    const map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to,
    const Character *viewer_ch = nullptr, const Character *target_ch = nullptr );
bool has_nearby_subtile_boundary(
    const map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to );
bool can_climb_through_subtile_window_part( const vehicle &veh, int part_index );
std::pair<double, double> compute_fringe_nudge_at( const map &here, const tripoint_bub_ms &pos );

bool subtile_overlaps_vehicle( const vehicle &self, const vehicle &other,
                               const tripoint_rel_ms &dp_this, const map &here );
bool subtile_overlaps_point( const vehicle &self, const tripoint_abs_ms &world_tile,
                             const tripoint_rel_ms &dp_this, int part_idx );
void collect_collision_probes( const vehicle &self, const tripoint_rel_ms &dp,
                               std::vector<collision_probe> &probes, bool &empty );
void collect_subtile_vehicle_collisions( const vehicle &self, map &here,
        const tripoint_rel_ms &dp, std::vector<veh_collision> &colls, bool just_detect );
int find_subtile_roof_index( const vehicle &self, const vehicle_part &vp );
bool has_subtile_side_cover( const vehicle &self, const vehicle_part &vp,
                             const vehicle_part &roof_vp );
bool is_subtile_structure_connected( const vehicle &self, const vehicle_part &to,
                                     const vehicle_part &from, const vehicle_part &excluded );
std::vector<std::vector<int>> find_subtile_split_components( const vehicle &self,
                           const std::set<int> &exclude );
bool has_unbroken_window_guard_for_part( const vehicle &veh, int part_index );
bool has_open_cabin_window_for_part( const vehicle &veh, int part_index );
bool door_allows_melee_reach_through( const vehicle &veh, int door_part_index );
int find_vehicle_melee_blocker( const map &here, const tripoint_bub_ms &from,
                                const tripoint_bub_ms &to, const Creature *target,
                                tripoint_bub_ms &out_blocker_pos,
                                const Creature *attacker = nullptr );
bool is_melee_blocked_by_vehicle( const map &here, const tripoint_bub_ms &from,
                                  const tripoint_bub_ms &to, const Creature *target = nullptr,
                                  const Creature *attacker = nullptr );

} // namespace ccb::domains::vehicles::subtile

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_SUBTILE_H
