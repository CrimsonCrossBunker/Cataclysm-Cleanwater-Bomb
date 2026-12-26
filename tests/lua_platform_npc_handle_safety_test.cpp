#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/debug.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "legacy_frontends/menus/dialogue_win.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/global_vars.h"
#include "legacy_frontends/game.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_npcs.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "domains/map/map_helpers.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_opinion.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/dialogue/talker_character.h"
#include "domains/dialogue/talker_npc.h"
#include "domains/dialogue/talker_topic.h"
#include "domains/systems/calendar.h"
#include "domains/systems/path_info.h"
#include "domains/systems/units.h"
#include "lua_platform_test_support.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/computer/computer.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_predicates.h"
#include "domains/npc/faction.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "lua_platform_test_support.h"
#include "domains/map/map.h"
#include "domains/missions/mission.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npctalk.h"
#include "domains/dialogue/talker.h"
#include "talker_avatar.h"
#include "domains/dialogue/talker_furniture.h"
#include "domains/dialogue/talker_item.h"
#include "domains/dialogue/talker_monster.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

TEST_CASE( "lua_platform_exact_creature_subtypes_fail_closed", "[lua][platform]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 6 );
    monster value;
    value.bind_world( &g->runtime() );
    value.set_hp( 1 );
    const cata::lua_platform::game_handle handle =
        cata::lua_platform::game_handle::from_creature(
            value, { "monster", 0, 0, 0, 0, {} }, runtime, 2 );

    std::optional<cata::lua_platform::game_handle_error> error;
    CHECK( handle.subtype_name() == "monster" );
    CHECK( cata::lua_platform::resolve_exact_monster(
               handle, runtime, 2, error ) == &value );
    CHECK_FALSE( error );
    CHECK( cata::lua_platform::resolve_exact_character(
               handle, runtime, 2, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "wrong_subtype" );
    CHECK( cata::lua_platform::resolve_exact_npc(
               handle, runtime, 2, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "wrong_subtype" );

    value.set_hp( 0 );
    CHECK( cata::lua_platform::resolve_exact_monster(
               handle, runtime, 2, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "dead" );
}
TEST_CASE( "lua_platform_npc_and_avatar_handles_require_exact_subtypes", "[lua][platform]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 47 );
    monster value;
    value.bind_world( &g->runtime() );
    value.set_hp( 1 );

    const cata::lua_platform::game_handle npc_labeled_monster =
        cata::lua_platform::game_handle::from_creature(
            value, { "npc", 1, 0, 0, 0, {} }, runtime, 5 );
    std::optional<cata::lua_platform::game_handle_error> error;
    CHECK( cata::lua_platform::resolve_exact_npc(
               npc_labeled_monster, runtime, 5, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "wrong_subtype" );

    const cata::lua_platform::game_handle avatar_labeled_monster =
        cata::lua_platform::game_handle::from_creature(
            value, { "avatar", 1, 0, 0, 0, {} }, runtime, 5 );
    CHECK( cata::lua_platform::resolve_exact_avatar(
               avatar_labeled_monster, runtime, 5, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "wrong_subtype" );
}
TEST_CASE( "lua_platform_npc_identity_generation_rejects_id_replacement",
           "[lua][platform][npc]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 48 );
    npc original;
    original.bind_world( &g->runtime() );
    original.normalize();
    ccb::domains::character::setID( original,  character_id( 1201 ), true );
    const cata::lua_platform::game_handle original_handle =
        cata::lua_platform::game_handle::from_creature(
            original, { "npc", 1201, 0, 0, 0, {} }, runtime, 6 );

    std::optional<cata::lua_platform::game_handle_error> error;
    REQUIRE( cata::lua_platform::resolve_exact_npc(
                 original_handle, runtime, 6, error ) == &original );
    CHECK_FALSE( error );

    ccb::domains::character::setID( original,  character_id( 1202 ), true );
    CHECK( cata::lua_platform::resolve_exact_npc(
               original_handle, runtime, 6, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "stale_identity" );
}
TEST_CASE( "lua_platform_npc_identity_generation_rejects_same_id_replacement",
           "[lua][platform][npc]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 49 );
    npc original;
    original.bind_world( &g->runtime() );
    original.normalize();
    ccb::domains::character::setID( original,  character_id( 1203 ), true );
    const cata::lua_platform::game_handle original_handle =
        cata::lua_platform::game_handle::from_creature(
            original, { "npc", 1203, 0, 0, 0, {} }, runtime, 7 );

    npc replacement;
    replacement.bind_world( &g->runtime() );
    replacement.normalize();
    ccb::domains::character::setID( replacement,  character_id( 1203 ), true );
    const cata::lua_platform::game_handle replacement_handle =
        cata::lua_platform::game_handle::from_creature(
            replacement, { "npc", 1203, 0, 0, 0, {} }, runtime, 7 );

    std::optional<cata::lua_platform::game_handle_error> error;
    CHECK( cata::lua_platform::resolve_exact_npc(
               original_handle, runtime, 7, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "stale_identity" );
    CHECK( cata::lua_platform::resolve_exact_npc(
               replacement_handle, runtime, 7, error ) == &replacement );
    CHECK_FALSE( error );
}
TEST_CASE( "lua_platform_npc_unload_reload_and_death_fail_closed",
           "[lua][platform][npc]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 50 );
    npc value;
    value.bind_world( &g->runtime() );
    value.normalize();
    ccb::domains::character::setID( value,  character_id( 1204 ), true );
    cata::lua_platform::register_npc_handle_identity( value );
    const cata::lua_platform::game_handle before_unload =
        cata::lua_platform::game_handle::from_creature(
            value, { "npc", 1204, 0, 0, 0, {} }, runtime, 8 );

    const auto native_before = g->npc_lifetimes().acquire( value );
    value.on_unload();
    CHECK_FALSE( native_before.resolve( g->npc_lifetimes() ) );
    std::optional<cata::lua_platform::game_handle_error> error;
    CHECK( cata::lua_platform::resolve_exact_npc(
               before_unload, runtime, 8, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "stale_identity" );

    cata::lua_platform::register_npc_handle_identity( value );
    const cata::lua_platform::game_handle after_reload =
        cata::lua_platform::game_handle::from_creature(
            value, { "npc", 1204, 0, 0, 0, {} }, runtime, 8 );
    CHECK( cata::lua_platform::resolve_exact_npc(
               after_reload, runtime, 8, error ) == &value );
    CHECK_FALSE( error );

    value.set_part_hp_cur( bodypart_id( "torso" ), 0 );
    REQUIRE( value.is_dead_state() );
    CHECK( cata::lua_platform::resolve_exact_npc(
               after_reload, runtime, 8, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "dead" );
    cata::lua_platform::retire_npc_handle_identity( value );
}
TEST_CASE( "lua_platform_npc_handles_share_the_native_world_lifetime",
           "[lua][platform][npc][npc_lifetime]" )
{
    const auto owner = cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 51 );
    npc value;
    value.bind_world( &g->runtime() );
    value.normalize();
    ccb::domains::character::setID( value,  character_id( 12100 ), true );
    auto &world = g->npc_lifetimes();
    const auto native_before = world.acquire( value );
    const auto lua_before = cata::lua_platform::game_handle::from_creature(
                                value, { "npc", 12100, 0, 0, 0, {} }, runtime, 9 );
    REQUIRE( native_before.resolve( world ) == &value );
    std::optional<cata::lua_platform::game_handle_error> error;
    REQUIRE( cata::lua_platform::resolve_exact_npc( lua_before, runtime, 9, error ) == &value );

    // Keep the Lua runtime and native object alive, as with an in-place load.
    // World ownership alone must invalidate the earlier incarnation.
    world.reset();
    const auto native_after = world.acquire( value );
    const auto lua_after = cata::lua_platform::game_handle::from_creature(
                               value, { "npc", 12100, 0, 0, 0, {} }, runtime, 9 );
    CHECK_FALSE( native_before.resolve( world ) );
    CHECK_FALSE( cata::lua_platform::resolve_exact_npc( lua_before, runtime, 9, error ) );
    REQUIRE( error );
    CHECK( error->code == "stale_identity" );
    CHECK( native_after.resolve( world ) == &value );
    CHECK( cata::lua_platform::resolve_exact_npc( lua_after, runtime, 9, error ) == &value );
    CHECK_FALSE( error );
    cata::lua_platform::retire_npc_handle_identity( value );
    CHECK_FALSE( native_after.resolve( world ) );
}
TEST_CASE( "lua_platform_npc_handles_reject_stale_owner_world_and_runtime",
           "[lua][platform][npc]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime_owner_ptr other_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    other_owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 51 );
    const cata::lua_platform::game_handle_runtime other_runtime( other_owner, 51 );
    const cata::lua_platform::game_handle_runtime newer_runtime( owner, 52 );
    npc value;
    value.bind_world( &g->runtime() );
    value.normalize();
    ccb::domains::character::setID( value,  character_id( 1205 ), true );
    const cata::lua_platform::game_handle handle =
        cata::lua_platform::game_handle::from_creature(
            value, { "npc", 1205, 0, 0, 0, {} }, runtime, 9 );

    std::optional<cata::lua_platform::game_handle_error> error;
    CHECK( cata::lua_platform::resolve_exact_npc(
               handle, runtime, 10, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "stale_world" );
    CHECK( cata::lua_platform::resolve_exact_npc(
               handle, other_runtime, 9, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "stale_runtime" );
    CHECK( cata::lua_platform::resolve_exact_npc(
               handle, newer_runtime, 9, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "stale_runtime" );
}
TEST_CASE( "lua_platform_npc_write_gate_precedes_exact_resolution",
           "[lua][platform][npc]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 53 );
    const auto current_runtime = [&]() {
        return runtime;
    };
    const auto current_world = []() {
        return std::size_t( 10 );
    };
    npc target;
    target.bind_world( &g->runtime() );
    target.normalize();
    ccb::domains::character::setID( target,  character_id( 1206 ), true );
    avatar explicit_owner;
    explicit_owner.bind_world( &g->runtime() );
    explicit_owner.normalize();
    ccb::domains::character::setID( explicit_owner,  character_id( 1207 ), true );
    const cata::lua_platform::game_handle target_handle =
        cata::lua_platform::game_handle::from_creature(
            target, { "npc", 1206, 0, 0, 0, {} }, runtime, 10 );
    const cata::lua_platform::game_handle owner_handle =
        cata::lua_platform::game_handle::from_creature(
            explicit_owner, { "avatar", 1207, 0, 0, 0, {} }, runtime, 10 );

    bool write_gate_called = false;
    sol::state lua;
    sol::table services = lua.create_table();
    cata::lua_platform::install_game_handle_api(
    lua, services, current_runtime, current_world, []() {} );
    cata::lua_platform::install_npc_api(
    services, current_runtime, current_world, []() {},
    [&]() {
        write_gate_called = true;
        owner->retire();
    }, []() {} );

    const sol::table npc_services = services["npcs"];
    const sol::protected_function set_radio =
        npc_services["set_radio_representative"];
    const sol::protected_function_result result =
        set_radio( target_handle, owner_handle, true );
    REQUIRE( result.valid() );
    CHECK( write_gate_called );
    const sol::table envelope = result.get<sol::table>();
    CHECK_FALSE( envelope["ok"].get<bool>() );
    CHECK( envelope["error"].get<sol::table>()["code"].get<std::string>() ==
           "stale_runtime" );
}

TEST_CASE( "refugee_center_10am_guard_shift_unwraps_unique_npc_snapshot_handle",
           "[lua_platform][npc][refugee]" )
{
    clear_avatar();
    clear_map_without_vision();

    const time_point old_calendar = calendar::turn;
    const time_point old_runtime_now = calendar::now( g->runtime() );
    const on_out_of_scope restore_state( [&]() {
        if( g->unique_npc_exists( "GUARD1" ) ) {
            g->unique_npc_despawn( "GUARD1" );
        }
        if( g->runtime().global_vars() != nullptr ) {
            g->runtime().global_vars()->remove_global_value( "GUARD1_Second" );
        }
        calendar::set_now( g->runtime(), old_runtime_now );
        set_time( old_calendar );
    } );

    map &here = get_map();
    const character_id gid =
        here.place_npc( point_bub_ms( 62, 60 ), string_id<npc_template>( "test_talker" ) );
    npc *const guard = g->find_npc( gid );
    REQUIRE( guard != nullptr );
    guard->set_unique_id( "GUARD1" );
    REQUIRE( g->unique_npc_exists( "GUARD1" ) );

    const tripoint_abs_ms post_target = guard->pos_abs() + tripoint::east;
    REQUIRE( g->runtime().global_vars() != nullptr );
    g->runtime().global_vars()->set_global_value( "GUARD1_Second", post_target );

    const time_point nine_am = calendar::turn_zero + 9_hours;
    calendar::set_now( g->runtime(), nine_am );
    set_time( nine_am );
    cata::lua_platform::runtime_world_load_started();
    cata::lua_platform::runtime_world_ready( true, &g->runtime() );

    const time_point ten_am = nine_am + 1_hours;
    calendar::set_now( g->runtime(), ten_am );
    set_time( ten_am );

    const std::string err = capture_debugmsg_during( [&]() {
        cata::lua_platform::runtime_process_tasks();
    } );
    CHECK( err.empty() );
    REQUIRE( guard->get_guard_post().has_value() );
    CHECK( *guard->get_guard_post() == post_target );
}

#endif // CATA_ENABLE_LUA_PLATFORM
