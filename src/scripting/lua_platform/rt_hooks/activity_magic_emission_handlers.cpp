#include "scripting/lua_platform/rt_hooks/impl.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/character_action_guard.h"
#include "domains/items/item_wakeup.h"
#include "domains/systems/magic.h"
#include "activities/player_activity.h"
#include "domains/character/stomach.h"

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

namespace
{

struct activity_result_patch {
    int moves_total = 0;
    int moves_left = 0;
    int index = 0;
    int position = 0;
    std::string name;
    bool cancel = false;
};

int read_activity_integer_field( const sol::table &returned, const std::string &field,
                                 const int fallback )
{
    const sol::optional<sol::object> candidate = returned.get<sol::optional<sol::object>>( field );
    if( !candidate ) {
        return fallback;
    }
    if( candidate->get_type() != sol::type::number || !candidate->is<lua_Integer>() ) {
        throw std::invalid_argument( "activity result field '" + field + "' must be an integer" );
    }
    const lua_Integer value = candidate->as<lua_Integer>();
    if( value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( "activity result field '" + field +
                                     "' is outside the native integer range" );
    }
    return static_cast<int>( value );
}

void parse_activity_result_table( const sol::table &returned, activity_result_patch &patch )
{
    patch.moves_total = read_activity_integer_field( returned, "moves_total", patch.moves_total );
    patch.moves_left = read_activity_integer_field( returned, "moves_left", patch.moves_left );
    patch.index = read_activity_integer_field( returned, "index", patch.index );
    patch.position = read_activity_integer_field( returned, "position", patch.position );
    if( patch.moves_total < 0 ) {
        throw std::invalid_argument( "activity result field 'moves_total' cannot be negative" );
    }

    if( const sol::optional<sol::object> candidate =
            returned.get<sol::optional<sol::object>>( "cancel" ) ) {
        if( candidate->get_type() != sol::type::boolean ) {
            throw std::invalid_argument( "activity result field 'cancel' must be a boolean" );
        }
        patch.cancel = candidate->as<bool>();
    }

    if( const sol::optional<sol::object> candidate =
            returned.get<sol::optional<sol::object>>( "name" ) ) {
        if( candidate->get_type() != sol::type::string ) {
            throw std::invalid_argument( "activity result field 'name' must be a string" );
        }
        patch.name = candidate->as<std::string>();
        if( patch.name.size() > 1024 || patch.name.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "activity result field 'name' exceeds its native bound" );
        }
    }
}

} // namespace

bool invoke_activity_type_handler(
    const std::string_view activity_type_id_value, const std::string_view phase,
    player_activity &activity, Character &character )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        // Retain the runtime while its callback may change the active list.
        // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
        const std::shared_ptr<runtime> owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_activity_type_handler(
                activity_type_id_value, phase, handler_id ) ) {
            continue;
        }
        // The newest Lua-first definition owns both policy slots.  An omitted
        // slot intentionally suppresses the legacy EOC rather than exposing a
        // callback from an older replacement layer.
        if( handler_id.empty() || !owner->world_is_ready ) {
            return true;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first activity policy unavailable for '"
                                        << owner->mod_id << ':' << handler_id << "'";
            return true;
        }

        const character_action_guard character_reference( character );
        const std::uint64_t activity_identity = activity.identity_generation();
        const auto same_activity = [&]() {
            return character_reference && activity &&
                   activity.identity_generation() == activity_identity;
        };
        const std::string dispatched_id( activity_type_id_value );
        const std::string dispatched_phase( phase );
        const game_handle character_handle = platform_creature_handle( *owner, character );
        const int original_moves_total = activity.moves_total;
        const int original_moves_left = activity.moves_left;
        const int original_index = activity.index;
        const int original_position = activity.position;
        const std::string original_name = activity.name;
        callback_scope scope( *owner, &character );
        sol::protected_function callback = handler->second.callback;
        sol::table payload = owner->lua->create_table();
        payload["activity_type_id"] = dispatched_id;
        payload["phase"] = dispatched_phase;
        payload["character"] = character_handle;
        payload["moves_total"] = original_moves_total;
        payload["moves_left"] = original_moves_left;
        payload["index"] = original_index;
        payload["position"] = original_position;
        payload["name"] = original_name;

        if( !same_activity() ) {
            return true;
        }

        const sol::protected_function_result result = callback( payload );
        if( !result.valid() ) {
            report_callback_error( *owner, handler_id, result );
            return true;
        }
        if( result.return_count() == 0 || result.get_type() == sol::type::nil ) {
            return true;
        }
        if( result.return_count() != 1 || result.get_type() != sol::type::table ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first activity policy '"
                                        << owner->mod_id << ':' << handler_id
                                        << "' must return nil or one result table";
            return true;
        }

        if( !same_activity() ) {
            return true;
        }
        activity_result_patch patch = {
            activity.moves_total, activity.moves_left, activity.index,
            activity.position, activity.name, false
        };
        try {
            parse_activity_result_table( result.get<sol::table>(), patch );
            if( !same_activity() ) {
                return true;
            }
            activity.moves_total = patch.moves_total;
            activity.moves_left = patch.moves_left;
            activity.index = patch.index;
            activity.position = patch.position;
            activity.name = std::move( patch.name );
            if( patch.cancel ) {
                activity.set_to_null();
            }
        } catch( const std::exception &exception ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first activity policy '"
                                        << owner->mod_id << ':' << handler_id
                                        << "' returned invalid data: " << exception.what();
        }
        return true;
    }
    return false;
}

