#include "scripting/lua_platform/rt_hooks/impl.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/worldgen/weather.h"
#include "sim/world/world_runtime.h"
#include "domains/worldgen/weather_gen.h"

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

void invoke_damage_type_handler( const std::string_view damage_id,
                                 const std::string_view phase,
                                 Creature *source, Creature *target,
                                 const std::string_view body_part,
                                 const double total_damage,
                                 const double damage_taken )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_damage_handler( damage_id, phase, handler_id ) ) {
            continue;
        }
        // A later replacement owns the definition even when it deliberately
        // omits this callback, so an earlier layer must not leak through.
        if( handler_id.empty() || !owner->world_is_ready ) {
            return;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( handler == owner->handlers.end() ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first damage handler '"
                                        << owner->mod_id << ':' << handler_id
                                        << "' is no longer registered";
            return;
        }
        if( owner->callback_depth >= 16 ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first damage handler recursion limit reached for '"
                                        << owner->mod_id << ':' << handler_id << "'";
            return;
        }
        sol::table payload = owner->lua->create_table();
        payload["damage_type_id"] = std::string( damage_id );
        payload["phase"] = std::string( phase );
        payload["body_part"] = std::string( body_part );
        payload["total_damage"] = total_damage;
        payload["damage_taken"] = damage_taken;
        payload["source"] = source ?
                            sol::make_object( *owner->lua,
                                              platform_creature_handle( *owner, *source ) ) :
                            sol::make_object( *owner->lua, sol::lua_nil );
        payload["target"] = target ?
                            sol::make_object( *owner->lua,
                                              platform_creature_handle( *owner, *target ) ) :
                            sol::make_object( *owner->lua, sol::lua_nil );
        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner );
        const sol::protected_function_result result = callback( payload );
        if( !result.valid() ) {
            report_callback_error( *owner, handler_id, result );
        }
        return;
    }
}

void invoke_ammo_effect_handler( const std::string_view ammo_effect_id,
                                 Creature *source, Creature *target,
                                 const tripoint_bub_ms &position,
                                 const int dealt_damage )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_ammo_effect_handler( ammo_effect_id, handler_id ) ) {
            continue;
        }
        // The most recent replacement owns the effect even if it deliberately
        // has no Lua impact policy.
        if( handler_id.empty() || !owner->world_is_ready ) {
            return;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( handler == owner->handlers.end() ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first ammo-effect handler '"
                                        << owner->mod_id << ':' << handler_id
                                        << "' is no longer registered";
            return;
        }
        if( owner->callback_depth >= 16 ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first ammo-effect handler recursion limit reached for '"
                                        << owner->mod_id << ':' << handler_id << "'";
            return;
        }
        sol::table payload = owner->lua->create_table();
        payload["ammo_effect_id"] = std::string( ammo_effect_id );
        payload["dealt_damage"] = dealt_damage;
        const ccb::sim::WorldRuntime *const world =
            owner->world_runtime != nullptr ? owner->world_runtime :
            ( source != nullptr && source->world() != nullptr ? source->world() :
              ( target != nullptr ? target->world() : nullptr ) );
        const map &here = world->current_map();
        payload["absolute_position"] = script_tripoint_coord::from_native(
                                           coords::origin::abs, coords::scale::map_square,
                                           here.get_abs( position ).raw() );
        payload["source"] = source ?
                            sol::make_object( *owner->lua,
                                              platform_creature_handle( *owner, *source ) ) :
                            sol::make_object( *owner->lua, sol::lua_nil );
        payload["target"] = target ?
                            sol::make_object( *owner->lua,
                                              platform_creature_handle( *owner, *target ) ) :
                            sol::make_object( *owner->lua, sol::lua_nil );
        sol::table point = owner->lua->create_table();
        point["coordinate_space"] = "bub_ms";
        point["x"] = position.x();
        point["y"] = position.y();
        point["z"] = position.z();
        payload["position"] = std::move( point );
        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner );
        const sol::protected_function_result result = callback( payload );
        if( !result.valid() ) {
            report_callback_error( *owner, handler_id, result );
        }
        return;
    }
}

std::optional<bool> invoke_addiction_type_handler(
    const std::string_view addiction_type_id, Character &character,
    const int intensity, const std::int64_t sated_turns )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_addiction_type_handler( addiction_type_id, handler_id ) ) {
            continue;
        }
        if( handler_id.empty() || !owner->world_is_ready ) {
            return false;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first addiction policy unavailable for '"
                                        << owner->mod_id << ':' << handler_id << "'";
            return false;
        }
        sol::table payload = owner->lua->create_table();
        payload["addiction_type_id"] = std::string( addiction_type_id );
        payload["intensity"] = intensity;
        payload["sated_turns"] = sated_turns;
        payload["character"] = platform_creature_handle( *owner, character );
        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner, &character );
        const sol::protected_function_result result = callback( payload );
        if( !result.valid() ) {
            report_callback_error( *owner, handler_id, result );
            return false;
        }
        if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first addiction policy '"
                                        << owner->mod_id << ':' << handler_id
                                        << "' must return one boolean";
            return false;
        }
        return result.get<bool>();
    }
    return std::nullopt;
}

