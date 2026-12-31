#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "legacy_frontends/avatar.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
extern "C" {
#include <lua.h>
}
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_enums.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_structures.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include <limits>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "game.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_id.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "lua_platform_test_map_support.h"

using cata::lua_platform::test::platform_overmap_travel_fixture;
#include "domains/character/effect.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/trap.h"
#include "domains/missions/mission.h"
#include "domains/npc/npc.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/overmapbuffer.h"
#include "player_helpers.h"

TEST_CASE( "lua_platform_overmap_target_search_matches_native_mission_target",
           "[lua][platform][overmap][semantic]" )
{
    platform_overmap_travel_fixture fixture( 826, 56 );
    REQUIRE( fixture.edit_ready );

    constexpr int target_z = 1;
    const oter_id field( "field" );
    const oter_id camp( "faction_base_camp_0" );
    REQUIRE( field.is_valid() );
    REQUIRE( camp.is_valid() );

    struct terrain_preimage {
        tripoint_om_omt local;
        oter_id terrain;
    };
    std::vector<terrain_preimage> preimage;
    preimage.reserve( OVERMAP_DEPTH + OVERMAP_HEIGHT + 1 );
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        const tripoint_om_omt local( fixture.source_local.xy(), z );
        preimage.push_back( { local, fixture.source_overmap->ter( local ) } );
        fixture.source_overmap->ter_set( local, field );
    }
    const on_out_of_scope restore_terrain( [&]() {
        for( const terrain_preimage &tile : preimage ) {
            if( fixture.source_overmap->ter( tile.local ) != tile.terrain ) {
                fixture.source_overmap->ter_set( tile.local, tile.terrain );
            }
        }
    } );
    const tripoint_om_omt target_local( fixture.source_local.xy(), target_z );
    fixture.source_overmap->ter_set( target_local, camp );

    avatar &player = get_avatar();
    dialogue conversation( get_talker_for( player ), get_talker_for( player ) );
    if( g != nullptr ) {
        conversation.bind_world( &g->runtime() );
    }
    mission_target_params native_params;
    native_params.overmap_terrain = "faction_base";
    native_params.overmap_terrain_match_type = ot_match_type::prefix;
    native_params.random = true;
    native_params.search_range = 1.9;
    native_params.min_distance = 0.9;
    native_params.z = dbl_or_var( 1.9 );
    native_params.offset = tripoint_rel_omt( 1, 0, 0 );
    const tripoint_abs_omt native_target =
        mission_util::get_om_terrain_pos( native_params, conversation );

    const sol::protected_function find_target =
        fixture.overmap_api()["find_target"];
    sol::table selector = fixture.lua.create_table();
    selector["terrain"] = "faction_base";
    selector["match"] = cata::lua_platform::script_enum_value::from(
                            "OtMatchType", "prefix" );
    sol::table options = fixture.lua.create_table();
    options["random"] = true;
    options["search_range"] = 1.9;
    options["min_distance"] = 0.9;
    options["z"] = 1.9;
    options["offset"] = cata::lua_platform::script_tripoint_coord::from_native(
                            coords::origin::relative,
                            coords::scale::overmap_terrain,
                            tripoint::east );
    const sol::protected_function_result platform_result = find_target(
                fixture.abs_omt_position( fixture.source_omt ), selector, options );
    REQUIRE( platform_result.valid() );
    const tripoint_abs_omt platform_target(
        platform_result.get<cata::lua_platform::script_tripoint_coord>().to_native() );

    const tripoint_abs_omt expected( fixture.source_omt.xy(), target_z );
    const tripoint_abs_omt expected_with_offset = expected + tripoint::east;
    CHECK( native_target == expected_with_offset );
    CHECK( platform_target == native_target );
    CHECK_FALSE( fixture.write_called );
}

