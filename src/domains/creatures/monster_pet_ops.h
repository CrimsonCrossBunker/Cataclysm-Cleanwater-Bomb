#pragma once
#ifndef CATA_SRC_DOMAINS_CREATURES_MONSTER_PET_OPS_H
#define CATA_SRC_DOMAINS_CREATURES_MONSTER_PET_OPS_H

// Domain service declarations for Monster pet equipment, cargo, and mech power operations.

#include <optional>
#include <vector>

#include "core/monster_fwd.h"
#include "domains/creatures/pet_slot.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_fwd.h"
#include "domains/systems/value_ptr.h"

class Character;
class item;

namespace ccb::domains::creatures
{
const item *get_pet_equipment( const monster &mon, const pet_slot_id &slot );
item *get_pet_equipment( monster &mon, const pet_slot_id &slot );
const item *get_pet_storage( const monster &mon );
item *get_pet_storage( monster &mon );
std::vector<const item *> get_pet_storages( const monster &mon );
std::vector<item *> get_pet_storages( monster &mon );
const item *find_pet_storage( const monster &mon, const item &cargo );
item *find_pet_storage( monster &mon, const item &cargo );
std::optional<pet_slot_id> get_pet_storage_slot( const monster &mon );
int pet_storage_count( const monster &mon );
bool has_pet_equipment( const monster &mon, const pet_slot_id &slot );
bool pet_slot_available( const monster &mon, const pet_slot_id &slot );
bool equip_pet_equipment( monster &mon, const pet_slot_id &slot, const item &equipment );
cata::value_ptr<item> remove_pet_equipment( monster &mon, const pet_slot_id &slot );
int pet_equipment_mount_threshold_delta( const monster &mon );
double pet_equipment_melee_hit_multiplier( const monster &mon );
double pet_equipment_melee_damage_multiplier( const monster &mon );
double pet_equipment_fear_multiplier( const monster &mon );
double pet_equipment_spook_multiplier( const monster &mon );
double pet_equipment_mounted_move_cost_multiplier( const monster &mon );

units::mass get_carried_weight( const monster &mon );
units::mass get_load_weight( const monster &mon, const Character *rider = nullptr );
units::volume get_carried_volume( const monster &mon );
void move_special_item_to_inv( monster &mon, cata::value_ptr<item> &it );

int get_worn_armor_val( const monster &mon, const damage_type_id &dt );

/**
 * Consume UPS from mech battery.
 * @param amt amount of energy to consume. Is rounded down to kJ precision. Do not use negative values.
 * @return Actual amount of energy consumed
 */
units::energy use_mech_power( monster &mon, units::energy amt );
bool check_mech_powered( const monster &mon );
int mech_str_addition( const monster &mon );
} // namespace ccb::domains::creatures

#endif // CATA_SRC_DOMAINS_CREATURES_MONSTER_PET_OPS_H
