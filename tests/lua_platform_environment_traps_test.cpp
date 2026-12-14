#include "lua_platform_environment_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "avatar.h"
#include "cata_catch.h"
#include "domains/map/line.h"
#include "domains/map/mapdata.h"
#include "domains/map/trap.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/debug.h"
#include "domains/systems/type_id.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <string>

using lua_environment_test::field_square_index;
using lua_environment_test::loaded_adjacent_map_zlevel;

static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_pit( "t_pit" );
static const trap_str_id tr_beartrap( "tr_beartrap" );
static const trap_str_id tr_pit( "tr_pit" );

TEST_CASE( "lua_platform_environment_set_trap_area_matches_native_area_logic",
           "[lua][platform][environment_mutation][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    clear_map_without_vision();
    clear_avatar();
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "environment_set_trap_area", 4906, lua );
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
    REQUIRE( tr_beartrap.is_valid() );
    REQUIRE( ter_t_floor.is_valid() );
    REQUIRE( ter_t_pit.is_valid() );
    REQUIRE( tr_pit.is_valid() );

    const tripoint_bub_ms avatar_position = here.get_bub( get_avatar().pos_abs() );
    tripoint_bub_ms center( map_width / 2, map_height / 2, here.get_abs_sub().z() );
    if( trig_dist( center, avatar_position ) < 5.0f ) {
        const point offset( avatar_position.x() + 8 < map_width ? 8 : -8,
                            avatar_position.y() + 8 < map_height ? 8 : -8 );
        center = avatar_position + tripoint_rel_ms( tripoint( offset, 0 ) );
    }
    REQUIRE( here.inbounds( center ) );
    REQUIRE( center.x() > 2 );
    REQUIRE( center.x() + 2 < map_width );
    REQUIRE( center.y() > 2 );
    REQUIRE( center.y() + 2 < map_height );

    auto prepare_area = [&]( const tripoint_bub_ms & area_center ) {
        for( int dx = -2; dx <= 2; ++dx ) {
            for( int dy = -2; dy <= 2; ++dy ) {
                const tripoint_bub_ms position = area_center + tripoint_rel_ms( dx, dy, 0 );
                if( here.inbounds( position ) ) {
                    here.ter_set( position, ter_t_floor );
                    REQUIRE( here.ter( position ) == ter_t_floor.id() );
                    here.trap_set( position, tr_null );
                }
            }
        }
    };
    auto trap_coverage = [&]( const tripoint_bub_ms & area_center ) {
        std::array<bool, 25> coverage{};
        std::size_t index = 0;
        for( int dx = -2; dx <= 2; ++dx ) {
            for( int dy = -2; dy <= 2; ++dy ) {
                const tripoint_bub_ms position = area_center + tripoint_rel_ms( dx, dy, 0 );
                coverage[index++] = here.inbounds( position ) &&
                                    here.tr_at( position ).id.id() == tr_beartrap.id();
            }
        }
        return coverage;
    };
    auto run_native = [&]( const tripoint_bub_ms & area_center,
                           const bool has_radius, const double requested_radius,
    const bool square ) {
        const int radius = has_radius ? static_cast<int>( requested_radius ) : 1;
        if( radius < 0 || !here.inbounds_z( area_center.z() ) ) {
            return;
        }
        const float circle_radius = static_cast<float>( radius ) + 0.5f;
        for( const tripoint_bub_ms &dest : here.points_in_radius( area_center, radius ) ) {
            if( ( square || trig_dist( area_center, dest ) < circle_radius ) &&
                here.inbounds( dest ) ) {
                here.trap_set( dest, tr_beartrap.id() );
            }
        }
    };
    auto run_platform = [&]( const tripoint_bub_ms & area_center,
                             const bool has_radius, const double radius,
    const bool square ) {
        const tripoint_abs_ms absolute = here.get_abs( area_center );
        lua["trap_position"] = script_tripoint_coord::from_native(
                                   coords::origin::abs, coords::scale::map_square,
                                   absolute.raw() );
        lua["trap_radius"] = radius;
        lua["trap_square"] = square;
        const std::string radius_argument = has_radius ? "trap_radius" : "nil";
        const std::string script = "return services.gameplay.environment.set_trap_area("
                                   "trap_position, \"tr_beartrap\", " + radius_argument +
                                   ", trap_square)";
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script(
                script, sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
        return result.get<int>();
    };
    auto compare_case = [&]( const tripoint_bub_ms & area_center,
                             const bool has_radius, const double radius, const bool square ) {
        prepare_area( area_center );
        run_native( area_center, has_radius, radius, square );
        const std::array<bool, 25> native_coverage = trap_coverage( area_center );
        prepare_area( area_center );
        const int attempted_squares = run_platform( area_center, has_radius, radius, square );
        const std::array<bool, 25> platform_coverage = trap_coverage( area_center );
        CHECK( platform_coverage == native_coverage );
        CHECK( attempted_squares == std::count( native_coverage.begin(),
                                                native_coverage.end(), true ) );
        prepare_area( area_center );
        return attempted_squares;
    };

    CHECK( compare_case( center, false, 0.0, false ) == 9 );
    CHECK( compare_case( center, true, 1.9, false ) == 9 );
    CHECK( compare_case( center, true, 1.0, true ) == 9 );
    CHECK( compare_case( center, true, -1.9, true ) == 0 );
    prepare_area( center );
    run_native( center, true, -1.0, true );
    CHECK( here.tr_at( center + tripoint_rel_ms( 1, 1, 0 ) ).id.id() == tr_null.id() );
    prepare_area( center );
    CHECK( compare_case( center, true, -1.0, false ) == 0 );
    CHECK( compare_case( center, true, -0.9, false ) == 1 );

    tripoint_bub_ms edge_center( 0, map_height / 2, center.z() );
    REQUIRE( here.inbounds( edge_center ) );
    CHECK( compare_case( edge_center, true, 2.0, false ) > 0 );
    CHECK( compare_case( tripoint_bub_ms( center.x(), center.y(), OVERMAP_HEIGHT + 1 ),
                         true, 0.0, false ) == 0 );

    const int target_z = here.supports_zlevels() ?
                         loaded_adjacent_map_zlevel( here, center ) :
                         ( center.z() < OVERMAP_HEIGHT ? center.z() + 1 : center.z() - 1 );
    REQUIRE( target_z != center.z() );
    const tripoint_bub_ms upper_center( center.x(), center.y(), target_z );
    REQUIRE( here.inbounds( upper_center ) );
    submap *const upper_submap = map_meddler::get_submap_at_grid( here, tripoint_rel_sm{
        upper_center.x() / SEEX, upper_center.y() / SEEY, target_z
    } );
    if( here.supports_zlevels() ) {
        REQUIRE( upper_submap != nullptr );
    }
    const submap *const current_submap = map_meddler::get_submap_at_grid( here, tripoint_rel_sm{
        center.x() / SEEX, center.y() / SEEY, center.z()
    } );
    REQUIRE( current_submap != nullptr );
    const ter_id original_upper_terrain = here.ter( upper_center );
    const trap_id original_upper_trap = here.tr_at( upper_center ).id.id();
    on_out_of_scope restore_upper_tile( [&]() {
        here.ter_set( upper_center, ter_t_floor );
        here.trap_set( upper_center, tr_null );
        here.ter_set( upper_center, original_upper_terrain );
        if( original_upper_terrain->trap == tr_null && original_upper_trap != tr_null ) {
            here.trap_set( upper_center, original_upper_trap );
        }
    } );
    here.ter_set( upper_center, ter_t_floor );
    REQUIRE( here.ter( upper_center ) == ter_t_floor.id() );
    here.trap_set( upper_center, tr_null );
    const tripoint_abs_ms upper_absolute = here.get_abs( upper_center );
    lua["trap_position"] = script_tripoint_coord::from_native(
                               coords::origin::abs, coords::scale::map_square,
                               upper_absolute.raw() );
    here.trap_set( upper_center, tr_beartrap.id() );
    CHECK( here.tr_at( upper_center ).id.id() == tr_beartrap.id() );
    here.trap_set( upper_center, tr_null );
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script(
                "return services.gameplay.environment.set_trap_area("
                "trap_position, \"tr_beartrap\", 0, false)",
                sol::script_pass_on_error );
        REQUIRE( result.valid() );
        CHECK( result.get<int>() == 1 );
    }
    CHECK( here.tr_at( upper_center ).id.id() == tr_beartrap.id() );
    if( here.supports_zlevels() ) {
        CHECK( map_meddler::get_submap_at_grid( here, tripoint_rel_sm{ upper_center.x() / SEEX,
                upper_center.y() / SEEY, target_z } ) == upper_submap );
    } else {
        CHECK( map_meddler::get_submap_at_grid( here, tripoint_rel_sm{ center.x() / SEEX,
                center.y() / SEEY, center.z() } ) == current_submap );
    }

    // Same-id writes still pass through map::trap_set and repair its trap index.
    prepare_area( center );
    ccb::domains::maps::memory_cache_dec_set_dirty( here, center, false );
    run_native( center, true, 0.0, false );
    CHECK( ccb::domains::maps::memory_cache_dec_is_dirty( here, center ) );
    const auto &native_locations = ccb::domains::maps::trap_locations( here, tr_beartrap.id() );
    CHECK( std::count( native_locations.begin(), native_locations.end(), center ) == 1 );
    prepare_area( center );
    ccb::domains::maps::memory_cache_dec_set_dirty( here, center, false );
    CHECK( run_platform( center, true, 0.0, false ) == 1 );
    CHECK( ccb::domains::maps::memory_cache_dec_is_dirty( here, center ) );
    CHECK( run_platform( center, true, 0.0, false ) == 1 );
    const auto &platform_locations = ccb::domains::maps::trap_locations( here, tr_beartrap.id() );
    CHECK( std::count( platform_locations.begin(), platform_locations.end(), center ) == 1 );
    CHECK( here.tr_at( center ).id.id() == tr_beartrap.id() );
    prepare_area( center );

    const tripoint_bub_ms distant_center( -40000, -40000, center.z() );
    lua["trap_position"] = script_tripoint_coord::from_native(
                               coords::origin::abs, coords::scale::map_square,
                               here.get_abs( distant_center ).raw() );
    lua["trap_radius"] = 32768.0;
    lua["trap_square"] = true;
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script(
                "return services.gameplay.environment.set_trap_area("
                "trap_position, \"tr_beartrap\", trap_radius, trap_square)",
                sol::script_pass_on_error );
        REQUIRE( result.valid() );
        CHECK( result.get<int>() == 0 );
    }
    lua["trap_position"] = script_tripoint_coord::from_native(
                               coords::origin::abs, coords::scale::map_square,
                               here.get_abs( center ).raw() );
    lua["trap_radius"] = 46341.0;
    lua["trap_square"] = false;
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script(
                "return pcall(services.gameplay.environment.set_trap_area, "
                "trap_position, \"tr_beartrap\", trap_radius, trap_square)",
                sol::script_pass_on_error );
        REQUIRE( result.valid() );
        CHECK_FALSE( result.get<bool>() );
    }

    // The built-in terrain trap is refused by the native setter.
    const tripoint_bub_ms builtin_center = center + tripoint_rel_ms( 5, 0, 0 );
    REQUIRE( here.inbounds( builtin_center ) );
    here.ter_set( builtin_center, ter_t_pit );
    REQUIRE( here.ter( builtin_center ) == ter_t_pit.id() );
    const tripoint_abs_ms builtin_absolute = here.get_abs( builtin_center );
    const std::string native_builtin_diagnostic = capture_debugmsg_during( [&]() {
        here.trap_set( builtin_center, tr_beartrap.id() );
    } );
    lua["trap_position"] = script_tripoint_coord::from_native(
                               coords::origin::abs, coords::scale::map_square,
                               builtin_absolute.raw() );
    lua["trap_radius"] = 0.0;
    lua["trap_square"] = false;
    int platform_builtin_attempts = 0;
    const std::string platform_builtin_diagnostic = capture_debugmsg_during( [&]() {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script(
                "return services.gameplay.environment.set_trap_area("
                "trap_position, \"tr_beartrap\", trap_radius, trap_square)",
                sol::script_pass_on_error );
        REQUIRE( result.valid() );
        platform_builtin_attempts = result.get<int>();
    } );
    CHECK( native_builtin_diagnostic.find( "built-in trap" ) != std::string::npos );
    CHECK( platform_builtin_diagnostic == native_builtin_diagnostic );
    CHECK( platform_builtin_attempts == 1 );
    CHECK( here.tr_at( builtin_center ).id.id() == tr_pit.id() );
    CHECK( std::count( ccb::domains::maps::trap_locations( here, tr_beartrap.id() ).begin(),
                       ccb::domains::maps::trap_locations( here, tr_beartrap.id() ).end(),
                       builtin_center ) == 0 );
    here.ter_set( builtin_center, ter_t_floor );

    // Native trap IDs are std::string values supporting embedded NUL and long bytes.
    prepare_area( center );
    const std::string long_trap_bytes = std::string( 320, 'x' ) + std::string( "\0tail", 5 );
    const std::string native_invalid_id_diagnostic = capture_debugmsg_during( [&]() {
        const trap_id target_trap = trap_str_id( long_trap_bytes ).id();
        here.trap_set( center, target_trap );
    } );
    lua["trap_position"] = script_tripoint_coord::from_native(
                               coords::origin::abs, coords::scale::map_square,
                               here.get_abs( center ).raw() );
    lua["trap_text"] = long_trap_bytes;
    int long_id_attempts = 0;
    const std::string platform_invalid_id_diagnostic = capture_debugmsg_during( [&]() {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script(
                "return services.gameplay.environment.set_trap_area("
                "trap_position, trap_text, 0, false)", sol::script_pass_on_error );
        REQUIRE( result.valid() );
        long_id_attempts = result.get<int>();
    } );
    CHECK( native_invalid_id_diagnostic.find( "invalid trap id" ) != std::string::npos );
    CHECK( platform_invalid_id_diagnostic == native_invalid_id_diagnostic );
    CHECK( long_id_attempts == 1 );
    CHECK( here.tr_at( center ).id.id() == tr_null );
}

#endif // CATA_ENABLE_LUA_PLATFORM
