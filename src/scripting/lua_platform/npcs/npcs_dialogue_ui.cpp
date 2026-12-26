#include "scripting/lua_platform/npcs/npcs_internal.h"
#include "domains/character/player_session_state.h"
#include "domains/computer/computer.h"
#include "domains/creatures/monster.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_furniture.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/npc/npc.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::npcs_detail
{

namespace
{

void validate_dialogue_topic(
    const std::string &topic,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( topic.empty() || topic.size() > maximum_npc_topic_bytes ||
    std::any_of( topic.begin(), topic.end(), []( const unsigned char ch ) {
    return ch < 0x20U || ch == 0x7fU;
} ) ) {
        throw std::invalid_argument(
            "services.npcs.open_dialogue topic requires 1 to 256 non-control bytes" );
    }
    if( get_talk_topic( topic ) == nullptr &&
        !detail::runtime_has_dialogue_topic(
            topic, runtime_generation, world_generation ) ) {
        throw std::invalid_argument(
            "services.npcs.open_dialogue received an unknown dialogue topic" );
    }
}

item *find_character_item_by_uid(
    Character &character, const std::int64_t uid )
{
    item *found = nullptr;
    character.visit_items(
    [&]( item * entry, item * ) {
        if( entry->uid().get_value() == uid ) {
            found = entry;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    return found;
}

sol::table offer_item_to_npc(
    sol::this_state lua, const game_handle &npc_handle,
    const game_handle &giver_handle,
    const game_handle &item_handle, const bool use_item,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *recipient = resolve_exact_npc(
                         npc_handle, runtime_generation,
                         world_generation, error );
    if( recipient == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *giver = resolve_exact_character(
                           giver_handle, runtime_generation,
                           world_generation, error );
    if( giver == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const native_handle_result<item> resolved_item =
        item_handle.resolve_item(
            runtime_generation, world_generation );
    if( !resolved_item ) {
        return make_game_error_result(
                   state, *resolved_item.error );
    }
    item *offered = resolved_item.value;
    if( !giver->has_item( *offered ) ) {
        return make_game_error_result( state, {
            "not_owned",
            "services.npcs.offer_item requires the exact item to belong to giver"
        } );
    }
    const std::int64_t uid = offered->uid().get_value();
    const int charges_before = offered->charges;
    const int damage_before = offered->damage();
    const int moves_before = giver->get_moves();
    talker_npc recipient_talker( recipient );
    const std::string reason = recipient_talker.give_item_to(
                                   item_location( *giver, offered ),
                                   use_item );
    item *recipient_item = find_character_item_by_uid(
                               *recipient, uid );
    item *giver_item = find_character_item_by_uid(
                           *giver, uid );

    std::string outcome = "retained";
    if( recipient_item != nullptr ) {
        outcome = "transferred";
    } else if( giver_item == nullptr ) {
        outcome = use_item ? "consumed" : "removed";
    } else if( giver_item->charges != charges_before ||
               giver_item->damage() != damage_before ) {
        outcome = "used_partial";
    }
    sol::table value = state.create_table();
    value["accepted"] = outcome != "retained";
    value["outcome"] = outcome;
    value["reason"] = reason;
    value["uid"] = uid;
    value["requested_use"] = use_item;
    value["giver_moves_spent"] =
        moves_before - giver->get_moves();
    value["recipient_has_item"] =
        recipient_item != nullptr;
    value["giver_has_item"] =
        giver_item != nullptr;
    if( giver_item != nullptr ) {
        value["remaining_charges"] =
            giver_item->charges;
    } else if( recipient_item != nullptr ) {
        value["remaining_charges"] =
            recipient_item->charges;
    } else {
        value["remaining_charges"] = 0;
    }
    recipient->invalidate_crafting_inventory();
    giver->invalidate_crafting_inventory();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

std::optional<game_handle> extract_dialogue_target_handle(
    const sol::object &target )
{
    if( target.is<game_handle>() ) {
        return target.as<game_handle>();
    }
    if( target.get_type() == sol::type::table ) {
        const sol::table tbl = target.as<sol::table>();
        const sol::object mt_obj = tbl[sol::metatable_key];
        if( mt_obj.valid() && mt_obj.get_type() == sol::type::table ) {
            const sol::object hidden =
                mt_obj.as<sol::table>().raw_get<sol::object>( "__ccb_handle" );
            if( hidden.valid() && hidden.is<game_handle>() ) {
                return hidden.as<game_handle>();
            }
        }
    }
    return std::nullopt;
}

sol::table open_npc_dialogue(
    sol::this_state lua, const sol::object &target_obj,
    const game_handle &speaker_handle,
    const sol::object &topic_obj,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::function<void()> &invalidate_handles )
{
    sol::state_view state( lua );
    const std::optional<game_handle> target_handle =
        extract_dialogue_target_handle( target_obj );
    if( !target_handle ) {
        throw std::invalid_argument(
            "services.npcs.open_dialogue requires an NPC, monster, or computer target" );
    }
    std::string topic_str;
    if( topic_obj.valid() && topic_obj.get_type() != sol::type::lua_nil ) {
        if( topic_obj.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.npcs.open_dialogue topic must be a string when provided" );
        }
        topic_str = topic_obj.as<std::string>();
        validate_dialogue_topic(
            topic_str, runtime_generation, world_generation );
    }
    std::optional<game_handle_error> error;
    npc *npc_entry = nullptr;
    monster *mon_entry = nullptr;
    computer *comp_entry = nullptr;
    if( target_handle->kind() == game_handle_kind::computer ) {
        const native_handle_result<computer> resolved =
            target_handle->resolve_computer( runtime_generation, world_generation );
        if( !resolved ) {
            return make_game_error_result( state, *resolved.error );
        }
        comp_entry = resolved.value;
    } else if( target_handle->kind() == game_handle_kind::creature &&
               target_handle->subtype_name() == "monster" ) {
        mon_entry = resolve_exact_monster(
                        *target_handle, runtime_generation, world_generation, error );
        if( mon_entry == nullptr ) {
            return make_game_error_result( state, *error );
        }
    } else {
        npc_entry = resolve_exact_npc(
                        *target_handle, runtime_generation, world_generation, error );
        if( npc_entry == nullptr ) {
            return make_game_error_result( state, *error );
        }
    }
    Character *player = resolve_exact_avatar(
                            speaker_handle, runtime_generation,
                            world_generation, error );
    if( player == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::int64_t speaker_id_before =
        player->getID().get_value();
    ccb::sim::WorldRuntime *const talk_world =
        player->world() != nullptr ? player->world() : runtime_generation.world_runtime();
    int result = 0;
    if( npc_entry != nullptr ) {
        if( talk_world != nullptr && talk_world->sim_ops() != nullptr ) {
            result = talk_world->sim_ops()->talk_to_npc( *player, *npc_entry, topic_str );
        }
    } else if( mon_entry != nullptr ) {
        result = static_cast<int>( ccb::domains::character::talk_to(
                                       *player, talker::create( *mon_entry ), false, false, false,
                                       topic_str, std::string(), false ) );
    } else if( comp_entry != nullptr ) {
        result = static_cast<int>( ccb::domains::character::talk_to(
                                       *player, std::make_unique<talker_furniture>( comp_entry ),
                                       false, true, false, topic_str, std::string(), false ) );
    }
    const std::int64_t speaker_id_after =
        player->getID().get_value();
    const bool handles_invalidated =
        speaker_id_before != speaker_id_after;
    if( handles_invalidated ) {
        invalidate_handles();
    }
    return detail::make_npc_dialogue_result( state, result );
}

sol::table open_npc_rules(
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
    const npc_ai_rules_snapshot before_snapshot = capture_ai_rules( *entry );
    sol::table before = snapshot_ai_rules( state, before_snapshot );
    entry = resolve_exact_npc(
                handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    ccb::sim::prompts::show_follower_rules_ui( entry );
    entry = resolve_exact_npc(
                handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const npc_ai_rules_snapshot after = capture_ai_rules( *entry );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_ai_rules( state, after );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table open_npc_control_menu(
    sol::this_state lua,
    const sol::optional<game_handle> &avatar_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::function<void()> &invalidate_handles )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *player = nullptr;
    if( avatar_handle ) {
        player = resolve_exact_avatar(
                     *avatar_handle, runtime_generation,
                     world_generation, error );
        if( player == nullptr ) {
            return make_game_error_result( state, *error );
        }
    } else {
        ccb::sim::WorldRuntime *const wr = runtime_generation.world_runtime();
        player = wr != nullptr ? wr->primary_avatar() : nullptr;
        if( player == nullptr ) {
            return make_game_error_result( state, {
                "unavailable", "services.npcs.open_control_menu requires an active avatar"
            } );
        }
    }
    const std::int64_t speaker_id_before =
        player->getID().get_value();
    ccb::sim::WorldRuntime *const ctrl_world =
        player->world() != nullptr ? player->world() : runtime_generation.world_runtime();
    if( ctrl_world != nullptr && ctrl_world->sim_ops() != nullptr ) {
        ctrl_world->sim_ops()->control_npc_menu( *player );
    }
    const std::int64_t speaker_id_after =
        player->getID().get_value();
    const bool changed = speaker_id_before != speaker_id_after;
    if( changed ) {
        invalidate_handles();
    }
    sol::table value = state.create_table();
    value["changed"] = changed;
    value["speaker_id_before"] = speaker_id_before;
    value["speaker_id_after"] = speaker_id_after;
    value["handles_invalidated"] = changed;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table take_control_of_npc(
    sol::this_state lua, const game_handle &handle,
    const game_handle &avatar_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::function<void()> &require_write,
    const std::function<void()> &invalidate_handles,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation )
{
    require_write();
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = nullptr;
    Character *owner = nullptr;
    if( !resolve_exact_npc_with_avatar_owner(
            handle, avatar_handle, runtime_generation, world_generation,
            entry, owner, error ) ) {
        return make_game_error_result( state, *error );
    }
    if( !entry->is_player_ally() ) {
        return make_game_error_result( state, {
            "not_an_ally",
            "services.npcs.take_control requires an allied NPC"
        } );
    }
    const ccb::sim::WorldRuntime *const world =
        owner->world() != nullptr ? owner->world() :
        ( entry->world() != nullptr ? entry->world() : runtime_generation.world_runtime() );
    if( world == nullptr ) {
        return make_game_error_result( state, {
            "world_unavailable",
            "services.npcs.take_control requires an active game world"
        } );
    }
    const std::int64_t controlled_id =
        entry->getID().get_value();
    const std::string controlled_name = entry->get_name();
    if( world->sim_ops() != nullptr ) {
        const_cast<ccb::sim::WorldRuntime *>( world )->sim_ops()->control_npc( *owner, *entry );
    }

    // control_npc swaps native Character storage and logical identities.
    // Invalidate every pre-swap handle instead of allowing a safe_reference
    // to silently resolve to a different logical character.
    invalidate_handles();
    const tripoint_abs_ms position = owner->pos_abs();
    const game_handle new_avatar_handle = game_handle::from_creature(
    *owner, {
        "avatar", owner->getID().get_value(),
        position.x(), position.y(), position.z(), {}
    }, current_runtime_generation(), current_world_generation() );
    sol::table value = state.create_table();
    value["avatar"] = new_avatar_handle;
    value["controlled_id"] = controlled_id;
    value["controlled_name"] = controlled_name;
    value["handles_invalidated"] = true;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

} // namespace

void register_npc_dialogue_ui_services(
    sol::table &npcs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<void()> &invalidate_handles )
{
    npcs.set_function(
        "offer_item",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state,
            const game_handle & recipient,
            const game_handle & giver,
            const game_handle & item,
    const sol::optional<bool> &use_item ) {
        require_write();
        return offer_item_to_npc(
                   lua_state, recipient, giver, item,
                   use_item.value_or( false ),
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "open_dialogue",
        [current_runtime_generation, current_world_generation,
                                     require_write, invalidate_handles](
            sol::this_state lua_state, const sol::object & target,
            const game_handle & speaker,
    const sol::object & topic ) {
        require_write();
        return open_npc_dialogue(
                   lua_state, target, speaker, topic,
                   current_runtime_generation(),
                   current_world_generation(),
                   invalidate_handles );
    } );
    npcs.set_function(
        "open_rules",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return open_npc_rules(
                   lua_state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "open_control_menu",
        [current_runtime_generation, current_world_generation,
                                     require_write, invalidate_handles](
    sol::this_state lua_state, const sol::optional<game_handle> &avatar_handle ) {
        require_write();
        return open_npc_control_menu(
                   lua_state, avatar_handle,
                   current_runtime_generation(),
                   current_world_generation(), invalidate_handles );
    } );
    npcs.set_function(
        "take_control",
        [current_runtime_generation, current_world_generation,
                                     require_write, invalidate_handles](
            sol::this_state lua_state, const game_handle & handle,
    const game_handle & avatar_handle ) {
        return take_control_of_npc(
                   lua_state, handle, avatar_handle,
                   current_runtime_generation(),
                   current_world_generation(),
                   require_write,
                   invalidate_handles,
                   current_runtime_generation,
                   current_world_generation );
    } );
    npcs.set_function(
        "ai_rules",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        std::optional<game_handle_error> error;
        const npc *entry = resolve_exact_npc(
                               handle, current_runtime_generation(),
                               current_world_generation(), error );
        if( entry == nullptr ) {
            return make_game_error_result( lua_state, *error );
        }
        sol::state_view state( lua_state );
        const npc_ai_rules_snapshot snapshot = capture_ai_rules( *entry );
        return make_game_value_result(
                   state, sol::make_object(
                       state, snapshot_ai_rules( state, snapshot ) ) );
    } );
}

} // namespace cata::lua_platform::npcs_detail

#endif // CATA_ENABLE_LUA_PLATFORM
