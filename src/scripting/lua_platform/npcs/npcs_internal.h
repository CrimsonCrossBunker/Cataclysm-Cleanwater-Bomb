#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_NPCS_NPCS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_NPCS_NPCS_INTERNAL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_npcs.h"

#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/creatures/creature.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/items/inventory.h"
#include "domains/items/item_uid.h"
#include "domains/map/map_scale_constants.h"
#include "domains/npc/npc_opinion.h"
#include "domains/worldgen/overmap.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/items/auto_pickup.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/npc/faction.h"
#include "domains/systems/game_constants.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/map/line.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_missions.h"
#include "scripting/lua_platform/lua_platform_npc_services.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_companion.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_class.h"
#include "domains/npc/npctalk.h"
#include "domains/npc/npctalk_rules.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/dialogue/talker_npc.h"
#include "domains/systems/translations.h"
#include "domains/game/viewer.h"

namespace cata::lua_platform::npcs_detail
{

constexpr int default_definition_limit = 64;
constexpr int maximum_definition_limit = 256;
constexpr int maximum_definition_offset = 1000000;
constexpr std::size_t maximum_query_bytes = 128;
constexpr std::size_t maximum_nested_ids = 128;
constexpr int default_state_limit = 64;
constexpr int maximum_state_limit = 256;
constexpr int maximum_state_offset = 1000000;
constexpr std::size_t maximum_npc_name_bytes = 256;
constexpr std::size_t maximum_npc_topic_bytes = 256;
constexpr std::size_t maximum_npc_role_bytes = 256;
constexpr int maximum_opinion_delta = 1000000;
constexpr int maximum_npc_role_radius = 1000;

struct npc_ai_rules_snapshot {
    std::string aim;
    std::string engagement;
    std::string cbm_recharge;
    std::string cbm_reserve;
    std::vector<std::string> allies;
    std::vector<std::string> base_allies;
    std::vector<std::pair<std::string, bool>> overrides;
    bool pickup_whitelist = false;
};

struct companion_assignment_snapshot_data {
    npc_companion_mission companion;
    bool assigned = false;
    std::string source_role;
    time_point departure_time;
    time_point return_time;
    bool return_due = false;
    float exertion = 1.0f;
    time_duration travel_time;
    std::size_t point_count = 0;
    std::size_t inventory_stacks = 0;
};

struct selected_mission_snapshot_data {
    int uid = 0;
    std::size_t identity_generation = 0;
    std::string id;
    bool assigned = false;
    bool in_progress = false;
    bool failed = false;
    bool has_generic_rewards = false;
};

struct npc_snapshot_data {
    explicit npc_snapshot_data( game_handle native_handle ) : handle( std::move( native_handle ) ) {}

    game_handle handle;
    std::int64_t id = 0;
    std::string unique_id;
    int assigned_missions_value = 0;
    std::string name;
    std::string display_name;
    tripoint_abs_ms position;
    std::string class_id;
    std::optional<std::string> template_id;
    std::optional<std::string> faction_id;
    std::string attitude;
    std::string attitude_name;
    std::string mission;
    std::string status;
    std::string activity;
    bool male = false;
    bool dead = false;
    bool hallucination = false;
    bool enemy = false;
    bool friendly = false;
    bool following = false;
    bool player_ally = false;
    bool leader = false;
    bool guarding = false;
    bool patrolling = false;
    bool shopkeeper = false;
    std::int64_t restock_turn = 0;
    bool faction_representative = false;
    std::string first_topic;
    std::string companion_role;
    companion_assignment_snapshot_data companion_assignment;
    std::optional<tripoint_abs_omt> assigned_camp;
    std::size_t available_missions = 0;
    std::size_t assigned_missions = 0;
    bool selected_mission_stale = false;
    std::optional<selected_mission_snapshot_data> selected_mission;
    bool travelling = false;
    npc_ai_rules_snapshot ai_rules;
    npc_opinion opinion;
    int aggression = 0;
    int bravery = 0;
    int collector = 0;
    int altruism = 0;
};

std::string lowercase_ascii( std::string value );
void require_npc_class_id( const script_game_id &id, std::string_view api_name );
void require_npc_domain_id(
    const script_game_id &id, std::string_view kind, std::string_view api_name );
bool resolve_exact_npc_with_avatar_owner(
    const game_handle &npc_handle, const game_handle &avatar_handle,
    const game_handle_runtime &runtime_generation, std::size_t world_generation,
    npc *&npc_value, Character *&avatar_value, std::optional<game_handle_error> &error );
game_handle make_npc_handle(
    npc &entry, const game_handle_runtime &runtime_generation, std::size_t world_generation );
sol::table snapshot_opinion( sol::state_view lua, npc_opinion snapshot );
npc_ai_rules_snapshot capture_ai_rules( const npc &entry );
sol::table snapshot_ai_rules( sol::state_view lua, const npc_ai_rules_snapshot &snapshot );
companion_assignment_snapshot_data capture_companion_assignment( const npc &entry );
sol::table snapshot_companion_assignment(
    sol::state_view lua, const companion_assignment_snapshot_data &snapshot );
npc_snapshot_data capture_npc_snapshot(
    npc &entry, const game_handle_runtime &runtime_generation, std::size_t world_generation );
sol::table snapshot_npc(
    sol::state_view lua, const npc_snapshot_data &snapshot,
    const game_handle_runtime &runtime_generation, std::size_t world_generation );

void register_npc_query_services(
    sol::table &npcs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read );

void register_npc_identity_services(
    sol::table &npcs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write );

void register_npc_ai_rule_services(
    sol::table &npcs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write );

void register_npc_relationship_services(
    sol::table &npcs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write );

void register_npc_travel_companion_services(
    sol::table &npcs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write );

void register_npc_dialogue_ui_services(
    sol::table &npcs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<void()> &invalidate_handles );

} // namespace cata::lua_platform::npcs_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_NPCS_NPCS_INTERNAL_H
