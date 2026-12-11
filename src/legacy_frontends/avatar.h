#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_AVATAR_H
#define CATA_SRC_LEGACY_FRONTENDS_AVATAR_H

#include <string>

#include "domains/character/character.h"
#include "domains/character/player_session_state.h"

enum class character_type : int;
enum class pool_type;

using avatar = Character;

namespace ccb::legacy_frontends
{

bool create_avatar( Character &u, character_type type, const std::string &tempname = "" );
void initialize_avatar( Character &u, character_type type );
bool load_avatar_template( Character &u, const std::string &template_name, pool_type &pool );
void save_avatar_template( const Character &u, const std::string &name, pool_type pool );
void character_to_template( const Character &u, const std::string &name );

} // namespace ccb::legacy_frontends

#endif // CATA_SRC_LEGACY_FRONTENDS_AVATAR_H
