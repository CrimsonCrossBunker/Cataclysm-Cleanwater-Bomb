#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_INPUT_AVATAR_ACTION_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_INPUT_AVATAR_ACTION_UI_H

#include <optional>

#include "domains/systems/coordinates.h"
#include "domains/movement/walking.h"

class Character;
using avatar = Character;
class map;

namespace ccb::legacy_frontends::input
{

std::optional<walk_move_choices> query_walk( avatar &you, map &m, const tripoint_rel_ms &d );
void active_technique( avatar &you, map &m );
void unload( avatar &you );
void use_item_interactive( Character &you );
void plthrow_interactive( avatar &you );

} // namespace ccb::legacy_frontends::input

#endif // CATA_SRC_LEGACY_FRONTENDS_INPUT_AVATAR_ACTION_UI_H
