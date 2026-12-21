#include "scripting/lua_platform/rt_hooks/impl.h"
#include "domains/npc/npc.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/magic.h"
#include "domains/missions/mission.h"
#include "domains/systems/spell_impact.h"

namespace cata::lua_platform::detail
{

std::optional<bool> invoke_spell_condition_handler(
    const std::string_view mod_id, const std::string_view spell_id_value,
    const std::string_view phase, const std::string_view handler_id,
    const const_dialogue &dialogue )
{
    const std::shared_ptr<runtime> owner = find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first spell condition unavailable for '"
                                    << mod_id << ':' << handler_id << "'";
        return std::nullopt;
    }
    const const_talker *speaker = dialogue.has_alpha ? dialogue.const_actor( false ) : nullptr;
    const const_talker *interlocutor = dialogue.has_beta ? dialogue.const_actor( true ) : nullptr;
    sol::table payload = platform_callback_payload( *owner, {
        { "speaker", speaker },
        { "interlocutor", interlocutor },
        { "has_speaker", dialogue.has_alpha },
        { "has_interlocutor", dialogue.has_beta },
        {
            "spell", cata::lua_platform::native_callback_id{
                "spell", std::string( spell_id_value ) }
        },
        { "phase", std::string( phase ) }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope callback_guard( *owner );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first spell condition '"
                                    << mod_id << ':' << handler_id
                                    << "' must return exactly one boolean";
        return std::nullopt;
    }
    return result.get<bool>();
}

std::optional<double> invoke_spell_stat_handler(
    const std::string_view mod_id, const std::string_view spell_id_value,
    const std::string_view stat, const std::string_view handler_id,
    const const_dialogue &dialogue )
{
    const std::shared_ptr<runtime> owner = find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first spell stat unavailable for '"
                                    << mod_id << ':' << handler_id << "'";
        return std::nullopt;
    }
    const const_talker *speaker = dialogue.has_alpha ? dialogue.const_actor( false ) : nullptr;
    const const_talker *interlocutor = dialogue.has_beta ? dialogue.const_actor( true ) : nullptr;
    sol::table payload = platform_callback_payload( *owner, {
        { "speaker", speaker },
        { "interlocutor", interlocutor },
        { "has_speaker", dialogue.has_alpha },
        { "has_interlocutor", dialogue.has_beta },
        {
            "spell", cata::lua_platform::native_callback_id{
                "spell", std::string( spell_id_value ) }
        },
        { "stat", std::string( stat ) }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope callback_guard( *owner );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::number ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first spell stat '"
                                    << mod_id << ':' << handler_id
                                    << "' must return exactly one finite number";
        return std::nullopt;
    }
    const double value = result.get<double>();
    if( !std::isfinite( value ) ||
        std::abs( value ) > std::numeric_limits<int>::max() ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first spell stat '"
                                    << mod_id << ':' << handler_id
                                    << "' returned a value outside the native range";
        return std::nullopt;
    }
    return value;
}

static void run_spell_handler(
    const std::string_view mod_id, const std::string_view spell_id_value,
    const std::string_view handler_id, const spell &cast_spell,
    Creature &caster, const tripoint_bub_ms &target, const Creature *target_creature )
{
    const std::shared_ptr<runtime> owner = find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first spell effect unavailable for '"
                                    << mod_id << ':' << handler_id << "'";
        return;
    }
    const ccb::sim::WorldRuntime *const spell_world =
        caster.world() != nullptr ? caster.world() : owner->world_runtime;
    sol::table payload = platform_callback_payload( *owner, {
        { "caster", static_cast<const Creature *>( &caster ) },
        { "target_creature", target_creature },
        {
            "spell", cata::lua_platform::native_callback_id{
                "spell", std::string( spell_id_value ) }
        },
        {
            "target", cata::lua_platform::native_callback_point{
                "bubble", tripoint_rel_ms( target.x(), target.y(), target.z() ) }
        },
        { "level", static_cast<std::int64_t>( cast_spell.get_level( spell_world ) ) }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope callback_guard( *owner );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
    }
}

void invoke_spell_effect_handler(
    const std::string_view mod_id, const std::string_view spell_id_value,
    const std::string_view handler_id, const spell &cast_spell,
    Creature &caster, const tripoint_bub_ms &target )
{
    run_spell_handler( mod_id, spell_id_value, handler_id, cast_spell, caster, target, nullptr );
}

void invoke_spell_impact_handler( std::string_view mod, std::string_view handler,
                                  const spell &cast_spell, Creature &caster,
                                  const tripoint_bub_ms &target )
{
    spell_effect::for_each_impact( cast_spell, caster, target, [&]( const tripoint_bub_ms & position,
    Creature * victim ) {
        run_spell_handler( mod, cast_spell.id().str(), handler, cast_spell, caster, position, victim );
    } );
}

std::optional<bool> invoke_mission_condition_handler(
    const std::string_view mod_id, const std::string_view mission_type,
    const std::string_view phase, const std::string_view handler_id,
    const const_dialogue &dialogue )
{
    const std::shared_ptr<runtime> owner = find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first mission condition unavailable for '"
                                    << mod_id << ':' << handler_id << "'";
        return std::nullopt;
    }
    const const_talker *speaker = dialogue.has_alpha ? dialogue.const_actor( false ) : nullptr;
    const const_talker *interlocutor = dialogue.has_beta ? dialogue.const_actor( true ) : nullptr;
    sol::table payload = platform_callback_payload( *owner, {
        { "speaker", speaker },
        { "interlocutor", interlocutor },
        { "has_speaker", dialogue.has_alpha },
        { "has_interlocutor", dialogue.has_beta },
        {
            "mission_type", cata::lua_platform::native_callback_id{
                "mission", std::string( mission_type ) }
        },
        { "phase", std::string( phase ) }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope callback_guard( *owner );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first mission condition '"
                                    << mod_id << ':' << handler_id
                                    << "' must return exactly one boolean";
        return std::nullopt;
    }
    return result.get<bool>();
}

std::optional<std::int64_t> invoke_mission_deadline_handler(
    const std::string_view mod_id, const std::string_view mission_type,
    const std::string_view handler_id, const const_dialogue &dialogue )
{
    const std::shared_ptr<runtime> owner = find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first mission deadline unavailable for '"
                                    << mod_id << ':' << handler_id << "'";
        return std::nullopt;
    }
    const const_talker *speaker = dialogue.has_alpha ? dialogue.const_actor( false ) : nullptr;
    const const_talker *interlocutor = dialogue.has_beta ? dialogue.const_actor( true ) : nullptr;
    sol::table payload = platform_callback_payload( *owner, {
        { "speaker", speaker },
        { "interlocutor", interlocutor },
        { "has_speaker", dialogue.has_alpha },
        { "has_interlocutor", dialogue.has_beta },
        {
            "mission_type", cata::lua_platform::native_callback_id{
                "mission", std::string( mission_type ) }
        },
        { "phase", std::string( "deadline" ) }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope callback_guard( *owner );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || !result.get<sol::object>().is<lua_Integer>() ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first mission deadline '"
                                    << mod_id << ':' << handler_id
                                    << "' must return exactly one integer turn count";
        return std::nullopt;
    }
    const std::int64_t turns = result.get<std::int64_t>();
    if( turns < 0 || !fits_native_int( turns ) ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first mission deadline '"
                                    << mod_id << ':' << handler_id
                                    << "' returned an invalid turn count";
        return std::nullopt;
    }
    return turns;
}

std::optional<bool> invoke_mission_place_handler(
    const std::string_view mod_id, const std::string_view mission_type,
    const std::string_view handler_id, const tripoint_abs_omt &position )
{
    const std::shared_ptr<runtime> owner = find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        return std::nullopt;
    }
    sol::table payload = platform_callback_payload( *owner, {
        {
            "mission_type", cata::lua_platform::native_callback_id{
                "mission", std::string( mission_type ) }
        },
        {
            "position", cata::lua_platform::native_callback_point{
                "abs_omt", tripoint_rel_ms( position.x(), position.y(), position.z() ) }
        }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope callback_guard( *owner );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first mission place handler '"
                                    << mod_id << ':' << handler_id
                                    << "' must return exactly one boolean";
        return std::nullopt;
    }
    return result.get<bool>();
}

void invoke_mission_phase_handler(
    const std::string_view mod_id, const std::string_view mission_type,
    const std::string_view phase, const std::string_view handler_id,
    mission *active_mission, Character &character )
{
    if( active_mission == nullptr ) {
        return;
    }
    const std::shared_ptr<runtime> owner = find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        return;
    }
    sol::table payload = platform_callback_payload( *owner, {
        {
            "mission", cata::lua_platform::native_callback_mission{
                active_mission->get_id(), active_mission->identity_generation() }
        },
        {
            "mission_type", cata::lua_platform::native_callback_id{
                "mission", std::string( mission_type ) }
        },
        { "phase", std::string( phase ) }
    } );
    const game_handle character_handle = platform_creature_handle( *owner, character );
    payload["character"] = character_handle;
    const ccb::sim::WorldRuntime *const world =
        owner->world_runtime != nullptr ? owner->world_runtime : character.world();
    if( npc *giver = ( world != nullptr && world->creatures() != nullptr ) ?
                     world->creatures()->find_npc( active_mission->get_npc_id() ) : nullptr ) {
        payload["giver"] = platform_creature_handle( *owner, *giver );
    }
    sol::protected_function callback = handler->second.callback;
    callback_scope callback_guard( *owner, character_handle );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
    }
}

