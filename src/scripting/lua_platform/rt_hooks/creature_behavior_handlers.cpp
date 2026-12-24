#include "scripting/lua_platform/rt_hooks/impl.h"
#include "domains/items/item_reload.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/items/item_category.h"
#include "domains/items/itype.h"
#include "domains/systems/magic.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform
{

using detail::apply_platform_hook_table;
using detail::callback_scope;
using detail::persistent_item_hint;
using detail::persistent_task_item_hint;
using detail::platform_callback_payload;
using detail::platform_callback_talker_to_lua;
using detail::platform_creature_handle;
using detail::platform_event_character;
using detail::platform_item_handle;
using detail::platform_talker_to_lua;
using detail::platform_vehicle_handle;
using detail::report_callback_error;

std::optional<bool> invoke_behavior_condition_handler(
    const std::string_view mod_id, const std::string_view behavior_id,
    const std::string_view handler_id, const Creature *subject,
    const std::string_view argument )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "behavior_condition",
                                  "Lua-first behavior condition unavailable" );
        return std::nullopt;
    }

    sol::table payload = owner->lua->create_table();
    payload["behavior_id"] = std::string( behavior_id );
    payload["argument"] = std::string( argument );
    if( subject == nullptr ) {
        payload["subject_kind"] = "none";
        payload["subject"] = sol::lua_nil;
    } else {
        payload["subject_kind"] = subject->script_actor_kind() == "avatar" ? "avatar" :
                                  subject->script_actor_kind() == "npc" ? "npc" :
                                  subject->monster_type_id().has_value() ? "monster" : "creature";
        payload["subject"] = platform_creature_handle( *owner, *subject );
    }

    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        detail::report_lua_error( *owner, handler_id, "behavior_condition",
                                  "Lua-first behavior condition must return exactly one boolean" );
        return std::nullopt;
    }
    return result.get<bool>();
}

std::optional<bool> invoke_shopkeeper_whitelist_handler(
    const std::string_view mod_id, const std::string_view handler_id,
    const item &candidate, const npc &shopkeeper )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "shopkeeper_whitelist",
                                  "Lua-first shopkeeper whitelist unavailable" );
        return std::nullopt;
    }

    sol::table payload = owner->lua->create_table();
    sol::table item_value = owner->lua->create_table();
    item_value["id"] = cata::lua_platform::script_game_id(
                           "item", candidate.typeId().str() );
    item_value["category_id"] = ccb::domains::items::get_category_shallow( candidate ).get_id().str();
    item_value["comestible"] = candidate.is_comestible();
    item_value["food"] = candidate.is_food();
    item_value["medication"] = candidate.is_medication();
    item_value["base_enjoyment"] = candidate.is_comestible() ?
                                   candidate.get_comestible()->get_fun() : 0;
    item_value["fresh"] = ccb::domains::items::is_fresh( candidate );
    item_value["going_bad"] = ccb::domains::items::is_going_bad( candidate );
    item_value["rotten"] = ccb::domains::items::rotten( candidate );
    payload["item"] = std::move( item_value );

    sol::table shopkeeper_value = owner->lua->create_table();
    shopkeeper_value["name"] = shopkeeper.get_name();
    shopkeeper_value["class_id"] = shopkeeper.myclass.str();
    shopkeeper_value["faction_id"] = shopkeeper.get_fac_id().str();
    payload["shopkeeper"] = std::move( shopkeeper_value );

    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        detail::report_lua_error( *owner, handler_id, "shopkeeper_whitelist",
                                  "Lua-first shopkeeper whitelist must return exactly one boolean" );
        return std::nullopt;
    }
    return result.get<bool>();
}

