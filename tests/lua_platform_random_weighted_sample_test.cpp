#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstddef>
#include <cstdint>
#include <memory>
#include <numeric>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_id.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/rng.h"
#include "domains/systems/weighted_list.h"
#include "game.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"

TEST_CASE( "lua_platform_weighted_index_matches_native_weighted_list_draws",
           "[lua][platform][random_range][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    struct restore_rng {
        cata_default_random_engine saved = rng_get_engine(); // NOLINT(cata-determinism)
        ~restore_rng() {
            rng_get_engine() = saved;
        }
    } rng_scope;

    std::vector<std::vector<int>> weight_cases = {
        { 2, 0, 3, -1, 1 }, { 0, 7, -1 }, { 0, -2 }, {}
    };
    std::vector<int> long_weights( 1025, 0 );
    long_weights.back() = 1;
    weight_cases.push_back( long_weights );
    constexpr unsigned int seed = 58165;
    std::vector<std::int64_t> expected_picks;
    std::vector<int> expected_next_draws;
    rng_set_engine_seed( seed );
    for( const std::vector<int> &weights : weight_cases ) {
        weighted_int_list<std::size_t> native_entries;
        for( std::size_t index = 0; index < weights.size(); ++index ) {
            native_entries.add( index + 1, weights[index] );
        }
        const std::size_t *picked = native_entries.pick( rng_bits() );
        expected_picks.push_back( picked == nullptr ? -1 :
                                  static_cast<std::int64_t>( *picked ) );
        expected_next_draws.push_back( rng( -100, 100 ) );
    }
    const int expected_draw_after_rejected_total = rng( -100, 100 );

    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math, sol::lib::table );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "weighted_index", 4905, lua );
    const on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    lua["ccb"] = ccb;
    const sol::protected_function_result installed = lua.safe_script( R"(
local random = ccb.services.random
local cases = { { 2, 0, 3, -1, 1 }, { 0, 7, -1 }, { 0, -2 }, {} }
local long_weights = {}
for index = 1, 1025 do long_weights[index] = 0 end
long_weights[1025] = 1
cases[#cases + 1] = long_weights
picks, following_draws = {}, {}
ccb.runtime.handler("check_weighted_index", function()
    for index, weights in ipairs(cases) do
        picks[index] = random.weighted_index(weights) or -1
        following_draws[index] = random.native_int(-100, 100)
    end
    assert(not pcall(random.weighted_index, { 2147483647, 1 }))
    rejected_total_next_draw = random.native_int(-100, 100)
    done = true
end)
ccb.runtime.on("world_ready", "check_weighted_index")
)" );
    REQUIRE( installed.valid() );
    rng_set_engine_seed( seed );
    runtime_world_ready( true );
    CHECK( lua["done"].get_or( false ) );

    const sol::table actual_picks = lua["picks"];
    const sol::table actual_next_draws = lua["following_draws"];
    for( std::size_t index = 0; index < weight_cases.size(); ++index ) {
        CHECK( actual_picks.get<std::int64_t>( index + 1 ) == expected_picks[index] );
        CHECK( actual_next_draws.get<int>( index + 1 ) == expected_next_draws[index] );
    }
    CHECK( lua["rejected_total_next_draw"].get<int>() == expected_draw_after_rejected_total );
    const sol::protected_function_result outside_callback = lua.safe_script(
            "return pcall(ccb.services.random.weighted_index, {1})" );
    REQUIRE( outside_callback.valid() );
    CHECK_FALSE( outside_callback.get<bool>() );
}

TEST_CASE( "lua_platform_weighted_range_rows_keep_native_random_call_order",
           "[lua][platform][random_range][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    struct restore_rng {
        cata_default_random_engine saved = rng_get_engine(); // NOLINT(cata-determinism)
        ~restore_rng() {
            rng_get_engine() = saved;
        }
    } rng_scope;

    const std::vector<std::pair<int, int>> ranges = {
        { 2, 5 }, { -3, -1 }, { 8, 6 }
    };
    constexpr unsigned int seed = 37791;
    rng_set_engine_seed( seed );
    std::vector<int> expected_weights;
    expected_weights.reserve( ranges.size() );
    for( const std::pair<int, int> &range : ranges ) {
        expected_weights.push_back( rng( range.first, range.second ) );
    }
    weighted_int_list<std::size_t> native_entries;
    for( std::size_t index = 0; index < expected_weights.size(); ++index ) {
        native_entries.add( index + 1, expected_weights[index] );
    }
    const std::size_t *picked = native_entries.pick( rng_bits() );
    const std::int64_t expected_pick = picked == nullptr ? -1 :
                                       static_cast<std::int64_t>( *picked );
    const int expected_following_draw = rng( -100, 100 );

    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math, sol::lib::table );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "weighted_ranges", 4906, lua );
    const on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    lua["ccb"] = ccb;
    const sol::protected_function_result installed = lua.safe_script( R"(
local random = ccb.services.random
ccb.runtime.handler("check_weighted_ranges", function()
    local weights = {
        random.native_int(2, 5),
        random.native_int(-3, -1),
        random.native_int(6, 8),
    }
    range_pick = random.weighted_index(weights) or -1
    range_following_draw = random.native_int(-100, 100)
    done = true
end)
ccb.runtime.on("world_ready", "check_weighted_ranges")
)" );
    REQUIRE( installed.valid() );
    rng_set_engine_seed( seed );
    runtime_world_ready( true );
    CHECK( lua["done"].get_or( false ) );
    CHECK( lua["range_pick"].get<std::int64_t>() == expected_pick );
    CHECK( lua["range_following_draw"].get<int>() == expected_following_draw );
}

