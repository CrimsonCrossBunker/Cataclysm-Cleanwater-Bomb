#pragma once
#ifndef CATA_SRC_SUFFER_SPLIT_INTERNAL_H
#define CATA_SRC_SUFFER_SPLIT_INTERNAL_H

#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export

class Character;

namespace suffer
{
void from_sunburn( Character &you, bool severe );
void in_sunlight( Character &you );
void water_damage( Character &you );
void mutation_power( Character &you, const trait_id &mut_id );
void while_underwater( Character &you );
void while_grabbed( Character &you );
void from_addictions( Character &you );
void while_awake( Character &you, int current_stim );
void from_chemimbalance( Character &you );
void from_asthma( Character &you, int current_stim );
void from_item_dropping( Character &you );
void from_other_mutations( Character &you );
void from_radiation( Character &you );
void from_bad_bionics( Character &you );
void from_stimulants( Character &you, int current_stim );
void from_exertion( Character &you );
void without_sleep( Character &you, int sleep_deprivation );
void from_tourniquet( Character &you );
void from_nyctophobia( Character &you );
void from_artifact_resonance( Character &you, int amt );
} // namespace suffer

#endif // CATA_SRC_SUFFER_SPLIT_INTERNAL_H
