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


namespace cata::lua_platform::npc_services_detail
{

namespace
{

struct npc_mission_action_ctx {
    npc &provider;
    Character &owner;
    ::dialogue *conversation;
    talker *speaker;
    const character_action_guard &owner_lifetime;
    const character_action_guard &provider_lifetime;
    const game_handle_runtime &runtime_generation;
    std::size_t world_generation;

    bool live() const {
        if( !owner_lifetime || !provider_lifetime ) {
            return false;
        }
        return !conversation ||
               ( service_conversation( provider, runtime_generation, world_generation ) == conversation &&
                 owns_dialogue_service( conversation, owner ) );
    }

    npc_opinion &opinion() const {
        return conversation ? provider.opinion_of( owner.getID() ) : provider.op_of_u;
    }
};

game_handle_error stale_mission_participants_error()
{
    return {
        "stale_identity", "The mission participants changed during the native action"
    };
}

std::optional<game_handle_error> validate_selected_mission_membership(
    const npc_mission_action_ctx &ctx, const std::string &action, mission *&selected )
{
    const ccb::sim::WorldRuntime *const world =
        ctx.provider.world() != nullptr ? ctx.provider.world() :
        ( ctx.owner.world() != nullptr ? ctx.owner.world() : ctx.runtime_generation.world_runtime() );
    selected = selected_service_mission( ctx.provider, ctx.conversation );
    if( !live_mission_pointer( world, selected ) ) {
        return game_handle_error{
            selected == nullptr ? "no_selected_mission" : "stale_mission",
            selected == nullptr ?
            "The NPC has no selected dialogue mission" :
            "The NPC selected mission no longer exists"
        };
    }
    const bool available = contains_mission( ctx.provider.chatbin.missions, selected );
    const bool assigned = contains_mission( ctx.provider.chatbin.missions_assigned, selected );
    const std::size_t available_count = static_cast<std::size_t>(
                                            std::count(
                                                    ctx.provider.chatbin.missions.begin(),
                                                    ctx.provider.chatbin.missions.end(),
                                                    selected ) );
    const std::size_t assigned_count = static_cast<std::size_t>(
                                           std::count(
                                                   ctx.provider.chatbin.missions_assigned.begin(),
                                                   ctx.provider.chatbin.missions_assigned.end(),
                                                   selected ) );
    if( selected->get_npc_id() != ctx.provider.getID() ) {
        return game_handle_error{
            "not_provided_here",
            "The selected mission is not provided by this NPC"
        };
    }
    if( ( !available && !assigned ) ||
        available_count > 1 || assigned_count > 1 ||
        ( available && assigned ) ) {
        return game_handle_error{
            "invalid_selection",
            "The NPC selected mission has invalid or ambiguous collection membership"
        };
    }
    if( action == "assign" ) {
        if( !available || selected->is_assigned() ) {
            return game_handle_error{
                "not_available",
                "Only an available unassigned mission can be assigned"
            };
        }
    } else {
        if( !assigned || !selected->is_assigned() ) {
            return game_handle_error{
                "not_assigned",
                "The selected mission is not assigned through this NPC"
            };
        }
        if( selected->get_assigned_player_id() != ctx.owner.getID() ) {
            return game_handle_error{
                "wrong_assignee",
                "The selected mission is assigned to another character"
            };
        }
    }
    return std::nullopt;
}

std::optional<game_handle_error> validate_selected_mission_preconditions(
    const npc_mission_action_ctx &ctx, const std::string &action, const bool force,
    mission &selected, bool &goal_complete, int &reward_owed_after )
{
    if( action == "success" ) {
        if( !selected.in_progress() ) {
            return game_handle_error{
                "not_active",
                "Only an active selected mission can succeed"
            };
        }
        goal_complete = selected.is_complete( ctx.provider.getID(), ctx.owner );
        if( !goal_complete && !force ) {
            return game_handle_error{
                "goal_incomplete",
                "The selected mission goal is incomplete; pass force=true for an explicit override"
            };
        }
    } else if( action == "failure" ) {
        if( !selected.in_progress() ) {
            return game_handle_error{
                "not_active",
                "Only an active selected mission can fail"
            };
        }
    } else if( action == "reward" ) {
        if( selected.in_progress() || selected.has_failed() ) {
            return game_handle_error{
                "not_successful",
                "Only a successful selected mission can grant its generic reward"
            };
        }
        if( !selected.has_generic_rewards() ) {
            return game_handle_error{
                "no_generic_reward",
                "The selected mission does not provide a generic NPC reward"
            };
        }
        if( selected.generic_reward_claimed() ) {
            return game_handle_error{
                "already_claimed",
                "The selected mission generic reward was already claimed"
            };
        }
    }

    // The selected mission finalizers below are native void operations.  Do
    // every validation which can fail before entering one of them.  Success
    // and failure publish only non-throwing scalar opinion changes after the
    // finalizer commits.
    const int reward_value = selected.get_value();
    reward_owed_after = ctx.opinion().owed;
    if( action == "reward" ) {
        const std::int64_t owed_after =
            static_cast<std::int64_t>( ctx.opinion().owed ) +
            static_cast<std::int64_t>( reward_value );
        if( owed_after < std::numeric_limits<int>::min() ||
            owed_after > std::numeric_limits<int>::max() ) {
            return game_handle_error{
                "reward_overflow",
                "The NPC reward would overflow its owed-value state"
            };
        }
        reward_owed_after = static_cast<int>( owed_after );
    }
    return std::nullopt;
}

std::optional<game_handle_error> execute_assign_mission_action(
    const npc_mission_action_ctx &ctx, mission *selected )
{
    std::vector<mission *> available_after;
    std::vector<mission *> assigned_after;
    try {
        available_after = ctx.provider.chatbin.missions;
        const auto available = std::find(
                                   available_after.begin(),
                                   available_after.end(), selected );
        if( available == available_after.end() ) {
            return game_handle_error{
                "invalid_selection",
                "The selected mission disappeared before assignment"
            };
        }
        available_after.erase( available );
        assigned_after = ctx.provider.chatbin.missions_assigned;
        assigned_after.push_back( selected );
    } catch( const std::exception & ) {
        return game_handle_error{
            "rejected", "The NPC mission assignment could not be staged"
        };
    }

    // Assignment is the only potentially rejecting native operation.  It
    // runs before the no-throw vector publication, so a rejected or
    // throwing assignment leaves the provider collections unchanged.
    const ccb::sim::WorldRuntime *const wr =
        ctx.provider.world() != nullptr ? ctx.provider.world()
        : ( ctx.owner.world() != nullptr ? ctx.owner.world() : ctx.runtime_generation.world_runtime() );
    const auto identity = mission_dialogue::identify_mission( selected );
    try {
        selected->assign( ctx.owner );
    } catch( ... ) {
        // This mission already belongs to the provider's available
        // collection.  Removing it from the global mission table would
        // leave that collection dangling, and mission::assign has no
        // inverse for its start callback.  Report the boundary honestly
        // if the native finalizer ever throws after changing state.
        if( !ctx.live() || mission_dialogue::resolve_live_mission( wr, identity ) != selected ) {
            return stale_mission_participants_error();
        }
        const bool rolled_back = !selected->is_assigned();
        return game_handle_error{
            rolled_back ? "rejected" : "rollback_failed",
            rolled_back ? "The engine rejected NPC mission assignment" :
            "NPC mission assignment failed and rollback failed"
        };
    }
    if( !ctx.live() || mission_dialogue::resolve_live_mission( wr, identity ) != selected ) {
        return stale_mission_participants_error();
    }
    if( !selected->is_assigned() ||
        selected->get_assigned_player_id() != ctx.owner.getID() ) {
        const bool rolled_back = !selected->is_assigned();
        return game_handle_error{
            rolled_back ? "rejected" : "rollback_failed",
            rolled_back ? "The engine rejected NPC mission assignment" :
            "NPC mission assignment failed and rollback failed"
        };
    }
    // Vector swaps use the native default allocator and are non-throwing.
    ctx.provider.chatbin.missions.swap( available_after );
    ctx.provider.chatbin.missions_assigned.swap( assigned_after );
    return std::nullopt;
}

std::optional<game_handle_error> execute_outcome_mission_action(
    const npc_mission_action_ctx &ctx, const std::string &action, mission *selected )
{
    if( action == "success" ) {
        const int mission_value = npc_trading::cash_to_favor(
                                      ctx.provider, selected->get_value() );
        npc_opinion adjustment;
        adjustment.value = 1 + mission_value / 5;
        adjustment.anger = -1;
        faction *provider_faction = ctx.provider.get_faction();
        const int faction_value = std::min( 1 + mission_value / 10, 10 );

        if( !integer_addition_fits( ctx.opinion().value, adjustment.value ) ||
            !integer_addition_fits( ctx.opinion().anger, adjustment.anger ) ||
            ( provider_faction != nullptr && (
                  !integer_addition_fits( provider_faction->likes_u, faction_value ) ||
                  !integer_addition_fits( provider_faction->respects_u, faction_value ) ||
                  !integer_addition_fits( provider_faction->trusts_u, faction_value ) ||
                  !integer_addition_fits( provider_faction->power, faction_value ) ) ) ) {
            return game_handle_error{
                "rejected",
                "The NPC mission success state cannot be committed without overflow"
            };
        }

        // The native finalizer is the single irreversible commit for mission
        // completion.  All checks which can reject have happened above; the
        // scalar opinion/faction publication below is non-throwing.
        selected->wrap_up( ctx.owner );
        if( !ctx.live() ) {
            return stale_mission_participants_error();
        }
        ctx.opinion() += adjustment;
        if( provider_faction != nullptr && provider_faction == ctx.provider.get_faction() ) {
            provider_faction->likes_u += faction_value;
            provider_faction->respects_u += faction_value;
            provider_faction->trusts_u += faction_value;
            provider_faction->power += faction_value;
        }
        return std::nullopt;
    }

    npc_opinion adjustment;
    adjustment.trust = -1;
    adjustment.value = -1;
    adjustment.anger = 1;
    if( !integer_addition_fits( ctx.opinion().trust, adjustment.trust ) ||
        !integer_addition_fits( ctx.opinion().value, adjustment.value ) ||
        !integer_addition_fits( ctx.opinion().anger, adjustment.anger ) ) {
        return game_handle_error{
            "rejected",
            "The NPC mission failure state cannot be committed without overflow"
        };
    }
    selected->fail( ctx.owner );
    if( !ctx.live() ) {
        return stale_mission_participants_error();
    }
    ctx.opinion() += adjustment;
    return std::nullopt;
}

std::optional<game_handle_error> execute_clear_mission_action(
    const npc_mission_action_ctx &ctx, mission *selected )
{
    if( selected->in_progress() ) {
        return game_handle_error{
            "not_finished",
            "Only a finished selected mission can be cleared"
        };
    }
    const auto assigned_iterator = std::find(
                                       ctx.provider.chatbin.missions_assigned.begin(),
                                       ctx.provider.chatbin.missions_assigned.end(), selected );
    if( assigned_iterator == ctx.provider.chatbin.missions_assigned.end() ) {
        return game_handle_error{
            "invalid_selection",
            "The selected mission is not in the assigned collection"
        };
    }
    const ccb::sim::WorldRuntime *const world =
        ctx.provider.world() != nullptr ? ctx.provider.world() :
        ( ctx.owner.world() != nullptr ? ctx.owner.world() : ctx.runtime_generation.world_runtime() );
    mission *follow_up = nullptr;
    if( selected->has_follow_up() ) {
        if( world == nullptr || world->missions() == nullptr ) {
            return game_handle_error{
                "rejected", "The engine has no active mission store for follow-up creation"
            };
        }
        follow_up = world->missions()->reserve_new(
                        selected->get_follow_up(), ctx.provider.getID() );
        if( follow_up == nullptr ) {
            return game_handle_error{
                "rejected", "The engine rejected the follow-up mission"
            };
        }
    }
    std::vector<mission *> assigned_after;
    std::vector<mission *> available_after;
    try {
        assigned_after = ctx.provider.chatbin.missions_assigned;
        assigned_after.erase(
            assigned_after.begin() +
            std::distance( ctx.provider.chatbin.missions_assigned.begin(),
                           assigned_iterator ) );
        available_after = ctx.provider.chatbin.missions;
        if( follow_up != nullptr ) {
            available_after.push_back( follow_up );
        }
    } catch( const std::exception & ) {
        const bool rolled_back = follow_up == nullptr ||
                                 ( world != nullptr && world->missions() != nullptr &&
                                   world->missions()->remove_unassigned( follow_up->get_id() ) );
        return game_handle_error{
            rolled_back ? "rejected" : "rollback_failed",
            rolled_back ? "The selected mission clear could not be staged" :
            "The selected mission clear could not be staged and rollback failed"
        };
    }
    ctx.provider.chatbin.missions_assigned.swap( assigned_after );
    ctx.provider.chatbin.missions.swap( available_after );
    if( ctx.speaker ) {
        const auto mine = ctx.speaker->assigned_missions();
        ctx.speaker->select_mission( mine.empty() ? first_live_mission(
                                         world, ctx.provider.chatbin.missions,
                                         ctx.provider.getID() ) : mine.front() );
        if( ctx.provider.chatbin.mission_selected == selected ) {
            ctx.provider.chatbin.mission_selected = nullptr;
        }
    } else if( ctx.provider.chatbin.missions_assigned.empty() ) {
        ctx.provider.chatbin.mission_selected = first_live_mission(
                world, ctx.provider.chatbin.missions, ctx.provider.getID() );
    } else {
        ctx.provider.chatbin.mission_selected = first_live_mission(
                world, ctx.provider.chatbin.missions_assigned, ctx.provider.getID() );
    }
    return std::nullopt;
}

} // namespace

sol::table offer_npc_mission(
    sol::this_state lua, const game_handle &provider_handle,
    const script_game_id &requested_mission,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( requested_mission.kind() != "mission" ||
        !requested_mission.is_valid() ) {
        throw std::invalid_argument(
            "services.npcs.missions.offer requires a valid GameId<mission>" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle, runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table before = npc_mission_provider_state(
                            state, *provider,
                            runtime_generation,
                            world_generation );
    const ccb::sim::WorldRuntime *const world =
        provider->world() != nullptr ? provider->world() : runtime_generation.world_runtime();
    mission *created = ( world != nullptr && world->missions() != nullptr )
                       ? world->missions()->reserve_new(
                           mission_type_id( requested_mission.value() ),
                           provider->getID() )
                       : nullptr;
    if( created == nullptr ) {
        return make_game_error_result( state, {
            "rejected",
            "The engine rejected the NPC mission offer"
        } );
    }
    std::vector<mission *> available_after =
        provider->chatbin.missions;
    try {
        available_after.push_back( created );
    } catch( const std::exception & ) {
        const bool rolled_back = world != nullptr && world->missions() != nullptr &&
                                 world->missions()->remove_unassigned( created->get_id() );
        return make_game_error_result( state, {
            rolled_back ? "rejected" : "rollback_failed",
            rolled_back ? "The NPC mission offer could not be staged" :
            "The NPC mission offer could not be staged and rollback failed"
        } );
    }
    provider->chatbin.missions.swap( available_after );
    sol::table value = state.create_table();
    value["mission"] = npc_mission_state(
                           state, *created,
                           runtime_generation,
                           world_generation );
    value["before"] = std::move( before );
    value["after"] = npc_mission_provider_state(
                         state, *provider,
                         runtime_generation,
                         world_generation );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table run_selected_npc_mission_action(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &owner_handle,
    const std::string &action, const bool force,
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
    if( action != "assign" && action != "success" &&
        action != "failure" && action != "clear" &&
        action != "reward" ) {
        throw std::invalid_argument(
            "Unknown NPC mission action" );
    }
    ::dialogue *conversation = service_conversation( *provider, runtime_generation,
                               world_generation );
    if( !owner->getID().is_valid() || !owns_dialogue_service( conversation, *owner ) ) {
        return make_game_error_result( state, {
            "wrong_subtype", "A remote mission owner must be the current dialogue participant"
        } );
    }
    const character_action_guard owner_lifetime( *owner );
    const character_action_guard provider_lifetime( *provider );
    talker *speaker = conversation ? conversation->actor( true ) : nullptr;
    const npc_mission_action_ctx ctx{
        *provider, *owner, conversation, speaker,
        owner_lifetime, provider_lifetime, runtime_generation, world_generation
    };
    if( !ctx.live() ) {
        return make_game_error_result( state, stale_mission_participants_error() );
    }

    mission *selected = nullptr;
    if( const std::optional<game_handle_error> membership_error =
            validate_selected_mission_membership( ctx, action, selected ) ) {
        return make_game_error_result( state, *membership_error );
    }
    bool goal_complete = false;
    int reward_owed_after = 0;
    if( const std::optional<game_handle_error> precondition_error =
            validate_selected_mission_preconditions(
                ctx, action, force, *selected, goal_complete, reward_owed_after ) ) {
        return make_game_error_result( state, *precondition_error );
    }

    sol::table before = npc_mission_provider_state(
                            state, *provider,
                            runtime_generation,
                            world_generation, speaker );
    sol::table provider_before = provider_service_state( state, *provider, &ctx.opinion() );
    const int owed_before = ctx.opinion().owed;
    std::optional<game_handle_error> action_error;
    if( action == "assign" ) {
        action_error = execute_assign_mission_action( ctx, selected );
    } else if( action == "success" || action == "failure" ) {
        action_error = execute_outcome_mission_action( ctx, action, selected );
    } else if( action == "clear" ) {
        action_error = execute_clear_mission_action( ctx, selected );
    } else {
        commit_generic_mission_reward( *selected, ctx.opinion(), reward_owed_after );
    }
    if( action_error ) {
        return make_game_error_result( state, *action_error );
    }

    // This section only materializes detached Lua result data.  In
    // particular, it must not perform a recovery write after assign/success/
    // failure has reached its native terminal finalizer.
    sol::table value = state.create_table();
    value["action"] = action;
    value["owner"] = owner_handle;
    value["forced"] = action == "success" && force && !goal_complete;
    value["owed_delta"] = ctx.opinion().owed - owed_before;
    value["before"] = std::move( before );
    value["after"] = npc_mission_provider_state(
                         state, *provider,
                         runtime_generation,
                         world_generation, speaker );
    value["provider_before"] = std::move( provider_before );
    value["provider_after"] = provider_service_state( state, *provider, &ctx.opinion() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table open_selected_npc_mission_reward_trade(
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
    if( ::dialogue *conversation = service_conversation( *provider, runtime_generation,
        world_generation ) ) {
        if( !owns_dialogue_service( conversation, *owner ) ||
            !mission_dialogue::reward_selected_mission( *conversation, true ) ) {
            return make_game_error_result( state, {
                "reward_trade_unavailable", "The selected reward trade could not be opened"
            } );
        }
        return make_game_value_result( state, sol::make_object( state, true ) );
    }
    const ccb::sim::WorldRuntime *const world =
        owner->world() != nullptr ? owner->world() : runtime_generation.world_runtime();
    if( world == nullptr || world->primary_avatar() == nullptr || owner != &world->u() ) {
        return make_game_error_result( state, {
            "unsupported_participants",
            "The native mission reward trade requires the active avatar"
        } );
    }

    // Preserve WRAP mission_reward exactly: it reads beta's selected mission,
    // adds that mission's value to NPC debt, then opens the localized native
    // reward trade.  In particular, do not route through claim_selected_reward,
    // which validates and commits a generic-reward claim instead.
    talk_function::mission_reward( *provider );
    return make_game_value_result( state, sol::make_object( state, true ) );
}

sol::table finish_npc_dialogue(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::string topic_before =
        entry->chatbin.first_topic;
    const npc_attitude attitude_before =
        entry->get_attitude();
    talk_function::end_conversation( *entry );
    sol::table value = state.create_table();
    value["topic_before"] = topic_before;
    value["topic_after"] = entry->chatbin.first_topic;
    value["attitude_before"] = static_cast<int>( attitude_before );
    value["attitude_after"] = static_cast<int>(
                                  entry->get_attitude() );
    value["changed"] = topic_before != entry->chatbin.first_topic;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table provoke_npc_combat(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::string topic_before =
        entry->chatbin.first_topic;
    const npc_attitude attitude_before =
        entry->get_attitude();
    talk_function::insult_combat( *entry );
    sol::table value = state.create_table();
    value["topic_before"] = topic_before;
    value["topic_after"] = entry->chatbin.first_topic;
    value["attitude_before"] = static_cast<int>( attitude_before );
    value["attitude_after"] = static_cast<int>(
                                  entry->get_attitude() );
    value["hostile"] = entry->get_attitude() == NPCATT_KILL;
    value["changed"] = topic_before != entry->chatbin.first_topic ||
                       attitude_before != entry->get_attitude();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::npc_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