TEST_CASE( "lua_platform_overmap_target_search_retries_with_generation_and_returns_origin",
           "[lua][platform][overmap][semantic]" )
{
    platform_overmap_travel_fixture fixture( 827, 57 );
    REQUIRE( fixture.edit_ready );

    // Use an unloaded neighbor of the existing world instead of a distant
    // region whose mandatory specials recursively generate unrelated maps.
    point_abs_om remote_overmap = project_to<coords::om>( fixture.source_omt.xy() ) + point::east;
    for( int attempt = 0; attempt < 100 && overmap_buffer.has( remote_overmap ); ++attempt ) {
        remote_overmap += point::east;
    }
    REQUIRE_FALSE( overmap_buffer.has( remote_overmap ) );
    const tripoint_abs_omt remote_origin(
        project_to<coords::omt>( remote_overmap ) + point( OMAPX / 2, OMAPY / 2 ), 0 );

    const sol::protected_function find_target =
        fixture.overmap_api()["find_target"];
    sol::table selector = fixture.lua.create_table();
    selector["terrain"] = "__missing_platform_test_terrain__";
    selector["match"] = cata::lua_platform::script_enum_value::from(
                            "OtMatchType", "exact" );
    sol::table options = fixture.lua.create_table();
    options["search_range"] = lua_Integer{ 3 };
    options["min_distance"] = lua_Integer{ 0 };
    options["z"] = lua_Integer{ 0 };
    const sol::protected_function_result platform_result = find_target(
                fixture.abs_omt_position( remote_origin ), selector, options );
    REQUIRE( platform_result.valid() );
    const tripoint_abs_omt platform_target(
        platform_result.get<cata::lua_platform::script_tripoint_coord>().to_native() );
    CHECK( platform_target == remote_origin );
    CHECK( fixture.write_called );
    CHECK( overmap_buffer.has( remote_overmap ) );

    npc native_origin;
    if( g != nullptr ) {
        native_origin.bind_world( &g->runtime() );
    }
    native_origin.normalize();
    ccb::domains::character::setID( native_origin,  character_id( 8271 ), true );
    native_origin.spawn_at_precise( project_to<coords::ms>( remote_origin ) );
    avatar &player = get_avatar();
    dialogue conversation( get_talker_for( player ), get_talker_for( player ) );
    if( g != nullptr ) {
        conversation.bind_world( &g->runtime() );
    }
    mission_target_params native_params;
    native_params.overmap_terrain = "__missing_platform_test_terrain__";
    native_params.overmap_terrain_match_type = ot_match_type::exact;
    native_params.origin_u = false;
    native_params.guy = &native_origin;
    native_params.search_range = 3.0;
    native_params.min_distance = 0.0;
    native_params.z = dbl_or_var( 0.0 );
    tripoint_abs_omt native_target;
    const std::string missing_diagnostic = capture_debugmsg_during( [&]() {
        native_target = mission_util::get_om_terrain_pos( native_params, conversation );
    } );
    CHECK( missing_diagnostic.find( "Unable to find and assign mission target __missing_platform_test_terrain__" )
           != std::string::npos );
    CHECK( native_target == platform_target );
}

TEST_CASE( "lixa_rotation_enabled_and_find_target_creates_inner_cabins_at_surface",
           "[lua][platform][overmap][lixa]" )
{
    const overmap_special_id lixa_id( "physics_lab_LIXA" );
    REQUIRE( lixa_id.is_valid() );
    CHECK( lixa_id.obj().is_rotatable() );
    CHECK( oter_id( "LIXA_surface_1a_north" )->is_rotatable() );
    CHECK( oter_id( "LIXA_device_unfolded_A_north" )->is_rotatable() );
    CHECK( oter_id( "LIXA_device_3_north" )->is_rotatable() );

    const overmap_special_id cabin_id( "inner_cabins_cabin" );
    REQUIRE( cabin_id.is_valid() );
    // Verify finding with create_special = true and z = 0 creates inner_cabins_cabin
    // at z = 0 even when initiated from underground (z = -1).
    platform_overmap_travel_fixture fixture( 840, 80 );
    REQUIRE( fixture.edit_ready );
    const oter_id inner_cabins_ter( "inner_cabins" );
    REQUIRE( inner_cabins_ter.is_valid() );
    struct ter_backup {
        tripoint_om_omt local;
        oter_id terrain;
    };
    std::vector<ter_backup> backups;
    // Paint an ungenerated patch away from the avatar bubble so place_special can run.
    const int base_x = fixture.source_local.x() < OMAPX / 2 ?
                       fixture.source_local.x() + 15 : fixture.source_local.x() - 45;
    const int base_y = fixture.source_local.y() < OMAPY / 2 ?
                       fixture.source_local.y() + 15 : fixture.source_local.y() - 45;
    for( int dx = 0; dx < 30; ++dx ) {
        for( int dy = 0; dy < 30; ++dy ) {
            const tripoint_om_omt loc( base_x + dx, base_y + dy, 0 );
            if( !overmap::inbounds( loc ) || fixture.source_overmap->is_omt_generated( loc ) ) {
                continue;
            }
            backups.push_back( { loc, fixture.source_overmap->ter( loc ) } );
            fixture.source_overmap->ter_set( loc, inner_cabins_ter );
        }
    }
    const on_out_of_scope restore_backups( [&]() {
        for( const ter_backup &b : backups ) {
            fixture.source_overmap->ter_set( b.local, b.terrain );
        }
    } );
    const tripoint_abs_omt underground_origin( fixture.source_omt.xy(), -1 );
    const sol::protected_function find_target = fixture.overmap_api()["find_target"];
    sol::table options = fixture.lua.create_table();
    options["special"] = cata::lua_platform::script_game_id(
                             "overmap_special", "inner_cabins_cabin" );
    options["create_special"] = true;
    options["fallback_to_origin"] = false;
    options["z"] = 0;
    const sol::protected_function_result result =
        find_target( cata::lua_platform::script_tripoint_coord::from_native(
                         coords::origin::abs, coords::scale::overmap_terrain,
                         underground_origin.raw() ),
                     "inner_cabins_cabin", options );
    REQUIRE( result.valid() );
    REQUIRE( result.get_type() == sol::type::userdata );
    const tripoint_abs_omt found(
        result.get<cata::lua_platform::script_tripoint_coord>().to_native() );
    CHECK( found.z() == 0 );
    CHECK( overmap_buffer.ter( found )->type_is( oter_type_str_id( "inner_cabins_cabin" ) ) );
}

