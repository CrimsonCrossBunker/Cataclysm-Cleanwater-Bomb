#include "domains/character/char_inventory_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "activities/activity_actor_definitions.h"
#include "legacy_frontends/avatar.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/enums.h"
#include "legacy_frontends/game.h"
#include <item.h>
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_world.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monster_uid.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "lua_platform_test_map_support.h"

using cata::lua_platform::test::platform_overmap_travel_fixture;
using cata::lua_platform::test::platform_monster_relocation_fixture;
using cata::lua_platform::test::platform_avatar_relocation_fixture;
using cata::lua_platform::test::platform_npc_relocation_fixture;
using cata::lua_platform::test::platform_vehicle_relocation_fixture;
#include "lua_platform_test_support.h"
#include "player_helpers.h"
#include "domains/combat/teleport.h"

static const efftype_id effect_riding( "riding" );
static const itype_id itype_remotevehcontrol( "remotevehcontrol" );
static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_wall( "t_wall" );
static const vpart_id vpart_seat( "seat" );

TEST_CASE( "lua_platform_relocation_moves_monster_with_explicit_token",
           "[lua][platform][relocation][monster]" )
{
    platform_monster_relocation_fixture fixture( 709, 8 );
    REQUIRE( fixture.test_monster );
    const std::int64_t monster_uid = fixture.test_monster->uid().get_value();
    REQUIRE( monster_uid > 0 );
    CHECK( fixture.monster_handle.locator().stable_id == monster_uid );
    map &here = fixture.get_map();
    REQUIRE( ter_t_floor.is_valid() );
    here.ter_set( fixture.local, ter_t_floor.id() );
    here.ter_set( fixture.target_local, ter_t_floor.id() );
    REQUIRE( here.ter( fixture.local ) == ter_t_floor.id() );
    REQUIRE( here.ter( fixture.target_local ) == ter_t_floor.id() );

    const sol::protected_function tile = fixture.map_api()["tile"];
    const sol::protected_function_result token_result = tile(
                fixture.position( fixture.target_local ) );
    REQUIRE( token_result.valid() );
    const sol::table token_envelope = token_result.get<sol::table>();
    REQUIRE( token_envelope["ok"].get<bool>() );
    const cata::lua_platform::map_tile_token token =
        token_envelope["value"].get<cata::lua_platform::map_tile_token>();

    const sol::protected_function move = fixture.relocation_api()["move"];
    const sol::table force_options = fixture.lua.create_table_with(
                                         "force", true );
    CHECK_FALSE( move( fixture.monster_handle, token, force_options ).valid() );
    CHECK( fixture.test_monster->pos_abs() == fixture.source_abs );

    const cata::lua_platform::game_handle unsupported_handle;
    const sol::table strict_options = fixture.lua.create_table_with(
                                          "strict", true );
    const sol::protected_function_result unsupported = move(
                unsupported_handle, token, strict_options );
    REQUIRE( unsupported.valid() );
    const sol::table unsupported_envelope = unsupported.get<sol::table>();
    REQUIRE_FALSE( unsupported_envelope["ok"].get<bool>() );
    CHECK( unsupported_envelope["error"].get<sol::table>()
           ["code"].get<std::string>() == "unsupported" );

    const std::uint64_t epoch_before =
        cata::lua_platform::map_mutation_epoch();
    const std::size_t identity_generation =
        fixture.monster_handle.identity_generation();
    const sol::protected_function_result moved = move(
                fixture.monster_handle, token, strict_options );
    REQUIRE( moved.valid() );
    const sol::table moved_envelope = moved.get<sol::table>();
    REQUIRE( moved_envelope["ok"].get<bool>() );
    const sol::table moved_value = moved_envelope["value"].get<sol::table>();
    CHECK( moved_value["changed"].get<bool>() );
    CHECK( moved_value["scope"].get<std::string>() == "monster" );
    CHECK( fixture.test_monster->pos_abs() == fixture.target_abs );
    CHECK( get_creature_tracker().find( fixture.target_abs ).get() ==
           fixture.test_monster.get() );
    CHECK_FALSE( get_creature_tracker().find( fixture.source_abs ) );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before + 1 );
    CHECK( fixture.monster_handle.identity_generation() == identity_generation );
    CHECK( fixture.write_called );

    const tripoint_abs_ms committed_position = fixture.test_monster->pos_abs();
    const shared_ptr_fast<monster> committed_tracker =
        get_creature_tracker().find( fixture.target_abs );
    const std::uint64_t epoch_after_commit =
        cata::lua_platform::map_mutation_epoch();
    const sol::protected_function_result repeated = move(
                fixture.monster_handle, token, strict_options );
    REQUIRE( repeated.valid() );
    const sol::table repeated_envelope = repeated.get<sol::table>();
    REQUIRE( repeated_envelope["ok"].get<bool>() );
    const sol::table repeated_value = repeated_envelope["value"].get<sol::table>();
    CHECK_FALSE( repeated_value["changed"].get<bool>() );
    CHECK( repeated_value["scope"].get<std::string>() == "monster" );
    CHECK( fixture.test_monster->pos_abs() == committed_position );
    CHECK( get_creature_tracker().find( fixture.target_abs ).get() ==
           committed_tracker.get() );
    CHECK_FALSE( get_creature_tracker().find( fixture.source_abs ) );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_after_commit );
}

TEST_CASE( "lua_platform_relocation_moves_npc_with_explicit_token",
           "[lua][platform][relocation][npc]" )
{
    platform_npc_relocation_fixture fixture( 717, 16 );
    REQUIRE( fixture.test_npc );
    const sol::protected_function tile = fixture.map_api()["tile"];
    const sol::protected_function_result token_result = tile(
                fixture.position( fixture.target_local ) );
    REQUIRE( token_result.valid() );
    const sol::table token_envelope = token_result.get<sol::table>();
    REQUIRE( token_envelope["ok"].get<bool>() );
    const cata::lua_platform::map_tile_token token =
        token_envelope["value"].get<cata::lua_platform::map_tile_token>();
    REQUIRE( token.owner_is_current() );

    const sol::protected_function move = fixture.relocation_api()["move"];
    const sol::table strict_options = fixture.lua.create_table_with(
                                          "strict", true );
    const std::uint64_t epoch_before =
        cata::lua_platform::map_mutation_epoch();
    const std::size_t identity_generation =
        fixture.npc_handle.identity_generation();
    const sol::protected_function_result moved = move(
                fixture.npc_handle, token, strict_options );
    REQUIRE( moved.valid() );
    const sol::table moved_envelope = moved.get<sol::table>();
    REQUIRE( moved_envelope["ok"].get<bool>() );
    const sol::table moved_value = moved_envelope["value"].get<sol::table>();
    CHECK( moved_value["changed"].get<bool>() );
    CHECK( moved_value["scope"].get<std::string>() == "npc" );
    CHECK( fixture.test_npc->pos_abs() == fixture.target_abs );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before + 1 );
    CHECK( fixture.npc_handle.identity_generation() == identity_generation );
    CHECK( g->find_npc( fixture.npc_id ) == fixture.test_npc );

    const std::uint64_t epoch_after_commit =
        cata::lua_platform::map_mutation_epoch();
    const sol::protected_function_result repeated = move(
                fixture.npc_handle, token, strict_options );
    REQUIRE( repeated.valid() );
    const sol::table repeated_envelope = repeated.get<sol::table>();
    REQUIRE( repeated_envelope["ok"].get<bool>() );
    const sol::table repeated_value = repeated_envelope["value"].get<sol::table>();
    CHECK_FALSE( repeated_value["changed"].get<bool>() );
    CHECK( repeated_value["scope"].get<std::string>() == "npc" );
    CHECK( fixture.test_npc->pos_abs() == fixture.target_abs );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_after_commit );
}

