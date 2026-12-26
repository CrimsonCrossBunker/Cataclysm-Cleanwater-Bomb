#pragma once
#ifndef CATA_SRC_MONSTERGENERATOR_INTERNAL_H
#define CATA_SRC_MONSTERGENERATOR_INTERNAL_H

#include <map> // IWYU pragma: export

#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export

enum class creature_size : int;
class JsonObject;
struct mtype;

namespace ccb::internal::monstergenerator_split
{
const damage_type_id &damage_bash_id();
std::map<damage_type_id, int> calc_bash_skill( const mtype &t );
creature_size volume_to_size( const units::volume &vol );
void apply_monster_adjustments( mtype &mon );
void build_behavior_tree( mtype &type );
void load_mtype_upgrades_and_reproduction( mtype &mon, const JsonObject &jo );
} // namespace ccb::internal::monstergenerator_split

#endif // CATA_SRC_MONSTERGENERATOR_INTERNAL_H
