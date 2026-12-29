#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_SUBTILE_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_SUBTILE_H

#include <optional>
#include <set>
#include <string>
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
std::vector<vehicle_part_sprite> build_subtile_sprites( const vehicle &veh,
        const tripoint_rel_ms &world_rel, bool include_roof );
vpart_display get_display_of_world_tile( const vehicle &veh, const tripoint_rel_ms &precalc_pos,
        bool rotate, bool include_fake, bool below_roof, bool roof );
int part_displayed_at_world_tile( const vehicle &veh, const tripoint_rel_ms &precalc_pos,
                                  bool include_fake, bool below_roof, bool roof );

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
