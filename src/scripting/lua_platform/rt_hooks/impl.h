#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_HOOKS_IMPL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_HOOKS_IMPL_H

#include "lua_platform_runtime.h"
#include "lua_platform_runtime_internal.h"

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

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_variant.h"
#include "character.h"
#include "character_id.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "dialogue.h"
#include "enum_conversions.h"
#include "enums.h"
#include "event.h"
#include "field.h"
#include "item.h"
#include "item_location.h"
#include "item_uid.h"
#include "lua_platform_bindings_coords.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_creatures.h"
#include "lua_platform_handle.h"
#include "lua_platform_hooks.h"
#include "lua_platform_sol.h"
#include "map.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "npc.h"
#include "point.h"
#include "safe_reference.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "talker.h"
#include "type_id.h"
#include "units.h"
#include "vehicle.h"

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
