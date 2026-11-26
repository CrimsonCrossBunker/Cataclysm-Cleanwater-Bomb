#if CATA_ENABLE_LUA_PLATFORM

#include "lua_platform_npc_services.h"

#include <character_id.h>
#include <dialogue_chatbin.h>

extern "C" {
#include <lua.h>
}
#include <npc_opinion.h>
#include <pimpl.h>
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

#include "auto_pickup.h"
#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "character_action_guard.h"
#include "character_martial_arts.h"
#include "creature.h"
#include "dialogue.h"
#include "enum_conversions.h"
#include "faction.h"
#include "item_location.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_dialogue.h"
#include "lua_platform_handle.h"
#include "lua_platform_items.h"
#include "lua_platform_missions.h"
#include "mission.h"
#include "mission_dialogue.h"
#include "npc.h"
#include "npctalk.h"
#include "npctrade.h"
#include "player_activity.h"
#include "talker.h"
#include "type_id.h"
#include "scripting/lua_platform/npc_services/npc_services_internal.h"


namespace cata::lua_platform::npc_services_detail
{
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
    mission *created = mission::reserve_new(
                           mission_type_id(
                               requested_mission.value() ),
                           provider->getID() );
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
        const bool rolled_back = mission::remove_unassigned( created->get_id() );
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
    const auto live = [&]() {
        if( !owner_lifetime || !provider_lifetime ) {
            return false;
        }
        return !conversation ||
               ( service_conversation( *provider, runtime_generation, world_generation ) == conversation &&
                 owns_dialogue_service( conversation, *owner ) );
    };
    const auto stale = [&]() {
        return make_game_error_result( state, {
            "stale_identity", "The mission participants changed during the native action"
        } );
    };
    if( !live() ) {
        return stale();
    }
    const auto opinion = [&]() -> npc_opinion & {
        return conversation ? provider->opinion_of( owner->getID() ) : provider->op_of_u;
    };
    talker *speaker = conversation ? conversation->actor( true ) : nullptr;
    mission *selected = selected_service_mission( *provider, conversation );
    if( !live_mission_pointer( selected ) ) {
        return make_game_error_result( state, {
            selected == nullptr ? "no_selected_mission" : "stale_mission",
            selected == nullptr ?
            "The NPC has no selected dialogue mission" :
            "The NPC selected mission no longer exists"
        } );
    }
    const bool available = contains_mission(
                               provider->chatbin.missions, selected );
    const bool assigned = contains_mission(
                              provider->chatbin.missions_assigned,
                              selected );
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
    if( selected->get_npc_id() != provider->getID() ) {
        return make_game_error_result( state, {
            "not_provided_here",
            "The selected mission is not provided by this NPC"
        } );
    }
    if( ( !available && !assigned ) ||
        available_count > 1 || assigned_count > 1 ||
        ( available && assigned ) ) {
        return make_game_error_result( state, {
            "invalid_selection",
            "The NPC selected mission has invalid or ambiguous collection membership"
        } );
    }
    if( action == "assign" ) {
        if( !available || selected->is_assigned() ) {
            return make_game_error_result( state, {
                "not_available",
                "Only an available unassigned mission can be assigned"
            } );
        }
    } else {
        if( !assigned || !selected->is_assigned() ) {
            return make_game_error_result( state, {
                "not_assigned",
                "The selected mission is not assigned through this NPC"
            } );
        }
        if( selected->get_assigned_player_id() !=
            owner->getID() ) {
            return make_game_error_result( state, {
                "wrong_assignee",
                "The selected mission is assigned to another character"
            } );
        }
    }
    bool goal_complete = false;
    if( action == "success" ) {
        if( !selected->in_progress() ) {
            return make_game_error_result( state, {
                "not_active",
                "Only an active selected mission can succeed"
            } );
        }
        goal_complete = selected->is_complete(
                            provider->getID(), *owner );
        if( !goal_complete && !force ) {
            return make_game_error_result( state, {
                "goal_incomplete",
                "The selected mission goal is incomplete; pass force=true for an explicit override"
            } );
        }
    } else if( action == "failure" ) {
        if( !selected->in_progress() ) {
            return make_game_error_result( state, {
                "not_active",
                "Only an active selected mission can fail"
            } );
        }
    } else if( action == "reward" ) {
        if( selected->in_progress() || selected->has_failed() ) {
            return make_game_error_result( state, {
                "not_successful",
                "Only a successful selected mission can grant its generic reward"
            } );
        }
        if( !selected->has_generic_rewards() ) {
            return make_game_error_result( state, {
                "no_generic_reward",
                "The selected mission does not provide a generic NPC reward"
            } );
        }
        if( selected->generic_reward_claimed() ) {
            return make_game_error_result( state, {
                "already_claimed",
                "The selected mission generic reward was already claimed"
            } );
        }
    }

