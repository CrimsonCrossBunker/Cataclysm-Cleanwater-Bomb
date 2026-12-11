#pragma once

#include <map> // IWYU pragma: export

#include "domains/systems/type_id.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export

enum class creature_size : int;
struct mtype;

namespace ccb::internal::monstergenerator_split
{
const damage_type_id &damage_bash_id();
std::map<damage_type_id, int> calc_bash_skill( const mtype &t );
creature_size volume_to_size( const units::volume &vol );
void apply_monster_adjustments( mtype &mon );
void build_behavior_tree( mtype &type );
} // namespace ccb::internal::monstergenerator_split