TEST_CASE( "lua_platform_relocation_moves_vehicle_with_explicit_token_and_preserves_part_identity",
           "[lua][platform][relocation][vehicle]" )
{
    platform_vehicle_relocation_fixture fixture( 726, 25 );
    REQUIRE( fixture.test_vehicle );
    REQUIRE( fixture.live_part );
    REQUIRE( fixture.vehicle_handle.kind() ==
             cata::lua_platform::game_handle_kind::vehicle );
    REQUIRE( fixture.vehicle_part_handle.kind() ==
             cata::lua_platform::game_handle_kind::vehicle_part );
    REQUIRE_FALSE( fixture.vehicle_handle.validation_error(
                       fixture.runtime, fixture.active_world_generation ) );
    REQUIRE_FALSE( fixture.vehicle_part_handle.validation_error(
                       fixture.runtime, fixture.active_world_generation ) );

    const std::size_t vehicle_identity_generation =
        fixture.vehicle_handle.identity_generation();
    const std::size_t part_identity_generation =
        fixture.vehicle_part_handle.identity_generation();
    const std::int64_t part_uid = fixture.live_part->get_base().uid().get_value();

    const sol::protected_function tile = fixture.map_api()["tile"];
    const sol::protected_function_result token_result = tile(
                fixture.position( fixture.target_local ) );
    REQUIRE( token_result.valid() );
    const sol::table token_envelope = token_result.get<sol::table>();
    REQUIRE( token_envelope["ok"].get<bool>() );
    const cata::lua_platform::map_tile_token token =
        token_envelope["value"].get<cata::lua_platform::map_tile_token>();
    REQUIRE( token.owner_is_current() );

    const sol::protected_function move = fixture.relocation_api()["move"];
    const sol::table strict_options = fixture.lua.create_table_with(
                                          "strict", true );
    const std::uint64_t epoch_before =
        cata::lua_platform::map_mutation_epoch();
    const sol::protected_function_result moved = move(
                fixture.vehicle_handle, token, strict_options );
    REQUIRE( moved.valid() );
    const sol::table moved_envelope = moved.get<sol::table>();
    REQUIRE( moved_envelope["ok"].get<bool>() );
    const sol::table moved_value = moved_envelope["value"].get<sol::table>();
    CHECK( moved_value["scope"].get<std::string>() == "vehicle" );
    CHECK( moved_value["changed"].get<bool>() );
    CHECK( fixture.test_vehicle->pos_abs() == fixture.target_abs );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before + 1 );

    const cata::lua_platform::game_handle new_vehicle_handle =
        moved_value["handle"].get<cata::lua_platform::game_handle>();
    CHECK( new_vehicle_handle.identity_generation() ==
           vehicle_identity_generation );
    const cata::lua_platform::native_handle_result<vehicle> resolved_vehicle =
        new_vehicle_handle.resolve_vehicle(
            fixture.runtime, fixture.active_world_generation );
    REQUIRE( static_cast<bool>( resolved_vehicle ) );
    CHECK( resolved_vehicle.value == fixture.test_vehicle );
    CHECK( resolved_vehicle.value->pos_abs() == fixture.target_abs );

    CHECK( fixture.vehicle_part_handle.identity_generation() ==
           part_identity_generation );
    const cata::lua_platform::native_handle_result<vehicle_part> resolved_part =
        fixture.vehicle_part_handle.resolve_vehicle_part_for_vehicle(
            new_vehicle_handle, fixture.runtime,
            fixture.active_world_generation );
    REQUIRE( static_cast<bool>( resolved_part ) );
    CHECK( resolved_part.value == fixture.live_part );
    CHECK( resolved_part.value->get_base().uid().get_value() == part_uid );
    CHECK( token.owner_is_current() );

    const std::uint64_t epoch_after_commit =
        cata::lua_platform::map_mutation_epoch();
    const sol::protected_function_result repeated = move(
                new_vehicle_handle, token, strict_options );
    REQUIRE( repeated.valid() );
    const sol::table repeated_envelope = repeated.get<sol::table>();
    REQUIRE( repeated_envelope["ok"].get<bool>() );
    const sol::table repeated_value = repeated_envelope["value"].get<sol::table>();
    CHECK( repeated_value["scope"].get<std::string>() == "vehicle" );
    CHECK_FALSE( repeated_value["changed"].get<bool>() );
    CHECK( fixture.test_vehicle->pos_abs() == fixture.target_abs );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_after_commit );
    CHECK( token.owner_is_current() );
}

TEST_CASE( "lua_platform_relocation_rejects_vehicle_footprint_collisions_without_mutation",
           "[lua][platform][relocation][vehicle]" )
{
    SECTION( "terrain/furniture collision" ) {
        platform_vehicle_relocation_fixture fixture( 727, 26 );
        REQUIRE( fixture.test_vehicle );
        REQUIRE( fixture.live_part );

        const std::size_t vehicle_identity_generation =
            fixture.vehicle_handle.identity_generation();
        const std::size_t part_identity_generation =
            fixture.vehicle_part_handle.identity_generation();

        map &here = fixture.get_map();
        REQUIRE( ter_t_wall.is_valid() );
        here.ter_set( fixture.target_local, ter_t_wall.id() );
        REQUIRE( here.ter( fixture.target_local ) == ter_t_wall.id() );

        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        const sol::protected_function_result blocked = move(
                    fixture.vehicle_handle, token, strict_options );
        REQUIRE( blocked.valid() );
        const sol::table blocked_envelope = blocked.get<sol::table>();
        REQUIRE_FALSE( blocked_envelope["ok"].get<bool>() );
        CHECK( blocked_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "blocked" );

        CHECK( fixture.test_vehicle->pos_abs() == fixture.source_abs );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
        CHECK( fixture.vehicle_handle.identity_generation() ==
               vehicle_identity_generation );
        CHECK( fixture.vehicle_part_handle.identity_generation() ==
               part_identity_generation );

        const cata::lua_platform::native_handle_result<vehicle> resolved_vehicle =
            fixture.vehicle_handle.resolve_vehicle(
                fixture.runtime, fixture.active_world_generation );
        REQUIRE( static_cast<bool>( resolved_vehicle ) );
        CHECK( resolved_vehicle.value == fixture.test_vehicle );
        const cata::lua_platform::native_handle_result<vehicle_part> resolved_part =
            fixture.vehicle_part_handle.resolve_vehicle_part_for_vehicle(
                fixture.vehicle_handle, fixture.runtime,
                fixture.active_world_generation );
        REQUIRE( static_cast<bool>( resolved_part ) );
        CHECK( resolved_part.value == fixture.live_part );
    }

    SECTION( "Creature collision" ) {
        platform_vehicle_relocation_fixture fixture( 728, 27 );
        REQUIRE( fixture.test_vehicle );
        REQUIRE( fixture.live_part );

        const std::size_t vehicle_identity_generation =
            fixture.vehicle_handle.identity_generation();
        const std::size_t part_identity_generation =
            fixture.vehicle_part_handle.identity_generation();
        const shared_ptr_fast<monster> occupant = fixture.add_monster(
                    fixture.target_local );
        REQUIRE( occupant );

        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        const sol::protected_function_result blocked = move(
                    fixture.vehicle_handle, token, strict_options );
        REQUIRE( blocked.valid() );
        const sol::table blocked_envelope = blocked.get<sol::table>();
        REQUIRE_FALSE( blocked_envelope["ok"].get<bool>() );
        CHECK( blocked_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "blocked" );

        CHECK( fixture.test_vehicle->pos_abs() == fixture.source_abs );
        CHECK( get_creature_tracker().find( fixture.target_abs ).get() ==
               occupant.get() );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
        CHECK( fixture.vehicle_handle.identity_generation() ==
               vehicle_identity_generation );
        CHECK( fixture.vehicle_part_handle.identity_generation() ==
               part_identity_generation );

        const cata::lua_platform::native_handle_result<vehicle> resolved_vehicle =
            fixture.vehicle_handle.resolve_vehicle(
                fixture.runtime, fixture.active_world_generation );
        REQUIRE( static_cast<bool>( resolved_vehicle ) );
        CHECK( resolved_vehicle.value == fixture.test_vehicle );
        const cata::lua_platform::native_handle_result<vehicle_part> resolved_part =
            fixture.vehicle_part_handle.resolve_vehicle_part_for_vehicle(
                fixture.vehicle_handle, fixture.runtime,
                fixture.active_world_generation );
        REQUIRE( static_cast<bool>( resolved_part ) );
        CHECK( resolved_part.value == fixture.live_part );
    }

    SECTION( "other Vehicle collision" ) {
        platform_vehicle_relocation_fixture fixture( 729, 28 );
        REQUIRE( fixture.test_vehicle );
        REQUIRE( fixture.live_part );

        const std::size_t vehicle_identity_generation =
            fixture.vehicle_handle.identity_generation();
        const std::size_t part_identity_generation =
            fixture.vehicle_part_handle.identity_generation();
        REQUIRE( fixture.add_target_blocker_vehicle() );

        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        const sol::protected_function_result blocked = move(
                    fixture.vehicle_handle, token, strict_options );
        REQUIRE( blocked.valid() );
        const sol::table blocked_envelope = blocked.get<sol::table>();
        REQUIRE_FALSE( blocked_envelope["ok"].get<bool>() );
        CHECK( blocked_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "blocked" );

        CHECK( fixture.test_vehicle->pos_abs() == fixture.source_abs );
        CHECK( fixture.target_blocker_vehicle->pos_abs() == fixture.target_abs );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
        CHECK( fixture.vehicle_handle.identity_generation() ==
               vehicle_identity_generation );
        CHECK( fixture.vehicle_part_handle.identity_generation() ==
               part_identity_generation );

        const cata::lua_platform::native_handle_result<vehicle> resolved_vehicle =
            fixture.vehicle_handle.resolve_vehicle(
                fixture.runtime, fixture.active_world_generation );
        REQUIRE( static_cast<bool>( resolved_vehicle ) );
        CHECK( resolved_vehicle.value == fixture.test_vehicle );
        const cata::lua_platform::native_handle_result<vehicle_part> resolved_part =
            fixture.vehicle_part_handle.resolve_vehicle_part_for_vehicle(
                fixture.vehicle_handle, fixture.runtime,
                fixture.active_world_generation );
        REQUIRE( static_cast<bool>( resolved_part ) );
        CHECK( resolved_part.value == fixture.live_part );
    }
}

