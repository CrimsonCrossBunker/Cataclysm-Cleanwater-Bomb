#include "scripting/lua_platform/rt_hooks/impl.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/character_action_guard.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/profession.h"
#include "domains/systems/scenario.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_progression_social_ops.h"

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

bool has_platform_item_use_handler( const std::string_view item_id )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner || !owner->world_is_ready ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_item_handler(
                item_id, "use", handler_id ) ) {
            continue;
        }
        return !handler_id.empty();
    }
    return false;
}

std::optional<int> invoke_platform_item_use_handler(
    Character *character, item &used_item, map *here,
    const tripoint_bub_ms &position )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner || !owner->world_is_ready ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_item_handler(
                used_item.typeId().str(), "use", handler_id ) ) {
            continue;
        }
        if( handler_id.empty() ) {
            return std::nullopt;
        }
        return invoke_use_handler(
                   owner->mod_id, handler_id, character, used_item, here,
                   position );
    }
    return std::nullopt;
}

std::optional<bool> invoke_shop_condition_handler(
    const std::string_view mod_id, const std::string_view owner_id,
    const std::string_view policy_kind, const std::string_view selector_kind,
    const std::string_view selector_id, const std::string_view handler_id,
    const item *candidate, const npc &shopkeeper, const Character &customer )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "shop_policy",
                                  "Lua-first shop policy unavailable" );
        return std::nullopt;
    }

    const ccb::sim::WorldRuntime *const world =
        owner->world_runtime != nullptr ? owner->world_runtime :
        ( shopkeeper.world() != nullptr ? shopkeeper.world() : customer.world() );
    sol::table payload = platform_callback_payload( *owner, {
        {
            "avatar", world != nullptr ?
            static_cast<const Character *>( world->primary_avatar() ) : nullptr
        },
        { "customer", &customer },
        { "shopkeeper", static_cast<const Character *>( &shopkeeper ) },
        { "item", candidate },
        { "owner_id", std::string( owner_id ) },
        { "policy_kind", std::string( policy_kind ) },
        { "selector_kind", std::string( selector_kind ) },
        { "selector_id", std::string( selector_id ) }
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
        detail::report_lua_error( *owner, handler_id, "shop_policy",
                                  "Lua-first shop policy must return exactly one boolean" );
        return std::nullopt;
    }
    return result.get<bool>();
}

void invoke_overmap_terrain_handler(
    const oter_t &terrain, const std::string_view phase,
    const tripoint_abs_omt &old_position, const tripoint_abs_omt &new_position,
    const Character &character )
{
    const std::string &terrain_id = terrain.get_type_id().str();
    const auto &entry = terrain.get_lua_entry_handler();
    const bool bound_entry = phase == "entry" && entry.has_value();
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( bound_entry ) {
            if( owner->mod_id != entry->mod_id ) {
                continue;
            }
            handler_id = entry->handler_id;
        } else if( !owner->content.find_overmap_terrain_handler( terrain_id, phase, handler_id ) ) {
            continue;
        }
        if( handler_id.empty() || !owner->world_is_ready ) {
            return;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
            detail::report_lua_error( *owner, handler_id, "overmap_terrain",
                                      "Lua-first overmap terrain policy unavailable" );
            return;
        }
        sol::table payload = owner->lua->create_table();
        payload["terrain_id"] = std::string( terrain_id );
        payload["phase"] = std::string( phase );
        payload["character"] = platform_creature_handle( *owner, character );
        const auto add_position = [&payload, &owner](
        const char *name, const tripoint_abs_omt & value ) {
            sol::table point = owner->lua->create_table();
            point["coordinate_space"] = "abs_omt";
            point["x"] = value.x();
            point["y"] = value.y();
            point["z"] = value.z();
            payload[name] = std::move( point );
        };
        add_position( "old_position", old_position );
        add_position( "new_position", new_position );
        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner );
        const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
                payload );
        if( !result.valid() ) {
            report_callback_error( *owner, handler_id, result );
        }
        return;
    }
    if( bound_entry ) {
        detail::report_lua_error( entry->mod_id, entry->handler_id, "overmap_terrain",
                                  "Lua-first overmap terrain handler owner is unavailable" );
    }
}

