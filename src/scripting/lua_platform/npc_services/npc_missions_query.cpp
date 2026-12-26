#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_npc_services.h"

#include "domains/character/character_id.h"
#include "domains/dialogue/dialogue_chatbin.h"

extern "C" {
#include <lua.h>
}
#include "domains/npc/npc_opinion.h"
#include "domains/character/pimpl.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/items/auto_pickup.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_martial_arts.h"
#include "domains/creatures/creature.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_conversions.h"
#include "domains/npc/faction.h"
#include "domains/items/item_location.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "scripting/lua_platform/lua_platform_missions.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctalk.h"
#include "domains/npc/npctrade.h"
#include "activities/player_activity.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include "scripting/lua_platform/npc_services/npc_services_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_progression_social_ops.h"


namespace cata::lua_platform::npc_services_detail
{
bool contains_mission(
    const std::vector<mission *> &missions,
    const mission *candidate )
{
    return std::find(
               missions.begin(), missions.end(), candidate ) !=
           missions.end();
}

bool live_mission_pointer( const ccb::sim::WorldRuntime *world, const mission *candidate )
{
    if( candidate == nullptr || world == nullptr || world->missions() == nullptr ) {
        return false;
    }
    const std::vector<mission *> live = world->missions()->get_all_active();
    return contains_mission( live, candidate );
}

mission *first_live_mission(
    const ccb::sim::WorldRuntime *world,
    const std::vector<mission *> &missions,
    const character_id &provider_id )
{
    for( mission *entry : missions ) {
        if( live_mission_pointer( world, entry ) &&
            entry->get_npc_id() == provider_id ) {
            return entry;
        }
    }
    return nullptr;
}

bool rollback_new_assigned_mission( mission *entry, Character &owner )
{
    if( entry == nullptr || !entry->is_assigned() ) {
        return true;
    }
    if( entry->get_assigned_player_id() != owner.getID() ||
        !entry->in_progress() ||
        !contains_mission( owner.get_active_missions(), entry ) ) {
        return false;
    }
    const int uid = entry->get_id();
    ccb::domains::character::remove_active_mission( owner,  *entry );
    const ccb::sim::WorldRuntime *const world = owner.world();
    return world != nullptr && world->missions() != nullptr &&
           world->missions()->find( uid, true ) == nullptr;
}

std::string mission_service_status( const mission &entry )
{
    if( entry.has_failed() ) {
        return "failure";
    }
    if( entry.in_progress() ) {
        return "active";
    }
    if( !entry.is_assigned() ) {
        return "available";
    }
    return "success";
}

sol::table npc_mission_state(
    sol::state_view lua, const mission &entry,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::table result = lua.create_table();
    result["token"] = mission_token(
                          entry.get_id(), entry.identity_generation(),
                          runtime_generation,
                          world_generation );
    result["uid"] = entry.get_id();
    result["id"] = script_game_id(
                       "mission", entry.mission_id().str() );
    result["name"] = entry.name();
    result["status"] = mission_service_status( entry );
    result["assigned"] = entry.is_assigned();
    result["in_progress"] = entry.in_progress();
    result["failed"] = entry.has_failed();
    result["has_generic_rewards"] =
        entry.has_generic_rewards();
    result["generic_reward_claimed"] =
        entry.generic_reward_claimed();
    if( entry.has_follow_up() ) {
        result["follow_up"] = script_game_id(
                                  "mission",
                                  entry.get_follow_up().str() );
    } else {
        result["follow_up"] = sol::nil;
    }
    return result;
}

sol::table npc_mission_collection(
    sol::state_view lua, const std::vector<mission *> &source,
    const character_id &provider_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::optional<character_id> &assigned_owner,
    const ccb::sim::WorldRuntime *world )
{
    const ccb::sim::WorldRuntime *const resolved_world =
        world != nullptr ? world : runtime_generation.world_runtime();
    const std::size_t capacity = std::min(
                                     source.size(), maximum_npc_mission_results );
    sol::table items = lua.create_table(
                           static_cast<int>( capacity ), 0 );
    std::size_t total = 0;
    std::size_t output = 0;
    for( mission *entry : source ) {
        if( !live_mission_pointer( resolved_world, entry ) ||
            entry->get_npc_id() != provider_id ||
            ( assigned_owner &&
              entry->get_assigned_player_id() != *assigned_owner ) ) {
            continue;
        }
        ++total;
        if( output >= maximum_npc_mission_results ) {
            continue;
        }
        items[output + 1] = npc_mission_state(
                                lua, *entry,
                                runtime_generation,
                                world_generation );
        ++output;
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = total;
    result["returned"] = output;
    result["truncated"] = output < total;
    return result;
}

sol::table npc_mission_provider_state(
    sol::state_view lua, const npc &provider,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const const_talker *speaker )
{
    const ccb::sim::WorldRuntime *const world =
        provider.world() != nullptr ? provider.world() : runtime_generation.world_runtime();
    const mission *selected = speaker ? speaker->selected_mission() :
                              provider.chatbin.mission_selected;
    sol::table result = lua.create_table();
    result["provider_id"] = provider.getID().get_value();
    result["available"] = npc_mission_collection(
                              lua, provider.chatbin.missions,
                              provider.getID(),
                              runtime_generation,
                              world_generation, std::nullopt, world );
    const std::vector<mission *> owned = speaker ? speaker->assigned_missions() :
                                         std::vector<mission *> {};
    result["assigned"] = npc_mission_collection(
                             lua, speaker ? owned : provider.chatbin.missions_assigned,
                             provider.getID(),
                             runtime_generation,
                             world_generation, std::nullopt, world );
    const std::size_t selected_available_count = static_cast<std::size_t>(
                std::count( provider.chatbin.missions.begin(),
                            provider.chatbin.missions.end(),
                            selected ) );
    const std::size_t selected_assigned_count = static_cast<std::size_t>(
                std::count( provider.chatbin.missions_assigned.begin(),
                            provider.chatbin.missions_assigned.end(),
                            selected ) );
    if( !live_mission_pointer( world, selected ) ) {
        result["selected"] = sol::nil;
        result["selected_stale"] = selected != nullptr;
    } else if(
        selected->get_npc_id() != provider.getID() ||
        selected_available_count + selected_assigned_count != 1 ) {
        result["selected"] = sol::nil;
        result["selected_invalid"] = true;
    } else {
        result["selected"] = npc_mission_state(
                                 lua,
                                 *selected,
                                 runtime_generation,
                                 world_generation );
    }
    return result;
}

mission *resolve_mission_token(
    const mission_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error,
    const ccb::sim::WorldRuntime *world )
{
    if( !token.belongs_to( runtime_generation ) ) {
        error = game_handle_error{
            "stale_runtime",
            "MissionToken belongs to an inactive or different Lua runtime"
        };
        return nullptr;
    }
    if( token.world_generation() != world_generation ) {
        error = game_handle_error{
            "stale_world",
            "MissionToken belongs to a different world generation"
        };
        return nullptr;
    }
    const ccb::sim::WorldRuntime *const resolved_world =
        world != nullptr ? world : runtime_generation.world_runtime();
    mission *entry = ( resolved_world != nullptr && resolved_world->missions() != nullptr )
                     ? resolved_world->missions()->find( token.uid(), true )
                     : nullptr;
    if( entry == nullptr ) {
        error = game_handle_error{
            "missing_mission",
            "The mission referenced by this MissionToken no longer exists"
        };
        return nullptr;
    }
    if( entry->identity_generation() != token.identity_generation() ) {
        error = game_handle_error{
            "stale_mission",
            "The MissionToken refers to a retired mission instance"
        };
        return nullptr;
    }
    error.reset();
    return entry;
}

sol::table get_npc_mission_provider_state(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle, runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const ::dialogue *conversation = service_conversation( *provider, runtime_generation,
                                     world_generation );
    const const_talker *speaker = conversation ? conversation->const_actor( true ) : nullptr;
    return make_game_value_result(
               state, sol::make_object(
                   state, npc_mission_provider_state(
                       state, *provider,
                       runtime_generation,
                       world_generation, speaker ) ) );
}

sol::table get_npc_mission_assigned_for_owner(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &owner_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle, runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *owner = resolve_exact_character(
                           owner_handle, runtime_generation,
                           world_generation, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }
    ::dialogue *conversation = service_conversation( *provider, runtime_generation,
                               world_generation );
    if( !owns_dialogue_service( conversation, *owner ) ) {
        return make_game_error_result( state, {
            "wrong_subtype", "A remote mission owner must be the current dialogue participant"
        } );
    }
    // Native dialogue snapshots assigned missions only for the talker's
    // assigned player.  Return just that owner-filtered collection so callers
    // cannot confuse provider-wide selection with dialogue-owned state.
    const ccb::sim::WorldRuntime *const world =
        provider->world() != nullptr ? provider->world() :
        ( owner->world() != nullptr ? owner->world() : runtime_generation.world_runtime() );
    return make_game_value_result(
               state, sol::make_object(
                   state, npc_mission_collection(
                       state, provider->chatbin.missions_assigned,
                       provider->getID(), runtime_generation,
                       world_generation, owner->getID(), world ) ) );
}

sol::table get_npc_mission_available_count(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle, runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result( state, *error );
    }
    // Match native dialogue filtering: retired, foreign and already assigned
    // entries must not appear as available tasks.
    return make_game_value_result(
               state, sol::make_object(
                   state, mission_dialogue::filter_available_missions( *provider ).size() ) );
}

sol::table get_npc_mission_selected_condition(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &owner_handle, const std::string &predicate,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    if( predicate != "complete" && predicate != "incomplete" &&
        predicate != "failed" ) {
        return make_game_error_result( state, {
            "invalid_predicate",
            "NPC mission selected condition must be complete, incomplete, or failed"
        } );
    }
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle, runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *owner = resolve_exact_character(
                           owner_handle, runtime_generation,
                           world_generation, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }

    ::dialogue *conversation = service_conversation( *provider, runtime_generation,
                               world_generation );
    if( !owns_dialogue_service( conversation, *owner ) ) {
        return make_game_error_result( state, {
            "wrong_subtype", "A remote mission owner must be the current dialogue participant"
        } );
    }
    const ccb::sim::WorldRuntime *const world =
        provider->world() != nullptr ? provider->world() :
        ( owner->world() != nullptr ? owner->world() : runtime_generation.world_runtime() );
    const mission *selected = selected_service_mission( *provider, conversation );
    if( !live_mission_pointer( world, selected ) ) {
        return make_game_value_result(
                   state, sol::make_object( state, false ) );
    }
    // Compute only the requested native predicate.  is_complete can inspect
    // world and inventory state; has_failed only checks mission status.
    if( predicate == "complete" ) {
        return make_game_value_result(
                   state, sol::make_object( state,
                                            selected->is_complete(
                                                provider->getID(), *owner ) ) );
    }
    if( predicate == "incomplete" ) {
        return make_game_value_result(
                   state, sol::make_object( state,
                                            !selected->is_complete(
                                                provider->getID(), *owner ) ) );
    }
    return make_game_value_result(
               state, sol::make_object( state, selected->has_failed() ) );
}

sol::table get_npc_mission_selected_has_goal(
    sol::this_state lua, const game_handle &provider_handle,
    const std::string &goal_name,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle, runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const ccb::sim::WorldRuntime *const world =
        provider->world() != nullptr ? provider->world() : runtime_generation.world_runtime();
    const mission *selected = selected_service_mission( *provider, service_conversation(
                                  *provider, runtime_generation, world_generation ) );
    if( !live_mission_pointer( world, selected ) ) {
        return make_game_value_result(
                   state, sol::make_object( state, false ) );
    }
    const std::optional<mission_goal> requested_goal =
        io::string_to_enum_optional<mission_goal>( goal_name );
    if( !requested_goal ) {
        return make_game_error_result( state, {
            "invalid_mission_goal",
            "Mission goal must be a native mission_goal enum name"
        } );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, selected->get_type().goal == *requested_goal ) );
}

