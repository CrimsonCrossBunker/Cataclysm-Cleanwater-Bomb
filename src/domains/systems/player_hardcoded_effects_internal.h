#pragma once
#ifndef CATA_SRC_PLAYER_HARDCODED_EFFECTS_INTERNAL_H
#define CATA_SRC_PLAYER_HARDCODED_EFFECTS_INTERNAL_H

#include "domains/character/character.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export

class Character;
class effect;

namespace ccb::internal::hardcoded_effects_split
{

void eff_fun_onfire( Character &u, const effect &it, bodypart_id bp );
void eff_fun_spores( Character &u, effect &it );
void eff_fun_antifungal( Character &u, effect & );
void eff_fun_fake_common_cold( Character &u, effect & );
void eff_fun_fake_flu( Character &u, effect & );
void eff_fun_fungus( Character &u, effect &it );
void eff_fun_rat( Character &u, effect &it );
void eff_fun_bleed( Character &u, effect &it );
void eff_fun_hallu( Character &u, effect &it );
void eff_fun_cold( Character &u, effect &it );
void eff_fun_hot( Character &u, effect &it );
void eff_fun_frostbite( Character &u, effect &it );
void eff_fun_teleglow( Character &u, effect &it );
void eff_fun_datura( Character &u, effect &it );
void eff_fun_hypovolemia( Character &u, effect &it );
void eff_fun_redcells_anemia( Character &u, effect &it );
void eff_fun_sleep( Character &u, effect &it );

} // namespace ccb::internal::hardcoded_effects_split

#endif // CATA_SRC_PLAYER_HARDCODED_EFFECTS_INTERNAL_H
