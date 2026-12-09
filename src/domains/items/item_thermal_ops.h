#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_ITEM_THERMAL_OPS_H
#define CATA_SRC_DOMAINS_ITEMS_ITEM_THERMAL_OPS_H

// Domain service declarations for item temperature, processing, charges, and category operations.

#include <cstdint>
#include <functional>
#include <list>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "core/item_fwd.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_wakeup.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
class item;
class map;
class relic;
struct mtype;

namespace ccb::domains::items
{
void set_countdown( item &item_self, int num_turns );
bool on_drop( item &item_self, const tripoint_bub_ms &pos, map &map, Character *dropper = nullptr );
bool allow_crafting_component( const item &item_self );
void heat_up( item &item_self );
void cold_up( item &item_self );
void set_item_temperature( item &item_self, units::temperature new_temperature );
void set_item_specific_energy( item &item_self, const units::specific_energy &specific_energy );
float get_item_thermal_energy( const item &item_self );
void reset_temp_check( item &item_self, const time_point &now = calendar::turn_zero );
bool is_smokable( const item &item_self );
bool already_used_by_player( const item &item_self, const Character &p );
void mark_as_used_by_player( item &item_self, const Character &p );
bool process( item &item_self, map &here, Character *carrier, const tripoint_bub_ms &pos, float insulation = 1, temperature_flag flag = temperature_flag::NORMAL, float spoil_multiplier_parent = 1.0f, bool watertight_container = false, bool recursive = true );
std::vector<desired_wakeup> enumerate_scheduled_wakeups( const item &item_self, const item_location &loc );
void actualize_scheduled( item &item_self, item_wakeup_kind kind, time_point now, const item_location &loc );
bool needs_processing( const item &item_self );
bool has_processing_work( const item &item_self );
int processing_speed( const item &item_self );
void process_relic( item &item_self, Character *carrier, const tripoint_bub_ms &pos );
void overwrite_relic( item &item_self, const relic &nrelic );
void set_last_temp_check( item &item_self, const time_point &pt );
void set_snippet( item &item_self, const snippet_id &id );
std::string components_to_string( const item &item_self );
uint64_t make_component_hash( const item &item_self );
bool affects_fall( const item &item_self );
int fall_damage_reduction( const item &item_self );
bool use_relic( item &item_self, Character &guy, const tripoint_bub_ms &pos );
bool getlight( const item &item_self, float &luminance, units::angle &width, units::angle &direction );
bool getlight( const item &item_self, const map &here, float &luminance, units::angle &width, units::angle &direction );
int getlight_emit( const item &item_self );
int getlight_emit( const item &item_self, const map &here );
std::string get_plant_name( const item &item_self );
std::string get_corpse_name( const item &item_self );
std::optional < ammotype > ammotype_of( const itype_id &id );
bool has_label( const item &item_self );
std::string label( const item &item_self, unsigned int quantity = 0, bool use_variant = true, bool use_cond_name = true, bool use_corpse = true );
skill_id contextualize_skill( const item &item_self, const skill_id &id );
bool use_amount_internal( item &item_self, const itype_id &it, int &quantity, std::list < item > &used, const std::function < bool( const item & ) > &filter = return_true < item > );
bool process_internal( item &item_self, map &here, Character *carrier, const tripoint_bub_ms &pos, float insulation, temperature_flag flag, float spoil_modifier, bool watertight_container );
void calc_temp( item &item_self, const units::temperature &temp, float insulation, const time_duration &time_delta );
units::specific_energy get_specific_energy_from_temperature( const item &item_self, const units::temperature &new_temperature );
void set_temp_flags( item &item_self, units::temperature new_temperature, float freeze_percentage );
bool process_corpse( item &item_self, map &here, Character *carrier, const tripoint_bub_ms &pos );
bool process_wet( item &item_self, Character *carrier, const tripoint_bub_ms &pos );
bool process_litcig( item &item_self, map &here, Character *carrier, const tripoint_bub_ms &pos );
bool process_extinguish( item &item_self, map &here, Character *carrier, const tripoint_bub_ms &pos );
bool process_fake_smoke( item &item_self, map &here, Character *carrier, const tripoint_bub_ms &pos );
bool process_fake_mill( item &item_self, map &here, Character *carrier, const tripoint_bub_ms &pos );
const mtype *get_corpse_mon( const item &item_self );
} // namespace ccb::domains::items

#endif // CATA_SRC_DOMAINS_ITEMS_ITEM_THERMAL_OPS_H