bool invoke_snippet_examine_handler( const std::string_view snippet_id_value,
                                     const std::string_view item_type_id,
                                     Character &character )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string category_id;
        std::string handler_id;
        if( !owner->content.find_snippet_handler(
                snippet_id_value, category_id, handler_id ) ) {
            continue;
        }
        if( handler_id.empty() || !owner->world_is_ready ) {
            return true;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first snippet examine policy unavailable for '"
                                        << owner->mod_id << ':' << handler_id << "'";
            return true;
        }
        sol::table payload = owner->lua->create_table();
        payload["snippet_id"] = std::string( snippet_id_value );
        payload["category_id"] = category_id;
        payload["item_type_id"] = std::string( item_type_id );
        payload["character"] = platform_creature_handle( *owner, character );
        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner, &character );
        const sol::protected_function_result result = callback( payload );
        if( !result.valid() ) {
            report_callback_error( *owner, handler_id, result );
        }
        return true;
    }
    return false;
}

namespace
{
std::optional<double> evaluate_magic_number_callback(
    const std::shared_ptr<runtime> &owner, const std::string_view handler_id,
    const std::string_view magic_type_id, const std::string_view phase,
    const std::string_view spell_id, const Creature *caster, const double input )
{
    if( !owner || handler_id.empty() || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first magic handler '"
                                    << owner->mod_id << ':' << handler_id
                                    << "' is no longer registered";
        return std::nullopt;
    }
    if( owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first magic handler recursion limit reached for '"
                                    << owner->mod_id << ':' << handler_id << "'";
        return std::nullopt;
    }
    sol::table payload = owner->lua->create_table();
    payload["magic_type_id"] = std::string( magic_type_id );
    payload["spell_id"] = std::string( spell_id );
    payload["phase"] = std::string( phase );
    payload["input"] = input;
    if( phase == "level_for_experience" ) {
        payload["experience"] = input;
    } else if( phase == "experience_for_level" ) {
        payload["level"] = input;
    }
    payload["caster"] = caster ?
                        sol::make_object( *owner->lua,
                                          platform_creature_handle( *owner, *caster ) ) :
                        sol::make_object( *owner->lua, sol::lua_nil );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() != 1 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first magic handler '"
                                    << owner->mod_id << ':' << handler_id
                                    << "' must return one finite number";
        return std::nullopt;
    }
    const sol::object returned = result.get<sol::object>();
    if( returned.get_type() != sol::type::number ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first magic handler '"
                                    << owner->mod_id << ':' << handler_id
                                    << "' must return one finite number";
        return std::nullopt;
    }
    const double value = returned.as<double>();
    const bool integral_domain = phase == "level_for_experience" ||
                                 phase == "experience_for_level" ||
                                 phase == "casting_experience";
    const bool fraction_domain = phase == "failure_chance";
    if( !std::isfinite( value ) || value < 0.0 ||
        ( integral_domain && value > std::numeric_limits<int>::max() ) ||
        ( fraction_domain && value > 1.0 ) ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first magic handler '"
                                    << owner->mod_id << ':' << handler_id
                                    << "' returned a value outside the " << phase << " domain";
        return std::nullopt;
    }
    return value;
}
} // namespace

std::optional<double> invoke_magic_formula_handler(
    const std::string_view mod_id, const std::string_view handler_id,
    const std::string_view magic_type_id, const std::string_view phase,
    const std::string_view spell_id, const Creature *caster, const double input )
{
    if( mod_id.empty() || handler_id.empty() ) {
        return std::nullopt;
    }
    return evaluate_magic_number_callback(
               detail::find_active_runtime( mod_id ), handler_id,
               magic_type_id, phase, spell_id, caster, input );
}

