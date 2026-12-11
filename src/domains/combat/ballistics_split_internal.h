#pragma once
#ifndef CATA_SRC_BALLISTICS_SPLIT_INTERNAL_H
#define CATA_SRC_BALLISTICS_SPLIT_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <set> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export

class map;
struct dealt_projectile_attack;
struct projectile;

namespace ccb::internal::ballistics_split
{

const map &resolve_bubble_map( const map *here );
void drop_or_embed_projectile( map *here, const dealt_projectile_attack &attack,
                               projectile &proj_arg, bool is_thrown );
size_t blood_trail_len( int damage );
void play_beam_vfx( const map &here, const tripoint_bub_ms &source, const tripoint_bub_ms &impact,
                    const std::set<ammo_effect_str_id> &fx );
void play_tracer_vfx( const map &here, const tripoint_bub_ms &source, const tripoint_bub_ms &impact );
void play_impact_spark_vfx( const map &here, const tripoint_bub_ms &impact );

} // namespace ccb::internal::ballistics_split

#endif // CATA_SRC_BALLISTICS_SPLIT_INTERNAL_H