std::optional<double> invoke_behavior_score_handler(
    const std::string_view mod_id, const std::string_view behavior_id,
    const std::string_view handler_id, const Creature *subject,
    const std::string_view argument )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "behavior_score",
                                  "Lua-first behavior score unavailable" );
        return std::nullopt;
    }

    sol::table payload = owner->lua->create_table();
    payload["behavior_id"] = std::string( behavior_id );
    payload["argument"] = std::string( argument );
    if( subject == nullptr ) {
        payload["subject_kind"] = "none";
        payload["subject"] = sol::lua_nil;
    } else {
        payload["subject_kind"] = subject->script_actor_kind() == "avatar" ? "avatar" :
                                  subject->script_actor_kind() == "npc" ? "npc" :
                                  subject->monster_type_id().has_value() ? "monster" : "creature";
        payload["subject"] = platform_creature_handle( *owner, *subject );
    }

    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::number ) {
        detail::report_lua_error( *owner, handler_id, "behavior_score",
                                  "Lua-first behavior score must return exactly one finite number" );
        return std::nullopt;
    }
    const double value = result.get<double>();
    if( !std::isfinite( value ) ||
        std::abs( value ) > std::numeric_limits<float>::max() ) {
        detail::report_lua_error( *owner, handler_id, "behavior_score",
                                  "Lua-first behavior score returned a value outside the native float range" );
        return std::nullopt;
    }
    return value;
}

std::optional<bool> invoke_monster_attack_handler(
    const std::string_view mod_id, const std::string_view attack_id,
    const std::string_view handler_id, const Creature &attacker, const Creature *target )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "monster_attack",
                                  "Lua-first monster attack unavailable" );
        return std::nullopt;
    }

    sol::table payload = owner->lua->create_table();
    payload["attack_id"] = std::string( attack_id );
    payload["attacker"] = platform_creature_handle( *owner, attacker );
    payload["attacker_size"] = static_cast<int>( attacker.get_size() );
    if( target ) {
        payload["target_size"] = static_cast<int>( target->get_size() );
    }
    payload["target"] = target == nullptr ?
                        sol::make_object( *owner->lua, sol::lua_nil ) :
                        sol::make_object( *owner->lua,
                                          platform_creature_handle( *owner, *target ) );

    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        detail::report_lua_error( *owner, handler_id, "monster_attack",
                                  "Lua-first monster attack must return exactly one boolean" );
        return std::nullopt;
    }
    return result.get<bool>();
}

void invoke_monster_attack_result_handler(
    const std::string_view monster_type_id, const std::string_view attack_id,
    const std::string_view mod_id, const std::string_view handler_id,
    Creature &attacker, Creature *target, const int total_damage )
{
    if( mod_id.empty() || handler_id.empty() ) {
        return;
    }
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        detail::report_lua_error( mod_id, handler_id, "monster_attack_result",
                                  "Lua-first monster attack result runtime unavailable",
                                  {}, attacker.world() );
        return;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "monster_attack_result",
                                  "Lua-first monster attack result handler unavailable" );
        return;
    }
    sol::table payload = owner->lua->create_table();
    payload["monster_type_id"] = std::string( monster_type_id );
    payload["attack_id"] = std::string( attack_id );
    payload["attacker"] = platform_creature_handle( *owner, attacker );
    payload["target"] = target == nullptr ?
                        sol::make_object( *owner->lua, sol::lua_nil ) :
                        sol::make_object( *owner->lua,
                                          platform_creature_handle( *owner, *target ) );
    payload["total_damage"] = total_damage;
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
    }
}

void invoke_monster_death_handler(
    const std::string_view monster_type_id, const std::string_view mod_id,
    const std::string_view handler_id, Creature &monster, Creature *killer,
    const tripoint_abs_ms &position )
{
    if( mod_id.empty() || handler_id.empty() ) {
        return;
    }
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        detail::report_lua_error( mod_id, handler_id, "monster_death",
                                  "Lua-first monster death runtime unavailable",
                                  {}, monster.world() );
        return;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "monster_death",
                                  "Lua-first monster death handler unavailable" );
        return;
    }
    sol::table payload = owner->lua->create_table();
    payload["monster_type_id"] = std::string( monster_type_id );
    payload["monster"] = platform_creature_handle( *owner, monster );
    payload["killer"] = killer == nullptr ?
                        sol::make_object( *owner->lua, sol::lua_nil ) :
                        sol::make_object( *owner->lua,
                                          platform_creature_handle( *owner, *killer ) );
    sol::table point = owner->lua->create_table();
    point["coordinate_space"] = "abs_ms";
    point["x"] = position.x();
    point["y"] = position.y();
    point["z"] = position.z();
    payload["position"] = std::move( point );
    if( killer != nullptr ) {
        payload["killer_position"] = script_tripoint_coord::from_native(
                                         coords::origin::abs, coords::scale::map_square, killer->pos_abs().raw() );
    }
    // Keep reads scoped to this invocation, without making a dead GameHandle live.
    const std::shared_ptr<safe_reference<Creature>> variable_source =
                std::make_shared<safe_reference<Creature>>( monster.get_safe_reference() );
    payload.set_function( "get_number",
                          [source = std::weak_ptr<safe_reference<Creature>>( variable_source )](
    const std::string & key ) -> std::optional<double> {
        const std::shared_ptr<safe_reference<Creature>> readable = source.lock();
        const Creature *dead = readable ? readable->get() : nullptr;
        if( dead == nullptr )
        {
            throw std::runtime_error( "Monster death variable reads require an active death callback" );
        }
        const diag_value *stored = dead->maybe_get_value( key );
        return stored ? std::optional<double>( stored->dbl() ) : std::nullopt;
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
    }
}