TEST_CASE( "lua_platform_sample_range_matches_native_draw_order_and_state",
           "[lua][platform][random_range][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    struct restore_rng {
        cata_default_random_engine saved = rng_get_engine(); // NOLINT(cata-determinism)
        ~restore_rng() {
            rng_get_engine() = saved;
        }
    } rng_scope;

    const bool replace = GENERATE( false, true );
    const unsigned int seed = replace ? 58164 : 58163;
    const std::vector<std::string> names = {
        "sample_range_a", "sample_range_b", "sample_range_c", "sample_range_d"
    };
    rng_set_engine_seed( seed );
    std::vector<int> expected_samples;
    expected_samples.reserve( names.size() );
    if( replace ) {
        for( std::size_t index = 0; index < names.size(); ++index ) {
            expected_samples.push_back( rng( -2, 4 ) );
        }
    } else {
        std::vector<int> pool( 7 );
        std::iota( pool.begin(), pool.end(), -2 );
        for( std::size_t index = 0; index < names.size(); ++index ) {
            const std::size_t swap_index = static_cast<std::size_t>(
                                               rng( static_cast<int>( index ), static_cast<int>( pool.size() - 1 ) ) );
            std::swap( pool[index], pool[swap_index] );
            expected_samples.push_back( pool[index] );
        }
    }
    const int expected_next_draw = rng( -100, 100 );

    clear_active_runtimes();
    avatar platform_actor;
    if( g != nullptr ) {
        platform_actor.bind_world( &g->runtime() );
    }
    platform_actor.normalize();
    ccb::domains::character::setID( platform_actor,  character_id( 4911 ), true );
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math, sol::lib::table );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "sample_range_semantics", 4912, lua );
    const on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    lua["ccb"] = ccb;
    lua["sample_replace"] = replace;
    lua.set_function( "sample_handle", [&]() {
        return game_handle::from_creature(
                   platform_actor, { "avatar", 4911, 0, 0, 0, {} },
                   owner->handle_runtime(), cata::lua_platform::detail::runtime_world_generation_storage() );
    } );
    const sol::protected_function_result installed = lua.safe_script( R"(
local services = ccb.services
ccb.runtime.handler("sample_range", function()
    local sample_actor = sample_handle()
    local samples = {}
    if sample_replace then
        for index = 1, 4 do
            samples[index] = services.random.native_int(-2, 4)
        end
    else
        local values = {}
        for value = -2, 4 do
            values[#values + 1] = value
        end
        for index = 1, 4 do
            local swap_index = services.random.native_int(index - 1, #values - 1) + 1
            values[index], values[swap_index] = values[swap_index], values[index]
            samples[index] = values[index]
        end
    end
    for index, name in ipairs({
        "sample_range_a", "sample_range_b", "sample_range_c", "sample_range_d"
    }) do
        local result = services.variables.set(sample_actor, name, samples[index])
        assert(result.ok, result.error and result.error.code)
    end
    done = true
end)
ccb.runtime.on("world_ready", "sample_range")
)" );
    REQUIRE( installed.valid() );
    rng_set_engine_seed( seed );
    runtime_world_ready( true );
    REQUIRE( lua["done"].get_or( false ) );

    std::vector<int> actual_samples;
    actual_samples.reserve( names.size() );
    for( const std::string &name : names ) {
        actual_samples.push_back( static_cast<int>( platform_actor.get_value( name ).dbl() ) );
    }
    CHECK( actual_samples == expected_samples );
    if( !replace ) {
        CHECK( std::set<int>( actual_samples.begin(), actual_samples.end() ).size() == 4 );
    }
    CHECK( rng( -100, 100 ) == expected_next_draw );
}

#endif
