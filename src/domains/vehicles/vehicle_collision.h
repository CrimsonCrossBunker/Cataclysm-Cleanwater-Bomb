#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_COLLISION_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_COLLISION_H

// Stateless vehicle collision detection, impulse/damage propagation, and wheel-trap solvers.

#include <string>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/vehicles/vehicle_types.h"
#include "domains/systems/type_id.h"

namespace ccb::domains::vehicles::collision
{
int damage_direct( vehicle &veh_self, map &here, vehicle_part &vp, int dmg, const damage_type_id &type = damage_type_id( "pure" ) );
int break_off( vehicle &veh_self, map &here, vehicle_part &vp, int dmg );
bool explode_fuel( vehicle &veh_self, map &here, vehicle_part &vp, const damage_type_id &type );
void smash_security_system( vehicle &veh_self, map &here );
void damage_all_parts( vehicle &veh_self, float hp_percent_loss_min = 0.1f, float hp_percent_loss_max = 1.2f, float percent_of_parts_to_affect = 1.0f, point_rel_ms damage_origin = point_rel_ms::zero, float damage_size = 0 );
void smash( vehicle &veh_self, map &m, float hp_percent_loss_min = 0.1f, float hp_percent_loss_max = 1.2f, float percent_of_parts_to_affect = 1.0f, point_rel_ms damage_origin = point_rel_ms::zero, float damage_size = 0 );
void check_flats_do_rim_damage_or_sounds( vehicle &veh_self, map &here );
bool collision( vehicle &veh_self, map &here, std::vector < veh_collision > &colls, const tripoint_rel_ms &dp, bool just_detect, bool bash_floor = false );
double wheel_damage_chance_vs_item( const vehicle &veh_self, const item &it, const vehicle_part &vp_wheel );
void damage_wheel_on_item( const vehicle &veh_self, vehicle_part *vp_wheel, const item &it, std::vector < std::string > *messages );
void handle_trap( vehicle &veh_self, map *here, const tripoint_bub_ms &p, vehicle_part &vp_wheel );
int damage( vehicle &veh_self, map &here, int p, int dmg, const damage_type_id &type = damage_type_id( "bash" ), bool aimed = true );
void damage_all( vehicle &veh_self, map &here, int dmg1, int dmg2, const damage_type_id &type, const point_rel_ms &impact );
void crash_terrain_around( vehicle &veh_self, map &here );
} // namespace ccb::domains::vehicles::collision

namespace ccb::domains::vehicles
{
namespace VehicleCollision = collision;
} // namespace ccb::domains::vehicles

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_COLLISION_H