TEST_CASE( "lua_platform_relocation_rejects_unloaded_inactive_npc_without_mutation",
           "[lua][platform][relocation][npc]" )
{
    SECTION( "stale token" ) {
        platform_npc_relocation_fixture fixture( 718, 17 );
        REQUIRE( fixture.test_npc );
        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const tripoint_abs_ms source_position = fixture.test_npc->pos_abs();
        const npc *source_npc = fixture.test_npc;
        const character_id npc_id = fixture.npc_id;
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        cata::lua_platform::reset_map_tile_tokens();

        const sol::protected_function_result stale = move(
                    fixture.npc_handle, token, strict_options );
        REQUIRE( stale.valid() );
        const sol::table stale_envelope = stale.get<sol::table>();
        REQUIRE_FALSE( stale_envelope["ok"].get<bool>() );
        CHECK( stale_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "stale_owner" );
        CHECK( source_npc->pos_abs() == source_position );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
        CHECK( g->find_npc( npc_id ) == source_npc );
    }

    SECTION( "unloaded/inactive" ) {
        platform_npc_relocation_fixture fixture( 719, 18 );
        REQUIRE( fixture.test_npc );
        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const cata::lua_platform::game_handle npc_handle = fixture.npc_handle;
        const character_id npc_id = fixture.npc_id;
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        fixture.test_npc->on_unload();
        get_creature_tracker().clear_npcs();
        const shared_ptr_fast<npc> unloaded_npc =
            overmap_buffer.find_npc( npc_id );
        REQUIRE( unloaded_npc );
        CHECK( unloaded_npc.get() == fixture.test_npc );
        CHECK_FALSE( unloaded_npc->is_active() );

        const sol::protected_function_result rejected = move(
                    npc_handle, token, strict_options );
        REQUIRE( rejected.valid() );
        const sol::table rejected_envelope = rejected.get<sol::table>();
        REQUIRE_FALSE( rejected_envelope["ok"].get<bool>() );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
    }
}

TEST_CASE( "lua_platform_relocation_rejects_coupled_npc_states_and_preserves_registration",
           "[lua][platform][relocation][npc][state]" )
{
    SECTION( "in_vehicle" ) {
        platform_npc_relocation_fixture fixture( 720, 19 );
        REQUIRE( fixture.test_npc );
        fixture.test_npc->body_state().in_vehicle = true;

        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const tripoint_abs_ms source_position = fixture.test_npc->pos_abs();
        const npc *source_npc = fixture.test_npc;
        const character_id npc_id = fixture.npc_id;
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        const sol::protected_function_result rejected = move(
                    fixture.npc_handle, token, strict_options );
        REQUIRE( rejected.valid() );
        const sol::table rejected_envelope = rejected.get<sol::table>();
        REQUIRE_FALSE( rejected_envelope["ok"].get<bool>() );
        CHECK( rejected_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "unsupported_state" );
        CHECK( source_npc->pos_abs() == source_position );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
        CHECK( g->find_npc( npc_id ) == source_npc );
    }

    SECTION( "active activity" ) {
        platform_npc_relocation_fixture fixture( 721, 20 );
        REQUIRE( fixture.test_npc );
        fixture.test_npc->mind().activity = player_activity( meditate_activity_actor() );
        REQUIRE( fixture.test_npc->mind().activity );

        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const tripoint_abs_ms source_position = fixture.test_npc->pos_abs();
        const npc *source_npc = fixture.test_npc;
        const character_id npc_id = fixture.npc_id;
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        const sol::protected_function_result rejected = move(
                    fixture.npc_handle, token, strict_options );
        REQUIRE( rejected.valid() );
        const sol::table rejected_envelope = rejected.get<sol::table>();
        REQUIRE_FALSE( rejected_envelope["ok"].get<bool>() );
        CHECK( rejected_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "unsupported_state" );
        CHECK( source_npc->pos_abs() == source_position );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
        CHECK( g->find_npc( npc_id ) == source_npc );
    }

    SECTION( "riding effect" ) {
        platform_npc_relocation_fixture fixture( 722, 21 );
        REQUIRE( fixture.test_npc );
        fixture.test_npc->add_effect( effect_riding, 1_turns );
        REQUIRE( fixture.test_npc->has_effect( effect_riding ) );

        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const tripoint_abs_ms source_position = fixture.test_npc->pos_abs();
        const npc *source_npc = fixture.test_npc;
        const character_id npc_id = fixture.npc_id;
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        const sol::protected_function_result rejected = move(
                    fixture.npc_handle, token, strict_options );
        REQUIRE( rejected.valid() );
        const sol::table rejected_envelope = rejected.get<sol::table>();
        REQUIRE_FALSE( rejected_envelope["ok"].get<bool>() );
        CHECK( rejected_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "unsupported_state" );
        CHECK( source_npc->pos_abs() == source_position );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
        CHECK( g->find_npc( npc_id ) == source_npc );
    }

    SECTION( "companion mission role" ) {
        platform_npc_relocation_fixture fixture( 723, 22 );
        REQUIRE( fixture.test_npc );
        fixture.test_npc->companion_mission_role_id =
            std::string( "test_companion_mission_role" );
        REQUIRE_FALSE( fixture.test_npc->companion_mission_role_id.empty() );

        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const tripoint_abs_ms source_position = fixture.test_npc->pos_abs();
        const npc *source_npc = fixture.test_npc;
        const character_id npc_id = fixture.npc_id;
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        const sol::protected_function_result rejected = move(
                    fixture.npc_handle, token, strict_options );
        REQUIRE( rejected.valid() );
        const sol::table rejected_envelope = rejected.get<sol::table>();
        REQUIRE_FALSE( rejected_envelope["ok"].get<bool>() );
        CHECK( rejected_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "unsupported_state" );
        CHECK( source_npc->pos_abs() == source_position );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
        CHECK( g->find_npc( npc_id ) == source_npc );
    }

    SECTION( "assigned camp" ) {
        platform_npc_relocation_fixture fixture( 724, 23 );
        REQUIRE( fixture.test_npc );
        fixture.test_npc->assigned_camp = tripoint_abs_omt{ 1, 2, 0 };
        REQUIRE( fixture.test_npc->assigned_camp.has_value() );

        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const tripoint_abs_ms source_position = fixture.test_npc->pos_abs();
        const npc *source_npc = fixture.test_npc;
        const character_id npc_id = fixture.npc_id;
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        const sol::protected_function_result rejected = move(
                    fixture.npc_handle, token, strict_options );
        REQUIRE( rejected.valid() );
        const sol::table rejected_envelope = rejected.get<sol::table>();
        REQUIRE_FALSE( rejected_envelope["ok"].get<bool>() );
        CHECK( rejected_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "unsupported_state" );
        CHECK( source_npc->pos_abs() == source_position );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
        CHECK( g->find_npc( npc_id ) == source_npc );
    }

    SECTION( "marked for death" ) {
        platform_npc_relocation_fixture fixture( 725, 24 );
        REQUIRE( fixture.test_npc );
        fixture.test_npc->marked_for_death = true;
        REQUIRE( fixture.test_npc->marked_for_death );

        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const tripoint_abs_ms source_position = fixture.test_npc->pos_abs();
        const npc *source_npc = fixture.test_npc;
        const character_id npc_id = fixture.npc_id;
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        const sol::protected_function_result rejected = move(
                    fixture.npc_handle, token, strict_options );
        REQUIRE( rejected.valid() );
        const sol::table rejected_envelope = rejected.get<sol::table>();
        REQUIRE_FALSE( rejected_envelope["ok"].get<bool>() );
        CHECK( rejected_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "unsupported_state" );
        CHECK( source_npc->pos_abs() == source_position );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
        CHECK( g->find_npc( npc_id ) == source_npc );
    }
}