std::optional<double> invoke_character_modifier_handler(
    const std::string_view modifier_id, const Character &character,
    const std::string_view skill_id_value )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_character_modifier_handler( modifier_id, handler_id ) ) {
            continue;
        }
        if( handler_id.empty() || !owner->world_is_ready ) {
            return 0.0;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first character-modifier evaluator unavailable for '"
                                        << owner->mod_id << ':' << handler_id << "'";
            return 0.0;
        }
        sol::table payload = owner->lua->create_table();
        payload["modifier_id"] = std::string( modifier_id );
        payload["skill_id"] = std::string( skill_id_value );
        payload["character"] = platform_creature_handle( *owner, character );
        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner );
        const sol::protected_function_result result = callback( payload );
        if( !result.valid() ) {
            report_callback_error( *owner, handler_id, result );
            return 0.0;
        }
        if( result.return_count() != 1 || result.get_type() != sol::type::number ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first character-modifier evaluator '"
                                        << owner->mod_id << ':' << handler_id
                                        << "' must return one finite number";
            return 0.0;
        }
        const double value = result.get<double>();
        if( !std::isfinite( value ) ||
            std::abs( value ) > std::numeric_limits<float>::max() ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first character-modifier evaluator '"
                                        << owner->mod_id << ':' << handler_id
                                        << "' returned a value outside the native float range";
            return 0.0;
        }
        return value;
    }
    return std::nullopt;
}

std::optional<bool> invoke_weather_type_handler(
    const std::string_view weather_type_id_value, const w_point &sample,
    const std::optional<bool> climate_match )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_weather_type_handler(
                weather_type_id_value, handler_id ) ) {
            continue;
        }
        if( handler_id.empty() ) {
            return std::nullopt;
        }
        if( !owner->world_is_ready ) {
            return false;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first weather condition unavailable for '"
                                        << owner->mod_id << ':' << handler_id << "'";
            return false;
        }
        sol::table payload = owner->lua->create_table();
        payload["weather_type_id"] = std::string( weather_type_id_value );
        payload["temperature_kelvin"] = units::to_kelvin( sample.temperature );
        payload["temperature_celsius"] = units::to_celsius( sample.temperature );
        payload["humidity"] = sample.humidity;
        payload["pressure"] = sample.pressure;
        payload["windpower"] = sample.windpower;
        payload["wind_description"] = sample.wind_desc;
        payload["wind_direction"] = sample.winddirection;
        payload["turn"] = to_turn<std::int64_t>( sample.time.t );
        payload["daylight"] = !is_night( owner->world_runtime, calendar::now( owner->world_runtime ) );
        payload["dimension"] = ( owner->world_runtime != nullptr &&
                                 owner->world_runtime->sim_ops() != nullptr ) ?
                               owner->world_runtime->sim_ops()->dimension_prefix_str() : std::string();
        if( climate_match ) {
            payload["climate_match"] = *climate_match;
        }
        sol::table location = owner->lua->create_table();
        location["coordinate_space"] = "abs_ms";
        location["x"] = sample.location.x();
        location["y"] = sample.location.y();
        location["z"] = sample.location.z();
        payload["location"] = std::move( location );
        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner );
        const sol::protected_function_result result = callback( payload );
        if( !result.valid() ) {
            report_callback_error( *owner, handler_id, result );
            return false;
        }
        if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first weather condition '"
                                        << owner->mod_id << ':' << handler_id
                                        << "' must return one boolean";
            return false;
        }
        return result.get<bool>();
    }
    return std::nullopt;
}

bool invoke_weather_debug_handler( const std::string_view weather_type_id_value,
                                   const bool entering, Character &character )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_weather_debug_handler( weather_type_id_value, entering,
                handler_id ) ) {
            continue;
        }
        if( handler_id.empty() ) {
            return true;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( !owner->world_is_ready || handler == owner->handlers.end() ||
            owner->callback_depth >= 16 ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first weather debug action unavailable for '"
                                        << owner->mod_id << ':' << handler_id << "'";
            return true;
        }
        sol::table payload = owner->lua->create_table();
        payload["weather_type_id"] = std::string( weather_type_id_value );
        payload["phase"] = entering ? "enter" : "leave";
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

std::optional<bool> invoke_end_screen_handler(
    const std::string_view end_screen_id_value, const Character &character )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_end_screen_handler(
                end_screen_id_value, handler_id ) ) {
            continue;
        }
        if( handler_id.empty() || !owner->world_is_ready ) {
            return false;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first end-screen policy unavailable for '"
                                        << owner->mod_id << ':' << handler_id << "'";
            return false;
        }
        sol::table payload = owner->lua->create_table();
        payload["end_screen_id"] = std::string( end_screen_id_value );
        payload["character"] = platform_creature_handle( *owner, character );
        payload["alive"] = !character.is_dead_state();
        sol::table traits = owner->lua->create_table();
        for( const trait_id &trait : character.get_mutations() ) {
            traits[trait.str()] = true;
        }
        payload["traits"] = std::move( traits );
        sol::table effects = owner->lua->create_table();
        for( const effect &entry : character.get_effects() ) {
            effects[entry.get_id().str()] = true;
        }
        payload["effects"] = std::move( effects );
        sol::table items = owner->lua->create_table();
        character.visit_items( [&items]( item * it, item * ) {
            if( it != nullptr && !it->is_null() &&
                ( !it->count_by_charges() || it->charges > 0 ) ) {
                items[it->typeId().str()] = true;
            }
            return VisitResponse::NEXT;
        } );
        payload["items"] = std::move( items );
        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner );
        const sol::protected_function_result result = callback( payload );
        if( !result.valid() ) {
            report_callback_error( *owner, handler_id, result );
            return false;
        }
        if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first end-screen policy '"
                                        << owner->mod_id << ':' << handler_id
                                        << "' must return one boolean";
            return false;
        }
        return result.get<bool>();
    }
    return std::nullopt;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
