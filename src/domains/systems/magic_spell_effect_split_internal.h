#pragma once
#ifndef CATA_SRC_MAGIC_SPELL_EFFECT_SPLIT_INTERNAL_H
#define CATA_SRC_MAGIC_SPELL_EFFECT_SPLIT_INTERNAL_H

#include <set> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "core/map_fwd.h" // IWYU pragma: export
#include "domains/systems/magic.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

class Creature;
class spell;

namespace ccb::internal::magic_spell_effect_split
{

::map &target_map( const Creature *who );
std::set<tripoint_bub_ms> spell_effect_area( const spell &sp, const tripoint_bub_ms &target,
        const Creature &caster );
std::set<tripoint_bub_ms> spell_effect_cone_range_override(
    const ::map *here, const spell_effect::override_parameters &params,
    const tripoint_bub_ms &source, const tripoint_bub_ms &target );
void damage_targets( const spell &sp, Creature &caster,
                     const std::set<tripoint_bub_ms> &targets );
void move_items( ::map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to );
void move_field( ::map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to );

} // namespace ccb::internal::magic_spell_effect_split

#endif // CATA_SRC_MAGIC_SPELL_EFFECT_SPLIT_INTERNAL_H
