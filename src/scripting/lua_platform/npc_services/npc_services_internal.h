#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_NPC_SERVICES_NPC_SERVICES_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_NPC_SERVICES_NPC_SERVICES_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export

class Character;
class const_talker;
class item;
class mission;
class npc;
struct npc_opinion;
class character_id;
struct dialogue;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class game_handle;
class game_handle_runtime;
class script_game_id;
namespace npc_services_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr std::size_t maximum_npc_mission_results = 256;

constexpr std::size_t maximum_training_students = 64;


::dialogue *service_conversation( const npc &provider,
                                  const game_handle_runtime &runtime, std::size_t world );
bool owns_dialogue_service( ::dialogue *conversation, const Character &owner );
mission *selected_service_mission( const npc &provider, const ::dialogue *conversation );
bool integer_addition_fits( const int current, const int delta ) noexcept;
void commit_generic_mission_reward(
    mission &entry, npc_opinion &opinion, const int owed_after ) noexcept;
void collect_stolen_item_subtree_for_retirement(
    item &entry, std::vector<item *> &items );
void collect_stolen_item_identities(
    item &entry, npc &owner, std::vector<item *> &items );
sol::table character_service_state(
    sol::state_view lua, Character &character );
sol::table provider_service_state(
    sol::state_view lua, npc &provider, const npc_opinion *opinion = nullptr );
Character *resolve_npc_service_character(
    const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const bool avatar_only,
    std::optional<game_handle_error> &error );
sol::table provide_medical_aid(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &patient_handle,
    const std::string &level, const bool include_allies,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table open_bionic_service(
    sol::this_state lua, const game_handle &provider_handle,
    const std::string &operation,
    const game_handle &patient_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table repair_bionic_limbs_with_provider(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &patient_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table open_grooming_style(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &client_handle,
    const std::string &area,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table provide_grooming(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &client_handle,
    const std::string &service,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
bool contains_mission(
    const std::vector<mission *> &missions,
    const mission *candidate );
bool live_mission_pointer( const ccb::sim::WorldRuntime *world, const mission *candidate );
mission *first_live_mission(
    const ccb::sim::WorldRuntime *world,
    const std::vector<mission *> &missions,
    const character_id &provider_id );
bool rollback_new_assigned_mission( mission *entry, Character &owner );
std::string mission_service_status( const mission &entry );
sol::table npc_mission_state(
    sol::state_view lua, const mission &entry,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table npc_mission_collection(
    sol::state_view lua, const std::vector<mission *> &source,
    const character_id &provider_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::optional<character_id> &assigned_owner = std::nullopt,
    const ccb::sim::WorldRuntime *world = nullptr );
sol::table npc_mission_provider_state(
    sol::state_view lua, const npc &provider,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const const_talker *speaker = nullptr );
mission *resolve_mission_token(
    const mission_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error,
    const ccb::sim::WorldRuntime *world = nullptr );
sol::table get_npc_mission_provider_state(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_npc_mission_assigned_for_owner(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &owner_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_npc_mission_available_count(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_npc_mission_selected_condition(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &owner_handle, const std::string &predicate,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_npc_mission_selected_has_goal(
    sol::this_state lua, const game_handle &provider_handle,
    const std::string &goal_name,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_npc_mission_selected_has_generic_rewards(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table select_npc_mission(
    sol::this_state lua, const game_handle &provider_handle,
    const mission_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table offer_npc_mission(
    sol::this_state lua, const game_handle &provider_handle,
    const script_game_id &requested_mission,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table run_selected_npc_mission_action(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &owner_handle,
    const std::string &action, const bool force,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table open_selected_npc_mission_reward_trade(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &owner_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table finish_npc_dialogue(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table provoke_npc_combat(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table run_npc_order(
    sol::this_state lua, const game_handle &handle,
    const std::string &order,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table open_npc_pickup_rules(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table choose_npc_combat_style(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table drop_npc_weapon(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table drop_stolen_npc_items(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table open_npc_character_sheet(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table npc_training_offerings(
    sol::this_state lua,
    const game_handle &teacher_handle,
    const game_handle &student_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table add_assigned_npc_mission(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &owner_handle,
    const script_game_id &requested_mission,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
bool configure_training_domain(
    Character &teacher, Character &student,
    const script_game_id &subject,
    talk_function::teach_domain &domain );
sol::table start_npc_training(
    sol::this_state lua,
    const game_handle &teacher_handle,
    const sol::table &requested_students,
    const script_game_id &subject,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table start_selected_npc_training(
    sol::this_state lua,
    const game_handle &provider_handle,
    const game_handle &student_handle,
    const std::string &mode,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );

template<typename Id>
sol::table training_ids(
    sol::state_view lua, const std::vector<Id> &ids,
    const std::string &kind )
{
    sol::table result = lua.create_table(
                            static_cast<int>( ids.size() ), 0 );
    for( std::size_t index = 0;
         index < ids.size(); ++index ) {
        result[index + 1] =
            script_game_id(
                kind, ids[index].str() );
    }
    return result;
}

template<typename Id>
bool contains_training_id(
    const std::vector<Id> &ids, const Id &requested )
{
    return std::find(
               ids.begin(), ids.end(),
               requested ) != ids.end();
}

#endif
} // namespace npc_services_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_NPC_SERVICES_NPC_SERVICES_INTERNAL_H
