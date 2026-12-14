#include "lua_platform_environment_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "avatar.h"
#include "cata_catch.h"
#include "domains/map/field.h"
#include "domains/map/line.h"
#include "domains/map/mapdata.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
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

using lua_environment_test::field_square_index;
using lua_environment_test::loaded_adjacent_map_zlevel;

static const efftype_id effect_webbed( "webbed" );
static const field_type_str_id field_fd_blood( "fd_blood" );
static const field_type_str_id field_fd_fire( "fd_fire" );
static const field_type_str_id field_fd_smoke( "fd_smoke" );
static const field_type_str_id field_fd_web( "fd_web" );
static const ter_str_id ter_t_floor( "t_floor" );

TEST_CASE( "lua_platform_environment_add_field_area_matches_native_area_logic",
           "[lua][platform][environment_mutation][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    clear_map_without_vision();
    clear_avatar();
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "environment_add_field_area", 4905, lua );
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
    const tripoint_bub_ms avatar_position = here.get_bub( get_avatar().pos_abs() );
    tripoint_bub_ms center( map_width / 2, map_height / 2, here.get_abs_sub().z() );
    if( trig_dist( center, avatar_position ) < 4.0f ) {
        const point offset( avatar_position.x() + 7 < map_width ? 7 : -7,
                            avatar_position.y() + 7 < map_height ? 7 : -7 );
        center = avatar_position + tripoint_rel_ms( tripoint( offset, 0 ) );
    }
    REQUIRE( here.inbounds( center ) );
    REQUIRE( trig_dist( center, avatar_position ) >= 4.0f );
    const tripoint_bub_ms edge = center + tripoint_rel_ms( 2, 1, 0 );
    const tripoint_bub_ms corner = center + tripoint_rel_ms( 2, 2, 0 );
    REQUIRE( here.inbounds( edge ) );
    REQUIRE( here.inbounds( corner ) );
    const tripoint_abs_ms center_abs = here.get_abs( center );
    const tripoint_abs_ms out_of_world_z_abs( center_abs.x(), center_abs.y(),
            OVERMAP_HEIGHT + 1 );
    lua["center_position"] = script_tripoint_coord::from_native(
                                 coords::origin::abs, coords::scale::map_square, center_abs.raw() );
    lua["out_of_world_z_position"] = script_tripoint_coord::from_native(
                                         coords::origin::abs, coords::scale::map_square,
                                         out_of_world_z_abs.raw() );

    REQUIRE( field_fd_web.is_valid() );
    REQUIRE( field_fd_blood.is_valid() );
    REQUIRE( field_fd_smoke.is_valid() );
    REQUIRE( field_fd_fire.is_valid() );
    REQUIRE( here.ter_set( center, ter_t_floor ) );
    here.set_outside_cache_dirty( center.z() );
    ccb::domains::maps::build_outside_cache( here, center.z() );
    CHECK_FALSE( here.is_outside( center ) );
    CHECK( here.is_outside( edge ) );

    auto clear_test_field = [&]( const field_type_id & field_id ) {
        for( int dx = -2; dx <= 2; ++dx ) {
            for( int dy = -2; dy <= 2; ++dy ) {
                const tripoint_bub_ms pt = center + tripoint_rel_ms( dx, dy, 0 );
                if( here.inbounds( pt ) ) {
                    here.remove_field( pt, field_id );
                }
            }
        }
    };
    auto field_coverage = [&]( const field_type_id & field_id ) {
        std::array<bool, 25> coverage{};
        std::size_t index = 0;
        for( int dx = -2; dx <= 2; ++dx ) {
            for( int dy = -2; dy <= 2; ++dy ) {
                const tripoint_bub_ms pt = center + tripoint_rel_ms( dx, dy, 0 );
                coverage[index++] = here.inbounds( pt ) &&
                                    here.get_field( pt, field_id ) != nullptr;
            }
        }
        return coverage;
    };
    auto run_native_field_effect = [&]( const field_type_id & field_id,
                                        const tripoint_bub_ms & area_center,
                                        const int radius, const int intensity,
                                        const time_duration & age, const bool square,
                                        const bool outdoor_only, const bool indoor_only,
    const bool hit_player ) {
        if( !here.inbounds_z( area_center.z() ) ) {
            return;
        }
        const float circle_radius = static_cast<float>( radius ) + 0.5f;
        for( const tripoint_bub_ms &dest : here.points_in_radius( area_center, radius ) ) {
            if( !here.inbounds( dest ) ) {
                continue;
            }
            if( !square && trig_dist( area_center, dest ) >= circle_radius ) {
                continue;
            }
            if( outdoor_only && !here.is_outside( dest ) ) {
                continue;
            }
            if( indoor_only && here.is_outside( dest ) ) {
                continue;
            }
            here.add_field( dest, field_id, intensity, age, hit_player );
        }
    };

    run_native_field_effect( field_fd_web.id(), center, 2, 3, 17_turns, false, false, false, false );
    const std::array<bool, 25> native_circle_coverage = field_coverage( field_fd_web.id() );
    CHECK( std::count( native_circle_coverage.begin(), native_circle_coverage.end(), true ) == 21 );
    clear_test_field( field_fd_web.id() );
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script( R"(
            local environment = services.gameplay.environment
            assert(environment.add_field_area(center_position, "fd_web", {
                radius = 2, intensity = 3,
                age = services.time.duration(17, "turn"), hit_player = false
            }) == 21)
            assert(environment.add_field_area(out_of_world_z_position, "fd_web", {radius=0}) == 0)
            assert(environment.add_field_area(center_position, "unknown_field_for_test") == 0)
            assert(not pcall(environment.add_field_area,
                center_position, "fd_web", {radius=32768}))
            assert(not pcall(environment.add_field_area,
                center_position, "fd_web", {unknown_option=true}))
        )", sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
    }
    const field_entry *web_edge = here.get_field( edge, field_fd_web.id() );
    REQUIRE( web_edge != nullptr );
    CHECK( web_edge->get_field_intensity() == 3 );
    CHECK( web_edge->get_field_age() == 17_turns );
    CHECK( here.get_field( corner, field_fd_web.id() ) == nullptr );
    CHECK( field_coverage( field_fd_web.id() ) == native_circle_coverage );

    run_native_field_effect( field_fd_blood.id(), center, 2, 1, 1_turns, true, false, false, false );
    const std::array<bool, 25> native_square_coverage = field_coverage( field_fd_blood.id() );
    CHECK( std::count( native_square_coverage.begin(), native_square_coverage.end(), true ) == 25 );
    clear_test_field( field_fd_blood.id() );
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script(
                "assert(services.gameplay.environment.add_field_area("
                "center_position, \"fd_blood\", {radius=2, square=true, hit_player=false}) == 25)",
                sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
    }
    CHECK( here.get_field( corner, field_fd_blood.id() ) != nullptr );
    CHECK( field_coverage( field_fd_blood.id() ) == native_square_coverage );

    run_native_field_effect( field_fd_smoke.id(), center, 2, 1, 1_turns, false, true, false, false );
    const std::array<bool, 25> native_outdoor_coverage = field_coverage( field_fd_smoke.id() );
    const int expected_outdoor = static_cast<int>( std::count(
            native_outdoor_coverage.begin(), native_outdoor_coverage.end(), true ) );
    REQUIRE( expected_outdoor > 0 );
    REQUIRE( expected_outdoor == 12 );
    clear_test_field( field_fd_smoke.id() );
    lua["expected_outdoor"] = expected_outdoor;
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script(
                "assert(services.gameplay.environment.add_field_area("
                "center_position, \"fd_smoke\", {radius=2, outdoor_only=true, hit_player=false}) == "
                "expected_outdoor)",
                sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
    }
    CHECK( here.get_field( center, field_fd_smoke.id() ) == nullptr );
    CHECK( here.get_field( edge, field_fd_smoke.id() ) != nullptr );
    CHECK( field_coverage( field_fd_smoke.id() ) == native_outdoor_coverage );

    run_native_field_effect( field_fd_fire.id(), center, 2, 1, 1_turns, false, false, true, false );
    const std::array<bool, 25> native_indoor_coverage = field_coverage( field_fd_fire.id() );
    const int expected_indoor = static_cast<int>( std::count(
            native_indoor_coverage.begin(), native_indoor_coverage.end(), true ) );
    REQUIRE( expected_indoor > 0 );
    REQUIRE( expected_indoor == 9 );
    clear_test_field( field_fd_fire.id() );
    lua["expected_indoor"] = expected_indoor;
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script(
                "assert(services.gameplay.environment.add_field_area("
                "center_position, \"fd_fire\", {radius=2, indoor_only=true, hit_player=false}) == "
                "expected_indoor)",
                sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
    }
    CHECK( here.get_field( center, field_fd_fire.id() ) != nullptr );
    CHECK( here.get_field( edge, field_fd_fire.id() ) == nullptr );
    CHECK( field_coverage( field_fd_fire.id() ) == native_indoor_coverage );

    if( here.supports_zlevels() ) {
        const int target_z = loaded_adjacent_map_zlevel( here, center );
        REQUIRE( target_z != center.z() );
        const tripoint_bub_ms target_center( center.x(), center.y(), target_z );
        REQUIRE( here.inbounds( target_center ) );
        const tripoint_rel_sm target_grid( target_center.x() / SEEX,
                                           target_center.y() / SEEY, target_z );
        submap *const target_submap = map_meddler::get_submap_at_grid( here, target_grid );
        REQUIRE( target_submap != nullptr );
        const ter_id original_target_terrain = here.ter( target_center );
        REQUIRE( here.ter_set( target_center, ter_t_floor ) );
        on_out_of_scope restore_target_tile( [&]() {
            here.remove_field( target_center, field_fd_smoke.id() );
            here.ter_set( target_center, original_target_terrain );
        } );
        const tripoint_abs_ms target_center_abs = here.get_abs( target_center );
        lua["target_center_position"] = script_tripoint_coord::from_native(
                                            coords::origin::abs, coords::scale::map_square,
                                            target_center_abs.raw() );
        here.remove_field( target_center, field_fd_smoke.id() );
        run_native_field_effect( field_fd_smoke.id(), target_center, 0, 1, 1_turns, false, false, false,
                                 false );
        REQUIRE( here.get_field( target_center, field_fd_smoke.id() ) != nullptr );
        CHECK( here.get_field( center, field_fd_smoke.id() ) == nullptr );
        here.remove_field( target_center, field_fd_smoke.id() );
        {
            cata::lua_platform::detail::callback_scope active_callback( *owner );
            const sol::protected_function_result result = lua.safe_script(
                    "assert(services.gameplay.environment.add_field_area("
                    "target_center_position, \"fd_smoke\", {radius=0, hit_player=false}) == 1)",
                    sol::script_pass_on_error );
            if( !result.valid() ) {
                const sol::error error = result;
                INFO( error.what() );
            }
            REQUIRE( result.valid() );
        }
        CHECK( here.get_field( target_center, field_fd_smoke.id() ) != nullptr );
        CHECK( here.get_field( center, field_fd_smoke.id() ) == nullptr );
        CHECK( map_meddler::get_submap_at_grid( here, target_grid ) == target_submap );
        here.remove_field( target_center, field_fd_smoke.id() );
    }

    center = tripoint_bub_ms( 1, 1, center.z() );
    REQUIRE( here.inbounds( center ) );
    const tripoint_abs_ms edge_center_abs = here.get_abs( center );
    lua["center_position"] = script_tripoint_coord::from_native(
                                 coords::origin::abs, coords::scale::map_square,
                                 edge_center_abs.raw() );
    clear_test_field( field_fd_smoke.id() );
    run_native_field_effect( field_fd_smoke.id(), center, 2, 1, 1_turns, false, false, false, false );
    const std::array<bool, 25> native_edge_coverage = field_coverage( field_fd_smoke.id() );
    const int native_edge_count = static_cast<int>( std::count(
            native_edge_coverage.begin(), native_edge_coverage.end(), true ) );
    REQUIRE( native_edge_count > 0 );
    clear_test_field( field_fd_smoke.id() );
    lua["expected_edge_count"] = native_edge_count;
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script( R"(
            assert(services.gameplay.environment.add_field_area(
                center_position, "fd_smoke", {
                    radius=2, hit_player=false
                }) == expected_edge_count)
        )", sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
    }
    CHECK( field_coverage( field_fd_smoke.id() ) == native_edge_coverage );
    clear_test_field( field_fd_smoke.id() );

    const tripoint_bub_ms far_center( -32767, -32767, center.z() );
    const tripoint_abs_ms far_center_abs = here.get_abs( far_center );
    lua["far_center_position"] = script_tripoint_coord::from_native(
                                     coords::origin::abs, coords::scale::map_square,
                                     far_center_abs.raw() );
    run_native_field_effect( field_fd_smoke.id(), far_center, 0, 1, 1_turns, false, false, false,
                             false );
    const std::array<bool, 25> native_far_coverage = field_coverage( field_fd_smoke.id() );
    CHECK( std::count( native_far_coverage.begin(), native_far_coverage.end(), true ) == 0 );
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script(
                "assert(services.gameplay.environment.add_field_area("
                "far_center_position, \"fd_smoke\", {radius=0, hit_player=false}) == 0)",
                sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
    }
    CHECK( field_coverage( field_fd_smoke.id() ) == native_far_coverage );

    const ter_id original_avatar_terrain = here.ter( avatar_position );
    on_out_of_scope restore_avatar_field_fixture( [&]() {
        here.remove_field( avatar_position, field_fd_web.id() );
        get_avatar().remove_effect( effect_webbed );
        here.ter_set( avatar_position, original_avatar_terrain );
    } );
    here.ter_set( avatar_position, ter_t_floor );
    lua["field_avatar_position"] = script_tripoint_coord::from_native(
                                       coords::origin::abs, coords::scale::map_square,
                                       here.get_abs( avatar_position ).raw() );

    run_native_field_effect( field_fd_web.id(), avatar_position, 0, 3, 17_turns, false, false, false,
                             true );
    const field_entry *native_default_hit = here.get_field( avatar_position, field_fd_web.id() );
    REQUIRE( native_default_hit != nullptr );
    const int native_default_intensity = native_default_hit->get_field_intensity();
    CHECK( native_default_intensity == 2 );
    CHECK( get_avatar().has_effect( effect_webbed ) );
    here.remove_field( avatar_position, field_fd_web.id() );
    get_avatar().remove_effect( effect_webbed );
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script( R"(
            assert(services.gameplay.environment.add_field_area(
                field_avatar_position, "fd_web", {
                    radius=0, intensity=3, age=services.time.duration(17, "turn")
                }) == 1)
        )", sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
    }
    const field_entry *platform_default_hit = here.get_field( avatar_position, field_fd_web.id() );
    REQUIRE( platform_default_hit != nullptr );
    const int platform_default_intensity = platform_default_hit->get_field_intensity();
    CHECK( platform_default_intensity == native_default_intensity );
    CHECK( get_avatar().has_effect( effect_webbed ) );
    here.remove_field( avatar_position, field_fd_web.id() );
    get_avatar().remove_effect( effect_webbed );

    run_native_field_effect( field_fd_web.id(), avatar_position, 0, 3, 17_turns, false, false, false,
                             false );
    const field_entry *native_no_hit = here.get_field( avatar_position, field_fd_web.id() );
    REQUIRE( native_no_hit != nullptr );
    const int native_no_hit_intensity = native_no_hit->get_field_intensity();
    CHECK( native_no_hit_intensity == 3 );
    CHECK_FALSE( get_avatar().has_effect( effect_webbed ) );
    here.remove_field( avatar_position, field_fd_web.id() );
    {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script( R"(
            assert(services.gameplay.environment.add_field_area(
                field_avatar_position, "fd_web", {
                    radius=0, intensity=3, age=services.time.duration(17, "turn"),
                    hit_player=false
                }) == 1)
        )", sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
    }
    const field_entry *platform_no_hit = here.get_field( avatar_position, field_fd_web.id() );
    REQUIRE( platform_no_hit != nullptr );
    const int platform_no_hit_intensity = platform_no_hit->get_field_intensity();
    CHECK( platform_no_hit_intensity == native_no_hit_intensity );
    CHECK_FALSE( get_avatar().has_effect( effect_webbed ) );
    CHECK( platform_default_intensity < platform_no_hit_intensity );
}

#endif // CATA_ENABLE_LUA_PLATFORM
