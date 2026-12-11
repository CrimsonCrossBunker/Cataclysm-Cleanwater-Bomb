#pragma once
#ifndef CATA_SRC_ACTIVITIES_ACTOR_DEFS_COMMON_H
#define CATA_SRC_ACTIVITIES_ACTOR_DEFS_COMMON_H


#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_helpers.h"
#include "activities/activity_item_handling.h"
#include "activities/activity_type.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "activities/chopping_activity.h"
#include "domains/systems/clone_ptr.h"
#include "domains/map/clzones.h"
#include "domains/items/contents_change_handler.h"
#include "domains/crafting/disassembly.h"
#include "domains/map/gates.h"
#include "domains/movement/grab.h"
#include "domains/movement/walking.h"
#include "domains/items/handle_liquid.h"
#include "item.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_location.h"
#include "domains/items/item_move.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "domains/systems/memory_fast.h"
#include "domains/npc/npctalk.h"
#include "domains/items/pickup.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/safecracking.h"
#include "domains/systems/string_id.h"
#include "domains/systems/spell_casting_choice.h"
#include "domains/systems/type_id.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/units.h"
#include "domains/systems/units_fwd.h"
#include "domains/vehicles/vehicle_work_types.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_tool_use.h"

#include "activities/activity_actor.h"

class Character;
class Creature;
class JsonOut;
class npc;
class SkillLevel;
class player_activity;

struct islot_book;
struct pulp_data;


#endif // CATA_SRC_ACTIVITIES_ACTOR_DEFS_COMMON_H
