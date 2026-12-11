#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_TOPOLOGY_OPS_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_TOPOLOGY_OPS_H

// Stateless vehicle structural topology, mounting, splitting, racking, and geometry solvers.

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/vehicles/vehicle_types.h"
#include "domains/systems/enums.h"
#include "domains/systems/ret_val.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class RemovePartHandler;
class vpart_info;
class vpart_reference;

namespace ccb::domains::vehicles::topology
{
bool has_structural_part( const vehicle &veh_self, const point &dp );
bool has_structural_part( const vehicle &veh_self, const point_rel_ms &dp );
bool has_structural_part( const vehicle &veh_self, const tripoint_rel_ms &dp );
bool is_structural_part_removed( const vehicle &veh_self );
bool is_connected( const vehicle &veh_self, const vehicle_part &to, const vehicle_part &from, const vehicle_part &excluded );
bool is_external_part( const vehicle &veh_self, map *here, const tripoint_bub_ms &part_pt );
bool is_external_part( const vehicle &veh_self, const point_rel_ms &mount );
void connect( vehicle &veh_self, map *here, const tripoint_bub_ms &source_pos, const tripoint_bub_ms &target_pos );
ret_val<void> can_mount( const vehicle &veh_self, const point_rel_ms &dp, const vpart_info &vpi );
ret_val<void> can_mount( const vehicle &veh_self, const tripoint_rel_ms &dp, const vpart_info &vpi );
ret_val<void> can_unmount( const vehicle &veh_self, const vehicle_part &vp_to_remove, bool allow_splits = false );
int install_part( vehicle &veh_self, map &here, const point_rel_ms &dp, const vpart_id &type );
int install_part( vehicle &veh_self, map &here, const tripoint_rel_ms &dp, const vpart_id &type );
int install_part( vehicle &veh_self, map &here, const point_rel_ms &dp, const vpart_id &type, item &&base );
int install_part( vehicle &veh_self, map &here, const tripoint_rel_ms &dp, const vpart_id &type, item &&base );
int install_part( vehicle &veh_self, map &here, const point_rel_ms &dp, const vpart_id &type, item &&base, std::vector<item> &installed_with );
int install_part( vehicle &veh_self, map &here, const tripoint_rel_ms &dp, const vpart_id &type, item &&base, std::vector<item> &installed_with );
int install_part( vehicle &veh_self, map &here, const point_rel_ms &dp, vehicle_part &&vp );
int install_part( vehicle &veh_self, map &here, const tripoint_rel_ms &dp, vehicle_part &&vp );
std::vector < rackable_vehicle > find_vehicles_to_rack( const vehicle &veh_self, map *here, int rack );
std::vector < unrackable_vehicle > find_vehicles_to_unrack( const vehicle &veh_self, int rack, bool only_healthy = true );
bool merge_rackable_vehicle( vehicle &veh_self, map *here, vehicle *carry_veh, const std::vector < int > &rack_parts );
bool merge_vehicle_parts( vehicle &veh_self, map *here, vehicle *veh );
bool merge_appliance_into_grid( vehicle &veh_self, map *here, vehicle &veh_target );
bool can_separate_from_grid( const vehicle &veh_self, const point_rel_ms &mount );
void separate_from_grid( vehicle &veh_self, map &here, const point_rel_ms &mount, Character &who );
bool remove_part( vehicle &veh_self, vehicle_part &vp );
bool remove_part( vehicle &veh_self, vehicle_part &vp, RemovePartHandler &handler );
void part_removal_cleanup( vehicle &veh_self, map &here );
bool do_remove_part_actual( vehicle &veh_self, map *here );
bool remove_carried_vehicle( vehicle &veh_self, map &here, const std::vector < int > &carried_parts, const std::vector < int > &racks );
bool find_and_split_vehicles( vehicle &veh_self, map &here, std::set < int > exclude );
void relocate_passengers( const vehicle &veh_self, const std::vector < Character * > &passengers );
bool split_vehicles( vehicle &veh_self, map &here, const std::vector < std::vector < int>> &new_vehs, const std::vector < vehicle * > &new_vehicles, const std::vector < std::vector < point_rel_ms>> &new_mounts, std::vector < vehicle * > *added_vehicles = nullptr );
std::optional < vpart_reference > get_remote_part( const vehicle &veh_self, map &here, const vehicle_part &vp_local );
void remove_remote_part( const vehicle &veh_self, map &here, const vehicle_part &vp_local );
int get_next_shifted_index( const vehicle &veh_self, int original_index, Character &you );
std::vector < std::vector < int>> find_lines_of_parts( const vehicle &veh_self, int part, const std::string &flag, bool only_healthy = true );
point_rel_ms coord_translate( const vehicle &veh_self, const point_rel_ms &p );
void coord_translate( const vehicle &veh_self, const units::angle &dir, const point_rel_ms &pivot, const point_rel_ms &p, tripoint_rel_ms &q );
void coord_translate( const vehicle &veh_self, tileray tdir, const point_rel_ms &pivot, const point_rel_ms &p, tripoint_rel_ms &q );
tripoint_bub_ms mount_to_tripoint( const vehicle &veh_self, map *here, const point_rel_ms &mount );
tripoint_abs_ms mount_to_tripoint_abs( const vehicle &veh_self, const point_rel_ms &mount );
tripoint_bub_ms mount_to_tripoint( const vehicle &veh_self, map *here, const tripoint_rel_ms &mount );
tripoint_abs_ms mount_to_tripoint_abs( const vehicle &veh_self, const tripoint_rel_ms &mount );
std::optional<tripoint_bub_ms> deck_transition( const vehicle &veh_self, const map &here, const tripoint_bub_ms &from, int dz );
tripoint_bub_ms mount_to_tripoint( const vehicle &veh_self, map *here, const point_rel_ms &mount, const point_rel_ms &offset );
tripoint_abs_ms mount_to_tripoint_abs( const vehicle &veh_self, const point_rel_ms &mount, const point_rel_ms &offset );
void precalc_mounts( vehicle &veh_self, int idir, const units::angle &dir, const point_rel_ms &pivot );
void shift_parts( vehicle &veh_self, map &here, const point_rel_ms &delta );
bool shift_if_needed( vehicle &veh_self, map &here );
void shed_loose_parts( vehicle &veh_self, trinary shed_cables = trinary::NONE, map *here = nullptr, const tripoint_bub_ms *dst = nullptr );
void unlink_cables( vehicle &veh_self, map &here, const point_rel_ms &mount, Character &remover, bool unlink_items = false, bool unlink_tow_cables = false, bool unlink_power_cords = false );
void unlink_cables( vehicle &veh_self, map &here, const tripoint_rel_ms &mount, Character &remover, bool unlink_items = false, bool unlink_tow_cables = false, bool unlink_power_cords = false );
void part_project_points( vehicle &veh_self, const tripoint_rel_ms &dp );
std::set < tripoint_abs_ms > get_projected_part_points( const vehicle &veh_self );
bool is_foldable( const vehicle &veh_self );
time_duration folding_time( const vehicle &veh_self );
time_duration unfolding_time( const vehicle &veh_self );
item get_folded_item( const vehicle &veh_self, map &here );
bool restore_folded_parts( vehicle &veh_self, const item &it, bool apply_damage = true );
void translate_cables( vehicle &veh_self, const tripoint_rel_ms &offset );
bounding_box get_bounding_box( vehicle &veh_self, bool use_precalc = true, bool no_fake = false );
vpart_edge_info get_edge_info( const vehicle &veh_self, const point_rel_ms &mount );
vpart_edge_info get_edge_info( const vehicle &veh_self, const tripoint_rel_ms &mount );
void remove_fake_parts( vehicle &veh_self, map &here, bool cleanup = true );
bool should_enable_fake( const vehicle &veh_self, const tripoint_rel_ms &fake_precalc, const tripoint_rel_ms &parent_precalc, const tripoint_rel_ms &neighbor_precalc );
void update_active_fakes( vehicle &veh_self );
item part_to_item( const vehicle &veh_self, map &here, const vehicle_part &vp );
item removed_part( const vehicle &veh_self, map &here, const vehicle_part &vp );
std::set < int > advance_precalc_mounts( vehicle &veh_self, const point_sm_ms &new_pos, map *here, const tripoint_bub_ms &src, const tripoint_rel_ms &dp, int ramp_offset, bool adjust_pos, std::set < int > parts_to_move );
bool level_vehicle( vehicle &veh_self, map &here );
} // namespace ccb::domains::vehicles::topology

namespace ccb::domains::vehicles
{
namespace VehicleTopology = topology;
} // namespace ccb::domains::vehicles

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_TOPOLOGY_OPS_H
