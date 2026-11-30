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

#include "action.h"
#include "activities/activity_helpers.h"
#include "activity_item_handling.h"
#include "activity_type.h"
#include "butchery.h"
#include "calendar.h"
#include "character.h"
#include "chopping_activity.h"
#include "clone_ptr.h"
#include "clzones.h"
#include "contents_change_handler.h"
#include "disassembly.h"
#include "game.h"
#include "gates.h"
#include "grab.h"
#include "walking.h"
#include "handle_liquid.h"
#include "item.h"
#include "item_activation.h"
#include "item_consumption.h"
#include "item_insert.h"
#include "item_location.h"
#include "item_move.h"
#include "item_repair.h"
#include "item_source.h"
#include "item_unload.h"
#include "itype.h"
#include "memory_fast.h"
#include "mp_equipment.h"
#include "npctalk.h"
#include "pickup.h"
#include "point.h"
#include "recipe.h"
#include "safecracking.h"
#include "string_id.h"
#include "spell_casting_choice.h"
#include "type_id.h"
#include "tool_activity_target.h"
#include "uistate.h"
#include "units.h"
#include "units_fwd.h"
#include "domains/vehicles/vehicle_work_types.h"
#include "vehicle.h"
#include "vehicle_tool_use.h"

#include "activity_actor.h"

class Character;
class Creature;
class JsonOut;
class avatar;
class npc;
class SkillLevel;
class player_activity;

struct islot_book;
struct pulp_data;


#endif // CATA_SRC_ACTIVITIES_ACTOR_DEFS_COMMON_H
