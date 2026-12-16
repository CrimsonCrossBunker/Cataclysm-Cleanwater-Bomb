#include "lua_platform_environment_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "avatar.h"
#include "cata_catch.h"
#include "domains/map/line.h"
#include "domains/map/mapdata.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/debug.h"
#include "domains/systems/type_id.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"

#include <array>
#include <cstddef>
#include <limits>
#include <memory>
#include <string>

using lua_environment_test::field_square_index;
using lua_environment_test::loaded_adjacent_map_zlevel;

static const furn_str_id furn_test_f_eoc( "test_f_eoc" );
static const ter_str_id ter_t_floor( "t_floor" );

TEST_CASE( "lua_platform_environment_set_furniture_matches_bounded_map_semantics",
           "[lua][platform][environment_mutation][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    clear_map_without_vision();
    clear_avatar();
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "environment_set_furniture", 4904, lua );
    on_out_of_scope cleanup( []() {
        clear_active_runtimes();
        runtime_world_ready( false );
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    runtime_world_ready( true );
    lua["services"] = ccb["services"];

    map &here = get_map();
    const int map_width = here.getmapsize() * SEEX;
    const int map_height = here.getmapsize() * SEEY;
    const tripoint_abs_ms actor_abs = get_avatar().pos_abs();
    const tripoint_bub_ms actor_bubble = here.get_bub( actor_abs );
    REQUIRE( here.inbounds( actor_bubble ) );
    tripoint_bub_ms center( map_width / 2, map_height / 2, actor_bubble.z() );
    if( trig_dist( center, actor_bubble ) < 3.0f ) {
        const point offset( actor_bubble.x() + 7 < map_width ? 7 : -7,
                            actor_bubble.y() + 7 < map_height ? 7 : -7 );
        center = actor_bubble + tripoint_rel_ms( tripoint( offset, 0 ) );
    }
    REQUIRE( trig_dist( center, actor_bubble ) >= 3.0f );
    const tripoint_bub_ms edge = center + tripoint_rel_ms( 2, 1, 0 );
    const tripoint_bub_ms corner = center + tripoint_rel_ms( 2, 2, 0 );
    const tripoint_abs_ms center_abs = here.get_abs( center );
    const tripoint_bub_ms far_center( -32767, -32767, center.z() );
    const tripoint_bub_ms far_corner( 0, 0, center.z() );
    const tripoint_abs_ms far_abs = here.get_abs( far_center );
    const tripoint_abs_ms out_of_bounds_z_abs( std::numeric_limits<int>::max(),
            std::numeric_limits<int>::lowest(), std::numeric_limits<int>::max() );
    lua["center_position"] = script_tripoint_coord::from_native(
                                 coords::origin::abs, coords::scale::map_square, center_abs.raw() );
    lua["actor_position"] = script_tripoint_coord::from_native(
                                coords::origin::abs, coords::scale::map_square, actor_abs.raw() );
    lua["far_position"] = script_tripoint_coord::from_native(
                              coords::origin::abs, coords::scale::map_square, far_abs.raw() );
    lua["out_of_bounds_z_position"] = script_tripoint_coord::from_native(
                                          coords::origin::abs, coords::scale::map_square,
                                          out_of_bounds_z_abs.raw() );
    const std::string clear_furniture_id = furn_str_id::NULL_ID().str();
    lua["clear_furniture_id"] = clear_furniture_id;

    REQUIRE( furn_test_f_eoc.is_valid() );
    REQUIRE( here.furn_set( actor_bubble, furn_test_f_eoc.id() ) );
    REQUIRE( here.furn_set( center, furn_test_f_eoc.id() ) );
    REQUIRE( here.furn_set( edge, furn_test_f_eoc.id() ) );
    REQUIRE( here.furn_set( corner, furn_test_f_eoc.id() ) );

    const tripoint_bub_ms edge_center( 1, 1, center.z() );
    REQUIRE( here.inbounds( edge_center ) );
    const tripoint_abs_ms edge_center_abs = here.get_abs( edge_center );
    lua["edge_center_position"] = script_tripoint_coord::from_native(
                                      coords::origin::abs, coords::scale::map_square,
                                      edge_center_abs.raw() );
    std::array<ter_id, 25> edge_original_terrain;
    std::array<furn_id, 25> edge_original_furniture;
    std::array<bool, 25> edge_inbounds{};
    for( int dy = -2; dy <= 2; ++dy ) {
        for( int dx = -2; dx <= 2; ++dx ) {
            const tripoint_bub_ms position = edge_center + tripoint_rel_ms( dx, dy, 0 );
            const std::size_t index = field_square_index( point( dx, dy ) );
            edge_inbounds[index] = here.inbounds( position );
            if( edge_inbounds[index] ) {
                edge_original_terrain[index] = here.ter( position );
                edge_original_furniture[index] = here.furn( position );
            }
        }
    }
    on_out_of_scope restore_edge_area( [&]() {
        for( int dy = -2; dy <= 2; ++dy ) {
            for( int dx = -2; dx <= 2; ++dx ) {
                const std::size_t index = field_square_index( point( dx, dy ) );
                if( edge_inbounds[index] ) {
                    const tripoint_bub_ms position = edge_center + tripoint_rel_ms( dx, dy, 0 );
                    here.ter_set( position, edge_original_terrain[index] );
                    here.furn_set( position, edge_original_furniture[index] );
                }
            }
        }
    } );
    for( int dy = -2; dy <= 2; ++dy ) {
        for( int dx = -2; dx <= 2; ++dx ) {
            const std::size_t index = field_square_index( point( dx, dy ) );
            if( edge_inbounds[index] ) {
                const tripoint_bub_ms position = edge_center + tripoint_rel_ms( dx, dy, 0 );
                here.ter_set( position, ter_t_floor );
                here.furn_set( position, furn_test_f_eoc.id() );
                REQUIRE( here.ter( position ) == ter_t_floor.id() );
                REQUIRE( here.furn( position ) == furn_test_f_eoc.id() );
            }
        }
    }
    const std::string native_edge_diagnostic = capture_debugmsg_during( [&]() {
        for( int dy = -2; dy <= 2; ++dy ) {
            for( int dx = -2; dx <= 2; ++dx ) {
                const tripoint_bub_ms dest = edge_center + tripoint_rel_ms( dx, dy, 0 );
                if( trig_dist( edge_center, dest ) < 2.5f ) {
                    here.furn_set( dest, furn_str_id::NULL_ID().id(), false, false );
                }
            }
        }
    } );
    CHECK( native_edge_diagnostic.find( "map::furn_set" ) != std::string::npos );
    CHECK( native_edge_diagnostic.find( "out of bounds" ) != std::string::npos );
    std::array<bool, 25> native_edge_furniture_cleared{};
    int native_edge_furniture_count = 0;
    for( int dy = -2; dy <= 2; ++dy ) {
        for( int dx = -2; dx <= 2; ++dx ) {
            const std::size_t index = field_square_index( point( dx, dy ) );
            if( edge_inbounds[index] ) {
                const tripoint_bub_ms position = edge_center + tripoint_rel_ms( dx, dy, 0 );
                native_edge_furniture_cleared[index] =
                    here.furn( position ) == furn_str_id::NULL_ID().id();
                native_edge_furniture_count += native_edge_furniture_cleared[index] ? 1 : 0;
                here.furn_set( position, furn_test_f_eoc.id() );
                REQUIRE( here.furn( position ) == furn_test_f_eoc.id() );
            }
        }
    }
    lua["clear_furniture_id"] = clear_furniture_id;
    sol::protected_function_result edge_furniture_result;
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        edge_furniture_result = lua.safe_script(
                                    "return services.gameplay.environment.set_furniture("
                                    "edge_center_position, clear_furniture_id, 2, false, false)",
                                    sol::script_pass_on_error );
    }
    if( !edge_furniture_result.valid() ) {
        const sol::error error = edge_furniture_result;
        INFO( error.what() );
    }
    REQUIRE( edge_furniture_result.valid() );
    CHECK( edge_furniture_result.get<int>() == native_edge_furniture_count );
    for( int dy = -2; dy <= 2; ++dy ) {
        for( int dx = -2; dx <= 2; ++dx ) {
            const std::size_t index = field_square_index( point( dx, dy ) );
            if( edge_inbounds[index] ) {
                const tripoint_bub_ms position = edge_center + tripoint_rel_ms( dx, dy, 0 );
                CHECK( ( here.furn( position ) == furn_str_id::NULL_ID().id() ) ==
                       native_edge_furniture_cleared[index] );
            }
        }
    }

    if( !here.supports_zlevels() ) {
        const auto run_native_effect_at_z = [&]( const int z ) {
            if( here.inbounds_z( z ) ) {
                here.furn_set( tripoint_bub_ms( center.x(), center.y(), z ),
                               furn_str_id::NULL_ID().id(), false, false );
            }
        };
        for( const int z : {
                 -OVERMAP_DEPTH, OVERMAP_HEIGHT, -OVERMAP_DEPTH - 1,
                 OVERMAP_HEIGHT + 1
             } ) {
            const tripoint_bub_ms target( center.x(), center.y(), z );
            lua["boundary_position"] = script_tripoint_coord::from_native(
                                           coords::origin::abs, coords::scale::map_square,
                                           here.get_abs( target ).raw() );
            REQUIRE( here.furn_set( center, furn_test_f_eoc.id() ) );
            run_native_effect_at_z( z );
            const furn_id native_result = here.furn( center );
            const int native_accepted = native_result == furn_str_id::NULL_ID().id() ? 1 : 0;

            REQUIRE( here.furn_set( center, furn_test_f_eoc.id() ) );
            sol::protected_function_result lua_result;
            {
                cata::lua_platform::detail::callback_scope active_callback( *owner );
                lua_result = lua.safe_script(
                                 "return services.gameplay.environment.set_furniture("
                                 "boundary_position, clear_furniture_id, 0, false, false)",
                                 sol::script_pass_on_error );
            }
            if( !lua_result.valid() ) {
                const sol::error error = lua_result;
                INFO( error.what() );
            }
            REQUIRE( lua_result.valid() );
            CHECK( lua_result.get<int>() == native_accepted );
            CHECK( here.furn( center ) == native_result );
        }
    } else {
        const int target_z = loaded_adjacent_map_zlevel( here, center );
        REQUIRE( target_z != center.z() );
        const tripoint_bub_ms target( center.x(), center.y(), target_z );
        REQUIRE( map_meddler::get_submap_at_grid( here, tripoint_rel_sm{ target.x() / SEEX, target.y() / SEEY, target_z } )
                 != nullptr );
        const ter_id original_target_terrain = here.ter( target );
        const ter_id original_current_terrain = here.ter( center );
        const furn_id original_target = here.furn( target );
        const furn_id original_current = here.furn( center );
        on_out_of_scope restore_furniture( [&]() {
            here.ter_set( target, original_target_terrain );
            here.ter_set( center, original_current_terrain );
            here.furn_set( target, original_target );
            here.furn_set( center, original_current );
        } );

        const tripoint_abs_ms target_abs = here.get_abs( target );
        lua["loaded_z_position"] = script_tripoint_coord::from_native(
                                       coords::origin::abs, coords::scale::map_square,
                                       target_abs.raw() );

        here.ter_set( target, ter_t_floor );
        here.ter_set( center, ter_t_floor );
        REQUIRE( here.furn_set( target, furn_test_f_eoc.id() ) );
        REQUIRE( here.furn_set( center, furn_test_f_eoc.id() ) );
        here.furn_set( target, furn_str_id::NULL_ID().id(), false, false );
        const furn_id native_target = here.furn( target );
        const furn_id native_current = here.furn( center );
        const int native_accepted = native_target == furn_str_id::NULL_ID().id() ? 1 : 0;
        CHECK( native_target == furn_str_id::NULL_ID().id() );
        CHECK( native_current == furn_test_f_eoc.id() );

        REQUIRE( here.furn_set( target, furn_test_f_eoc.id() ) );
        REQUIRE( here.furn_set( center, furn_test_f_eoc.id() ) );
        sol::protected_function_result lua_result;
        {
            cata::lua_platform::detail::callback_scope active_callback( *owner );
            lua_result = lua.safe_script(
                             "return services.gameplay.environment.set_furniture("
                             "loaded_z_position, clear_furniture_id, 0, false, false)",
                             sol::script_pass_on_error );
        }
        if( !lua_result.valid() ) {
            const sol::error error = lua_result;
            INFO( error.what() );
        }
        REQUIRE( lua_result.valid() );
        CHECK( lua_result.get<int>() == native_accepted );
        CHECK( here.furn( target ) == native_target );
        CHECK( here.furn( center ) == native_current );
    }
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script( R"(
            local environment = services.gameplay.environment
            -- The native default is a circle; radius 2 includes (2, 1) but not (2, 2).
            assert(environment.set_furniture(
                center_position, clear_furniture_id, 2, false, false) == 21)
            assert(not pcall(environment.set_furniture,
                center_position, "missing_furniture_id", 0))
        )", sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
    }
    CHECK( here.furn( actor_bubble ) == furn_test_f_eoc.id() );
    CHECK( here.furn( edge ) == furn_str_id::NULL_ID().id() );
    CHECK( here.furn( corner ) == furn_test_f_eoc.id() );

    REQUIRE( here.furn_set( center, furn_test_f_eoc.id() ) );
    REQUIRE( here.furn_set( edge, furn_test_f_eoc.id() ) );
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script(
                "assert(services.gameplay.environment.set_furniture("
                "center_position, clear_furniture_id, 2, true, false) == 25)",
                sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
    }
    CHECK( here.furn( corner ) == furn_str_id::NULL_ID().id() );

    REQUIRE( here.furn_set( center, furn_test_f_eoc.id() ) );
    REQUIRE( here.furn_set( edge, furn_test_f_eoc.id() ) );
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script(
                "assert(services.gameplay.environment.set_furniture("
                "center_position, clear_furniture_id) == 9)",
                sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
    }
    CHECK( here.furn( edge ) == furn_test_f_eoc.id() );

    REQUIRE( here.furn_set( center, furn_test_f_eoc.id() ) );
    REQUIRE( here.furn_set( edge, furn_test_f_eoc.id() ) );
    REQUIRE( here.furn_set( far_corner, furn_test_f_eoc.id() ) );
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script( R"(
            local environment = services.gameplay.environment
            -- 1.9 truncates to radius 1; (2, 1) remains outside the circle.
            assert(environment.set_furniture(
                center_position, clear_furniture_id, 1.9, false, false) == 9)
            -- The extreme corner delta is still evaluated with bounded int64 arithmetic.
            assert(environment.set_furniture(
                far_position, clear_furniture_id, 32767, false, false) == 0)
            assert(not pcall(environment.set_furniture,
                far_position, clear_furniture_id, 32768, false, false))
            -- Out-of-range z-levels and distant coordinates are not loaded.
            assert(environment.set_furniture(
                out_of_bounds_z_position, clear_furniture_id, 0, false, false) == 0)
        )", sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
    }
    CHECK( here.furn( edge ) == furn_test_f_eoc.id() );
    CHECK( here.furn( center ) == furn_str_id::NULL_ID().id() );
    CHECK( here.furn( far_corner ) == furn_test_f_eoc.id() );

    const tripoint_bub_ms actor_position = here.get_bub( actor_abs );
    REQUIRE( here.furn_set( actor_position, furn_test_f_eoc.id() ) );
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script( R"(
            local environment = services.gameplay.environment
            assert(environment.set_furniture(
                actor_position, clear_furniture_id, 0, false, true) == 0)
            assert(environment.set_furniture(
                actor_position, clear_furniture_id, 0, false, false) == 1)
        )", sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
    }
    CHECK( here.furn( actor_position ) == furn_str_id::NULL_ID().id() );
}

#endif // CATA_ENABLE_LUA_PLATFORM
