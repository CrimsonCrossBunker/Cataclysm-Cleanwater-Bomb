#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_HOOKS_IMPL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_HOOKS_IMPL_H

#include "scripting/lua_platform/lua_platform_runtime.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_runtime_internal.h" // IWYU pragma: export

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm> // IWYU pragma: export
#include <array> // IWYU pragma: export
#include <cmath> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <limits> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <stdexcept> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <type_traits> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <variant> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/character/bodypart.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/cata_scope_helpers.h" // IWYU pragma: export
#include "domains/systems/cata_variant.h" // IWYU pragma: export
#include "domains/character/character_action_guard.h" // IWYU pragma: export
#include "domains/character/character_id.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/creatures/creature.h" // IWYU pragma: export
#include "domains/creatures/creature_tracker.h" // IWYU pragma: export
#include "domains/systems/debug.h" // IWYU pragma: export
#include "domains/dialogue/dialogue.h" // IWYU pragma: export
#include "domains/systems/enum_conversions.h" // IWYU pragma: export
#include "domains/systems/enums.h" // IWYU pragma: export
#include "domains/systems/event.h" // IWYU pragma: export
#include "domains/map/field.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "domains/items/item_uid.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_error_reporter.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_coords.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_creatures.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_handle.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_hooks.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/map/mapdata.h" // IWYU pragma: export
#include "domains/systems/messages.h" // IWYU pragma: export
#include "domains/creatures/mtype.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/systems/safe_reference.h" // IWYU pragma: export
#include "sim/scripting/domain_script_husbandry_types.h" // IWYU pragma: export
#include "sim/scripting/domain_script_types.h" // IWYU pragma: export
#include "sim/world/world_runtime.h" // IWYU pragma: export
#include "sim/world/world_sim_ops.h" // IWYU pragma: export
#include "domains/dialogue/talker.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export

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
                         const talker *interlocutor_actor,
                         const damage_event_participants *damage = nullptr );
bool dispatch_event_handler( runtime &owner, const std::string &name,
                             const std::string &handler_id,
                             const sol::object &payload,
                             bool cancellable = false,
                             bool explicit_character = false );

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

struct hook_callback_entry {
    std::shared_ptr<runtime> owner;
    std::string handler_id;
    int priority;
};

std::vector<hook_callback_entry> collect_hook_callbacks( std::string_view name );

void apply_platform_hook_table( std::string_view name, const sol::table &table,
                                cata::lua_platform::native_hook_result &aggregate,
                                bool &stop, bool shared_results );
void dispatch_platform_event( ccb::sim::WorldRuntime *world,
                              const cata::event &event, const item *event_item,
                              const talker *alpha_actor,
                              const talker *beta_actor,
                              const damage_event_participants *damage = nullptr );

} // namespace cata::lua_platform::detail

namespace cata::lua_platform
{

ccb::sim::scripting::MonsterRefillUddersPlan dispatch_monster_refill_udders(
    const Creature &monster, std::string_view item_id,
    int current_amount, int default_amount, int cooldown_turns );
ccb::sim::scripting::MonsterShearPlan dispatch_monster_shear(
    const Character &actor, const Creature &monster,
    const std::vector<ccb::sim::scripting::MonsterDropEntry> &default_drops,
    int default_cooldown_turns );
ccb::sim::scripting::ButcheryHarvestPlan dispatch_butchery_harvest(
    const Character &actor, const item &corpse,
    std::string_view monster_type_id, std::string_view action,
    const std::vector<ccb::sim::scripting::MonsterDropEntry> &default_products );
ccb::sim::scripting::MonsterBeforeReproducePlan dispatch_monster_before_reproduce(
    const Creature &monster, std::int64_t due_turn,
    std::string_view season, bool season_match,
    bool native_will_spawn, int default_count,
    int default_next_interval_turns );
void dispatch_monster_reproduce(
    const Creature &parent,
    const std::vector<const Creature *> &offspring,
    const std::vector<const item *> &eggs,
    ccb::sim::scripting::DomainPoint3 position, std::int64_t due_turn );
void dispatch_egg_hatch(
    const item &egg,
    const std::vector<const Creature *> &offspring,
    ccb::sim::scripting::DomainPoint3 position );

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_HOOKS_IMPL_H
