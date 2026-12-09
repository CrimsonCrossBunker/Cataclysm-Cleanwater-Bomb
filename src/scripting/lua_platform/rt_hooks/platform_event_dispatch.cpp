#include "scripting/lua_platform/rt_hooks/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/debug.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform
{

using detail::platform_creature_handle;

namespace
{

struct pending_platform_event_callback {
    std::shared_ptr<runtime> owner;
    std::string handler_id;
    sol::object payload;
};

std::int64_t event_turn_for_runtime( const runtime &owner,
                                     const ccb::sim::WorldRuntime *const fallback_world )
{
    const ccb::sim::WorldRuntime *const world =
        owner.world_runtime != nullptr ? owner.world_runtime : fallback_world;
    return world != nullptr ? world->clock().current_turn() : 0;
}

sol::object build_befor_installs_cbm_payload(
    const runtime &owner, const ccb::sim::WorldRuntime *const world,
    const Character &character, const Character &installer,
    const std::string_view bionic, const bool autodoc )
{
    sol::table payload = owner.lua->create_table();
    payload["type"] = "befor_installs_cbm";
    payload["turn"] = event_turn_for_runtime( owner, world );

    sol::table data = owner.lua->create_table();
    data["character"] = character.getID().get_value();
    data["installer"] = installer.getID().get_value();
    data["bionic"] = std::string( bionic );
    data["autodoc"] = autodoc;
    payload["data"] = std::move( data );

    sol::table data_types = owner.lua->create_table();
    data_types["character"] = "character_id";
    data_types["installer"] = "character_id";
    data_types["bionic"] = "bionic_id";
    data_types["autodoc"] = "bool";
    payload["data_types"] = std::move( data_types );

    sol::table actors = owner.lua->create_table();
    actors["character"] = platform_creature_handle( owner, character );
    actors["installer"] = platform_creature_handle( owner, installer );
    payload["actors"] = std::move( actors );
    return sol::make_object( *owner.lua, std::move( payload ) );
}

sol::object build_character_gender_changed_payload(
    const runtime &owner, const ccb::sim::WorldRuntime *const world,
    const Character &character, const bool old_male, const bool new_male )
{
    sol::table payload = owner.lua->create_table();
    payload["type"] = "character_gender_changed";
    payload["turn"] = event_turn_for_runtime( owner, world );

    sol::table data = owner.lua->create_table();
    data["character"] = character.getID().get_value();
    data["old_male"] = old_male;
    data["new_male"] = new_male;
    payload["data"] = std::move( data );

    sol::table data_types = owner.lua->create_table();
    data_types["character"] = "character_id";
    data_types["old_male"] = "bool";
    data_types["new_male"] = "bool";
    payload["data_types"] = std::move( data_types );

    sol::table actors = owner.lua->create_table();
    actors["character"] = platform_creature_handle( owner, character );
    payload["actors"] = std::move( actors );
    return sol::make_object( *owner.lua, std::move( payload ) );
}

template<typename Builder>
std::vector<pending_platform_event_callback> collect_platform_event_callbacks(
    const std::string &event_name, Builder &&build_payload )
{
    std::vector<pending_platform_event_callback> pending;
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner || !owner->world_is_ready ) {
            continue;
        }
        const auto subscription = owner->subscriptions.find( event_name );
        if( subscription == owner->subscriptions.end() ) {
            continue;
        }
        for( const std::string &handler_id : subscription->second ) {
            try {
                pending.push_back( { owner, handler_id, build_payload( *owner ) } );
            } catch( const std::exception &exception ) {
                DebugLog( D_ERROR, D_MAIN ) << "Lua-first event payload for '"
                                            << owner->mod_id << ':' << event_name << ':'
                                            << handler_id << "' failed: " << exception.what();
            }
        }
    }
    return pending;
}

} // namespace

bool dispatch_befor_installs_cbm(
    const Character &character, const Character &installer,
    const std::string_view bionic, const bool autodoc )
{
    ccb::sim::WorldRuntime *const world =
        character.world() != nullptr ? character.world() : installer.world();
    const std::string event_name = "game:befor_installs_cbm";
    if( detail::current_platform_event_dispatch_depth( world ) >= 16 ) {
        DebugLog( D_WARNING, D_MAIN ) << "Lua-first global event recursion limit reached for '"
                                      << event_name << "'";
        return true;
    }
    detail::platform_event_dispatch_scope event_scope( world );
    const std::vector<pending_platform_event_callback> pending = collect_platform_event_callbacks(
    event_name, [&]( const runtime & owner ) {
        return build_befor_installs_cbm_payload(
                   owner, world, character, installer, bionic, autodoc );
    } );
    for( const pending_platform_event_callback &callback : pending ) {
        if( !detail::dispatch_event_handler( *callback.owner, event_name, callback.handler_id,
                                             callback.payload, true ) ) {
            return false;
        }
    }
    return true;
}

void dispatch_character_gender_changed(
    Character &character, const bool old_male, const bool new_male )
{
    const character_action_guard lifetime( character );
    if( !lifetime.get() ) {
        return;
    }
    ccb::sim::WorldRuntime *const world = character.world();
    const std::string event_name = "game:character_gender_changed";
    if( detail::current_platform_event_dispatch_depth( world ) >= 16 ) {
        DebugLog( D_WARNING, D_MAIN ) << "Lua-first global event recursion limit reached for '"
                                      << event_name << "'";
        return;
    }
    detail::platform_event_dispatch_scope event_scope( world );
    const std::vector<pending_platform_event_callback> pending = collect_platform_event_callbacks(
    event_name, [&]( const runtime & owner ) {
        return build_character_gender_changed_payload(
                   owner, world, character, old_male, new_male );
    } );
    for( const pending_platform_event_callback &callback : pending ) {
        detail::dispatch_event_handler(
            *callback.owner, event_name, callback.handler_id, callback.payload );
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