namespace
{

sol::table overmap_special_handler_payload(
    runtime &owner, const std::string_view special_id,
    const std::string_view phase, const tripoint_abs_omt &position,
    const int rotation, const std::string_view city_name,
    const int city_size, const int city_population )
{
    sol::table payload = owner.lua->create_table();
    payload["special_id"] = std::string( special_id );
    payload["phase"] = std::string( phase );
    payload["rotation"] = rotation;
    payload["city_name"] = std::string( city_name );
    payload["city_size"] = city_size;
    payload["city_population"] = city_population;
    sol::table point = owner.lua->create_table();
    point["coordinate_space"] = "abs_omt";
    point["x"] = position.x();
    point["y"] = position.y();
    point["z"] = position.z();
    payload["position"] = std::move( point );
    return payload;
}

} // namespace

bool has_overmap_special_handlers()
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( owner && owner->content.has_overmap_special_handlers() ) {
            return true;
        }
    }
    return false;
}

std::optional<bool> invoke_overmap_special_condition_handler(
    const std::string_view special_id, const tripoint_abs_omt &position,
    const int rotation, const std::string_view city_name, const int city_size,
    const int city_population )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_overmap_special_handler(
                special_id, "condition", handler_id ) ) {
            continue;
        }
        if( handler_id.empty() ) {
            return true;
        }
        if( !owner->world_is_ready ) {
            return false;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
            detail::report_lua_error( *owner, handler_id, "overmap_special_condition",
                                      "Lua-first overmap-special condition unavailable" );
            return false;
        }
        sol::table payload = overmap_special_handler_payload(
                                 *owner, special_id, "condition", position, rotation,
                                 city_name, city_size, city_population );
        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner );
        const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
                payload );
        if( !result.valid() ) {
            report_callback_error( *owner, handler_id, result );
            return false;
        }
        if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
            detail::report_lua_error( *owner, handler_id, "overmap_special_condition",
                                      "Lua-first overmap-special condition must return exactly one boolean" );
            return false;
        }
        return result.get<bool>();
    }
    return std::nullopt;
}

void invoke_overmap_special_placement_handler(
    const std::string_view special_id, const tripoint_abs_omt &position,
    const int rotation, const std::string_view city_name, const int city_size,
    const int city_population )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_overmap_special_handler(
                special_id, "placement", handler_id ) ) {
            continue;
        }
        if( handler_id.empty() || !owner->world_is_ready ) {
            return;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
            detail::report_lua_error( *owner, handler_id, "overmap_special_placement",
                                      "Lua-first overmap-special placement unavailable" );
            return;
        }
        sol::table payload = overmap_special_handler_payload(
                                 *owner, special_id, "placement", position, rotation,
                                 city_name, city_size, city_population );
        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner );
        const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
                payload );
        if( !result.valid() ) {
            report_callback_error( *owner, handler_id, result );
        }
        return;
    }
}

void invoke_vehicle_part_activation_handler(
    const std::string_view part_id, vehicle &subject, vehicle_part &part,
    Character &character )
{
    for( auto iterator = detail::active_runtime_values().rbegin();
         iterator != detail::active_runtime_values().rend(); ++iterator ) {
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner ) {
            continue;
        }
        std::string handler_id;
        if( !owner->content.find_vehicle_part_handler(
                part_id, "activation", handler_id ) ) {
            continue;
        }
        if( handler_id.empty() || !owner->world_is_ready ) {
            return;
        }
        const auto handler = owner->handlers.find( handler_id );
        if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
            detail::report_lua_error( *owner, handler_id, "vehicle_part_activation",
                                      "Lua-first vehicle-part activation unavailable" );
            return;
        }

        const tripoint_abs_ms position = subject.pos_abs();
        sol::table payload = owner->lua->create_table();
        payload["part_id"] = std::string( part_id );
        payload["part_index"] = subject.index_of_part( &part, true );
        payload["character"] = platform_creature_handle( *owner, character );
        payload["vehicle"] = cata::lua_platform::game_handle::from_vehicle(
        subject, {
            "platform_vehicle_part_activation", 0,
            position.x(), position.y(), position.z(), {}
        }, owner->handle_runtime(), detail::runtime_world_generation_storage() );
        sol::table mount = owner->lua->create_table();
        mount["coordinate_space"] = "vehicle_mount_ms";
        mount["x"] = part.mount.x();
        mount["y"] = part.mount.y();
        mount["z"] = 0;
        payload["mount"] = std::move( mount );

        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner, &character );
        const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
                payload );
        if( !result.valid() ) {
            report_callback_error( *owner, handler_id, result );
        }
        return;
    }
}