std::optional<double> invoke_magic_type_number_handler(
    const std::string_view magic_type_id, const std::string_view phase,
    const std::string_view spell_id, const Creature *caster, const double input )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_magic_type_handler( magic_type_id, phase, handler_id ) ) {
            continue;
        }
        // A later replacement owns the policy even if it intentionally uses
        // the engine default for this phase.
        return evaluate_magic_number_callback(
                   owner, handler_id, magic_type_id, phase, spell_id, caster, input );
    }
    return std::nullopt;
}

void invoke_magic_type_failure_handler( const std::string_view magic_type_id_value,
                                        const std::string_view spell_id,
                                        Character &caster )
{
    const magic_type_id id( magic_type_id_value );
    if( !id.is_valid() ) {
        return;
    }
    const std::string handler_id = id->lua_failure_handler;
    if( handler_id.empty() ) {
        return;
    }
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( id->lua_failure_mod );
    if( !owner || !owner->world_is_ready ) {
        return;
    }
    const auto handler = owner->handlers.find( handler_id );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first magic-type failure handler unavailable for '"
                                    << owner->mod_id << ':' << handler_id << "'";
        return;
    }
    sol::table payload = owner->lua->create_table();
    payload["magic_type_id"] = id.str();
    payload["spell_id"] = std::string( spell_id );
    payload["caster"] = platform_creature_handle( *owner, caster );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner, &caster );
    const sol::protected_function_result result = callback( payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
    }
}

std::optional<emission_profile> invoke_emission_profile_handler(
    const std::string_view emission_id, const tripoint_bub_ms &position,
    const emission_profile &fallback )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_emission_handler( emission_id, handler_id ) ) {
            continue;
        }
        // A later static replacement owns the emission even when it omits a
        // dynamic profile, so an older replacement's callback must not leak.
        if( handler_id.empty() || !owner->world_is_ready ) {
            return std::nullopt;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first emission profile unavailable for '"
                                        << owner->mod_id << ':' << handler_id << "'";
            return std::nullopt;
        }

        sol::table payload = owner->lua->create_table();
        payload["emission_id"] = std::string( emission_id );
        sol::table point = owner->lua->create_table();
        point["coordinate_space"] = "bub_ms";
        point["x"] = position.x();
        point["y"] = position.y();
        point["z"] = position.z();
        payload["position"] = std::move( point );
        sol::table fallback_value = owner->lua->create_table();
        fallback_value["field"] = fallback.field;
        fallback_value["intensity"] = fallback.intensity;
        fallback_value["quantity"] = fallback.quantity;
        fallback_value["chance"] = fallback.chance;
        payload["fallback"] = std::move( fallback_value );

        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner );
        const sol::protected_function_result result = callback( payload );
        if( !result.valid() ) {
            report_callback_error( *owner, handler_id, result );
            return std::nullopt;
        }
        if( result.return_count() == 0 || result.get_type() == sol::type::nil ) {
            return std::nullopt;
        }
        if( result.return_count() != 1 || result.get_type() != sol::type::table ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first emission profile '"
                                        << owner->mod_id << ':' << handler_id
                                        << "' must return nil or one complete profile table";
            return std::nullopt;
        }

        try {
            const sol::table returned = result.get<sol::table>();
            const sol::object field_value = returned.raw_get<sol::object>( "field" );
            if( field_value.get_type() != sol::type::string ) {
                throw std::invalid_argument( "field must be a string" );
            }
            emission_profile profile;
            profile.field = field_value.as<std::string>();
            const auto integer_field = [&returned]( const char *name ) {
                const sol::object candidate = returned.raw_get<sol::object>( name );
                if( candidate.get_type() != sol::type::number ||
                    !candidate.is<lua_Integer>() ) {
                    throw std::invalid_argument( std::string( name ) + " must be an integer" );
                }
                const lua_Integer value = candidate.as<lua_Integer>();
                if( value < std::numeric_limits<int>::min() ||
                    value > std::numeric_limits<int>::max() ) {
                    throw std::invalid_argument( std::string( name ) +
                                                 " is outside the native integer range" );
                }
                return static_cast<int>( value );
            };
            profile.intensity = integer_field( "intensity" );
            profile.quantity = integer_field( "quantity" );
            profile.chance = integer_field( "chance" );

            const field_type_str_id field( profile.field );
            if( profile.field.empty() || profile.field == "fd_null" ||
                profile.field.find( '\0' ) != std::string::npos || !field.is_valid() ||
                profile.intensity <= 0 ||
                profile.intensity > field->get_max_intensity() ||
                profile.quantity < 0 || profile.chance < 0 || profile.chance > 100 ) {
                throw std::invalid_argument( "field profile is outside native bounds" );
            }
            return profile;
        } catch( const std::exception &exception ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first emission profile '"
                                        << owner->mod_id << ':' << handler_id
                                        << "' returned invalid data: " << exception.what();
            return std::nullopt;
        }
    }
    return std::nullopt;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
