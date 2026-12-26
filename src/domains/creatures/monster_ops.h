#pragma once
#ifndef CATA_SRC_DOMAINS_CREATURES_MONSTER_OPS_H
#define CATA_SRC_DOMAINS_CREATURES_MONSTER_OPS_H

// Domain service declarations for Monster capabilities, movement, bash, anger, and death operations.

#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "core/monster_fwd.h"
#include "domains/character/bodypart.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"

class item;
class map;
struct monster_plan;

namespace ccb::domains::creatures
{
std::vector<material_id> get_absorb_material( const monster &mon );
std::vector<material_id> get_no_absorb_material( const monster &mon );
float get_mountable_weight_ratio( const monster &mon );
std::string name_with_armor( const monster &mon );
nc_color color_with_effects( const monster &mon );
bool can_climb_vehicle_window( const monster &mon, const map &here, const tripoint_bub_ms &p );
/** @returns dig skill. -1 if unable */
int dig_skill( const monster &mon );
/** @returns dig modifier. -1 if unable */
int get_dig_mod( const monster &mon );
/** @returns climb skill. -1 if unable */
int climb_skill( const monster &mon );
/** @returns climb modifier. -1 if unable */
int get_climb_mod( const monster &mon );
/** @returns swim skill. -1 if unable */
int swim_skill( const monster &mon );
/** @returns swim modifier. -1 if unable */
int get_swim_mod( const monster &mon );
bool shearable( const monster &mon );
bool is_pet_follow( const monster &mon );
bool has_intelligence( const monster &mon );
float weakpoint_skill( const monster &mon );
std::string get_effect_status( const monster &mon );

bool mating_angry( const monster &mon );
void anger_hostile_seen( monster &mon, const monster_plan &mon_plan );
void anger_mating_season( monster &mon, const monster_plan &mon_plan );
void anger_cub_threatened( monster &mon, monster_plan &mon_plan );
void shove_vehicle( monster &mon, const tripoint_bub_ms &remote_destination,
                    const tripoint_bub_ms &nearby_destination );
bool is_aquatic_danger( const monster &mon, const tripoint_bub_ms &at_pos );
bool die_if_drowning( monster &mon, const tripoint_bub_ms &at_pos, int chance = 1 );
tripoint_bub_ms scent_move( monster &mon );
int calc_movecost( const monster &mon, const map &here, const tripoint_bub_ms &f,
                   const tripoint_bub_ms &t, bool force = false );
bool bash_at( monster &mon, const tripoint_bub_ms &p );
bool push_to( monster &mon, const tripoint_bub_ms &p, int boost, size_t depth );
std::map<damage_type_id, int> bash_skill( const monster &mon );
std::map<damage_type_id, int> bash_estimate( const monster &mon );
std::map<damage_type_id, int> group_bash_skill( monster &mon, const tripoint_bub_ms &target );
void stumble_voluntary( monster &mon );
void stumble_involuntary( monster &mon );

void add_grab( monster &mon, bodypart_str_id bp );
void remove_grab( monster &mon, bodypart_str_id bp );
void drop_items_on_death( const monster &mon, map *here, item *corpse );
void spawn_dissectables_on_death( const monster &mon, item *corpse );
bool make_fungus( monster &mon );
void make_ally( monster &mon, const monster &z );
} // namespace ccb::domains::creatures

#endif // CATA_SRC_DOMAINS_CREATURES_MONSTER_OPS_H