TEST_CASE( "lua_platform_relocation_rejects_blocked_occupied_z_and_unloaded",
           "[lua][platform][relocation][monster]" )
{
    platform_monster_relocation_fixture fixture( 710, 9 );
    REQUIRE( fixture.test_monster );
    map &here = fixture.get_map();
    REQUIRE( ter_t_floor.is_valid() );
    REQUIRE( ter_t_wall.is_valid() );
    here.ter_set( fixture.target_local, ter_t_floor.id() );
    REQUIRE( here.ter( fixture.target_local ) == ter_t_floor.id() );

    const sol::protected_function tile = fixture.map_api()["tile"];
    const sol::protected_function_result token_result = tile(
                fixture.position( fixture.target_local ) );
    REQUIRE( token_result.valid() );
    REQUIRE( token_result.get<sol::table>()["ok"].get<bool>() );
    const cata::lua_platform::map_tile_token token =
        token_result.get<sol::table>()["value"]
        .get<cata::lua_platform::map_tile_token>();
    const sol::protected_function move = fixture.relocation_api()["move"];
    const sol::table strict_options = fixture.lua.create_table_with(
                                          "strict", true );
    const std::uint64_t epoch_before =
        cata::lua_platform::map_mutation_epoch();

    here.ter_set( fixture.target_local, ter_t_wall.id() );
    REQUIRE( here.ter( fixture.target_local ) == ter_t_wall.id() );
    const sol::protected_function_result blocked = move(
                fixture.monster_handle, token, strict_options );
    REQUIRE( blocked.valid() );
    const sol::table blocked_envelope = blocked.get<sol::table>();
    REQUIRE_FALSE( blocked_envelope["ok"].get<bool>() );
    CHECK( blocked_envelope["error"].get<sol::table>()
           ["code"].get<std::string>() == "blocked" );

    here.ter_set( fixture.target_local, ter_t_floor.id() );
    REQUIRE( here.ter( fixture.target_local ) == ter_t_floor.id() );
    const shared_ptr_fast<monster> occupant = fixture.add_monster(
                fixture.target_local );
    REQUIRE( occupant );
    const sol::protected_function_result occupied = move(
                fixture.monster_handle, token, strict_options );
    REQUIRE( occupied.valid() );
    const sol::table occupied_envelope = occupied.get<sol::table>();
    REQUIRE_FALSE( occupied_envelope["ok"].get<bool>() );
    CHECK( occupied_envelope["error"].get<sol::table>()
           ["code"].get<std::string>() == "occupied" );
    get_creature_tracker().remove( *occupant );

    const int current_z = here.get_abs_sub().z();
    const int other_z = current_z == OVERMAP_HEIGHT ?
                        current_z - 1 : current_z + 1;
    const tripoint_abs_ms z_position{
        fixture.target_abs.x(), fixture.target_abs.y(), other_z
    };
    const sol::protected_function_result z_token_result = tile(
                fixture.position( z_position ) );
    REQUIRE( z_token_result.valid() );
    const sol::table z_token_envelope = z_token_result.get<sol::table>();
    REQUIRE( z_token_envelope["ok"].is<bool>() );
    if( z_token_envelope["ok"].get<bool>() ) {
        const cata::lua_platform::map_tile_token z_token =
            z_token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        const sol::protected_function_result z_result = move(
                    fixture.monster_handle, z_token, strict_options );
        REQUIRE( z_result.valid() );
        const sol::table z_envelope = z_result.get<sol::table>();
        REQUIRE_FALSE( z_envelope["ok"].get<bool>() );
        CHECK( z_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "z_mismatch" );
    } else {
        const std::string z_code = z_token_envelope["error"]
                                   .get<sol::table>()["code"].get<std::string>();
        CHECK( ( z_code == "z_unloaded" || z_code == "unloaded" ||
                 z_code == "out_of_world" ) );
    }

    const int map_width = here.getmapsize() * SEEX;
    const tripoint_abs_ms unloaded_position = fixture.source_abs +
            tripoint_rel_ms( map_width, 0, 0 );
    const sol::protected_function_result unloaded = tile(
                fixture.position( unloaded_position ) );
    REQUIRE( unloaded.valid() );
    const sol::table unloaded_envelope = unloaded.get<sol::table>();
    REQUIRE_FALSE( unloaded_envelope["ok"].get<bool>() );
    const std::string unloaded_code = unloaded_envelope["error"]
                                      .get<sol::table>()["code"].get<std::string>();
    CHECK( ( unloaded_code == "unloaded" || unloaded_code == "out_of_world" ) );

    CHECK( fixture.test_monster->pos_abs() == fixture.source_abs );
    CHECK( get_creature_tracker().find( fixture.source_abs ).get() ==
           fixture.test_monster.get() );
    CHECK_FALSE( get_creature_tracker().find( fixture.target_abs ) );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );

    const std::uint64_t epoch_before_vehicle =
        cata::lua_platform::map_mutation_epoch();
    vehicle *vehicle_occupant = here.add_vehicle(
                                    vehicle_prototype_test_shopping_cart,
                                    fixture.target_local, 0_degrees, 0,
                                    veh_spawn_status::UNDAMAGED );
    REQUIRE( vehicle_occupant );
    const sol::protected_function_result vehicle_occupied = move(
                fixture.monster_handle, token, strict_options );
    REQUIRE( vehicle_occupied.valid() );
    const sol::table vehicle_occupied_envelope =
        vehicle_occupied.get<sol::table>();
    REQUIRE_FALSE( vehicle_occupied_envelope["ok"].get<bool>() );
    CHECK( vehicle_occupied_envelope["error"].get<sol::table>()
           ["code"].get<std::string>() == "vehicle_occupied" );
    CHECK( fixture.test_monster->pos_abs() == fixture.source_abs );
    CHECK( get_creature_tracker().find( fixture.source_abs ).get() ==
           fixture.test_monster.get() );
    CHECK_FALSE( get_creature_tracker().find( fixture.target_abs ) );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before_vehicle );

    const tripoint_abs_ms stale_position = fixture.test_monster->pos_abs();
    const shared_ptr_fast<monster> stale_source_tracker =
        get_creature_tracker().find( fixture.source_abs );
    const shared_ptr_fast<monster> stale_target_tracker =
        get_creature_tracker().find( fixture.target_abs );
    const std::uint64_t epoch_before_stale_token =
        cata::lua_platform::map_mutation_epoch();
    cata::lua_platform::reset_map_tile_tokens();
    const sol::protected_function_result stale_token_result = move(
                fixture.monster_handle, token, strict_options );
    REQUIRE( stale_token_result.valid() );
    const sol::table stale_token_envelope =
        stale_token_result.get<sol::table>();
    REQUIRE_FALSE( stale_token_envelope["ok"].get<bool>() );
    CHECK( stale_token_envelope["error"].get<sol::table>()
           ["code"].get<std::string>() == "stale_owner" );
    CHECK( fixture.test_monster->pos_abs() == stale_position );
    CHECK( get_creature_tracker().find( fixture.source_abs ).get() ==
           stale_source_tracker.get() );
    CHECK( get_creature_tracker().find( fixture.target_abs ).get() ==
           stale_target_tracker.get() );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before_stale_token );
}

