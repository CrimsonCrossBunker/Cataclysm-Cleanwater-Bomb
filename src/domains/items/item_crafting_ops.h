#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_ITEM_CRAFTING_OPS_H
#define CATA_SRC_DOMAINS_ITEMS_ITEM_CRAFTING_OPS_H

// Domain service declarations for item crafting, ownership, flags, spoilage, and degradation operations.

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "core/item_fwd.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_result_state.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/systems/enums.h"
#include "domains/items/item_components.h"
#include "domains/items/item_reload.h"
#include "domains/character/proficiency.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
class enchant_cache;
class enchantment;
class item;
class map;
class recipe;
struct fire_data;
struct item_comp;
struct itype;
struct mtype;
struct requirement_data;
struct use_function;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace enchant_vals
{
enum class mod : int;
} // namespace enchant_vals

namespace ccb::domains::items
{
void force_set_damage( item &item_self, int qty );
const mtype *get_mtype( const item &item_self );
void set_mtype( item &item_self, const mtype *m );
std::string degradation_symbol( const item &item_self );
nc_color get_fault_color( const item &item_self, nc_color base_color );
float simulate_burn( const item &item_self, fire_data &frd,
                     const ccb::sim::WorldRuntime *world = nullptr );
bool burn( item &item_self, fire_data &frd, const time_point &now,
           const ccb::sim::WorldRuntime *world = nullptr );
bool display_stacked_with( const item &item_self, const item &rhs, bool check_components = false );
#ifndef CATA_ITEM_SAME_FOR_RLE_DECLARED
    #define CATA_ITEM_SAME_FOR_RLE_DECLARED
    bool same_for_rle( const item &item_self, const item &rhs );
#endif
/**
 * Compare item state against a saved snapshot without rejecting items
 * that intentionally never stack (such as in-progress crafts or disassemblies).
 */
bool same_snapshot( const item &item_self, const item &rhs, int depth = 0, int maxdepth = 999 );
bool can_combine( const item &item_self, const item &rhs );
bool merge_charges( item &item_self, const item &rhs );
float calc_hourly_rotpoints_at_temp( const item &item_self, const units::temperature &temp );
void calc_rot( item &item_self, units::temperature temp, float spoil_modifier,
               const time_duration &time_delta );
double get_relative_rot_after( const item &item_self, units::temperature temp, float spoil_modifier,
                               const time_duration &time_delta );
void calc_rot_while_processing( item &item_self, time_duration processing_duration );
bool process_temperature_rot( item &item_self, float insulation, const tripoint_bub_ms &pos,
                              map &here, Character *carrier, temperature_flag flag = temperature_flag::NORMAL,
                              float spoil_modifier = 1.0f, bool watertight_container = false );
time_duration get_shelf_life( const item &item_self );
double max_components_relative_rot( const item &item_self );
void randomize_rot( item &item_self, const time_point &now,
                    const ccb::sim::WorldRuntime *world = nullptr );
int spoilage_sort_order( const item &item_self, float base_spoil_multiplier = 1.0f );
bool has_rotten_away( const item &item_self );
void apply_freezerburn( item &item_self );
void mod_rot( item &item_self, const time_duration &val );
bool will_explode_in_fire( const item &item_self );
const material_type &get_random_material( const item &item_self,
        const ccb::sim::WorldRuntime *world = nullptr );
const material_type &get_base_material( const item &item_self );
bool can_repair_with( const item &item_self, const material_id &mat_ident );
std::vector<item_comp> get_uncraft_components( const item &item_self );
bool flammable( const item &item_self, int threshold = 0 );
void rand_degradation( item &item_self, const ccb::sim::WorldRuntime *world = nullptr );
bool activation_success( const item &item_self, const ccb::sim::WorldRuntime *world = nullptr );
float damage_adjusted_melee_weapon_damage( const item &item_self, float value,
        const damage_type_id &dt );
int repairable_levels( const item &item_self );
bool mod_damage( item &item_self, int qty, const Character *holder = nullptr );
bool inc_damage( item &item_self, const Character *holder = nullptr );
std::string damage_indicator( const item &item_self );
std::string durability_indicator( const item &item_self, bool include_intact = false );
std::set<itype_id> repaired_with( const item &item_self );
bool is_disassemblable( const item &item_self );
bool is_same_relic( const item &item_self, item const &rhs );
bool is_same_temperature( const item &item_self, item const &rhs );
bool is_identifiable( const item &item_self );
bool is_broken_on_active( const item &item_self );
std::string get_book_skill( const item &item_self );
float get_specific_heat_liquid( const item &item_self );
float get_specific_heat_solid( const item &item_self );
float get_latent_heat( const item &item_self );
units::temperature get_freeze_point( const item &item_self );
std::set<fault_id> faults_potential( const item &item_self );
std::set<fault_id> faults_potential_of_type( const item &item_self, const std::string &fault_type );
int wheel_area( const item &item_self );
bool can_use_relic( const item &item_self, const Character &guy );
bool has_relic_recharge( const item &item_self );
void remove_var( item &item_self, const std::string &key );
void clear_vars( item &item_self );
bool remove_fault( item &item_self, const fault_id &fault_id );
void remove_single_fault_of_type( item &item_self, const std::string &fault_type );
bool can_have_fault( item &item_self, const fault_id &f_id );
std::string get_fault_description( const item &item_self, const fault_id &f_id );
bool has_fault_of_type( const item &item_self, const std::string &fault_type );
bool has_fault_flag( const item &item_self, const std::string &searched_flag );
book_proficiency_bonuses get_book_proficiency_bonuses( const item &item_self );
int pages_in_book( const itype &type );
int get_chapters( const item &item_self );
int get_remaining_chapters( const item &item_self, const Character &u );
void mark_chapter_as_read( item &item_self, Character &u );
std::set<recipe_id> get_saved_recipes( const item &item_self );
void set_saved_recipes( item &item_self, const std::set<recipe_id> &recipes );
void generate_recipes( item &item_self, const ccb::sim::WorldRuntime *world = nullptr );
std::vector<std::pair<const recipe *, int>> get_available_recipes( const item &item_self,
        const Character &u );
std::vector<const item *> softwares( const item &item_self );
std::vector<const item *> ebooks( const item &item_self );
time_duration age( const item &item_self, const time_point &now );
void set_age( item &item_self, const time_duration &age, const time_point &now );
void set_birthday( item &item_self, const time_point &bday );
void handle_pickup_ownership( item &item_self, Character &c );
std::string get_old_owner_name( const item &item_self, const ccb::sim::WorldRuntime *world );
std::string get_owner_name( const item &item_self, const ccb::sim::WorldRuntime *world );
void validate_ownership( const item &item_self );
void validate_ownership( const item &item_self, const ccb::sim::WorldRuntime *world );
const recipe &get_making( const item &item_self );
int get_making_batch_size( const item &item_self );
int get_next_failure_point( const item &item_self );
void set_next_failure_point( item &item_self, const Character &crafter );
bool handle_craft_failure( item &item_self, Character &crafter, bool prompt_continue = true );
requirement_data get_continue_reqs( const item &item_self );
void inherit_flags( item &item_self, const item &parent, const recipe &making );
void inherit_flags( item &item_self, const item_components &parents, const recipe &making );
void set_tools_to_continue( item &item_self, bool value );
bool has_tools_to_continue( const item &item_self );
void set_step_tool_allocs( item &item_self,
                           const std::vector < std::vector < step_tool_alloc>> &allocs );
const std::vector < std::vector < step_tool_alloc>> &get_step_tool_allocs( const item &item_self );
int get_current_step( const item &item_self );
void set_current_step( item &item_self, int step );
double get_step_progress( const item &item_self );
void set_step_progress( item &item_self, double progress );
void mod_step_progress( item &item_self, double delta );
const std::vector < attention_plan > &get_step_plans( const item &item_self );
void set_step_plans( item &item_self, std::vector < attention_plan > plans );
time_point get_passive_started_at( const item &item_self );
void set_passive_started_at( item &item_self, time_point t );
time_point get_ready_at( const item &item_self );
void set_ready_at( item &item_self, time_point t );
time_point get_alarm_at( const item &item_self );
void set_alarm_at( item &item_self, time_point t );
time_point get_fail_at( const item &item_self );
void set_fail_at( item &item_self, time_point t );
time_point get_pause_started_at( const item &item_self );
void set_pause_started_at( item &item_self, time_point t );
time_point get_saved_ready_at( const item &item_self );
void set_saved_ready_at( item &item_self, time_point t );
time_point get_saved_alarm_at( const item &item_self );
void set_saved_alarm_at( item &item_self, time_point t );
time_point get_saved_fail_at( const item &item_self );
void set_saved_fail_at( item &item_self, time_point t );
time_point get_env_check_at( const item &item_self );
void set_env_check_at( item &item_self, time_point t );
character_id get_crafter_id( const item &item_self );
craft_result_state &get_craft_results( item &item_self );
const craft_result_state &get_craft_results( const item &item_self );
void set_crafter_id( item &item_self, character_id id );
int get_passive_start_counter( const item &item_self );
void set_passive_start_counter( item &item_self, int c );
int get_passive_end_counter( const item &item_self );
void set_passive_end_counter( item &item_self, int c );
bool is_awaiting_collection( const item &item_self );
void set_awaiting_collection( item &item_self, bool v );
const std::vector < craft_reservation::binding > &get_reservations( const item &item_self );
void set_reservations( item &item_self, std::vector < craft_reservation::binding > b );
std::optional < tripoint_abs_ms > get_reserved_tile( const item &item_self );
void set_reserved_tile( item &item_self, std::optional < tripoint_abs_ms > tile );
int64_t reservation_owner_token( item &item_self, const ccb::sim::WorldRuntime *world = nullptr );
int64_t peek_reservation_owner_token( const item &item_self );
void bind_item_world( item &item_self, const ccb::sim::WorldRuntime *world );
time_point get_reservation_expiry( const item &item_self );
void set_reservation_expiry( item &item_self, time_point t );
uint8_t get_reservation_search_attempts( const item &item_self );
void set_reservation_search_attempts( item &item_self, uint8_t n );
uint64_t get_reservation_pool_fingerprint( const item &item_self );
void set_reservation_pool_fingerprint( item &item_self, uint64_t f );
uint8_t get_reservation_pause_reason( const item &item_self );
void set_reservation_pause_reason( item &item_self, uint8_t r );
std::vector < enchant_cache > get_proc_enchantments( const item &item_self );
std::vector < enchantment > get_defined_enchantments( const item &item_self );
double calculate_by_enchantment_wield( const item &item_self, const Character &owner, double modify,
                                       enchant_vals::mod value, bool round_value = false );
int get_recursive_disassemble_moves( const item &item_self, const Character &guy );
const use_function *get_use_internal( const item &item_self, const std::string &use_name );
void update_inherited_flags( item &item_self );
void update_prefix_suffix_flags( item &item_self );
void update_prefix_suffix_flags( item &item_self, const flag_id &flag );
void inherit_rot_from_components( item &item_self, item &it );
bool process_decay_in_air( item &item_self, map &here, Character *carrier,
                           const tripoint_bub_ms &pos, int max_air_exposure_hours, time_duration time_delta );
} // namespace ccb::domains::items

#endif // CATA_SRC_DOMAINS_ITEMS_ITEM_CRAFTING_OPS_H