void invoke_character_start_handler(
    const std::string_view kind, const std::string_view definition_id,
    const std::string_view mod_id, const std::string_view handler_id,
    Character &character )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        detail::report_lua_error( mod_id, handler_id, "character_start",
                                  "Lua-first " + std::string( kind ) + " start runtime unavailable",
                                  {}, character.world() );
        return;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "character_start",
                                  "Lua-first " + std::string( kind ) + " start handler unavailable" );
        return;
    }
    sol::table payload = owner->lua->create_table();
    payload["kind"] = std::string( kind );
    payload["definition_id"] = std::string( definition_id );
    payload["character"] = platform_creature_handle( *owner, character );
    payload["is_avatar"] = character.script_actor_kind() == "avatar";
    if( const profession *selected = ccb::domains::character::get_profession( character ) ) {
        payload["profession_id"] = selected->ident().str();
    } else {
        payload["profession_id"] = sol::lua_nil;
    }
    const ccb::sim::WorldRuntime *const world =
        owner->world_runtime != nullptr ? owner->world_runtime : character.world();
    if( const scenario *selected = ( world != nullptr ? world->scenario() : nullptr ) ) {
        payload["scenario_id"] = selected->ident().str();
    } else {
        payload["scenario_id"] = sol::lua_nil;
    }
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner, &character );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
    }
}

void invoke_recipe_completion_handler(
    const std::string_view recipe_id, const std::string_view mod_id,
    const std::string_view handler_id, Character &character, const int batch )
{
    if( mod_id.empty() || handler_id.empty() ) {
        return;
    }
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        detail::report_lua_error( mod_id, handler_id, "recipe_completion",
                                  "Lua-first recipe completion runtime unavailable",
                                  {}, character.world() );
        return;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "recipe_completion",
                                  "Lua-first recipe completion handler unavailable" );
        return;
    }
    sol::table payload = owner->lua->create_table();
    payload["recipe_id"] = std::string( recipe_id );
    payload["character"] = platform_creature_handle( *owner, character );
    payload["batch"] = batch;
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner, &character );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
    }
}

std::optional<bool> invoke_trap_trigger_handler(
    const std::string_view trap_id, const std::string_view mod_id,
    const std::string_view handler_id, const tripoint_abs_ms &position,
    Creature *creature, const item *triggering_item )
{
    if( mod_id.empty() || handler_id.empty() ) {
        return std::nullopt;
    }
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        detail::report_lua_error( mod_id, handler_id, "trap_trigger",
                                  "Lua-first trap runtime unavailable",
                                  {}, creature != nullptr ? creature->world() : nullptr );
        return false;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        detail::report_lua_error( *owner, handler_id, "trap_trigger",
                                  "Lua-first trap handler unavailable" );
        return false;
    }
    sol::table payload = owner->lua->create_table();
    payload["trap_id"] = std::string( trap_id );
    sol::table point = owner->lua->create_table();
    point["coordinate_space"] = "abs_ms";
    point["x"] = position.x();
    point["y"] = position.y();
    point["z"] = position.z();
    payload["position"] = std::move( point );
    if( creature != nullptr ) {
        payload["trigger_kind"] = "creature";
        payload["creature"] = platform_creature_handle( *owner, *creature );
    } else {
        payload["creature"] = sol::lua_nil;
        payload["trigger_kind"] = triggering_item != nullptr ? "item" : "environment";
    }
    if( triggering_item != nullptr ) {
        payload["item_id"] = triggering_item->typeId().str();
    } else {
        payload["item_id"] = sol::lua_nil;
    }
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
            payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return false;
    }
    if( result.return_count() == 0 ) {
        return false;
    }
    const sol::object returned = result.get<sol::object>();
    if( returned.get_type() == sol::type::nil ) {
        return false;
    }
    if( returned.get_type() != sol::type::boolean ) {
        detail::report_lua_error( *owner, handler_id, "trap_trigger",
                                  "Lua-first trap handler must return nil or one boolean" );
        return false;
    }
    return returned.as<bool>();
}

