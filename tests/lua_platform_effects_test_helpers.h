#pragma once

#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_vision_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "activities/player_activity.h"
#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/bodypart.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/character/pimpl.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/dialogue/dialogue_predicates.h"
#include "domains/dialogue/talker.h"
#include "domains/game/viewer.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/pickup.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "domains/map/point.h"
#include "domains/npc/faction.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_opinion.h"
#include "domains/npc/npctalk.h"
#include "domains/npc/npctrade.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_activities.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_creatures.h"
#include "scripting/lua_platform/lua_platform_effects.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "scripting/lua_platform/lua_platform_npc_services.h"
#include "scripting/lua_platform/lua_platform_npcs.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "scripting/lua_platform/lua_platform_trade.h"
#include "scripting/lua_platform/lua_platform_world_services.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

struct active_activity_npc {
    shared_ptr_fast<npc> target = make_shared_fast<npc>();

    explicit active_activity_npc( const int id ) {
        if( g != nullptr ) {
            target->bind_world( &g->runtime() );
        }
        target->normalize();
        ccb::domains::character::setID( *target, character_id( id ), true );
        cata::lua_platform::register_npc_handle_identity( *target );
        target->spawn_at_precise( get_avatar().pos_abs() + tripoint_rel_ms( 1, 0, 0 ) );
        overmap_buffer.insert_npc( target );
        g->load_npcs();
    }

    ~active_activity_npc() {
        g->remove_npc( target->getID() );
        overmap_buffer.remove_npc( target->getID() );
        cata::lua_platform::retire_npc_handle_identity( *target );
    }
};

struct effect_fixture {
    explicit effect_fixture( const int first_id = 3100 ) {
        if( g != nullptr ) {
            player.bind_world( &g->runtime() );
            other.bind_world( &g->runtime() );
        }
        player.normalize();
        ccb::domains::character::setID( player, character_id( first_id + 1 ), true );
        other.normalize();
        ccb::domains::character::setID( other, character_id( first_id + 2 ), true );
        cata::lua_platform::register_npc_handle_identity( other );
        cata::lua_platform::install_value_type_api( lua, services, []() {} );
        cata::lua_platform::install_game_handle_api(
            lua, services, [this]() {
            return runtime;
        },
        [this]() {
            return world;
        }, []() {} );
        cata::lua_platform::install_effect_api(
            services, [this]() {
            return runtime;
        }, [this]() {
            return world;
        },
        []() {}, [this]() {
            if( !writable ) {
                throw std::runtime_error( "test: mutation outside write phase" );
            }
        } );
    }

    ~effect_fixture() {
        cata::lua_platform::retire_npc_handle_identity( other );
    }

    cata::lua_platform::game_handle handle( const bool npc_target ) {
        Character &target = npc_target ? static_cast<Character &>( other ) : player;
        return cata::lua_platform::game_handle::from_creature(
                   target, { npc_target ? "npc" : "avatar", target.getID().get_value(), 0, 0, 0, {} },
                   runtime, world );
    }

    Character &target( const bool npc_target ) {
        return npc_target ? static_cast<Character &>( other ) : player;
    }

    bool query( const bool npc_target, const std::string &id,
                const std::string &part, const int intensity ) {
        sol::protected_function function = services["effects"]["has"];
        sol::protected_function_result call = function( handle( npc_target ),
                                              cata::lua_platform::script_game_id( "effect", id ),
                                              cata::lua_platform::script_game_id( "body_part", part ), intensity );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        return result["value"].get<bool>();
    }

    cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    cata::lua_platform::game_handle_runtime runtime{ owner, 1 };
    std::size_t world = 1;
    bool writable = true;
    avatar player;
    npc other;
    sol::state lua;
    sol::table services = lua.create_table();
};

#endif // CATA_ENABLE_LUA_PLATFORM
