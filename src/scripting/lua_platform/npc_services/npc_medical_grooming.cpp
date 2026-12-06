#include "domains/items/item_reload.h"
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
#include "domains/character/player_control.h"

static const efftype_id effect_bite( "bite" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_currently_busy( "currently_busy" );
static const efftype_id effect_infected( "infected" );

namespace cata::lua_platform::npc_services_detail
{
::dialogue *service_conversation( const npc &provider,
                                  const game_handle_runtime &runtime, std::size_t world )
{
    ::dialogue *conversation = scoped_npc_service_dialogue::current( runtime, world );
    if( !conversation || mission_dialogue::resolve_dialogue_npc( *conversation ) != &provider ) {
        return nullptr;
    }
    return conversation;
}

bool owns_dialogue_service( ::dialogue *conversation, const Character &owner )
{
    if( conversation && mission_dialogue::resolve_dialogue_character( *conversation ) != &owner ) {
        return false;
    }
    return ( owner.world() != nullptr &&
             owner.world()->controls() != nullptr ? owner.world()->controls()->controlled(
                 owner ) : owner.script_actor_kind() == "avatar" ) || ( conversation &&
                         owner.has_native_player_control() );
}

mission *selected_service_mission( const npc &provider, const ::dialogue *conversation )
{
    return conversation ? conversation->const_actor( true )->selected_mission() :
           provider.chatbin.mission_selected;
}

bool integer_addition_fits( const int current, const int delta ) noexcept
{
    const std::int64_t result =
        static_cast<std::int64_t>( current ) +
        static_cast<std::int64_t>( delta );
    return result >= std::numeric_limits<int>::min() &&
           result <= std::numeric_limits<int>::max();
}

void commit_generic_mission_reward(
    mission &entry, npc_opinion &opinion, const int owed_after ) noexcept
{
    opinion.owed = owed_after;
    entry.commit_generic_reward_claim();
}

void collect_stolen_item_subtree_for_retirement(
    item &entry, std::vector<item *> &items )
{
    items.push_back( &entry );
    for( item *const contained : entry.all_items_top() ) {
        collect_stolen_item_subtree_for_retirement( *contained, items );
    }
}

void collect_stolen_item_identities(
    item &entry, npc &owner, std::vector<item *> &items )
{
    if( ccb::domains::items::is_old_owner( entry,  owner ) ) {
        // The native talk function removes a matching item before it visits
        // its contents.  The complete subtree moves with it and all handles
        // into the old inventory tree must become stale.
        collect_stolen_item_subtree_for_retirement( entry, items );
    } else if( entry.is_container() ) {
        for( item *const contained : entry.all_items_top() ) {
            collect_stolen_item_identities( *contained, owner, items );
        }
    }
}

sol::table character_service_state(
    sol::state_view lua, Character &character )
{
    std::int64_t hp = 0;
    std::int64_t maximum_hp = 0;
    for( const bodypart_id &part : character.get_all_body_parts(
             get_body_part_flags::only_main ) ) {
        hp += character.get_part_hp_cur( part );
        maximum_hp += character.get_part_hp_max( part );
    }
    sol::table result = lua.create_table();
    result["id"] = character.getID().get_value();
    result["name"] = character.get_name();
    result["avatar"] = character.script_actor_kind() == "avatar";
    result["hp"] = hp;
    result["maximum_hp"] = maximum_hp;
    result["bionics"] = character.num_bionics();
    result["mutations"] = character.get_mutations().size();
    result["mounted"] = character.is_mounted();
    result["bleeding"] = character.has_effect( effect_bleed );
    result["bitten"] = character.has_effect( effect_bite );
    result["infected"] = character.has_effect( effect_infected );
    result["inventory_stacks"] = character.inv_dump().size();
    if( character.mind().activity ) {
        result["activity"] = script_game_id(
                                 "activity",
                                 character.mind().activity.id().str() );
    } else {
        result["activity"] = sol::nil;
    }
    return result;
}

sol::table provider_service_state(
    sol::state_view lua, npc &provider, const npc_opinion *opinion )
{
    sol::table result = character_service_state(
                            std::move( lua ), provider );
    result["owed"] = opinion ? opinion->owed : provider.op_of_u.owed;
    result["attitude"] = static_cast<int>(
                             provider.get_attitude() );
    result["busy_turns"] = to_turns<std::int64_t>(
                               provider.get_effect_dur(
                                   effect_currently_busy ) );
    result["current_activity"] =
        provider.get_current_activity();
    return result;
}

Character *resolve_npc_service_character(
    const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const bool avatar_only,
    std::optional<game_handle_error> &error )
{
    if( avatar_only ) {
        Character *patient = resolve_exact_avatar(
                              handle, runtime_generation, world_generation, error );
        ccb::sim::WorldRuntime *const world =
            ( patient != nullptr && patient->world() != nullptr )
            ? patient->world() : runtime_generation.world_runtime();
        if( patient != nullptr && ( world == nullptr || world->primary_avatar() == nullptr ||
                                    patient != &world->u() ) ) {
            error = game_handle_error{
                "invalid_patient", "This NPC service requires the active avatar"
            };
            return nullptr;
        }
        return patient;
    }
    Character *result = resolve_exact_character(
                            handle, runtime_generation,
                            world_generation, error );
    if( result == nullptr ) {
        return nullptr;
    }
    error.reset();
    return result;
}

sol::table provide_medical_aid(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &patient_handle,
    const std::string &level, const bool include_allies,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( level != "basic" && level != "advanced" ) {
        throw std::invalid_argument(
            "services.npcs.medical.provide_aid level must be basic or advanced" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle, runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *patient_target = resolve_npc_service_character(
                                    patient_handle, runtime_generation,
                                    world_generation, true, error );
    if( patient_target == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character &patient = *patient_target;
    sol::table patient_before = character_service_state(
                                    state, patient );
    sol::table provider_before = provider_service_state(
                                     state, *provider );
    if( level == "advanced" ) {
        if( include_allies ) {
            talk_function::give_all_aid( *provider );
        } else {
            talk_function::give_aid( *provider );
        }
    } else if( include_allies ) {
        talk_function::lesser_give_all_aid( *provider );
    } else {
        talk_function::lesser_give_aid( *provider );
    }
    sol::table value = state.create_table();
    value["level"] = level;
    value["include_allies"] = include_allies;
    value["patient_before"] = std::move( patient_before );
    value["patient_after"] = character_service_state(
                                 state, patient );
    value["provider_before"] = std::move( provider_before );
    value["provider_after"] = provider_service_state(
                                  state, *provider );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table open_bionic_service(
    sol::this_state lua, const game_handle &provider_handle,
    const std::string &operation,
    const game_handle &patient_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( operation != "install" && operation != "remove" ) {
        throw std::invalid_argument(
            "services.npcs.medical.open_bionic_service operation must be install or remove" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle, runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *patient = resolve_exact_character(
                             patient_handle, runtime_generation,
                             world_generation, error );
    if( patient == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table patient_before = character_service_state(
                                    state, *patient );
    sol::table provider_before = provider_service_state(
                                     state, *provider );
    const int bionics_before = patient->num_bionics();
    if( operation == "install" ) {
        talk_function::bionic_install( *provider, *patient );
    } else {
        talk_function::bionic_remove( *provider, *patient );
    }
    sol::table value = state.create_table();
    value["operation"] = operation;
    value["changed"] =
        bionics_before != patient->num_bionics();
    value["patient_before"] = std::move( patient_before );
    value["patient_after"] = character_service_state(
                                 state, *patient );
    value["provider_before"] = std::move( provider_before );
    value["provider_after"] = provider_service_state(
                                  state, *provider );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table repair_bionic_limbs_with_provider(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &patient_handle,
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
    Character *patient_target = resolve_npc_service_character(
                                    patient_handle, runtime_generation,
                                    world_generation, true, error );
    if( patient_target == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character &patient = *patient_target;
    sol::table patient_before = character_service_state(
                                    state, patient );
    sol::table provider_before = provider_service_state(
                                     state, *provider );
    talk_function::repair_bionic_limbs( *provider );
    sol::table value = state.create_table();
    value["patient_before"] = std::move( patient_before );
    value["patient_after"] = character_service_state(
                                 state, patient );
    value["provider_before"] = std::move( provider_before );
    value["provider_after"] = provider_service_state(
                                  state, *provider );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table open_grooming_style(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &client_handle,
    const std::string &area,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( area != "hair" && area != "beard" ) {
        throw std::invalid_argument(
            "services.npcs.grooming.open_style area must be hair or beard" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle, runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *client_target = resolve_npc_service_character(
                                   client_handle, runtime_generation,
                                   world_generation, true, error );
    if( client_target == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character &client = *client_target;
    const std::size_t mutations_before =
        client.get_mutations().size();
    if( area == "hair" ) {
        talk_function::barber_hair( *provider );
    } else {
        talk_function::barber_beard( *provider );
    }
    sol::table value = state.create_table();
    value["area"] = area;
    value["completed"] = true;
    value["mutation_count_before"] = mutations_before;
    value["mutation_count_after"] =
        client.get_mutations().size();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table provide_grooming(
    sol::this_state lua, const game_handle &provider_handle,
    const game_handle &client_handle,
    const std::string &service,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( service != "haircut" && service != "shave" ) {
        throw std::invalid_argument(
            "services.npcs.grooming.provide service must be haircut or shave" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *provider = resolve_exact_npc(
                        provider_handle, runtime_generation,
                        world_generation, error );
    if( provider == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *client_target = resolve_npc_service_character(
                                   client_handle, runtime_generation,
                                   world_generation, true, error );
    if( client_target == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character &client = *client_target;
    sol::table before = character_service_state(
                            state, client );
    if( service == "haircut" ) {
        talk_function::buy_haircut( *provider );
    } else {
        talk_function::buy_shave( *provider );
    }
    sol::table value = state.create_table();
    value["service"] = service;
    value["before"] = std::move( before );
    value["after"] = character_service_state(
                         state, client );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::npc_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
