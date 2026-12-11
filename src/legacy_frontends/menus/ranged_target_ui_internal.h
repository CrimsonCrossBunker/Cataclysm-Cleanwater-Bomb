#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_RANGED_TARGET_UI_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_RANGED_TARGET_UI_INTERNAL_H

#include "domains/combat/ranged.h"
#include "domains/combat/combat_internal.h"
#include "legacy_frontends/menus/ranged_target_ui.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_id.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/combat/dispersion.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/itype.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "domains/npc/npc.h"
#include "sim/prompts/combat_prompt_port.h"
#include "domains/systems/sounds.h"
#include "domains/map/trap.h"
#include "domains/systems/units_utility.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/enums.h"
#include "game.h"
#include "domains/items/gun_mode.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_type.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/map/point.h"
#include "domains/combat/ranged_actions.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_pathfinding_ops.h"

namespace ccb::internal::combat_split
{

inline constexpr int AIF_DURATION_LIMIT = 10;

struct target_ui_curses_state {
    catacurses::window w_target;
};

int print_aim( const target_ui &ui, const Character &you, const catacurses::window &w,
               int line_number, const input_context &ctxt, const item &weapon,
               const tripoint_bub_ms &pos, const item_location &load_loc );
void draw_throw_aim( const target_ui &ui, const Character &you, const catacurses::window &w,
                     int &text_y, const input_context &ctxt, const item &weapon,
                     const tripoint_bub_ms &target_pos, bool is_blind_throw );

} // namespace ccb::internal::combat_split

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_RANGED_TARGET_UI_INTERNAL_H
