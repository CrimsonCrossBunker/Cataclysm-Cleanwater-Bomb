#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_ITEM_FIREARM_OPS_H
#define CATA_SRC_DOMAINS_ITEMS_ITEM_FIREARM_OPS_H

// Domain service declarations for item firearm, gunmod, ammo, energy, and link operations.

#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/calendar.h"
#include "core/item_fwd.h"
#include "domains/combat/damage.h"
#include "domains/items/item_types.h"
#include "domains/systems/enums.h"
#include "domains/items/gun_mode.h"
#include "domains/items/item_location.h"
#include "domains/items/item_reload.h"
#include "domains/combat/ranged.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
class Creature;
class gun_type_type;
class gunmod_location;
class item;
class item_pocket;
class map;
class optional_vpart_position;
class vehicle;
struct itype;
struct pocket_consumption_entry;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::items
{
units::energy mod_energy( item &item_self, const units::energy &qty );
item &ammo_unset( item &item_self );
bool is_maybe_melee_weapon( const item &item_self );
bool has_edged_damage( const item &item_self );
std::string dirt_symbol( const item &item_self );
std::string overheat_symbol( const item &item_self );
bool reload( item &item_self, Character &u, item_location ammo, int qty, int pocket_index = -1 );
bool allows_speedloader( const item &item_self, const itype_id &speedloader_id );
units::length barrel_length( const item &item_self );
units::length sawn_off_reduction( const item &item_self );
int attack_time( const item &item_self, const Character &you );
damage_instance base_damage_melee( const item &item_self );
damage_instance base_damage_thrown( const item &item_self );
double effective_dps( const item &item_self, const Character &guy, Creature &mon );
std::map<std::string, double> dps( const item &item_self, bool for_display, bool for_calc,
                                   const Character &guy );
double average_dps( const item &item_self, const Character &guy );
std::pair<int, int> reach_range( const item &item_self, const Character &guy );
std::pair<int, int> current_reach_range( const item &item_self, const Character &guy );
bool is_magazine_full( const item &item_self );
bool detonate( item &item_self, const tripoint_bub_ms &p, std::vector<item> &drops );
bool detonate( item &item_self, const tripoint_bub_ms &p, std::vector<item> &drops,
               const ccb::sim::WorldRuntime *world );
float damage_adjusted_gun_damage( const item &item_self, float value );
bool link_has_state( const item &item_self, link_state state );
bool link_has_states( const item &item_self, link_state source, link_state target );
std::string link_name( const item &item_self );
ret_val<void> link_to( item &item_self, const optional_vpart_position &linked_vp,
                       link_state link_type = link_state::no_link );
ret_val<void> link_to( item &item_self, const optional_vpart_position &first_linked_vp,
                       const optional_vpart_position &second_linked_vp, link_state link_type = link_state::no_link );
ret_val<void> link_to( item &item_self, vehicle &veh, const tripoint_rel_ms &mount,
                       link_state link_type = link_state::no_link );
ret_val<void> link_to( item &item_self, vehicle &veh, const point_rel_ms &mount,
                       link_state link_type = link_state::no_link );
void update_link_traits( item &item_self, const time_point &now = calendar::turn_zero );
int link_length( const item &item_self );
int max_link_length( const item &item_self );
int link_sort_key( const item &item_self );
bool reset_link( item &item_self, bool unspool_if_too_long = true, Character *p = nullptr,
                 int vpart_index = -1, bool loose_message = false,
                 tripoint_bub_ms cable_position = tripoint_bub_ms::zero );
int charge_linked_batteries( item &item_self, map &here, vehicle &linked_veh,
                             int turns_elapsed = 1 );
bool is_medical_tool( const item &item_self );
bool is_battery( const item &item_self );
bool is_vehicle_battery( const item &item_self );
units::energy fuel_energy( const item &item_self );
std::string fuel_pump_terrain( const item &item_self );
bool can_reload_with( const item &item_self, const item &ammo, bool now );
int on_wield_cost( const item &item_self, const Character &you );
void on_wield( item &item_self, Character &you, bool combat = true );
std::vector<item *> toolmods( item &item_self );
std::vector<const item *> toolmods( const item &item_self );
int shots_remaining( const item &item_self, const map &here, const Character *carrier );
int ammo_remaining_linked( const item &item_self, const map &here, const Character *carrier );
int ammo_remaining_linked( const item &item_self, const map &here );
units::energy energy_per_second( const item &item_self );
item &first_ammo( item &item_self );
const item &first_ammo( const item &item_self );
int ammo_consume( item &item_self, int qty, const tripoint_bub_ms &pos, Character *carrier );
int ammo_consume( item &item_self, int qty, map *here, const tripoint_bub_ms &pos,
                  Character *carrier );
int ammo_consume( item &item_self, int qty, map &here, const tripoint_bub_ms &pos,
                  Character *carrier );
units::energy energy_consume( item &item_self, units::energy qty, const tripoint_bub_ms &pos,
                              Character *carrier, float fuel_efficiency = -1.0 );
units::energy energy_consume( item &item_self, units::energy qty, map *here,
                              const tripoint_bub_ms &pos, Character *carrier, float fuel_efficiency = -1.0 );
int activation_consume( item &item_self, int qty, const tripoint_bub_ms &pos, Character *carrier );
bool has_ammo( const item &item_self );
bool has_ammo_data( const item &item_self );
const itype *ammo_data( const item &item_self );
const item &loaded_ammo( const item &item_self );
std::string print_ammo( const item &item_self, ammotype at, const item *gun = nullptr );
itype_id common_ammo_default( const item &item_self, bool conversion = true );
std::set<ammo_effect_str_id> ammo_effects( const item &item_self, bool with_ammo = true );
std::string ammo_sort_name( const item &item_self );
int casings_count( const item &item_self );
void casings_handle( item &item_self, const std::function<bool( item & )> &func );
bool magazine_integral( const item &item_self );
bool uses_magazine( const item &item_self );
itype_id magazine_default( const item &item_self, bool conversion = false );
std::vector<itype_id> magazines_default( const item &item_self );
std::vector<item_pocket *> all_magazine_well_pockets( item &item_self );
std::vector<const item_pocket *> all_magazine_well_pockets( const item &item_self );
void dress_magazine_wells( item &item_self, bool insert_default_mag, bool fill_with_default_ammo );
std::set<itype_id> magazine_compatible( const item &item_self );
item *magazine_current( item &item_self );
const item *magazine_current( const item &item_self );
std::vector<item *> magazines_current( item &item_self );
std::vector<const item *> magazines_current( const item &item_self );
item_pocket *pocket_by_id( item &item_self, const std::string &id );
const item_pocket *pocket_by_id( const item &item_self, const std::string &id );
int ammo_remaining_in_pocket( const item &item_self, const std::string &id );
int ammo_consume_in_pocket( item &item_self, const std::string &id, int qty, map &here,
                            const tripoint_bub_ms &pos );
bool uses_firing_requirements( const item &item_self );
bool needs_charges_to_use( const item &item_self );
const item_pocket *primary_ammo_pocket( const item &item_self );
const item_pocket *pocket_for_ammo( const item &item_self, const ammotype &at );
const item *ammo_identity_mag( const item &item_self );
bool pocket_accepts_battery( const item &item_self, const item_pocket *p );
bool pocket_is_primary_ammo( const item &item_self, const item_pocket *p );
int effective_qty( const item &item_self, const pocket_consumption_entry &e );
std::string format_consumption_requirements( const item &item_self, const std::string &method = "",
        const gun_mode_id &mode = gun_mode_id( "DEFAULT" ), int uses = 1 );
int expected_cost_per_use( const item &item_self, const std::string &method = "" );
int tool_uses_remaining( const item &item_self, map &here, const Character *carrier );
int tool_uses_remaining_local( const item &item_self );
int feasible_tool_uses( const item &item_self, int external_pool );
int available_cable_charges( const item &item_self, map &here );
int available_ups_charges( const item &item_self, const Character *carrier );
int available_bionic_charges( const item &item_self, const Character *carrier );
int consume_shots( item &item_self, const gun_mode_id &mode, int shots, map &here,
                   const tripoint_bub_ms &pos, Character *carrier );
int consume_tool_uses( item &item_self, int uses, map &here, const tripoint_bub_ms &pos,
                       Character *carrier );
int consume_one_shot( item &item_self, map &here, const tripoint_bub_ms &pos, Character *carrier );
std::vector<item *> gunmods( item &item_self );
std::vector<const item *> gunmods( const item &item_self );
std::vector<const item *> mods( const item &item_self );
std::vector<const item *> cables( const item &item_self );
item *gunmod_find( item &item_self, const itype_id &mod );
const item *gunmod_find( const item &item_self, const itype_id &mod );
item *gunmod_find_by_flag( item &item_self, const flag_id &flag );
ret_val<void> is_gunmod_compatible( const item &item_self, const item &mod );
std::map<gun_mode_id, gun_mode> gun_all_modes( const item &item_self );
gun_mode gun_get_mode( const item &item_self, const gun_mode_id &mode );
gun_mode_id gun_get_mode_id( const item &item_self );
bool gun_set_mode( item &item_self, const gun_mode_id &mode );
void gun_cycle_mode( item &item_self );
bool firing_mode_blocked( const item &item_self, const gun_mode_id &mode );
std::pair<int, int> sight_dispersion( const item &item_self, const Character &character );
ItemSoundData gun_noise( const item &item_self, bool burst = false );
bool is_silent( const item &item_self );
int gun_range( const item &item_self, const Character *p );
int gun_range( const item &item_self, bool with_ammo = true );
int gun_recoil( const item &item_self, const Character &p, bool bipod = false,
                bool ideal_strength = false );
units::mass gun_base_weight( const item &item_self );
int min_cycle_recoil( const item &item_self );
int gun_dispersion( const item &item_self, bool with_ammo = true,
                    bool with_scaling = true ); // STEP3-LEGACY-WRAPPER (LF-ONLY)
int gun_dispersion( const item &item_self, const ccb::sim::WorldRuntime *world, bool with_ammo,
                    bool with_scaling );
float gun_shot_spread_multiplier( const item &item_self );
gun_type_type gun_type( const item &item_self );
std::map < gunmod_location, int > get_mod_locations( const item &item_self );
int get_free_mod_locations( const item &item_self, const gunmod_location &location );
int get_reload_time( const item &item_self );
int get_to_hit( const item &item_self );
units::energy get_gun_energy_drain( const item &item_self );
units::energy get_gun_ups_drain( const item &item_self );
units::energy get_gun_bionic_drain( const item &item_self );
int get_min_str( const item &item_self ); // STEP3-LEGACY-WRAPPER (LF-ONLY)
int get_min_str( const item &item_self, const ccb::sim::WorldRuntime *world );
int get_min_str( const item &item_self, const Character &p );
bool process_link( item &item_self, map &here, Character *carrier, const tripoint_bub_ms &pos );
bool process_linked_item( item &item_self, Character *carrier, const tripoint_bub_ms &pos,
                          link_state required_state );
bool process_blackpowder_fouling( item &item_self, Character *carrier );
bool process_gun_cooling( item &item_self, Character *carrier );
bool process_tool( item &item_self, map &here, Character *carrier, const tripoint_bub_ms &pos );

// Firearm chamber and manual bolt-action state helpers.
bool is_open_bolt( const item &gun );
bool is_open_bolt_in_current_mode( const item &gun );
int chamber_capacity( const item &gun );
bool supports_chamber( const item &gun );
bool is_manual_bolt_action( const item &gun );
itype_id chambered_ammo_id( const item &gun );
itype_id spent_chamber_ammo_id( const item &gun );
bool has_chamber_round( const item &gun );
bool has_spent_chamber_casing( const item &gun );
int chamber_ammo_count( const item &gun );
int chamber_free_capacity( const item &gun );
int chamber_reload_space( const item &gun );
bool reload_fills_chamber( const item &gun );
bool ejects_clip_on_last_shot( const item &gun );
bool eject_empty_magazine_if_needed( item &gun, map *here, const tripoint_bub_ms &pos,
                                     Character *carrier, bool on_last_shot );
bool can_auto_feed_chamber( const item &gun );
bool has_bolt_hold_open( const item &gun );
bool is_bolt_locked_open( const item &gun );
void set_bolt_locked_open( item &gun, bool locked );
bool release_bolt_lock( item &gun, map *here, const tripoint_bub_ms &pos, Character *carrier );
void release_bolt_on_reload( item &gun, Character *who );
int chamber_topoff_allowance( const item &gun, int mag_remaining_cap );
bool can_reload_integral_with_chamber( const item &gun, const item_pocket &pocket,
                                       const item &ammo, bool now );
void set_chambered_ammo( item &gun, const itype_id &ammo_id );
void set_spent_chamber_casing( item &gun, const itype_id &ammo_id );
void clear_chamber( item &gun );
bool load_round_into_chamber( item &gun, const itype_id &ammo_id );
bool feed_chamber_from_magazine( item &gun, map *here, const tripoint_bub_ms &pos,
                                 Character *carrier );
int bolt_cycle_moves( const Character &who, const item &gun );
bool is_hammer_cocked( const item &gun );
void set_hammer_cocked( item &gun, bool cocked );
bool is_single_action_mode( const item &gun );
bool is_double_action_shot( const item &gun );
bool requires_manual_hammer_cock( const item &gun );
bool uses_auto_cock_hammer( const item &gun );
int hammer_cock_moves( const Character &who, const item &gun );
int da_dispersion_penalty( const item &gun, const Character *shooter = nullptr );
std::string format_chamber_ammo_display( const item &gun, int mag_ammo, int mag_cap,
        const std::string &ammo_label );
} // namespace ccb::domains::items

#endif // CATA_SRC_DOMAINS_ITEMS_ITEM_FIREARM_OPS_H
