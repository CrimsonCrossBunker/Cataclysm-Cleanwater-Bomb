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
#include "domains/npc/npctalk.h"
#include "domains/npc/npctrade.h"
#include "activities/player_activity.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include "scripting/lua_platform/npc_services/npc_services_internal.h"

namespace cata::lua_platform
{
using namespace npc_services_detail;

scoped_npc_service_dialogue::scoped_npc_service_dialogue( ::dialogue &conversation,
        std::shared_ptr<dialogue::dialogue_session> session )
    : conversation_( &conversation ), session_( std::move( session ) )
{
    if( session_ ) {
        owner_ = session_->runtime_identity_.owner_.lock();
        if( owner_ ) {
            previous_ = static_cast<const scoped_npc_service_dialogue *>(
                            owner_->active_npc_service_dialogue() );
            owner_->set_active_npc_service_dialogue( this );
        }
    }
}

scoped_npc_service_dialogue::~scoped_npc_service_dialogue()
{
    if( owner_ ) {
        owner_->set_active_npc_service_dialogue( previous_ );
    }
}

::dialogue *scoped_npc_service_dialogue::current( const game_handle_runtime &runtime,
        std::size_t world )
{
    const game_handle_runtime_owner_ptr owner = runtime.owner_.lock();
    if( !owner || !owner->is_active() ) {
        return nullptr;
    }
    const auto *const active =
        static_cast<const scoped_npc_service_dialogue *>( owner->active_npc_service_dialogue() );
    if( !active || !active->session_ ||
        active->session_->validation_error( active->conversation_, runtime, world ) ) {
        return nullptr;
    }
    return active->conversation_;
}


namespace
{

void install_npc_medical_and_grooming_services(
    sol::table &npcs,
    sol::state_view lua,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    sol::table medical = lua.create_table();
    medical.set_function(
        "provide_aid",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
            const game_handle & patient,
            const sol::optional<std::string> &level,
    const sol::optional<bool> &include_allies ) {
        require_write();
        return provide_medical_aid(
                   state, provider, patient, level.value_or( "basic" ),
                   include_allies.value_or( false ),
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    medical.set_function(
        "open_bionic_service",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
            const std::string & operation,
    const game_handle & patient ) {
        require_write();
        return open_bionic_service(
                   state, provider, operation, patient,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    medical.set_function(
        "repair_bionic_limbs",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
    const game_handle & patient ) {
        require_write();
        return repair_bionic_limbs_with_provider(
                   state, provider, patient,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs["medical"] = std::move( medical );

    sol::table grooming = lua.create_table();
    grooming.set_function(
        "open_style",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
            const game_handle & client,
    const std::string & area ) {
        require_write();
        return open_grooming_style(
                   state, provider, client, area,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    grooming.set_function(
        "provide",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
            const game_handle & client,
    const std::string & service ) {
        require_write();
        return provide_grooming(
                   state, provider, client, service,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs["grooming"] = std::move( grooming );
}

void install_npc_training_services(
    sol::table &npcs,
    sol::state_view lua,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::table training = lua.create_table();
    training.set_function(
        "offerings",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state state,
            const game_handle & teacher,
    const game_handle & student ) {
        require_read();
        return npc_training_offerings(
                   state, teacher, student,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    training.set_function(
        "start",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state,
            const game_handle & teacher,
            const sol::table & students,
    const script_game_id & subject ) {
        require_write();
        return start_npc_training(
                   state, teacher, students, subject,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    training.set_function(
        "start_selected",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state,
            const game_handle & provider,
            const game_handle & student,
    const std::string & mode ) {
        require_write();
        return start_selected_npc_training(
                   state, provider, student, mode,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs["training"] = std::move( training );
}

void install_npc_mission_read_services(
    sol::table &missions,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    missions.set_function(
        "state",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state state, const game_handle & provider ) {
        require_read();
        return get_npc_mission_provider_state(
                   state, provider,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "assigned_for_owner",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state state, const game_handle & provider,
    const game_handle & owner ) {
        require_read();
        return get_npc_mission_assigned_for_owner(
                   state, provider, owner,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "available_count",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state state, const game_handle & provider ) {
        require_read();
        return get_npc_mission_available_count(
                   state, provider,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "selected_condition",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state state, const game_handle & provider,
    const game_handle & owner, const std::string & predicate ) {
        require_read();
        return get_npc_mission_selected_condition(
                   state, provider, owner, predicate,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "selected_has_goal",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state state, const game_handle & provider,
    const std::string & goal_name ) {
        require_read();
        return get_npc_mission_selected_has_goal(
                   state, provider, goal_name,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "selected_has_generic_rewards",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state state, const game_handle & provider ) {
        require_read();
        return get_npc_mission_selected_has_generic_rewards(
                   state, provider,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void install_npc_mission_write_services(
    sol::table &missions,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    missions.set_function(
        "select",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
    const mission_token & token ) {
        require_write();
        return select_npc_mission(
                   state, provider, token,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "offer",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
    const script_game_id & mission ) {
        require_write();
        return offer_npc_mission(
                   state, provider, mission,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "add_assigned",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
            const game_handle & owner,
    const script_game_id & mission ) {
        require_write();
        return add_assigned_npc_mission(
                   state, provider, owner, mission,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "assign_selected",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
    const game_handle & owner ) {
        require_write();
        return run_selected_npc_mission_action(
                   state, provider, owner, "assign", false,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "succeed_selected",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
            const game_handle & owner,
    const sol::optional<bool> &force ) {
        require_write();
        return run_selected_npc_mission_action(
                   state, provider, owner, "success",
                   force.value_or( false ),
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "fail_selected",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
    const game_handle & owner ) {
        require_write();
        return run_selected_npc_mission_action(
                   state, provider, owner, "failure", false,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "clear_selected",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
    const game_handle & owner ) {
        require_write();
        return run_selected_npc_mission_action(
                   state, provider, owner, "clear", false,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "claim_selected_reward",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
    const game_handle & owner ) {
        require_write();
        return run_selected_npc_mission_action(
                   state, provider, owner, "reward", false,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "open_selected_reward_trade",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & provider,
    const game_handle & owner ) {
        require_write();
        return open_selected_npc_mission_reward_trade(
                   state, provider, owner,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

void install_npc_dialogue_and_order_services(
    sol::table &npcs,
    sol::state_view lua,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::table dialogue = lua.create_table();
    dialogue.set_function(
        "finish",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state state, const game_handle & handle ) {
        require_write();
        return finish_npc_dialogue(
                   state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    dialogue.set_function(
        "provoke_combat",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state state, const game_handle & handle ) {
        require_write();
        return provoke_npc_combat(
                   state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs["dialogue"] = std::move( dialogue );

    npcs.set_function(
        "drop_weapon",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state state, const game_handle & handle ) {
        require_write();
        return drop_npc_weapon(
                   state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "drop_stolen_items",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state state, const game_handle & handle ) {
        require_write();
        return drop_stolen_npc_items(
                   state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );

    sol::table orders = lua.create_table();
    orders.set_function(
        "run",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state state, const game_handle & handle,
    const std::string & order ) {
        require_write();
        return run_npc_order(
                   state, handle, order,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    orders.set_function(
        "open_pickup_rules",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state state, const game_handle & handle ) {
        require_write();
        return open_npc_pickup_rules(
                   state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    orders.set_function(
        "choose_combat_style",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state state, const game_handle & handle ) {
        require_write();
        return choose_npc_combat_style(
                   state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    orders.set_function(
        "open_character_sheet",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state state, const game_handle & handle ) {
        require_read();
        return open_npc_character_sheet(
                   state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs["orders"] = std::move( orders );
}

} // namespace

void install_npc_domain_services(
    sol::table &npcs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( npcs.lua_state() );
    install_npc_medical_and_grooming_services(
        npcs, lua, current_runtime_generation, current_world_generation, require_write );
    install_npc_training_services(
        npcs, lua, current_runtime_generation, current_world_generation,
        require_read, require_write );
    sol::table missions = lua.create_table();
    install_npc_mission_read_services(
        missions, current_runtime_generation, current_world_generation, require_read );
    install_npc_mission_write_services(
        missions, current_runtime_generation, current_world_generation, require_write );
    npcs["missions"] = std::move( missions );
    install_npc_dialogue_and_order_services(
        npcs, lua, current_runtime_generation, current_world_generation,
        require_read, require_write );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