void invoke_plant_lifecycle_handlers(
    const std::string_view phase, Character &character, map &here,
    const tripoint_bub_ms &position, const std::string_view seed_id_value,
    const std::string_view old_stage, const std::string_view new_stage,
    const int effective_growth_turns, const int water,
    const std::map<std::string, std::string> &string_context,
    const std::map<std::string, double> &number_context )
{
    const character_action_guard lifetime( character );
    const auto context = here.get_context_reference();
    if( !lifetime || !context ) {
        return;
    }
    const std::string seed_id( seed_id_value );
    const auto captured_furniture = string_context.find( "furniture_id" );
    const std::string furniture_id = captured_furniture != string_context.end() ?
                                     captured_furniture->second : here.furn( position ).id().str();
    const tripoint_abs_ms absolute = here.get_abs( position );
    const auto runtimes = std::vector( detail::active_runtime_values() );
    for( auto iterator = runtimes.rbegin(); iterator != runtimes.rend(); ++iterator ) {
        if( !lifetime || !context ) {
            return;
        }
        const std::shared_ptr<runtime> &owner = *iterator;
        if( !owner || !owner->world_is_ready ) {
            continue;
        }
        const auto dispatch_target = [&]( const std::string_view target,
        const std::string & target_id ) {
            if( !lifetime || !context || !owner->world_is_ready ) {
                return;
            }
            std::string handler_id;
            if( !owner->content.find_plant_lifecycle_handler(
                    target, target_id, phase, handler_id ) || handler_id.empty() ) {
                return;
            }
            const auto handler = owner->handlers.find( handler_id );
            if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
                detail::report_lua_error( *owner, handler_id, "plant_lifecycle",
                                          "Lua-first plant lifecycle handler unavailable" );
                return;
            }
            sol::table payload = owner->lua->create_table();
            payload["phase"] = std::string( phase );
            payload["target"] = std::string( target );
            payload["target_id"] = target_id;
            payload["seed_id"] = seed_id;
            payload["furniture_id"] = furniture_id;
            payload["old_stage"] = std::string( old_stage );
            payload["new_stage"] = std::string( new_stage );
            payload["effective_growth_turns"] = effective_growth_turns;
            payload["water"] = water;
            payload["character"] = platform_creature_handle( *owner, character );
            sol::table position_value = owner->lua->create_table();
            position_value["coordinate_space"] = "abs_ms";
            position_value["x"] = absolute.x();
            position_value["y"] = absolute.y();
            position_value["z"] = absolute.z();
            payload["position"] = std::move( position_value );
            sol::table strings = owner->lua->create_table();
            for( const auto &[key, value] : string_context ) {
                strings[key] = value;
            }
            payload["strings"] = std::move( strings );
            sol::table numbers = owner->lua->create_table();
            for( const auto &[key, value] : number_context ) {
                numbers[key] = value;
            }
            payload["numbers"] = std::move( numbers );
            sol::protected_function callback = handler->second.callback;
            callback_scope scope( *owner, &character );
            const sol::protected_function_result result = detail::call_protected_with_traceback( callback,
                    payload );
            if( !result.valid() ) {
                report_callback_error( *owner, handler_id, result );
            }
        };
        dispatch_target( "furniture", furniture_id );
        dispatch_target( "seed", seed_id );
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
