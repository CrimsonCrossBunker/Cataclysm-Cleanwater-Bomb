#pragma once

#include "domains/character/player_session_state.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "cata_catch.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "scripting/lua_platform/lua_platform_world.h"

#include <cstddef>
#include <memory>
#include <string>
#include <utility>

struct platform_world_spawn_contract_fixture {
    platform_world_spawn_contract_fixture() :
        runtime_owner( cata::lua_platform::make_game_handle_runtime_owner() ),
        runtime( runtime_owner, 501 ),
        active_runtime( runtime ),
        active_world_generation( 1 ) {
        services = lua.create_table();
        cata::lua_platform::install_value_type_api( lua, services, []() {} );
        cata::lua_platform::install_game_handle_api(
            lua, services,
        [this]() {
            return active_runtime;
        },
        [this]() {
            return active_world_generation;
        }, []() {} );
        cata::lua_platform::install_world_api(
            services,
        [this]() {
            return active_runtime;
        },
        [this]() {
            return active_world_generation;
        }, []() {},
        [this]() {
            ++write_gate_calls;
        } );
    }

    sol::state lua;
    sol::table services;
    std::shared_ptr<const cata::lua_platform::game_handle_runtime_owner> runtime_owner;
    cata::lua_platform::game_handle_runtime runtime;
    cata::lua_platform::game_handle_runtime active_runtime;
    std::size_t active_world_generation;
    int write_gate_calls = 0;
};

struct platform_world_copy_globals_restore {
    global_variables::impl_t previous = get_globals().get_global_values();

    ~platform_world_copy_globals_restore() {
        get_globals().set_global_values( std::move( previous ) );
    }
};

struct location_copy_event_record {
    timed_event_type type = timed_event_type::NONE;
    time_point when = calendar::turn_zero;
    int faction_id = -1;
    tripoint_abs_ms map_square = tripoint_abs_ms::invalid;
    tripoint_abs_sm map_point = tripoint_abs_sm::invalid;
    int strength = -1;
    std::string string_id;
    std::string key;
    ter_id terrain;
    furn_id furniture;
};

#endif // CATA_ENABLE_LUA_PLATFORM