TEST_CASE( "lixa_corridor_entry_and_hallway_teleport_work_on_rotated_special",
           "[lua][platform][overmap][lixa]" )
{
    const point_abs_om test_om_pos( 9, 9 );
    overmap_special_batch empty_batch( test_om_pos );
    overmap_buffer.create_custom_overmap( test_om_pos, empty_batch );
    overmap &om = overmap_buffer.get( test_om_pos );

    const tripoint_om_omt anchor_local( 40, 40, 0 );
    struct lixa_tile_spec {
        tripoint_rel_omt rel;
        const char *oter_east;
    };
    const std::vector<lixa_tile_spec> tiles = {
        { tripoint_rel_omt( 0, 0, 0 ), "LIXA_surface_1a_east" },
        { tripoint_rel_omt( 1, 0, 0 ), "LIXA_surface_1b_east" },
        { tripoint_rel_omt( 0, 1, 0 ), "LIXA_surface_2a_east" },
        { tripoint_rel_omt( 1, 1, 0 ), "LIXA_surface_2b_east" },
        { tripoint_rel_omt( 0, 0, -3 ), "LIXA_workfloor_1a_east" },
        { tripoint_rel_omt( 1, 0, -3 ), "LIXA_workfloor_1b_east" },
        { tripoint_rel_omt( 0, 1, -3 ), "LIXA_workfloor_2a_east" },
        { tripoint_rel_omt( 1, 1, -3 ), "LIXA_workfloor_2b_east" },
        { tripoint_rel_omt( 1, 1, -4 ), "LIXA_device_1_east" },
        { tripoint_rel_omt( 1, 2, -4 ), "LIXA_device_2_east" },
        { tripoint_rel_omt( 1, 3, -4 ), "LIXA_device_3_east" },
        { tripoint_rel_omt( 1, 3, -8 ), "LIXA_device_unfolded_A_east" },
        { tripoint_rel_omt( 1, 4, -8 ), "LIXA_device_unfolded_B_east" },
    };
    for( const lixa_tile_spec &spec : tiles ) {
        const tripoint_om_omt loc = anchor_local +
                                    om_direction::rotate( spec.rel, om_direction::type::east );
        REQUIRE( overmap::inbounds( loc ) );
        const oter_id ter( spec.oter_east );
        REQUIRE( ter.is_valid() );
        om.ter_set( loc, ter );
    }

    const auto abs_omt_for = [&]( const tripoint_rel_omt & rel ) {
        const tripoint_om_omt loc = anchor_local +
                                    om_direction::rotate( rel, om_direction::type::east );
        return project_combine( test_om_pos, loc );
    };
    const tripoint_abs_omt device_1_omt = abs_omt_for( tripoint_rel_omt( 1, 1, -4 ) );
    const tripoint_abs_omt device_3_omt = abs_omt_for( tripoint_rel_omt( 1, 3, -4 ) );
    const tripoint_abs_omt unfolded_a_omt = abs_omt_for( tripoint_rel_omt( 1, 3, -8 ) );
    const tripoint_abs_omt unfolded_b_omt = abs_omt_for( tripoint_rel_omt( 1, 4, -8 ) );

    avatar &player = get_avatar();
    const tripoint_abs_omt orig_omt = player.pos_abs_omt();
    global_variables &globvars = *g->runtime().global_vars();
    const global_variables::impl_t orig_globals = globvars.get_global_values();
    on_out_of_scope cleanup( [&]() {
        globvars.set_global_values( orig_globals );
        ccb::domains::game::place_player_overmap( g->runtime(), orig_omt, true );
        clear_avatar();
    } );

    clear_avatar();
    globvars.clear_global_values();
    // Simulate a save polluted by the pre-fix (0,0,0) fallback while z=-8 is still ungenerated.
    globvars.set_global_value( "LIXA_forward_tp_3", tripoint_abs_ms::zero );

    ccb::domains::game::place_player_overmap( g->runtime(), device_1_omt, true );
    map &here = get_map();

    // Unrotated tr_LIXA_unfold_entry_3 is at (8, 9) in LIXA_device_1; rotated east (turns=1) -> (14, 8).
    const tripoint_abs_ms entry_abs =
        project_to<coords::ms>( device_1_omt ) + tripoint( 14, 8, 0 );
    const tripoint_bub_ms entry_bub = here.get_bub( entry_abs );
    player.setpos( here, entry_bub );
    REQUIRE( here.tr_at( entry_bub ).id == trap_str_id( "tr_LIXA_unfold_entry_3" ) );

    CHECK( capture_debugmsg_during( [&]() {
        here.tr_at( entry_bub ).trigger( here, entry_bub, player );
    } ).empty() );

    // Unrotated LIXA_forward_tp_3 is (8, 1) in unfolded_A; rotated east -> (22, 8).
    const tripoint_abs_ms expected_forward_3 =
        project_to<coords::ms>( unfolded_a_omt ) + tripoint( 22, 8, 0 );
    CHECK( player.pos_abs() == expected_forward_3 );
    CHECK( player.has_effect( efftype_id( "LIXA_unfolded_eff" ) ) );
    CHECK( here.tr_at( here.get_bub( entry_abs ) ).is_null() );

    // Unrotated LIXA_return_tp is (9, 13) in LIXA_device_3; rotated east -> (10, 9).
    const tripoint_abs_ms expected_return_tp =
        project_to<coords::ms>( device_3_omt ) + tripoint( 10, 9, 0 );
    const diag_value *return_tp_val = globvars.maybe_get_global_value( "LIXA_return_tp" );
    REQUIRE( return_tp_val != nullptr );
    REQUIRE( return_tp_val->is_tripoint() );
    CHECK( return_tp_val->tripoint() == expected_return_tp );

    // Stepping backward onto tr_LIXA_back_3 at rotated (23, 8) teleports to LIXA_back_tp_3 at rotated (1, 8).
    const tripoint_abs_ms back_trap_abs =
        project_to<coords::ms>( unfolded_a_omt ) + tripoint( 23, 8, 0 );
    const tripoint_bub_ms back_trap_bub = here.get_bub( back_trap_abs );
    REQUIRE( here.tr_at( back_trap_bub ).id == trap_str_id( "tr_LIXA_back_3" ) );
    CHECK( capture_debugmsg_during( [&]() {
        here.tr_at( back_trap_bub ).trigger( here, back_trap_bub, player );
    } ).empty() );
    const tripoint_abs_ms expected_back_3 =
        project_to<coords::ms>( unfolded_b_omt ) + tripoint( 1, 8, 0 );
    CHECK( player.pos_abs() == expected_back_3 );

    // Stepping forward onto tr_LIXA_forward_3 at rotated (0, 8) teleports back to LIXA_forward_tp_3.
    const tripoint_abs_ms fwd_trap_abs =
        project_to<coords::ms>( unfolded_b_omt ) + tripoint( 0, 8, 0 );
    const tripoint_bub_ms fwd_trap_bub = here.get_bub( fwd_trap_abs );
    REQUIRE( here.tr_at( fwd_trap_bub ).id == trap_str_id( "tr_LIXA_forward_3" ) );
    CHECK( capture_debugmsg_during( [&]() {
        here.tr_at( fwd_trap_bub ).trigger( here, fwd_trap_bub, player );
    } ).empty() );
    CHECK( player.pos_abs() == expected_forward_3 );
}

#endif // CATA_ENABLE_LUA_PLATFORM