TEST_CASE( "lua_platform_relocation_rolls_back_and_updates_tracker_atomically",
           "[lua][platform][relocation][monster][rollback]" )
{
    platform_monster_relocation_fixture fixture( 711, 10 );
    REQUIRE( fixture.test_monster );
    map &here = fixture.get_map();
    REQUIRE( ter_t_floor.is_valid() );
    REQUIRE( ter_t_wall.is_valid() );
    here.ter_set( fixture.target_local, ter_t_floor.id() );
    REQUIRE( here.ter( fixture.target_local ) == ter_t_floor.id() );

    const sol::protected_function tile = fixture.map_api()["tile"];
    const sol::protected_function_result token_result = tile(
                fixture.position( fixture.target_local ) );
    REQUIRE( token_result.valid() );
    REQUIRE( token_result.get<sol::table>()["ok"].get<bool>() );
    const cata::lua_platform::map_tile_token token =
        token_result.get<sol::table>()["value"]
        .get<cata::lua_platform::map_tile_token>();
    const sol::protected_function move = fixture.relocation_api()["move"];
    const sol::table strict_options = fixture.lua.create_table_with(
                                          "strict", true );
    const std::uint64_t epoch_before =
        cata::lua_platform::map_mutation_epoch();
    const std::size_t identity_generation =
        fixture.monster_handle.identity_generation();
    const std::int64_t monster_uid = fixture.test_monster->uid().get_value();
    REQUIRE( monster_uid > 0 );
    CHECK( fixture.monster_handle.locator().stable_id == monster_uid );

    get_creature_tracker().remove( *fixture.test_monster );
    const sol::protected_function_result stale_tracker = move(
                fixture.monster_handle, token, strict_options );
    REQUIRE( stale_tracker.valid() );
    const sol::table stale_tracker_envelope = stale_tracker.get<sol::table>();
    REQUIRE_FALSE( stale_tracker_envelope["ok"].get<bool>() );
    CHECK( stale_tracker_envelope["error"].get<sol::table>()
           ["code"].get<std::string>() == "stale_tracker" );
    CHECK( fixture.test_monster->pos_abs() == fixture.source_abs );
    CHECK_FALSE( get_creature_tracker().find( fixture.source_abs ) );
    CHECK_FALSE( get_creature_tracker().find( fixture.target_abs ) );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
    REQUIRE( get_creature_tracker().add( fixture.test_monster ) );
    CHECK( fixture.test_monster->uid().get_value() == monster_uid );
    CHECK( fixture.monster_handle.locator().stable_id == monster_uid );
    CHECK( get_creature_tracker().find_by_uid( monster_uid ).get() ==
           fixture.test_monster.get() );

    here.ter_set( fixture.target_local, ter_t_wall.id() );
    REQUIRE( here.ter( fixture.target_local ) == ter_t_wall.id() );
    const sol::protected_function_result blocked = move(
                fixture.monster_handle, token, strict_options );
    REQUIRE( blocked.valid() );
    REQUIRE_FALSE( blocked.get<sol::table>()["ok"].get<bool>() );
    CHECK( blocked.get<sol::table>()["error"].get<sol::table>()
           ["code"].get<std::string>() == "blocked" );
    CHECK( fixture.test_monster->pos_abs() == fixture.source_abs );
    CHECK( get_creature_tracker().find( fixture.source_abs ).get() ==
           fixture.test_monster.get() );
    CHECK_FALSE( get_creature_tracker().find( fixture.target_abs ) );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );

    here.ter_set( fixture.target_local, ter_t_floor.id() );
    REQUIRE( here.ter( fixture.target_local ) == ter_t_floor.id() );
    const sol::protected_function_result committed = move(
                fixture.monster_handle, token, strict_options );
    REQUIRE( committed.valid() );
    REQUIRE( committed.get<sol::table>()["ok"].get<bool>() );
    CHECK( fixture.test_monster->pos_abs() == fixture.target_abs );
    CHECK( get_creature_tracker().find( fixture.target_abs ).get() ==
           fixture.test_monster.get() );
    CHECK_FALSE( get_creature_tracker().find( fixture.source_abs ) );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before + 1 );
    CHECK( fixture.monster_handle.identity_generation() == identity_generation );
}

TEST_CASE( "lua_platform_relocation_moves_avatar_with_explicit_token",
           "[lua][platform][relocation][avatar]" )
{
    platform_avatar_relocation_fixture fixture( 712, 11 );
    const sol::protected_function tile = fixture.map_api()["tile"];
    const sol::protected_function_result token_result = tile(
                fixture.position( fixture.target_local ) );
    REQUIRE( token_result.valid() );
    const sol::table token_envelope = token_result.get<sol::table>();
    REQUIRE( token_envelope["ok"].get<bool>() );
    const cata::lua_platform::map_tile_token token =
        token_envelope["value"].get<cata::lua_platform::map_tile_token>();
    REQUIRE( token.owner_is_current() );

    const sol::protected_function move = fixture.relocation_api()["move"];
    const sol::table strict_options = fixture.lua.create_table_with(
                                          "strict", true );
    const std::uint64_t epoch_before =
        cata::lua_platform::map_mutation_epoch();
    const std::size_t identity_generation =
        fixture.avatar_handle.identity_generation();
    const sol::protected_function_result moved = move(
                fixture.avatar_handle, token, strict_options );
    REQUIRE( moved.valid() );
    const sol::table moved_envelope = moved.get<sol::table>();
    REQUIRE( moved_envelope["ok"].get<bool>() );
    const sol::table moved_value = moved_envelope["value"].get<sol::table>();
    CHECK( moved_value["scope"].get<std::string>() == "avatar" );
    CHECK( moved_value["changed"].get<bool>() );
    CHECK( get_avatar().pos_abs() == fixture.target_abs );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before + 1 );
    CHECK( fixture.avatar_handle.identity_generation() == identity_generation );
    CHECK( token.owner_is_current() );

    const std::uint64_t epoch_after_commit =
        cata::lua_platform::map_mutation_epoch();
    const sol::protected_function_result repeated = move(
                fixture.avatar_handle, token, strict_options );
    REQUIRE( repeated.valid() );
    const sol::table repeated_envelope = repeated.get<sol::table>();
    REQUIRE( repeated_envelope["ok"].get<bool>() );
    const sol::table repeated_value = repeated_envelope["value"].get<sol::table>();
    CHECK_FALSE( repeated_value["changed"].get<bool>() );
    CHECK( repeated_value["scope"].get<std::string>() == "avatar" );
    CHECK( get_avatar().pos_abs() == fixture.target_abs );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_after_commit );
    CHECK( token.owner_is_current() );
}

