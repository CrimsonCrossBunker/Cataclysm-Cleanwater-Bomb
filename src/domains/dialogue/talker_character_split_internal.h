#pragma once
#ifndef CATA_SRC_TALKER_CHARACTER_SPLIT_INTERNAL_H
#define CATA_SRC_TALKER_CHARACTER_SPLIT_INTERNAL_H

#include "item.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

class Character;
class map;

map &talker_character_target_map( const Character &who );

#endif // CATA_SRC_TALKER_CHARACTER_SPLIT_INTERNAL_H
