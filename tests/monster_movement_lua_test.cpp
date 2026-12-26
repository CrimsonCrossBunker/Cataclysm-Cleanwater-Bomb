#include "domains/map/map_world_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/math_parser_diag_value.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monster_movement_plan.h"
#include "domains/creatures/mtype.h"

TEST_CASE( "monster_movement_revalidates_after_platform_move_hook",
           "[monster][movement_plan][lua][platform]" )
{
    namespace platform = cata::lua_platform;
    clear_map_without_vision();
    map &here = get_map();
    monster &source = spawn_test_monster( "mon_zombie", { 50, 50, 0 } );
    const tripoint_bub_ms step{ 51, 50, 0 };
    source.set_moves( 100 );
    const auto previous = platform::detail::active_runtime_values();
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_named_table( "ccb" );
    const auto owner = platform::make_runtime( "movement-lifecycle-test", 1, lua );
    platform::install_runtime_api( owner, lua, ccb );
    const on_out_of_scope restore( [&]() {
        platform::set_active_runtimes( previous );
    } );
    bool allow = true;
    int calls = 0;
    lua.set_function( "test_move_boundary", [&]() {
        ++calls;
        return allow;
    } );
    SECTION( "ordinary cancellation" ) {
        allow = false;
    }
    SECTION( "actor removed during hook" ) {
        lua.set_function( "test_move_boundary", [&]() {
            ++calls;
            get_creature_tracker().remove( source );
            return true;
        } );
    }
    SECTION( "map context retired during hook" ) {
        lua.set_function( "test_move_boundary", [&]() {
            ++calls;
            ccb::domains::maps::vertical_shift( here,  here.get_abs_sub().z() );
            return true;
        } );
    }
    const auto loaded = lua.safe_script( R"lua(
ccb.runtime.handler("movement_probe", function() return test_move_boundary() end, 1)
ccb.runtime.hook("on_monster_try_move", "movement_probe")
)lua", sol::script_pass_on_error );
    REQUIRE( loaded.valid() );
    owner->world_is_ready = true;
    platform::set_active_runtimes( { owner } );
    REQUIRE( platform::has_native_hook( "on_monster_try_move" ) );
    monster_movement_plan plan( source, here, { here.get_abs( step ), step, true, false } );
    const auto result = plan.commit( plan.proposal(), here );
    CHECK( calls == 1 );
    CHECK( source.pos_bub( here ) == tripoint_bub_ms( 50, 50, 0 ) );
    CHECK( source.get_moves() == 100 );
    CHECK( result == ( allow ? monster_movement_result::cancelled :
                       monster_movement_result::blocked ) );
}

TEST_CASE( "monster_upgrade_dispatches_on_monster_upgraded_and_preserves_variables",
           "[monster][upgrade][lua][platform]" )
{
    namespace platform = cata::lua_platform;
    clear_map_without_vision();
    monster &chick = spawn_test_monster( "mon_chicken_chick", { 50, 50, 0 } );
    chick.set_value( "gene_coat", std::string( "golden" ) );
    const tripoint_abs_ms expected_pos = chick.pos_abs();
    const std::int64_t chick_uid = chick.uid().get_value();

    const auto previous = platform::detail::active_runtime_values();
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_named_table( "ccb" );
    const auto owner = platform::make_runtime( "monster-upgrade-hook-test", 1, lua );
    owner->world_runtime = &g->runtime();
    platform::install_runtime_api( owner, lua, ccb );
    const on_out_of_scope restore( [&]() {
        platform::set_active_runtimes( previous );
    } );

    int calls = 0;
    bool remove_on_hook = false;
    bool payload_ok = false;
    lua.set_function( "test_record_upgrade",
                      [&]( const bool ok, const int x, const int y, const int z ) {
        ++calls;
        payload_ok = ok && x == expected_pos.x() &&
                     y == expected_pos.y() && z == expected_pos.z();
    } );
    lua.set_function( "test_maybe_remove_upgraded_monster", [&]() {
        if( remove_on_hook ) {
            get_creature_tracker().remove( chick );
        }
    } );
    const auto loaded = lua.safe_script( R"lua(
ccb.runtime.handler("upgrade_probe", function(payload)
    local ok = payload.hook == "on_monster_upgraded"
        and payload.cancellable == false
        and payload.from_type.kind == "monster"
        and payload.from_type.value == "mon_chicken_chick"
        and payload.to_type.kind == "monster"
        and payload.to_type.value == "mon_chicken"
        and payload.reason == "age_grow"
        and payload.position.coordinate_space == "abs_ms"
    test_record_upgrade(ok, payload.position.x, payload.position.y, payload.position.z)
    local coat = ccb.services.variables.get_string(payload.monster, "gene_coat")
    assert(coat.ok and coat.value.exists and coat.value.value == "golden")
    local written = ccb.services.variables.set(
        payload.monster, "adult_initialized", "yes", { include_before = false })
    assert(written.ok)
    test_maybe_remove_upgraded_monster()
end, 1)
ccb.runtime.hook("on_monster_upgraded", "upgrade_probe")
)lua", sol::script_pass_on_error );
    REQUIRE( loaded.valid() );
    owner->world_is_ready = true;
    platform::set_active_runtimes( { owner } );
    REQUIRE( platform::has_native_hook( "on_monster_upgraded" ) );

    SECTION( "ordinary upgrade preserves variables" ) {
        chick.try_upgrade( true );
        CHECK( calls == 0 );
        CHECK( chick.type->id == mtype_id( "mon_chicken_chick" ) );

        chick.allow_upgrade();
        chick.try_upgrade( true );
        CHECK( calls == 1 );
        CHECK( payload_ok );
        CHECK( chick.type->id == mtype_id( "mon_chicken" ) );
        CHECK( chick.get_value( "adult_initialized" ).str() == "yes" );
    }
    SECTION( "monster removed during upgrade hook" ) {
        remove_on_hook = true;
        chick.allow_upgrade();
        chick.try_upgrade( true );
        CHECK( calls == 1 );
        CHECK( payload_ok );
        CHECK( get_creature_tracker().find_by_uid( chick_uid ) == nullptr );
    }
}
#endif