TEST_CASE( "lua_platform_avatar_teleport_matches_native_success_path",
           "[lua][platform][relocation][teleport][avatar]" )
{
    platform_avatar_relocation_fixture fixture( 739, 38 );
    map &here = fixture.get_map();
    REQUIRE( ter_t_floor.is_valid() );
    here.ter_set( fixture.local, ter_t_floor.id() );
    REQUIRE( here.ter( fixture.local ) == ter_t_floor.id() );
    here.ter_set( fixture.target_local, ter_t_floor.id() );
    REQUIRE( here.ter( fixture.target_local ) == ter_t_floor.id() );

    const bool native_accepted = teleport::teleport_to_point(
                                     get_avatar(), here.get_bub( fixture.target_abs ),
                                     true, false, false, false, false );
    REQUIRE( native_accepted );
    const tripoint_abs_ms native_position = get_avatar().pos_abs();
    REQUIRE( native_position == fixture.target_abs );

    get_avatar().setpos( here, fixture.local );
    const std::uint64_t epoch_before =
        cata::lua_platform::map_mutation_epoch();
    const cata::lua_platform::script_tripoint_coord target =
        cata::lua_platform::script_tripoint_coord::from_native(
            coords::origin::abs, coords::scale::map_square,
            fixture.target_abs.raw() );
    const sol::protected_function teleport_avatar =
        fixture.relocation_api()["teleport_avatar"];
    const sol::protected_function_result teleported = teleport_avatar(
                fixture.avatar_handle, target );
    REQUIRE( teleported.valid() );
    const sol::table envelope = teleported.get<sol::table>();
    REQUIRE( envelope["ok"].get<bool>() );
    const sol::table value = envelope["value"].get<sol::table>();
    CHECK( value["accepted"].get<bool>() == native_accepted );
    CHECK( value["changed"].get<bool>() );
    CHECK( value["scope"].get<std::string>() == "avatar" );
    CHECK( get_avatar().pos_abs() == native_position );
    CHECK( value["position"].get<cata::lua_platform::script_tripoint_coord>()
           .to_native() == native_position.raw() );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before + 1 );
}

TEST_CASE( "lua_platform_avatar_teleport_force_fallback_matches_native",
           "[lua][platform][relocation][teleport][avatar][force]" )
{
    platform_avatar_relocation_fixture fixture( 741, 40 );
    map &here = fixture.get_map();
    REQUIRE( ter_t_floor.is_valid() );
    REQUIRE( ter_t_wall.is_valid() );
    here.ter_set( fixture.local, ter_t_floor.id() );
    REQUIRE( here.ter( fixture.local ) == ter_t_floor.id() );
    here.ter_set( fixture.target_local, ter_t_wall.id() );
    REQUIRE( here.ter( fixture.target_local ) == ter_t_wall.id() );

    const bool native_accepted = teleport::teleport_to_point(
                                     get_avatar(), here.get_bub( fixture.target_abs ),
                                     true, false, false, true, false );
    REQUIRE( native_accepted );
    const tripoint_abs_ms native_position = get_avatar().pos_abs();
    get_avatar().setpos( here, fixture.local );

    const cata::lua_platform::script_tripoint_coord target =
        cata::lua_platform::script_tripoint_coord::from_native(
            coords::origin::abs, coords::scale::map_square,
            fixture.target_abs.raw() );
    const sol::protected_function teleport_avatar =
        fixture.relocation_api()["teleport_avatar"];
    const sol::table options = fixture.lua.create_table_with( "force", true );
    const sol::protected_function_result teleported = teleport_avatar(
                fixture.avatar_handle, target, options );
    REQUIRE( teleported.valid() );
    const sol::table envelope = teleported.get<sol::table>();
    REQUIRE( envelope["ok"].get<bool>() );
    const sol::table value = envelope["value"].get<sol::table>();
    CHECK( value["accepted"].get<bool>() == native_accepted );
    CHECK( get_avatar().pos_abs() == native_position );
    CHECK( value["position"].get<cata::lua_platform::script_tripoint_coord>()
           .to_native() == native_position.raw() );
}

TEST_CASE( "lua_platform_avatar_teleport_force_safe_collision_matches_native",
           "[lua][platform][relocation][teleport][avatar][force_safe]" )
{
    platform_avatar_relocation_fixture fixture( 742, 41 );
    map &here = fixture.get_map();
    // force_safe searches neighboring tiles; keep the entire search in the loaded map.
    fixture.local = tripoint_bub_ms( 60, 60, 0 );
    fixture.target_local = fixture.local + tripoint::east;
    fixture.source_abs = here.get_abs( fixture.local );
    fixture.target_abs = here.get_abs( fixture.target_local );
    get_avatar().setpos( here, fixture.local );
    REQUIRE( ter_t_floor.is_valid() );
    here.ter_set( fixture.local, ter_t_floor.id() );
    REQUIRE( here.ter( fixture.local ) == ter_t_floor.id() );
    here.ter_set( fixture.target_local, ter_t_floor.id() );
    REQUIRE( here.ter( fixture.target_local ) == ter_t_floor.id() );
    here.ter_set( fixture.target_local + tripoint::north, ter_t_floor.id() );
    REQUIRE( here.ter( fixture.target_local + tripoint::north ) == ter_t_floor.id() );
    here.ter_set( fixture.target_local + tripoint::south, ter_t_floor.id() );
    REQUIRE( here.ter( fixture.target_local + tripoint::south ) == ter_t_floor.id() );
    here.ter_set( fixture.target_local + tripoint::east, ter_t_floor.id() );
    REQUIRE( here.ter( fixture.target_local + tripoint::east ) == ter_t_floor.id() );
    REQUIRE( fixture.add_monster( fixture.target_local ) );

    const bool native_accepted = teleport::teleport_to_point(
                                     get_avatar(), here.get_bub( fixture.target_abs ),
                                     true, false, false, false, true );
    REQUIRE( native_accepted );
    const tripoint_abs_ms native_position = get_avatar().pos_abs();
    REQUIRE( native_position != fixture.target_abs );
    get_avatar().setpos( here, fixture.local );

    const cata::lua_platform::script_tripoint_coord target =
        cata::lua_platform::script_tripoint_coord::from_native(
            coords::origin::abs, coords::scale::map_square,
            fixture.target_abs.raw() );
    const sol::protected_function teleport_avatar =
        fixture.relocation_api()["teleport_avatar"];
    const sol::table options = fixture.lua.create_table_with( "force_safe", true );
    const sol::protected_function_result teleported = teleport_avatar(
                fixture.avatar_handle, target, options );
    REQUIRE( teleported.valid() );
    const sol::table envelope = teleported.get<sol::table>();
    REQUIRE( envelope["ok"].get<bool>() );
    const sol::table value = envelope["value"].get<sol::table>();
    CHECK( value["accepted"].get<bool>() == native_accepted );
    CHECK( get_avatar().pos_abs() == native_position );
    CHECK( value["position"].get<cata::lua_platform::script_tripoint_coord>()
           .to_native() == native_position.raw() );
}

TEST_CASE( "lua_platform_avatar_teleport_matches_native_same_position_rejection",
           "[lua][platform][relocation][teleport][avatar]" )
{
    platform_avatar_relocation_fixture fixture( 740, 39 );
    const tripoint_abs_ms before = get_avatar().pos_abs();
    const bool native_accepted = teleport::teleport_to_point(
                                     get_avatar(), fixture.get_map().get_bub( before ),
                                     true, false, false, false, false );
    CHECK_FALSE( native_accepted );

    const std::uint64_t epoch_before =
        cata::lua_platform::map_mutation_epoch();
    const cata::lua_platform::script_tripoint_coord target =
        cata::lua_platform::script_tripoint_coord::from_native(
            coords::origin::abs, coords::scale::map_square, before.raw() );
    const sol::protected_function teleport_avatar =
        fixture.relocation_api()["teleport_avatar"];
    const sol::protected_function_result unchanged = teleport_avatar(
                fixture.avatar_handle, target );
    REQUIRE( unchanged.valid() );
    const sol::table envelope = unchanged.get<sol::table>();
    REQUIRE( envelope["ok"].get<bool>() );
    const sol::table value = envelope["value"].get<sol::table>();
    CHECK_FALSE( value["accepted"].get<bool>() );
    CHECK_FALSE( value["changed"].get<bool>() );
    CHECK( get_avatar().pos_abs() == before );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );

    const cata::lua_platform::script_tripoint_coord local_target =
        cata::lua_platform::script_tripoint_coord::from_native(
            coords::origin::reality_bubble, coords::scale::map_square, tripoint::zero );
    CHECK_FALSE( teleport_avatar( fixture.avatar_handle, local_target ).valid() );
}