    // The selected mission finalizers below are native void operations.  Do
    // every validation which can fail before entering one of them.  Success
    // and failure publish only non-throwing scalar opinion changes after the
    // finalizer commits.
    const int reward_value = selected->get_value();
    int reward_owed_after = opinion().owed;
    if( action == "reward" ) {
        const std::int64_t owed_after =
            static_cast<std::int64_t>( opinion().owed ) +
            static_cast<std::int64_t>( reward_value );
        if( owed_after < std::numeric_limits<int>::min() ||
            owed_after > std::numeric_limits<int>::max() ) {
            return make_game_error_result( state, {
                "reward_overflow",
                "The NPC reward would overflow its owed-value state"
            } );
        }
        reward_owed_after = static_cast<int>( owed_after );
    }

    sol::table before = npc_mission_provider_state(
                            state, *provider,
                            runtime_generation,
                            world_generation, speaker );
    sol::table provider_before = provider_service_state( state, *provider, &opinion() );
    const int owed_before = opinion().owed;
    if( action == "assign" ) {
        std::vector<mission *> available_after;
        std::vector<mission *> assigned_after;
        try {
            available_after = provider->chatbin.missions;
            const auto available = std::find(
                                       available_after.begin(),
                                       available_after.end(), selected );
            if( available == available_after.end() ) {
                return make_game_error_result( state, {
                    "invalid_selection",
                    "The selected mission disappeared before assignment"
                } );
            }
            available_after.erase( available );
            assigned_after = provider->chatbin.missions_assigned;
            assigned_after.push_back( selected );
        } catch( const std::exception & ) {
            return make_game_error_result( state, {
                "rejected", "The NPC mission assignment could not be staged"
            } );
        }

        // Assignment is the only potentially rejecting native operation.  It
        // runs before the no-throw vector publication, so a rejected or
        // throwing assignment leaves the provider collections unchanged.
        const auto identity = mission_dialogue::identify_mission( selected );
        try {
            selected->assign( *owner );
        } catch( ... ) {
            // This mission already belongs to the provider's available
            // collection.  Removing it from the global mission table would
            // leave that collection dangling, and mission::assign has no
            // inverse for its start callback.  Report the boundary honestly
            // if the native finalizer ever throws after changing state.
            if( !live() || mission_dialogue::resolve_live_mission( identity ) != selected ) {
                return stale();
            }
            const bool rolled_back = !selected->is_assigned();
            return make_game_error_result( state, {
                rolled_back ? "rejected" : "rollback_failed",
                rolled_back ? "The engine rejected NPC mission assignment" :
                "NPC mission assignment failed and rollback failed"
            } );
        }
        if( !live() || mission_dialogue::resolve_live_mission( identity ) != selected ) {
            return stale();
        }
        if( !selected->is_assigned() ||
            selected->get_assigned_player_id() != owner->getID() ) {
            const bool rolled_back = !selected->is_assigned();
            return make_game_error_result( state, {
                rolled_back ? "rejected" : "rollback_failed",
                rolled_back ? "The engine rejected NPC mission assignment" :
                "NPC mission assignment failed and rollback failed"
            } );
        }
        // Vector swaps use the native default allocator and are non-throwing.
        provider->chatbin.missions.swap( available_after );
        provider->chatbin.missions_assigned.swap( assigned_after );
    } else if( action == "success" ) {
        const int mission_value = npc_trading::cash_to_favor(
                                      *provider, selected->get_value() );
        npc_opinion adjustment;
        adjustment.value = 1 + mission_value / 5;
        adjustment.anger = -1;
        faction *provider_faction = provider->get_faction();
        const int faction_value = std::min(
                                      1 + mission_value / 10, 10 );

        if( !integer_addition_fits( opinion().value, adjustment.value ) ||
            !integer_addition_fits( opinion().anger, adjustment.anger ) ||
            ( provider_faction != nullptr && (
                  !integer_addition_fits( provider_faction->likes_u, faction_value ) ||
                  !integer_addition_fits( provider_faction->respects_u, faction_value ) ||
                  !integer_addition_fits( provider_faction->trusts_u, faction_value ) ||
                  !integer_addition_fits( provider_faction->power, faction_value ) ) ) ) {
            return make_game_error_result( state, {
                "rejected",
                "The NPC mission success state cannot be committed without overflow"
            } );
        }

        // The native finalizer is the single irreversible commit for mission
        // completion.  All checks which can reject have happened above; the
        // scalar opinion/faction publication below is non-throwing.
        selected->wrap_up( *owner );
        if( !live() ) {
            return stale();
        }
        opinion() += adjustment;
        if( provider_faction != nullptr && provider_faction == provider->get_faction() ) {
            provider_faction->likes_u += faction_value;
            provider_faction->respects_u += faction_value;
            provider_faction->trusts_u += faction_value;
            provider_faction->power += faction_value;
        }
    } else if( action == "failure" ) {
        npc_opinion adjustment;
        adjustment.trust = -1;
        adjustment.value = -1;
        adjustment.anger = 1;
        if( !integer_addition_fits( opinion().trust, adjustment.trust ) ||
            !integer_addition_fits( opinion().value, adjustment.value ) ||
            !integer_addition_fits( opinion().anger, adjustment.anger ) ) {
            return make_game_error_result( state, {
                "rejected",
                "The NPC mission failure state cannot be committed without overflow"
            } );
        }
        selected->fail( *owner );
        if( !live() ) {
            return stale();
        }
        opinion() += adjustment;
    } else if( action == "clear" ) {
        if( selected->in_progress() ) {
            return make_game_error_result( state, {
                "not_finished",
                "Only a finished selected mission can be cleared"
            } );
        }
        const auto assigned_iterator = std::find(
                                           provider->chatbin.missions_assigned.begin(),
                                           provider->chatbin.missions_assigned.end(), selected );
        if( assigned_iterator == provider->chatbin.missions_assigned.end() ) {
            return make_game_error_result( state, {
                "invalid_selection",
                "The selected mission is not in the assigned collection"
            } );
        }
        mission *follow_up = nullptr;
        if( selected->has_follow_up() ) {
            follow_up = mission::reserve_new(
                            selected->get_follow_up(), provider->getID() );
            if( follow_up == nullptr ) {
                return make_game_error_result( state, {
                    "rejected", "The engine rejected the follow-up mission"
                } );
            }
        }
        std::vector<mission *> assigned_after;
        std::vector<mission *> available_after;
        try {
            assigned_after = provider->chatbin.missions_assigned;
            assigned_after.erase(
                assigned_after.begin() +
                std::distance( provider->chatbin.missions_assigned.begin(),
                               assigned_iterator ) );
            available_after = provider->chatbin.missions;
            if( follow_up != nullptr ) {
                available_after.push_back( follow_up );
            }
        } catch( const std::exception & ) {
            const bool rolled_back = follow_up == nullptr ||
                                     mission::remove_unassigned( follow_up->get_id() );
            return make_game_error_result( state, {
                rolled_back ? "rejected" : "rollback_failed",
                rolled_back ? "The selected mission clear could not be staged" :
                "The selected mission clear could not be staged and rollback failed"
            } );
        }
        provider->chatbin.missions_assigned.swap( assigned_after );
        provider->chatbin.missions.swap( available_after );
        if( speaker ) {
            const auto mine = speaker->assigned_missions();
            speaker->select_mission( mine.empty() ? first_live_mission( provider->chatbin.missions,
                    provider->getID() ) : mine.front() );
            if( provider->chatbin.mission_selected == selected ) {
                provider->chatbin.mission_selected = nullptr;
            }
        } else if( provider->chatbin.missions_assigned.empty() ) {
            provider->chatbin.mission_selected = first_live_mission(
                    provider->chatbin.missions, provider->getID() );
        } else {
            provider->chatbin.mission_selected = first_live_mission(
                    provider->chatbin.missions_assigned, provider->getID() );
        }
    } else {
        commit_generic_mission_reward(
            *selected, opinion(), reward_owed_after );
    }

    // This section only materializes detached Lua result data.  In
    // particular, it must not perform a recovery write after assign/success/
    // failure has reached its native terminal finalizer.
    sol::table value = state.create_table();
    value["action"] = action;
    value["owner"] = owner_handle;
    value["forced"] = action == "success" && force &&
                      !goal_complete;
    value["owed_delta"] = opinion().owed - owed_before;
    value["before"] = std::move( before );
    value["after"] = npc_mission_provider_state(
                         state, *provider,
                         runtime_generation,
                         world_generation, speaker );
    value["provider_before"] = std::move( provider_before );
    value["provider_after"] = provider_service_state( state, *provider, &opinion() );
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
    if( owner != &get_avatar() ) {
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
