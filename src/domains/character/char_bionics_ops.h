#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHAR_BIONICS_OPS_H
#define CATA_SRC_DOMAINS_CHARACTER_CHAR_BIONICS_OPS_H

// Domain service declarations for Character bionics operations.

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "core/character_fwd.h"
#include "domains/character/character_types.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/units.h"

class item;
class map;
class monster;
class vehicle;
struct bionic;
struct itype;

namespace ccb::domains::character
{
int get_arms_power_use( const Character &char_self );
int get_legs_power_use( const Character &char_self );
float get_arms_stam_mult( const Character &char_self );
float get_legs_stam_mult( const Character &char_self );
void recalc_limb_energy_usage( Character &char_self );
float bionic_armor_bonus( const Character &char_self, const bodypart_id &bp,
                          const damage_type_id &dt );
bool has_bionic_with_flag( const Character &char_self, const json_character_flag &flag );
bool any_body_part_type_has_flag( const json_character_flag &flag );
bool has_bodypart_with_flag( const Character &char_self, const json_character_flag &flag );
int count_bionic_with_flag( const Character &char_self, const json_character_flag &flag );
int count_bodypart_with_flag( const Character &char_self, const json_character_flag &flag );
int count_flag( const Character &char_self, const json_character_flag &flag );
bionic *bionic_by_invlet( Character &char_self, int ch );
std::vector<bionic_id> get_bionics( const Character &char_self );
void update_last_bionic_uid( const Character &char_self );
bionic_uid generate_bionic_uid( const Character &char_self );
bool has_active_bionic( const Character &char_self, const bionic_id &b );
bool has_any_bionic( const Character &char_self );
std::vector<bionic_id> get_bionic_fueled_with_muscle( const Character &char_self );
std::vector<bionic_id> get_fueled_bionics( const Character &char_self );
bionic_id get_remote_fueled_bionic( const Character &char_self );
std::vector<item *> get_bionic_fuels( Character &char_self, const bionic_id &bio );
std::vector<item *> get_cable_ups( Character &char_self );
std::vector<item *> get_cable_solar( Character &char_self );
std::vector<vehicle *> get_cable_vehicle( const Character &char_self );
bool is_using_bionic_weapon( const Character &char_self );
void force_bionic_deactivation( Character &char_self, bionic &bio );
bionic &bionic_at_index( Character &char_self, int i );
void clear_bionics( Character &char_self );
int get_used_bionics_slots( const Character &char_self, const bodypart_id &bp );
int get_total_bionics_slots( const Character &char_self, const bodypart_id &bp );
int get_free_bionics_slots( const Character &char_self, const bodypart_id &bp );
/** Slots granted by mutations that ignore body part limits. */
int get_universal_bionic_slots( const Character &char_self );
/** Universal slots already consumed by overfilled body parts. */
int get_used_universal_bionic_slots( const Character &char_self );
/** Universal slots still available for any body part. */
int get_free_universal_bionic_slots( const Character &char_self );
bool has_enough_anesth( const Character &char_self, const itype &cbm, Character &patient );
bool has_enough_anesth( const Character &char_self, const itype &cbm );
void consume_anesth_requirement( Character &char_self, const itype &cbm, Character &patient );
bool has_installation_requirement( const Character &char_self, const bionic_id &bid );
void consume_installation_requirement( Character &char_self, const bionic_id &bid );
void introduce_into_anesthesia( Character &char_self, const time_duration &duration,
                                Character &installer, bool needs_anesthesia );
float env_surgery_bonus( const Character &char_self, int radius );
float bionics_adjusted_skill( const Character &char_self, bool autodoc, int skill_level = -1 );
int bionics_pl_skill( const Character &char_self, bool autodoc, int skill_level = -1 );
bool can_install_bionics( const Character &char_self, const itype &type, Character &installer,
                          bool autodoc = false, int skill_level = -1 );
ret_val<void> is_installable( const Character &char_self, const item *it, bool by_autodoc );
std::map<bodypart_id, int> bionic_installation_issues( const Character &char_self,
        const bionic_id &bioid );
void bionics_install_failure( Character &char_self, const bionic_id &bid,
                              const std::string &installer, int difficulty, int success, float adjusted_skill,
                              const tripoint_bub_ms &patient_pos );
bool can_uninstall_bionic( const Character &char_self, const bionic &bio, Character &installer,
                           bool autodoc = false, int skill_level = -1 );
bool uninstall_bionic( Character &char_self, const bionic &bio, Character &installer,
                       bool autodoc = false, int skill_level = -1 );
void perform_uninstall( Character &char_self, const bionic &bio, int difficulty, int success,
                        int pl_skill );
void bionics_uninstall_failure( Character &char_self, int difficulty, int success,
                                float adjusted_skill );
void roll_critical_bionics_failure( Character &char_self, const bodypart_id &bp );
bool uninstall_bionic( Character &char_self, const bionic &bio, monster &installer,
                       Character &patient, float adjusted_skill );
void bionics_uninstall_failure( Character &char_self, monster &installer, Character &patient,
                                int difficulty, int success, float adjusted_skill );
void heat_emission( Character &char_self, const bionic &bio, units::energy fuel_energy );
float get_effective_efficiency( const Character &char_self, const bionic &bio,
                                float fuel_efficiency );
void mod_power_level( Character &char_self, const units::energy &npower );
void mod_max_power_level_modifier( Character &char_self, const units::energy &npower_max );
void set_max_power_level( Character &char_self, const units::energy &capacity );
void set_max_power_level_modifier( Character &char_self, const units::energy &capacity );
void update_bionic_power_capacity( Character &char_self );
bool is_max_power( const Character &char_self );
bool has_power( const Character &char_self );
bool enough_power_for( const Character &char_self, const bionic_id &bid );
bool is_rad_immune( const Character &char_self );
bool is_knockdown_immune( const Character &char_self );
units::mass bionics_weight( const Character &char_self );
void burn_energy_arms( Character &char_self, int mod );
void burn_energy_legs( Character &char_self, int mod );
void burn_energy_all( Character &char_self, int mod );
bionic_uid get_weapon_bionic_uid( const Character &char_self );
void process_bionic( Character &char_self, bionic &bio );
ret_val<void> can_deactivate_bionic( const Character &char_self, bionic &bio,
                                     bool eff_only = false );
bool install_bionics( Character &char_self, const itype &type, Character &installer,
                      bool autodoc = false, int skill_level = -1 );
bool install_bionics( Character &char_self, const itype &type, Character &installer,
                      bool autodoc, int skill_level, const std::optional<item> &source_item );
void perform_install( Character &char_self, const bionic_id &bid, bionic_uid upbio_uid,
                      int difficulty, int success, int pl_skill,
                      const std::string &installer_name, const std::vector<trait_id> &trait_to_rem,
                      const tripoint_bub_ms &patient_pos );
void perform_install( Character &char_self, const bionic_id &bid, bionic_uid upbio_uid,
                      int difficulty, int success, int pl_skill,
                      const std::string &installer_name, const std::vector<trait_id> &trait_to_rem,
                      const tripoint_bub_ms &patient_pos, const std::optional<item> &source_item );
bool has_max_power( const Character &char_self );
} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_CHAR_BIONICS_OPS_H