void invoke_mutation_lifecycle_handler(
    const std::string_view mod_id, const std::string_view mutation_id, const std::string_view phase,
    const std::string_view handler_id, Character &character )
{
    const std::shared_ptr<runtime> owner = find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first mutation " << phase << " unavailable for '"
                                    << mod_id << ':' << handler_id << "'";
        return;
    }
    sol::table payload = platform_callback_payload( *owner, {
        { "character", static_cast<const Character *>( &character ) },
        { "mutation", cata::lua_platform::native_callback_id{ "mutation", std::string( mutation_id ) } }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope guard( *owner, &character );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
    }
}

std::optional<bool> invoke_mutation_condition_handler(
    const std::string_view mod_id, const std::string_view mutation_id,
    const std::string_view handler_id, const const_dialogue &dialogue )
{
    const std::shared_ptr<runtime> owner = find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first mutation condition unavailable for '"
                                    << mod_id << ':' << handler_id << "'";
        return std::nullopt;
    }
    const const_talker *speaker = dialogue.has_alpha ? dialogue.const_actor( false ) : nullptr;
    const const_talker *interlocutor = dialogue.has_beta ? dialogue.const_actor( true ) : nullptr;
    sol::table payload = platform_callback_payload( *owner, {
        { "speaker", speaker },
        { "interlocutor", interlocutor },
        { "has_speaker", dialogue.has_alpha },
        { "has_interlocutor", dialogue.has_beta },
        {
            "mutation", cata::lua_platform::native_callback_id{
                "mutation", std::string( mutation_id ) }
        }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope callback_guard( *owner );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first mutation condition '"
                                    << mod_id << ':' << handler_id
                                    << "' must return exactly one boolean";
        return std::nullopt;
    }
    return result.get<bool>();
}

} // namespace cata::lua_platform::detail

#endif // CATA_ENABLE_LUA_PLATFORM
