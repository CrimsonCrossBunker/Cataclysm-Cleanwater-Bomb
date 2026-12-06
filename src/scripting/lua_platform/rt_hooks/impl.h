#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_HOOKS_IMPL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_HOOKS_IMPL_H

#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_variant.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/map/field.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_creatures.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"

namespace cata
{
class event;
} // namespace cata

namespace cata::lua_platform::detail
{

bool platform_event_contract_exists( std::string_view name );
std::map<std::string, Character *> platform_event_characters(
    const ccb::sim::WorldRuntime *world,
    const cata::event &event );
const item *platform_event_item( const cata::event &event,
                                 const talker *item_actor );
sol::table event_to_lua( runtime &owner, const cata::event &event,
                         const std::map<std::string, Character *> &characters,
                         const item *event_item, const talker *speaker_actor,
                         const talker *interlocutor_actor );
void dispatch_event_handler( runtime &owner, const std::string &name,
                             const std::string &handler_id,
                             const sol::object &payload );

sol::table enchantment_handler_payload( runtime &owner,
                                        const const_dialogue &dialogue,
                                        std::string_view enchantment,
                                        std::string_view scope,
                                        std::string_view target,
                                        std::string_view part,
                                        bool include_handles = true );
sol::table collect_enchantment_character_inputs(
    runtime &owner, const const_dialogue &dialogue,
    const enchantment_character_inputs &requested );
sol::table collect_enchantment_vision_target(
    runtime &owner, const const_dialogue &dialogue,
    const enchantment_vision_target_inputs &requested );

void apply_platform_hook_table( std::string_view name, const sol::table &table,
                                cata::lua_platform::native_hook_result &aggregate,
                                bool &stop, bool shared_results );
void dispatch_platform_event( ccb::sim::WorldRuntime *world,
                              const cata::event &event, const item *event_item,
                              const talker *alpha_actor,
                              const talker *beta_actor );

} // namespace cata::lua_platform::detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_HOOKS_IMPL_H