std::optional<bool> invoke_npc_death_handler(
    const std::string_view npc_template_id, const std::string_view mod_id,
    const std::string_view handler_id, npc &subject, Creature *killer,
    const tripoint_abs_ms &position )
{
    if( mod_id.empty() || handler_id.empty() ) {
        return std::nullopt;
    }
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        detail::report_lua_error( mod_id, handler_id, "npc_death",
                                  "Lua-first NPC death runtime unavailable",
                                  {}, subject.world() );
        return false;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "npc_death",
                                  "Lua-first NPC death handler unavailable" );
        return false;
    }
    sol::table payload = owner->lua->create_table();
    payload["npc_template_id"] = std::string( npc_template_id );
    payload["npc"] = platform_creature_handle( *owner, subject );
    payload["killer"] = killer == nullptr ?
                        sol::make_object( *owner->lua, sol::lua_nil ) :
                        sol::make_object( *owner->lua,
                                          platform_creature_handle( *owner, *killer ) );
    sol::table point = owner->lua->create_table();
    point["coordinate_space"] = "abs_ms";
    point["x"] = position.x();
    point["y"] = position.y();
    point["z"] = position.z();
    payload["position"] = std::move( point );
    // The death callback can act on its dying NPC without making the general
    // Creature handle live or leaving a callable native reference behind.
    const auto target = std::make_shared<safe_reference<Creature>>( subject.get_safe_reference() );
    const auto require_subject = [weak = std::weak_ptr<safe_reference<Creature>>( target )]() -> npc & {
        const auto reference = weak.lock();
        Creature *dying = reference ? reference->get() : nullptr;
        if( dying == nullptr )
        {
            throw std::runtime_error( "NPC death actions require an active death callback" );
        }
        return static_cast<npc &>( *dying );
    };
    payload.set_function( "prevent_death", [require_subject]() {
        require_subject().prevent_death();
    } );
    payload.set_function( "cast_spell", [require_subject]( const script_game_id & requested ) {
        npc &caster = require_subject();
        if( requested.kind() != "spell" || !requested.is_valid() ) {
            throw std::invalid_argument( "NPC death cast_spell requires a valid spell ID" );
        }
        const fake_spell cast( spell_id( requested.value() ), false, std::nullopt );
        const safe_reference<Creature> caster_ref = caster.get_safe_reference();
        cast.get_spell( caster, 0 ).cast_all_effects( caster, caster.pos_bub() );
        if( const Creature *remaining = caster_ref.get() ) {
            remaining->add_msg_player_or_npc( cast.trigger_message.translated(),
                                              cast.npc_trigger_message.translated() );
        }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return false;
    }
    if( result.return_count() == 0 || result.get_type() == sol::type::nil ) {
        return true;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        detail::report_lua_error( *owner, handler_id, "npc_death",
                                  "Lua-first NPC death handler must return a boolean or nil" );
        return false;
    }
    return result.get<bool>();
}

