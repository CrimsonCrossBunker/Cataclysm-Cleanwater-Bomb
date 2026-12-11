#pragma once

#include <string> // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export

class Character;
class character_id;
class memorial_logger;

namespace cata
{
class event;
} // namespace cata

namespace ccb::internal::memorial_logger_split
{
bool dispatch_health_and_combat_event( memorial_logger &logger, const cata::event &e,
                                       const Character &player_character,
                                       character_id avatar_id );
bool dispatch_world_and_meta_event( memorial_logger &logger, const cata::event &e,
                                    character_id avatar_id, const std::string &avatar_name );
} // namespace ccb::internal::memorial_logger_split