TEST_CASE( "lua_platform_relocation_avatar_never_loads_map_or_uses_fallback",
           "[lua][platform][relocation][avatar][contract]" )
{
    platform_avatar_relocation_fixture fixture( 713, 12 );
    map &here = fixture.get_map();
    const tripoint_abs_sm map_origin_before = here.get_abs_sub();
    const sol::protected_function tile = fixture.map_api()["tile"];
    const sol::protected_function move = fixture.relocation_api()["move"];
    const sol::table strict_options = fixture.lua.create_table_with(
                                          "strict", true );
    const sol::table relocation = fixture.relocation_api();
    CHECK_FALSE( relocation["current"].valid() );
    CHECK_FALSE( relocation["nearest"].valid() );
    CHECK_FALSE( relocation["raw"].valid() );
    CHECK_FALSE( relocation["raw_coordinate"].valid() );
    CHECK_FALSE( relocation["x"].valid() );
    CHECK_FALSE( relocation["y"].valid() );
    CHECK_FALSE( relocation["z"].valid() );

    const sol::protected_function_result token_result = tile(
                fixture.position( fixture.target_local ) );
    REQUIRE( token_result.valid() );
    const sol::table token_envelope = token_result.get<sol::table>();
    REQUIRE( token_envelope["ok"].get<bool>() );
    const cata::lua_platform::map_tile_token token =
        token_envelope["value"].get<cata::lua_platform::map_tile_token>();
    REQUIRE( token.owner_is_current() );

    const tripoint_abs_ms position_before = get_avatar().pos_abs();
    const std::uint64_t epoch_before =
        cata::lua_platform::map_mutation_epoch();
    const shared_ptr_fast<monster> occupant = fixture.add_monster(
                fixture.target_local );
    REQUIRE( occupant );
    const sol::protected_function_result occupied = move(
                fixture.avatar_handle, token, strict_options );
    REQUIRE( occupied.valid() );
    const sol::table occupied_envelope = occupied.get<sol::table>();
    REQUIRE_FALSE( occupied_envelope["ok"].get<bool>() );
    CHECK( occupied_envelope["error"].get<sol::table>()
           ["code"].get<std::string>() == "occupied" );
    CHECK( get_avatar().pos_abs() == position_before );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
    CHECK( here.get_abs_sub() == map_origin_before );
    get_creature_tracker().remove( *occupant );

    const sol::protected_function_result stale_token_result = tile(
                fixture.position( fixture.target_local ) );
    REQUIRE( stale_token_result.valid() );
    const sol::table stale_token_envelope = stale_token_result.get<sol::table>();
    REQUIRE( stale_token_envelope["ok"].get<bool>() );
    const cata::lua_platform::map_tile_token stale_token =
        stale_token_envelope["value"].get<cata::lua_platform::map_tile_token>();
    REQUIRE( stale_token.owner_is_current() );

    const tripoint_abs_ms stale_position = get_avatar().pos_abs();
    const std::uint64_t epoch_before_stale_token =
        cata::lua_platform::map_mutation_epoch();
    const tripoint_abs_sm map_origin_before_stale_token = here.get_abs_sub();
    cata::lua_platform::reset_map_tile_tokens();
    const sol::protected_function_result stale = move(
                fixture.avatar_handle, stale_token, strict_options );
    REQUIRE( stale.valid() );
    const sol::table stale_envelope = stale.get<sol::table>();
    REQUIRE_FALSE( stale_envelope["ok"].get<bool>() );
    CHECK( stale_envelope["error"].get<sol::table>()
           ["code"].get<std::string>() == "stale_owner" );
    CHECK( get_avatar().pos_abs() == stale_position );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before_stale_token );
    CHECK( here.get_abs_sub() == map_origin_before );
    CHECK( here.get_abs_sub() == map_origin_before_stale_token );
}

TEST_CASE( "lua_platform_relocation_rejects_coupled_avatar_states",
           "[lua][platform][relocation][avatar][state]" )
{
    const auto check_rejected = []( platform_avatar_relocation_fixture & fixture ) {
        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const tripoint_abs_ms position_before = get_avatar().pos_abs();
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        const sol::protected_function_result rejected = move(
                    fixture.avatar_handle, token, strict_options );
        REQUIRE( rejected.valid() );
        const sol::table rejected_envelope = rejected.get<sol::table>();
        REQUIRE_FALSE( rejected_envelope["ok"].get<bool>() );
        CHECK( rejected_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "unsupported_state" );
        CHECK( get_avatar().pos_abs() == position_before );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
    };

    SECTION( "in_vehicle" ) {
        platform_avatar_relocation_fixture fixture( 714, 13 );
        get_avatar().body_state().in_vehicle = true;
        check_rejected( fixture );
    }

    SECTION( "grab" ) {
        platform_avatar_relocation_fixture fixture( 715, 14 );
        get_avatar().grab( object_type::VEHICLE, tripoint_rel_ms::east );
        check_rejected( fixture );
    }

    SECTION( "hauling" ) {
        platform_avatar_relocation_fixture fixture( 716, 15 );
        get_avatar().inventory_state().hauling = true;
        check_rejected( fixture );
    }
}

