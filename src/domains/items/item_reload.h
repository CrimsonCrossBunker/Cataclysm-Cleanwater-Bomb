#pragma once
#ifndef CATA_SRC_ITEM_RELOAD_H
#define CATA_SRC_ITEM_RELOAD_H

#include <optional>
#include <vector>
#include <cstddef>
#include <set>
#include <string>

#include "core/item_fwd.h"
#include "domains/items/item_location.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

// Preview the same contents transition used by item::reload, without consuming
// ammunition, ejecting items, spending linkages or mutating the character/world.
// This is a prospective item, not permission to reload: callers must still
// validate ownership, access, selected ammunition and character requirements.
std::optional<item> preview_reload( const item &target, item_location ammo, int qty,
                                    int pocket_index = -1 );

// Check prospective ancestor capacities, including ammunition removed from a
// shared container. No live item or location is changed.
bool reload_would_fit( const item_location &target, item_location ammo, int qty,
                       int pocket_index = -1 );

// A local path used only while one known item tree is copied/moved. It is not
// a network identity: copied items receive new UIDs.
std::optional<std::vector<size_t>> reload_item_path( const item &root, const item &child );
item_location reload_item_at( item_location root, const std::vector<size_t> &path );

class Character;
bool query_crush_frozen_liquid( Character &who, item_location loc );
bool execute_crush_frozen_liquid( Character &who, item_location loc, bool allow_hammer );

// === CCB_WP43_ITEMS_BRIDGE_BEGIN ===
class item_category;
class map;

namespace ccb::domains::items
{
struct ItemLinkData;
bool is_money( const item &item_self );
bool is_money( const item &item_self, const std::set<ammotype> &ammo );
bool is_browsed( const item &item_self );
void set_browsed( item &item_self, bool browsed );
const item_category &get_category_shallow( const item &item_self );
const item_category &get_category_of_contents( const item &item_self, int depth = 0,
        int maxdepth = 2,
        const time_point &now = calendar::turn_zero );
int price( const item &item_self, bool practical );
int price_no_contents( const item &item_self, bool practical,
                       std::optional<int> price_override = std::nullopt );
units::volume base_volume( const item &item_self );
int damage_melee( const item &item_self, const damage_type_id &dt );
bool is_two_handed( const item &item_self, const Character &guy );
skill_id melee_skill( const item &item_self );
bool container_type_pockets_empty( const item &item_self );
bool is_watertight_container( const item &item_self );
bool is_container_empty( const item &item_self );
int get_quality( const item &item_self, const quality_id &id, bool strict_boiling = true );
bool is_stackable( const item &item_self );
void mod_charges( item &item_self, int mod );
void preserve_location( item &item_self, const tripoint_abs_ms &location );
int get_comestible_fun( const item &item_self );
bool goes_bad( const item &item_self );
double get_relative_rot( const item &item_self );
void set_relative_rot( item &item_self, double val, const time_point &now );
void set_rot( item &item_self, time_duration val );
bool is_fresh( const item &item_self );
bool is_going_bad( const item &item_self );
bool rotten( const item &item_self );
time_duration get_rot( const item &item_self );
bool conductive( const item &item_self );
float get_relative_health( const item &item_self );
ItemLinkData &link( item &item_self );
const ItemLinkData &link( const item &item_self );
bool has_link_data( const item &item_self );
bool has_no_links( const item &item_self );
bool is_food_container( const item &item_self );
bool is_ammo_container( const item &item_self );
bool is_bionic( const item &item_self );
bool is_ammo_belt( const item &item_self );
bool is_holster( const item &item_self );
bool is_map( const item &item_self );
bool is_salvageable( const item &item_self );
bool is_deployable( const item &item_self );
bool is_transformable( const item &item_self );
bool is_engine( const item &item_self );
bool is_wheel( const item &item_self );
bool is_fuel( const item &item_self );
bool is_toolmod( const item &item_self );
bool is_irremovable( const item &item_self );
bool has_temperature( const item &item_self );
bool is_reloadable( const item &item_self );
bool is_dangerous( const item &item_self );
bool is_tainted( const item &item_self );
bool is_soft( const item &item_self );
bool is_rigid( const item &item_self );
bool spill_contents( item &item_self, Character &c );
bool spill_contents( item &item_self, const tripoint_bub_ms &pos );
bool spill_contents( item &item_self, map *here, const tripoint_bub_ms &pos );
void on_pickup( item &item_self, Character &p );
bool has_relic_activation( const item &item_self );
bool set_fault( item &item_self, const fault_id &f_id, bool force = false,
                const Character *holder = nullptr, bool skip_rate_mult = false,
                const ccb::sim::WorldRuntime *world = nullptr );
void set_random_fault_of_type( item &item_self, const std::string &fault_type, bool force = false,
                               const Character *holder = nullptr, bool skip_rate_mult = false,
                               const ccb::sim::WorldRuntime *world = nullptr );
bool has_fault( const item &item_self, const fault_id &fault );
std::optional<side> covers_overlaps( const item &item_self, const item &rhs );
bool is_sided( const item &item_self );
bool is_power_armor( const item &item_self );
int max_worn( const item &item_self );
bool has_technique( const item &item_self, const matec_id &tech );
std::set<matec_id> get_techniques( const item &item_self );
void add_technique( item &item_self, const matec_id &tech );
bool remove_technique( item &item_self, const matec_id &tech );
bool uses_energy( const item &item_self );
bool is_chargeable( const item &item_self );
units::energy energy_remaining( const item &item_self, const Character *carrier = nullptr );
units::energy energy_remaining( const item &item_self, const Character *carrier, bool ignoreExternalSources );
int ammo_capacity( const item &item_self, const ammotype &ammo, bool include_linked = false );
int ammo_capacity( const item &item_self, const ammotype &ammo, bool include_linked,
                   const ccb::sim::WorldRuntime *world );
int remaining_ammo_capacity( const item &item_self );
int ammo_capacity( const item &item_self, int well_idx );
int remaining_ammo_capacity( const item &item_self, int well_idx );
int ammo_required( const item &item_self );
bool ammo_sufficient( const item &item_self, const Character *carrier, int qty = 1 );
bool ammo_sufficient( const item &item_self, const Character *carrier, const std::string &method, int qty = 1 );
bool is_firearm( const item &item_self );
bool is_upgrade( const item &item_self );
const item *get_usable_item( const item &item_self, const std::string &use_name );
item *get_usable_item( item &item_self, const std::string &use_name );
bool has_infinite_charges( const item &item_self );
time_point birthday( const item &item_self );
void set_old_owner( item &item_self, const faction_id &temp_owner );
void remove_old_owner( const item &item_self );
void remove_owner( const item &item_self );
bool is_old_owner( const item &item_self, const Character &c, bool available_to_take = false );
size_t num_item_stacks( const item &item_self );
void set_favorite( item &item_self, bool favorite );
} // namespace ccb::domains::items
// === CCB_WP43_ITEMS_BRIDGE_END ===

#endif // CATA_SRC_ITEM_RELOAD_H
