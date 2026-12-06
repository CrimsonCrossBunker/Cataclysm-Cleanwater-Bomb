#pragma once
#ifndef CATA_SRC_CHARACTER_ATTIRE_SPLIT_INTERNAL_H
#define CATA_SRC_CHARACTER_ATTIRE_SPLIT_INTERNAL_H

#include "domains/character/character.h" // IWYU pragma: export

class Character;
class item;

bool attire_character_controlled( const Character &ch );
bool attire_is_stackable_container_with_contents( const item &it );

#endif // CATA_SRC_CHARACTER_ATTIRE_SPLIT_INTERNAL_H
