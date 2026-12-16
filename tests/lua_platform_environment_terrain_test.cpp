#include "lua_platform_environment_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "avatar.h"
#include "cata_catch.h"
#include "domains/map/line.h"
#include "domains/map/mapdata.h"
#include "domains/systems/cata_scope_helpers.h"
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

static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_wall( "t_wall" );

TEST_CASE( "lua_platform_environment_set_terrain_matches_native_area_semantics",
           "[lua][platform][environment_mutation][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    clear_map_without_vision();
    clear_avatar();
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "environment_set_terrain", 4905, lua );
    on_out_of_scope cleanup( []() {
        clear_active_runtimes();
        runtime_world_ready( false );
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    runtime_world_ready( true );
    lua["services"] = ccb["services"];

    map &here = get_map();
    REQUIRE( ter_t_floor.is_valid() );
    REQUIRE( ter_t_wall.is_valid() );
    const int map_width = here.getmapsize() * SEEX;
    const int map_height = here.getmapsize() * SEEY;
    const tripoint_bub_ms actor_center = here.get_bub( get_avatar().pos_abs() );
    REQUIRE( here.inbounds( actor_center ) );
    REQUIRE( here.inbounds( actor_center + tripoint_rel_ms( -2, -2, 0 ) ) );
    REQUIRE( here.inbounds( actor_center + tripoint_rel_ms( 2, 2, 0 ) ) );
    tripoint_bub_ms center( map_width / 2, map_height / 2, actor_center.z() );
    if( trig_dist( center, actor_center ) < 3.0f ) {
        center = actor_center + tripoint_rel_ms( 7, 7, 0 );
        if( !here.inbounds( center + tripoint_rel_ms( 2, 2, 0 ) ) ) {
            center = actor_center + tripoint_rel_ms( -7, -7, 0 );
        }
    }
    REQUIRE( here.inbounds( center + tripoint_rel_ms( -2, -2, 0 ) ) );
    REQUIRE( here.inbounds( center + tripoint_rel_ms( 2, 2, 0 ) ) );

    const std::string &terrain_id = ter_t_wall.str();
    lua["terrain_position"] = script_tripoint_coord::from_native(
                                  coords::origin::abs, coords::scale::map_square,
                                  here.get_abs( center ).raw() );
    lua["terrain_id"] = terrain_id;
    const tripoint_abs_ms out_of_bounds_z_abs( std::numeric_limits<int>::max(),
            std::numeric_limits<int>::lowest(), OVERMAP_HEIGHT + 1 );
    lua["out_of_bounds_z_position"] = script_tripoint_coord::from_native(
                                          coords::origin::abs, coords::scale::map_square,
                                          out_of_bounds_z_abs.raw() );

    struct terrain_area_case {
        tripoint_bub_ms center;
        double radius;
        bool square;
        bool avoid_creatures;
        int expected_changed;
    };
    const std::array<terrain_area_case, 4> cases = {{
            { center, 2.0, false, false, 21 },
            { center, 2.0, true, false, 25 },
            { center, 1.9, false, false, 9 },
            { actor_center, 1.0, false, true, -1 },
        }
    };

    for( const terrain_area_case &test_case : cases ) {
        lua["terrain_position"] = script_tripoint_coord::from_native(
                                      coords::origin::abs, coords::scale::map_square,
                                      here.get_abs( test_case.center ).raw() );
        std::array<ter_id, 25> original;
        for( int dy = -2; dy <= 2; ++dy ) {
            for( int dx = -2; dx <= 2; ++dx ) {
                const tripoint_bub_ms position = test_case.center + tripoint_rel_ms( dx, dy, 0 );
                REQUIRE( here.inbounds( position ) );
                const std::size_t index = field_square_index( point( dx, dy ) );
                original[index] = here.ter( position );
                here.ter_set( position, ter_t_floor );
            }
        }
        on_out_of_scope restore_terrain( [&]() {
            for( int dy = -2; dy <= 2; ++dy ) {
                for( int dx = -2; dx <= 2; ++dx ) {
                    const tripoint_bub_ms position = test_case.center + tripoint_rel_ms( dx, dy, 0 );
                    const std::size_t index = field_square_index( point( dx, dy ) );
                    here.ter_set( position, original[index] );
                }
            }
        } );

        const int radius = static_cast<int>( test_case.radius );
        const float circle_radius = static_cast<float>( radius ) + 0.5f;
        for( const tripoint_bub_ms &dest : here.points_in_radius( test_case.center, radius ) ) {
            if( ( test_case.square || trig_dist( test_case.center, dest ) < circle_radius ) &&
                here.inbounds( dest ) ) {
                here.ter_set( dest, ter_t_wall.id(), test_case.avoid_creatures );
            }
        }

        std::array<ter_id, 25> native_result;
        int native_changed = 0;
        for( int dy = -2; dy <= 2; ++dy ) {
            for( int dx = -2; dx <= 2; ++dx ) {
                const tripoint_bub_ms position = test_case.center + tripoint_rel_ms( dx, dy, 0 );
                const std::size_t index = field_square_index( point( dx, dy ) );
                native_result[index] = here.ter( position );
                native_changed += native_result[index] == ter_t_wall.id() ? 1 : 0;
            }
        }
        if( test_case.expected_changed >= 0 ) {
            CHECK( native_changed == test_case.expected_changed );
        }

        for( int dy = -2; dy <= 2; ++dy ) {
            for( int dx = -2; dx <= 2; ++dx ) {
                const tripoint_bub_ms position = test_case.center + tripoint_rel_ms( dx, dy, 0 );
                here.ter_set( position, ter_t_floor );
            }
        }
        const std::string call =
            "return services.gameplay.environment.set_terrain(terrain_position, terrain_id, " +
            std::to_string( test_case.radius ) + ", " +
            ( test_case.square ? "true" : "false" ) + ", " +
            ( test_case.avoid_creatures ? "true" : "false" ) + ")";
        sol::protected_function_result lua_result;
        {
            cata::lua_platform::detail::callback_scope active_callback( *owner );
            lua_result = lua.safe_script( call, sol::script_pass_on_error );
        }
        if( !lua_result.valid() ) {
            const sol::error error = lua_result;
            INFO( error.what() );
        }
        REQUIRE( lua_result.valid() );
        CHECK( lua_result.get<int>() == native_changed );
        for( int dy = -2; dy <= 2; ++dy ) {
            for( int dx = -2; dx <= 2; ++dx ) {
                const tripoint_bub_ms position = test_case.center + tripoint_rel_ms( dx, dy, 0 );
                const std::size_t index = field_square_index( point( dx, dy ) );
                CHECK( here.ter( position ) == native_result[index] );
            }
        }
    }

    const tripoint_bub_ms edge_center( 1, 1, center.z() );
    REQUIRE( here.inbounds( edge_center ) );
    const tripoint_abs_ms edge_center_abs = here.get_abs( edge_center );
    lua["terrain_position"] = script_tripoint_coord::from_native(
                                  coords::origin::abs, coords::scale::map_square,
                                  edge_center_abs.raw() );
    std::array<ter_id, 25> edge_original;
    std::array<bool, 25> edge_inbounds{};
    for( int dy = -2; dy <= 2; ++dy ) {
        for( int dx = -2; dx <= 2; ++dx ) {
            const tripoint_bub_ms position = edge_center + tripoint_rel_ms( dx, dy, 0 );
            const std::size_t index = field_square_index( point( dx, dy ) );
            edge_inbounds[index] = here.inbounds( position );
            if( edge_inbounds[index] ) {
                edge_original[index] = here.ter( position );
            }
        }
    }
    on_out_of_scope restore_edge_terrain( [&]() {
        for( int dy = -2; dy <= 2; ++dy ) {
            for( int dx = -2; dx <= 2; ++dx ) {
                const std::size_t index = field_square_index( point( dx, dy ) );
                if( edge_inbounds[index] ) {
                    const tripoint_bub_ms position = edge_center + tripoint_rel_ms( dx, dy, 0 );
                    here.ter_set( position, edge_original[index] );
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
                REQUIRE( here.ter( position ) == ter_t_floor.id() );
            }
        }
    }
    for( const tripoint_bub_ms &dest : here.points_in_radius( edge_center, 2 ) ) {
        if( here.inbounds( dest ) && trig_dist( edge_center, dest ) < 2.5f ) {
            here.ter_set( dest, ter_t_wall.id(), false );
        }
    }
    std::array<bool, 25> native_edge_coverage{};
    int native_edge_changed = 0;
    for( int dy = -2; dy <= 2; ++dy ) {
        for( int dx = -2; dx <= 2; ++dx ) {
            const std::size_t index = field_square_index( point( dx, dy ) );
            if( edge_inbounds[index] ) {
                const tripoint_bub_ms position = edge_center + tripoint_rel_ms( dx, dy, 0 );
                native_edge_coverage[index] = here.ter( position ) == ter_t_wall.id();
                native_edge_changed += native_edge_coverage[index] ? 1 : 0;
                here.ter_set( position, ter_t_floor );
                REQUIRE( here.ter( position ) == ter_t_floor.id() );
            }
        }
    }
    sol::protected_function_result edge_terrain_result;
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        edge_terrain_result = lua.safe_script(
                                  "return services.gameplay.environment.set_terrain("
                                  "terrain_position, terrain_id, 2, false, false)",
                                  sol::script_pass_on_error );
    }
    if( !edge_terrain_result.valid() ) {
        const sol::error error = edge_terrain_result;
        INFO( error.what() );
    }
    REQUIRE( edge_terrain_result.valid() );
    CHECK( edge_terrain_result.get<int>() == native_edge_changed );
    for( int dy = -2; dy <= 2; ++dy ) {
        for( int dx = -2; dx <= 2; ++dx ) {
            const std::size_t index = field_square_index( point( dx, dy ) );
            if( edge_inbounds[index] ) {
                const tripoint_bub_ms position = edge_center + tripoint_rel_ms( dx, dy, 0 );
                CHECK( ( here.ter( position ) == ter_t_wall.id() ) == native_edge_coverage[index] );
            }
        }
    }

    sol::protected_function_result out_of_bounds_z_result;
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        out_of_bounds_z_result = lua.safe_script(
                                     "return services.gameplay.environment.set_terrain("
                                     "out_of_bounds_z_position, terrain_id, 0, false, false)",
                                     sol::script_pass_on_error );
    }
    if( !out_of_bounds_z_result.valid() ) {
        const sol::error error = out_of_bounds_z_result;
        INFO( error.what() );
    }
    REQUIRE( out_of_bounds_z_result.valid() );
    CHECK( out_of_bounds_z_result.get<int>() == 0 );

    if( !here.supports_zlevels() ) {
        const ter_id original_terrain = here.ter( center );
        on_out_of_scope restore_center_terrain( [&]() {
            here.ter_set( center, original_terrain );
        } );
        for( const int z : {
                 -OVERMAP_DEPTH, OVERMAP_HEIGHT, -OVERMAP_DEPTH - 1,
                 OVERMAP_HEIGHT + 1
             } ) {
            const tripoint_bub_ms target( center.x(), center.y(), z );
            lua["boundary_position"] = script_tripoint_coord::from_native(
                                           coords::origin::abs, coords::scale::map_square,
                                           here.get_abs( target ).raw() );

            here.ter_set( center, ter_t_floor );
            if( here.inbounds_z( z ) ) {
                here.ter_set( target, ter_t_wall.id(), false );
            }
            const ter_id native_result = here.ter( center );
            const int native_changed = native_result == ter_t_wall.id() ? 1 : 0;

            here.ter_set( center, ter_t_floor );
            sol::protected_function_result lua_result;
            {
                cata::lua_platform::detail::callback_scope active_callback( *owner );
                lua_result = lua.safe_script(
                                 "return services.gameplay.environment.set_terrain("
                                 "boundary_position, terrain_id, 0, false, false)",
                                 sol::script_pass_on_error );
            }
            if( !lua_result.valid() ) {
                const sol::error error = lua_result;
                INFO( error.what() );
            }
            REQUIRE( lua_result.valid() );
            CHECK( lua_result.get<int>() == native_changed );
            CHECK( here.ter( center ) == native_result );
        }
    } else {
        const int target_z = loaded_adjacent_map_zlevel( here, center );
        REQUIRE( target_z != center.z() );
        const tripoint_bub_ms target( center.x(), center.y(), target_z );
        REQUIRE( map_meddler::get_submap_at_grid( here, tripoint_rel_sm{ target.x() / SEEX, target.y() / SEEY, target_z } )
                 != nullptr );
        const ter_id original_target_terrain = here.ter( target );
        const ter_id original_current_terrain = here.ter( center );
        on_out_of_scope restore_terrain( [&]() {
            here.ter_set( target, original_target_terrain );
            here.ter_set( center, original_current_terrain );
        } );
        const tripoint_abs_ms target_abs = here.get_abs( target );
        lua["loaded_z_position"] = script_tripoint_coord::from_native(
                                       coords::origin::abs, coords::scale::map_square,
                                       target_abs.raw() );
        here.ter_set( target, ter_t_floor );
        here.ter_set( center, ter_t_floor );
        here.ter_set( target, ter_t_wall.id(), false );
        const ter_id native_target = here.ter( target );
        const ter_id native_current = here.ter( center );
        const int native_changed = native_target == ter_t_wall.id() ? 1 : 0;
        CHECK( native_target == ter_t_wall.id() );
        CHECK( native_current == ter_t_floor.id() );

        here.ter_set( target, ter_t_floor );
        here.ter_set( center, ter_t_floor );
        sol::protected_function_result lua_result;
        {
            cata::lua_platform::detail::callback_scope active_callback( *owner );
            lua_result = lua.safe_script(
                             "return services.gameplay.environment.set_terrain("
                             "loaded_z_position, terrain_id, 0, false, false)",
                             sol::script_pass_on_error );
        }
        if( !lua_result.valid() ) {
            const sol::error error = lua_result;
            INFO( error.what() );
        }
        REQUIRE( lua_result.valid() );
        CHECK( lua_result.get<int>() == native_changed );
        CHECK( here.ter( target ) == native_target );
        CHECK( here.ter( center ) == native_current );
    }
}

#endif // CATA_ENABLE_LUA_PLATFORM