sol::table get_npc_mission_selected_has_generic_rewards(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle, runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const ccb::sim::WorldRuntime *const world =
        provider->world() != nullptr ? provider->world() : runtime_generation.world_runtime();
    const mission *selected = selected_service_mission( *provider, service_conversation(
                                  *provider, runtime_generation, world_generation ) );
    if( selected == nullptr ) {
        // f_mission_has_generic_rewards explicitly treats an empty selection
        // as true (without reproducing its diagnostic message).  Keep a stale
        // non-null pointer distinct from that case.
        return make_game_value_result(
                   state, sol::make_object( state, true ) );
    }
    if( !live_mission_pointer( world, selected ) ) {
        return make_game_error_result( state, {
            "stale_mission",
            "The NPC selected mission no longer exists"
        } );
    }
    return make_game_value_result(
               state, sol::make_object( state, selected->has_generic_rewards() ) );
}

sol::table select_npc_mission(
    sol::this_state lua, const game_handle &provider_handle,
    const mission_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle, runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const ccb::sim::WorldRuntime *const world =
        provider->world() != nullptr ? provider->world() : runtime_generation.world_runtime();
    mission *selected = resolve_mission_token(
                            token, runtime_generation,
                            world_generation, error, world );
    if( selected == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::size_t available_count = static_cast<std::size_t>(
                                            std::count(
                                                    provider->chatbin.missions.begin(),
                                                    provider->chatbin.missions.end(),
                                                    selected ) );
    const std::size_t assigned_count = static_cast<std::size_t>(
                                           std::count(
                                                   provider->chatbin.missions_assigned.begin(),
                                                   provider->chatbin.missions_assigned.end(),
                                                   selected ) );
    const bool selected_belongs_to_provider =
        selected->get_npc_id() == provider->getID();
    if( !selected_belongs_to_provider ||
        available_count + assigned_count != 1 ) {
        return make_game_error_result( state, {
            !selected_belongs_to_provider ? "not_provided_here" :
            "invalid_selection",
            !selected_belongs_to_provider ?
            "The mission is not available or assigned through this NPC" :
            "The mission has ambiguous collection membership for this NPC"
        } );
    }
    ::dialogue *conversation = service_conversation( *provider, runtime_generation,
                               world_generation );
    talker *speaker = conversation ? conversation->actor( true ) : nullptr;
    if( conversation ) {
        const Character *owner = mission_dialogue::resolve_dialogue_character( *conversation );
        if( !owner || !mission_dialogue::is_authorized_dialogue_mission( *provider, owner->getID(),
                selected ) ) {
            return make_game_error_result( state, {
                "wrong_assignee", "The selected mission is unavailable to this participant"
            } );
        }
    }
    sol::table before = npc_mission_provider_state( state, *provider, runtime_generation,
                        world_generation, speaker );
    if( speaker ) {
        speaker->select_mission( selected );
    } else {
        provider->chatbin.mission_selected = selected;
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = npc_mission_provider_state( state, *provider, runtime_generation,
                     world_generation, speaker );
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::npc_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