TEST_CASE( "lua_platform_relocation_rejects_vehicle_coupled_states_without_mutation",
           "[lua][platform][relocation][vehicle][state]" )
{
    const auto check_rejected = []( platform_vehicle_relocation_fixture & fixture ) {
        REQUIRE( fixture.test_vehicle );
        const std::size_t vehicle_identity_generation =
            fixture.vehicle_handle.identity_generation();
        const tripoint_abs_ms source_anchor = fixture.test_vehicle->pos_abs();

        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        const sol::protected_function_result rejected = move(
                    fixture.vehicle_handle, token, strict_options );
        REQUIRE( rejected.valid() );
        const sol::table rejected_envelope = rejected.get<sol::table>();
        REQUIRE_FALSE( rejected_envelope["ok"].get<bool>() );
        CHECK( rejected_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "unsupported_state" );
        CHECK( fixture.test_vehicle->pos_abs() == source_anchor );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
        CHECK( fixture.vehicle_handle.identity_generation() ==
               vehicle_identity_generation );

        const cata::lua_platform::native_handle_result<vehicle> resolved_vehicle =
            fixture.vehicle_handle.resolve_vehicle(
                fixture.runtime, fixture.active_world_generation );
        REQUIRE( static_cast<bool>( resolved_vehicle ) );
        CHECK( resolved_vehicle.value == fixture.test_vehicle );
    };

    SECTION( "active remote" ) {
        platform_vehicle_relocation_fixture fixture( 730, 29 );
        REQUIRE( fixture.test_vehicle );
        map &here = fixture.get_map();
        get_avatar().setpos( here, fixture.source_local + tripoint_rel_ms::west, false );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(fixture.test_vehicle),  here, point_rel_ms::zero,
                 vpart_id( "drive_by_wire_controls" ) ) >= 0 );
        const int battery = ccb::domains::vehicles::topology::install_part( *(fixture.test_vehicle),  here, point_rel_ms::zero,
                            vpart_id( "battery_car" ) );
        REQUIRE( battery >= 0 );
        fixture.test_vehicle->part( battery ).ammo_set( itype_id( "battery" ), 100 );
        fixture.test_vehicle->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  fixture.test_vehicle );
        item_location remote_control = get_avatar().i_add(
                                           item( itype_remotevehcontrol,
                                                   calendar::turn_zero ) );
        REQUIRE( remote_control != item_location::nowhere );
        remote_control->active = true;
        REQUIRE( ccb::domains::character::has_active_item( get_avatar(), 
                     itype_remotevehcontrol ) );
        g->setremoteveh( fixture.test_vehicle );
        REQUIRE( g->remoteveh() == fixture.test_vehicle );
        check_rejected( fixture );
    }

    SECTION( "avatar vehicle grab" ) {
        platform_vehicle_relocation_fixture fixture( 731, 30 );
        REQUIRE( fixture.test_vehicle );
        clear_avatar();
        avatar &player = get_avatar();
        const tripoint_bub_ms avatar_local =
            fixture.source_local + tripoint_rel_ms( -1, 0, 0 );
        player.setpos( fixture.get_map(), avatar_local );
        const tripoint_rel_ms grab_point = fixture.source_local - avatar_local;
        player.grab( object_type::VEHICLE, grab_point );
        REQUIRE( player.get_grab_type() == object_type::VEHICLE );
        REQUIRE( player.body_state().grab_point == grab_point );
        const optional_vpart_position grabbed_vehicle = fixture.get_map().veh_at(
                    player.pos_bub() + player.body_state().grab_point );
        REQUIRE( grabbed_vehicle );
        REQUIRE( &grabbed_vehicle->vehicle() == fixture.test_vehicle );
        check_rejected( fixture );
    }

    SECTION( "boarded rider" ) {
        platform_vehicle_relocation_fixture fixture( 732, 31 );
        REQUIRE( fixture.test_vehicle );
        clear_avatar();
        avatar &player = get_avatar();
        map &here = fixture.get_map();
        player.setpos( here, fixture.source_local, false );
        const int cargo_part = fixture.test_vehicle->part_with_feature(
                                   point_rel_ms::zero,
                                   vpart_bitflags::VPFLAG_CARGO, true );
        REQUIRE( cargo_part >= 0 );
        ccb::domains::vehicles::topology::remove_part( *(fixture.test_vehicle), 
            fixture.test_vehicle->part( cargo_part ) );
        REQUIRE( fixture.test_vehicle->part( cargo_part ).removed );
        ccb::domains::vehicles::topology::part_removal_cleanup( *(fixture.test_vehicle),  here );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(fixture.test_vehicle), 
                     here, point_rel_ms::zero, vpart_seat ) >= 0 );
        ccb::domains::maps::add_vehicle_to_cache( here,  fixture.test_vehicle );
        ccb::domains::maps::board_vehicle( here,  fixture.source_local, &player );
        REQUIRE( player.body_state().in_vehicle );
        const std::vector<int> boarded_parts =
            fixture.test_vehicle->boarded_parts();
        REQUIRE( boarded_parts.size() == 1 );
        const int boarded_part = boarded_parts.front();
        REQUIRE( fixture.test_vehicle->get_passenger( boarded_part ) == &player );

        const sol::protected_function tile = fixture.map_api()["tile"];
        const sol::protected_function_result token_result = tile(
                    fixture.position( fixture.target_local ) );
        REQUIRE( token_result.valid() );
        const sol::table token_envelope = token_result.get<sol::table>();
        REQUIRE( token_envelope["ok"].get<bool>() );
        const cata::lua_platform::map_tile_token token =
            token_envelope["value"].get<cata::lua_platform::map_tile_token>();
        REQUIRE( token.owner_is_current() );

        const tripoint_abs_ms source_anchor = fixture.test_vehicle->pos_abs();
        const std::uint64_t epoch_before =
            cata::lua_platform::map_mutation_epoch();
        const std::size_t vehicle_identity_generation =
            fixture.vehicle_handle.identity_generation();
        const sol::protected_function move = fixture.relocation_api()["move"];
        const sol::table strict_options = fixture.lua.create_table_with(
                                              "strict", true );
        const sol::protected_function_result rejected = move(
                    fixture.vehicle_handle, token, strict_options );
        REQUIRE( rejected.valid() );
        const sol::table rejected_envelope = rejected.get<sol::table>();
        REQUIRE_FALSE( rejected_envelope["ok"].get<bool>() );
        CHECK( rejected_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "unsupported_state" );
        CHECK( fixture.test_vehicle->pos_abs() == source_anchor );
        CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
        CHECK( fixture.vehicle_handle.identity_generation() ==
               vehicle_identity_generation );

        ccb::domains::maps::unboard_vehicle( here, 
            vpart_reference( *fixture.test_vehicle, boarded_part ), &player );
    }
}

TEST_CASE( "lua_platform_dimension_travel_rejects_inputs_without_mutating_state",
           "[lua][platform][relocation][dimension]" )
{
    platform_overmap_travel_fixture fixture( 804, 34 );
    const sol::protected_function travel =
        fixture.relocation_api()["travel_to_dimension"];
    REQUIRE( travel.valid() );

    const dimension_id dimension_before = g->get_dimension_prefix();
    const tripoint_abs_ms avatar_position_before = get_avatar().pos_abs();
    const tripoint_abs_sm map_abs_sub_before = get_map().get_abs_sub();

    const sol::protected_function_result invalid_dimension = travel(
                "", fixture.lua.create_table() );
    REQUIRE( invalid_dimension.valid() );
    const sol::table invalid_envelope = invalid_dimension.get<sol::table>();
    REQUIRE_FALSE( invalid_envelope["ok"].get<bool>() );
    CHECK( invalid_envelope["error"]["code"].get<std::string>() == "invalid_dimension" );
    CHECK( g->get_dimension_prefix() == dimension_before );
    CHECK( get_avatar().pos_abs() == avatar_position_before );
    CHECK( get_map().get_abs_sub() == map_abs_sub_before );

    for( const char *filter : {
             "all", "follower", "enemy", "none"
         } ) {
        const sol::table options = fixture.lua.create_table_with(
                                       "npc_travel_radius", 60,
                                       "npc_travel_filter", filter,
                                       "item_travel_radius", 60 );
        const sol::protected_function_result already_there = travel(
                    dimension_before.str(), options );
        REQUIRE( already_there.valid() );
        const sol::table envelope = already_there.get<sol::table>();
        REQUIRE( envelope["ok"].get<bool>() );
        const sol::table value = envelope["value"].get<sol::table>();
        CHECK_FALSE( value["accepted"].get<bool>() );
        CHECK_FALSE( value["changed"].get<bool>() );
        CHECK( value["reason"].get<std::string>() == "already_there" );
        CHECK( value["before"].get<std::string>() == dimension_before.str() );
        CHECK( value["after"].get<std::string>() == dimension_before.str() );
    }

    const sol::table invalid_options = fixture.lua.create_table_with(
                                           "npc_travel_radius", 61 );
    const sol::protected_function_result rejected_options = travel(
                dimension_before.str(), invalid_options );
    CHECK_FALSE( rejected_options.valid() );

    const std::string alternate_dimension = dimension_before.str() == "highlands" ?
                                            "default" : "highlands";
    REQUIRE( dimension_id( alternate_dimension ).is_valid() );
    REQUIRE_FALSE( get_map().veh_at( get_avatar().pos_bub() ) );
    const sol::table take_vehicle = fixture.lua.create_table_with(
                                        "take_vehicle", true );
    const sol::protected_function_result missing_vehicle = travel(
                alternate_dimension, take_vehicle );
    REQUIRE( missing_vehicle.valid() );
    const sol::table vehicle_envelope = missing_vehicle.get<sol::table>();
    REQUIRE_FALSE( vehicle_envelope["ok"].get<bool>() );
    CHECK( vehicle_envelope["error"]["code"].get<std::string>() == "no_vehicle" );
    CHECK( g->get_dimension_prefix() == dimension_before );
    CHECK( get_avatar().pos_abs() == avatar_position_before );
    CHECK( get_map().get_abs_sub() == map_abs_sub_before );
}

#endif // CATA_ENABLE_LUA_PLATFORM
