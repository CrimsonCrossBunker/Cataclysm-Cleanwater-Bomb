#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_INTERACTION_OPS_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_INTERACTION_OPS_H

// Stateless vehicle doors, turrets, tools, appliances, and interaction menu operations.

#include <map>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/vehicles/vehicle_types.h"
#include "domains/systems/type_id.h"

class turret_data;
class veh_menu;

struct vehicle_part_sprite;

namespace ccb::domains::vehicles::interaction
{
void open_or_close( vehicle &veh_self, map &here, int part_index, bool opening );
void lock_or_unlock( vehicle &veh_self, int part_index, bool locking );
int next_part_to_open( const vehicle &veh_self, int p, bool outside = false,
                       bool include_hood = true );
int next_part_to_close( const vehicle &veh_self, int p, bool outside = false,
                        bool include_hood = true );
int next_part_to_lock( const vehicle &veh_self, int p, bool outside = false );
int next_part_to_unlock( const vehicle &veh_self, int p, bool outside = false );
vpart_display get_display_of_tile( const vehicle &veh_self, const point_rel_ms &dp,
                                   bool rotate = true, bool include_fake = true, bool below_roof = true, bool roof = true );
vpart_display get_display_of_tile( const vehicle &veh_self, const tripoint_rel_ms &dp,
                                   bool rotate = true, bool include_fake = true, bool below_roof = true, bool roof = true );
vpart_display get_display_of_world_tile( const vehicle &veh_self,
        const tripoint_rel_ms &precalc_pos, bool rotate = true, bool include_fake = true,
        bool below_roof = true, bool roof = true );
void alarm( vehicle &veh_self, map &here );
int prepare_tool( const vehicle &veh_self, map &here, item &tool );
std::pair < const itype_id &, int > tool_ammo_available( const vehicle &veh_self, map &here,
        const itype_id &tool_type );
int run_legacy_charge_tool_uses( vehicle &veh_self, map &here, const itype_id &tool_type,
                                 int uses );
std::map < item, int > prepare_tools( const vehicle &veh_self, map &here, const vehicle_part &vp );
std::vector < vehicle_part * > turrets( vehicle &veh_self );
turret_data turret_query( vehicle &veh_self, vehicle_part &pt );
turret_data turret_query( vehicle &veh_self, map *here, const tripoint_bub_ms &pos );
turret_data turret_query( vehicle &veh_self, const tripoint_abs_ms &pos );
void turrets_set_targeting( vehicle &veh_self );
void turrets_set_mode( vehicle &veh_self );
void turrets_aim_and_fire_single( vehicle &veh_self );
bool turrets_aim_and_fire_all_manual( vehicle &veh_self, bool show_msg = false );
void turrets_override_automatic_aim( vehicle &veh_self );
int automatic_fire_turret( vehicle &veh_self, vehicle_part &pt );
void open( vehicle &veh_self, map &here, int part_index );
void close( vehicle &veh_self, map &here, int part_index );
void lock( vehicle &veh_self, int part_index );
void unlock( vehicle &veh_self, int part_index );
bool part_has_lock( const vehicle &veh_self, int part_index );
bool can_close( vehicle &veh_self, int part_index, Character &who );
bool has_security_working( const vehicle &veh_self, map &here );
bool has_active_immobilizer( const vehicle &veh_self );
void clear_immobilizer( vehicle &veh_self );
bool try_lock_with_key( vehicle &veh_self, Character &who, const tripoint_bub_ms *pos = nullptr );
void unlock( vehicle &veh_self );
void open_all_at( vehicle &veh_self, map &here, int p );
void honk_horn( const vehicle &veh_self, map &here, const Character &who );
void reload_seeds( vehicle &veh_self, map *here, const tripoint_bub_ms &pos );
void beeper_sound( const vehicle &veh_self, map &here );
void play_music( const vehicle &veh_self, map &here );
void play_chimes( const vehicle &veh_self, map &here );
void operate_planter( vehicle &veh_self, map &here );
void display_effects( vehicle &veh_self );
void operate_scoop( vehicle &veh_self, map &here );
void operate_reaper( vehicle &veh_self, map &here );
void transform_terrain( vehicle &veh_self, map &here );
void control_reactors( vehicle &veh_self, map &here );
void control_engines( vehicle &veh_self, map &here );
void control_doors( vehicle &veh_self, map &here );
void use_autoclave( vehicle &veh_self, map &here, int p );
void use_washing_machine( vehicle &veh_self, map &here, int p );
void use_dishwasher( vehicle &veh_self, map &here, int p );
void use_mws( vehicle &veh_self, map &here, int p );
void use_auto_cooker( vehicle &veh_self, map &here, int p );
void process_auto_cooker_part( vehicle &veh_self, map &here, int p );
void catch_up_auto_cooker( vehicle &veh_self, map &here, int p, const time_duration &elapsed );
void use_auto_dryer( vehicle &veh_self, map &here, int p );
void process_auto_dryer_part( vehicle &veh_self, map &here, int p );
void catch_up_auto_dryer( vehicle &veh_self, map &here, int p, const time_duration &elapsed );
void use_nl_boiler( vehicle &veh_self, map &here, int p );
void use_monster_capture( vehicle &veh_self, int part, map *here, const tripoint_bub_ms &pos );
void use_tiedown_furniture( vehicle &veh_self, int part, map *here, const tripoint_bub_ms & );
void use_harness( vehicle &veh_self, int part, map *here, const tripoint_bub_ms &pos );
void build_electronics_menu( const vehicle &veh_self, map &here, veh_menu &menu );
void build_bike_rack_menu( vehicle &veh_self, map &here, veh_menu &menu, int part );
void build_interact_menu( vehicle &veh_self, veh_menu &menu, map *here, const tripoint_bub_ms &p,
                          bool with_pickup );
void interact_with( vehicle &veh_self, map *here, const tripoint_bub_ms &p,
                    bool with_pickup = false );
item *auto_cooker_current_item( vehicle &veh_self, vehicle_part &vp );
} // namespace ccb::domains::vehicles::interaction

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_INTERACTION_OPS_H