void invoke_examine_handler(
    const std::string_view target_kind, const std::string_view target_id,
    const std::string_view mod_id, const std::string_view handler_id,
    Character &character, const tripoint_bub_ms &position )
{
    if( mod_id.empty() || handler_id.empty() ) {
        return;
    }
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        detail::report_lua_error( mod_id, handler_id, "examine",
                                  "Lua-first examine runtime unavailable",
                                  {}, character.world() );
        return;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "examine",
                                  "Lua-first examine handler unavailable" );
        return;
    }
    const ccb::sim::WorldRuntime *const world =
        ( character.world() != nullptr && character.world()->active_map_context() != nullptr )
        ? character.world() : owner->world_runtime;
    map &here = world->current_map();
    const tripoint_abs_ms absolute = here.get_abs( position );
    sol::table payload = owner->lua->create_table();
    payload["target_kind"] = std::string( target_kind );
    payload["target_id"] = target_id.empty() ?
                           ( target_kind == "terrain" ? here.ter( position ).id().str() :
                             here.furn( position ).id().str() ) : std::string( target_id );
    payload["terrain_id"] = here.ter( position ).id().str();
    payload["furniture_id"] = here.furn( position ).id().str();
    payload["character"] = platform_creature_handle( *owner, character );
    sol::table point = owner->lua->create_table();
    point["coordinate_space"] = "abs_ms";
    point["x"] = absolute.x();
    point["y"] = absolute.y();
    point["z"] = absolute.z();
    payload["position"] = std::move( point );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner, &character );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
    }
}

std::optional<bool> invoke_mortar_condition_handler(
    const std::string_view mod_id, const std::string_view handler_id,
    const const_dialogue &dialogue )
{
    if( mod_id.empty() || handler_id.empty() ) {
        return std::nullopt;
    }
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "mortar_condition",
                                  "Lua-first mortar condition unavailable" );
        return std::nullopt;
    }
    const const_talker *speaker = dialogue.has_alpha ? dialogue.const_actor( false ) : nullptr;
    sol::table payload = detail::platform_callback_payload( *owner, {
        { "character", speaker }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        detail::report_lua_error( *owner, handler_id, "mortar_condition",
                                  "Lua-first mortar condition must return exactly one boolean" );
        return std::nullopt;
    }
    return result.get<bool>();
}

std::optional<double> invoke_mortar_number_handler(
    const std::string_view mod_id, const std::string_view handler_id,
    const const_dialogue &dialogue )
{
    if( mod_id.empty() || handler_id.empty() ) {
        return std::nullopt;
    }
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "mortar_numeric",
                                  "Lua-first mortar numeric handler unavailable" );
        return std::nullopt;
    }
    const const_talker *speaker = dialogue.has_alpha ? dialogue.const_actor( false ) : nullptr;
    sol::table payload = detail::platform_callback_payload( *owner, {
        { "character", speaker }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::number ) {
        detail::report_lua_error( *owner, handler_id, "mortar_numeric",
                                  "Lua-first mortar numeric handler must return one finite number" );
        return std::nullopt;
    }
    const double value = result.get<double>();
    if( !std::isfinite( value ) ) {
        detail::report_lua_error( *owner, handler_id, "mortar_numeric",
                                  "Lua-first mortar numeric handler returned a non-finite number" );
        return std::nullopt;
    }
    return value;
}

std::optional<bool> invoke_monster_revive_handler(
    const std::string_view mod_id, const std::string_view handler_id,
    const const_dialogue &dialogue )
{
    if( mod_id.empty() || handler_id.empty() ) {
        return std::nullopt;
    }
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "monster_revive",
                                  "Lua-first monster revive condition unavailable" );
        return std::nullopt;
    }
    sol::table payload = owner->lua->create_table();
    if( const diag_value *loc = dialogue.maybe_get_value( "loc" );
        loc != nullptr && loc->is_tripoint() ) {
        payload["position"] = script_tripoint_coord::from_native(
                                  coords::origin::abs, coords::scale::map_square,
                                  loc->tripoint().raw() );
    }
    if( const diag_value *damage = dialogue.maybe_get_value( "corpse_damage" );
        damage != nullptr && damage->is_dbl() ) {
        payload["corpse_damage"] = static_cast<int>( damage->dbl() );
    }
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        detail::report_lua_error( *owner, handler_id, "monster_revive",
                                  "Lua-first monster revive condition must return exactly one boolean" );
        return std::nullopt;
    }
    return result.get<bool>();
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
