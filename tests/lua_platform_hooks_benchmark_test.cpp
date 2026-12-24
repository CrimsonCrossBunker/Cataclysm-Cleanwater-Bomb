#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character_id.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/debug.h"
#include "domains/systems/messages.h"
#include "domains/systems/path_info.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_platform_test_support.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "sim/world/world_runtime.h"

#if defined(__SANITIZE_THREAD__)
    #define CATA_TEST_HAS_TSAN 1
#elif defined(__has_feature)
    #if __has_feature( thread_sanitizer )
        #define CATA_TEST_HAS_TSAN 1
    #endif
#endif

namespace
{

namespace platform = cata::lua_platform;

struct hook_bench_session {
    platform_lua_test_directory temp;
    std::string old_savedir;
    WORLD *old_world = nullptr;
    time_point old_turn = calendar::turn_zero;
    std::shared_ptr<void> old_domain_slot;
    WORLD isolated_world;

    hook_bench_session() :
        old_savedir( PATH_INFO::savedir() ),
        old_world( world_generator != nullptr ? world_generator->current_world : nullptr ),
        old_turn( calendar::turn ),
        old_domain_slot( g != nullptr ?
                         g->runtime().domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry ) :
                         nullptr ),
        isolated_world( temp.root.filename().u8string() + "_hooks_bench" ) {
        REQUIRE( g != nullptr );
        REQUIRE( world_generator != nullptr );
        platform::shutdown();
        clear_avatar();
        clear_map_without_vision();
        ccb::domains::character::setID( get_avatar(), character_id( 4799 ), true );
        PATH_INFO::set_savedir( temp.root.u8string() + "/" );
        world_generator->current_world = &isolated_world;
        g->runtime().set_current_world( &isolated_world );
        REQUIRE( std::filesystem::create_directory(
                     isolated_world.folder_path().get_unrelative_path() ) );
    }

    ~hook_bench_session() {
        if( g != nullptr ) {
            g->runtime().set_domain_slot(
                ccb::sim::WorldDomainSlot::lua_hook_registry, old_domain_slot );
        }
        platform::shutdown();
        if( world_generator != nullptr ) {
            world_generator->current_world = old_world;
        }
        if( g != nullptr ) {
            g->runtime().set_current_world( old_world );
        }
        PATH_INFO::set_savedir( old_savedir );
        calendar::turn = old_turn;
        Messages::clear_messages();
        clear_avatar();
    }
};

} // namespace

TEST_CASE( "lua_platform_hooks_dispatch_latency_benchmark",
           "[.][hooks_bench][lua][platform]" )
{
    hook_bench_session session;
    const platform_lua_test_directory base_dir;
    const platform_lua_test_directory over_dir;

    base_dir.write( std::filesystem::u8path( "mod.lua" ), R"lua(
local ccb = require("ccb")
return ccb.ModDefinition {
    id = "bench_base",
    name = "Hook Benchmark Base",
    version = "0.1.0",
    dependencies = {},
}
)lua" );
    base_dir.write( std::filesystem::u8path( "main.lua" ), R"lua(
local hooks = require("ccb_hooks")

hooks.define {
    id = "bench_base:fast.add",
    kind = "action",
    params = { x = "int" },
    run = function(p)
        return p.x + 1
    end,
}

hooks.define {
    id = "bench_base:fast.query",
    kind = "query",
    params = { x = "int" },
    run = function(p)
        return p.x * 2
    end,
}

hooks.define {
    id = "bench_base:cross.add",
    kind = "action",
    params = { x = "int" },
    run = function(p)
        return p.x + 1
    end,
}

local fast_params = { x = 41 }
local cross_params = { x = 41 }

function bench_run_fast(iters)
    local acc = 0
    for i = 1, iters do
        acc = acc + hooks.call("bench_base:fast.add", fast_params)
    end
    return acc
end

function bench_run_query(iters)
    local acc = 0
    for i = 1, iters do
        acc = acc + hooks.query("bench_base:fast.query", fast_params)
    end
    return acc
end

function bench_run_cross(iters)
    local acc = 0
    for i = 1, iters do
        acc = acc + hooks.call("bench_base:cross.add", cross_params)
    end
    return acc
end
)lua" );

    over_dir.write( std::filesystem::u8path( "mod.lua" ), R"lua(
local ccb = require("ccb")
return ccb.ModDefinition {
    id = "bench_overlay",
    name = "Hook Benchmark Overlay",
    version = "0.1.0",
    dependencies = { "bench_base" },
}
)lua" );
    over_dir.write( std::filesystem::u8path( "main.lua" ), R"lua(
local hooks = require("ccb_hooks")

hooks.override("bench_base:cross.add", {
    run = function(p)
        return p.x + 2
    end,
})
)lua" );

    std::string error;
    REQUIRE( platform::prepare_mods( {
        {
            "bench_base", base_dir.root, base_dir.root / "main.lua",
            platform::mod_source_type::mod
        },
        {
            "bench_overlay", over_dir.root, over_dir.root / "main.lua",
            platform::mod_source_type::mod
        },
    }, error ) );
    INFO( error );
    REQUIRE( platform::apply_prepared_content( error ) );
    REQUIRE( platform::validate_finalized_prepared_content( error ) );
    platform::commit_prepared_mods();
    const restore_on_out_of_scope<bool> restore_test_mode( test_mode );
    const restore_on_out_of_scope<bool> restore_debug_mode( debug_mode );
    test_mode = false;
    debug_mode = false;
    platform::runtime_world_ready( true, &g->runtime() );

    const std::shared_ptr<platform::runtime> base_rt =
        platform::detail::find_active_runtime( "bench_base" );
    REQUIRE( base_rt );
    REQUIRE( base_rt->hook_registry );
    REQUIRE( base_rt->hook_registry->is_frozen() );

    const platform::ResolvedHook *fast_hook =
        base_rt->hook_registry->find_by_id( "bench_base:fast.add" );
    const platform::ResolvedHook *query_hook =
        base_rt->hook_registry->find_by_id( "bench_base:fast.query" );
    const platform::ResolvedHook *cross_hook =
        base_rt->hook_registry->find_by_id( "bench_base:cross.add" );
    REQUIRE( fast_hook != nullptr );
    REQUIRE( query_hook != nullptr );
    REQUIRE( cross_hook != nullptr );
    CHECK( base_rt->hook_registry->is_single_state_for( *fast_hook, "bench_base" ) );
    CHECK( base_rt->hook_registry->is_single_state_for( *query_hook, "bench_base" ) );
    CHECK_FALSE( base_rt->hook_registry->is_single_state_for( *cross_hook, "bench_base" ) );

    const sol::protected_function fast_fn = ( *base_rt->lua )["bench_run_fast"];
    const sol::protected_function query_fn = ( *base_rt->lua )["bench_run_query"];
    const sol::protected_function cross_fn = ( *base_rt->lua )["bench_run_cross"];
    REQUIRE( fast_fn.valid() );
    REQUIRE( query_fn.valid() );
    REQUIRE( cross_fn.valid() );

    REQUIRE( fast_fn( 10000 ).get<std::int64_t>() == 420000 );
    REQUIRE( query_fn( 10000 ).get<std::int64_t>() == 820000 );
    REQUIRE( cross_fn( 2000 ).get<std::int64_t>() == 86000 );

    constexpr std::int64_t fast_iters = 200000;
    constexpr std::int64_t cross_iters = 50000;

    const auto fast_t0 = std::chrono::steady_clock::now();
    const sol::protected_function_result fast_res = fast_fn( fast_iters );
    const auto fast_t1 = std::chrono::steady_clock::now();
    REQUIRE( fast_res.valid() );
    REQUIRE( fast_res.get<std::int64_t>() == fast_iters * 42 );

    const auto query_t0 = std::chrono::steady_clock::now();
    const sol::protected_function_result query_res = query_fn( fast_iters );
    const auto query_t1 = std::chrono::steady_clock::now();
    REQUIRE( query_res.valid() );
    REQUIRE( query_res.get<std::int64_t>() == fast_iters * 82 );

    const auto cross_t0 = std::chrono::steady_clock::now();
    const sol::protected_function_result cross_res = cross_fn( cross_iters );
    const auto cross_t1 = std::chrono::steady_clock::now();
    REQUIRE( cross_res.valid() );
    REQUIRE( cross_res.get<std::int64_t>() == cross_iters * 43 );

    const double same_state_us =
        std::chrono::duration<double, std::micro>( fast_t1 - fast_t0 ).count() /
        static_cast<double>( fast_iters );
    const double same_query_us =
        std::chrono::duration<double, std::micro>( query_t1 - query_t0 ).count() /
        static_cast<double>( fast_iters );
    const double cross_state_us =
        std::chrono::duration<double, std::micro>( cross_t1 - cross_t0 ).count() /
        static_cast<double>( cross_iters );

    std::cout << "[hooks_bench] same-state call: " << same_state_us
              << " us/call (target <= 0.3 us), same-state query: " << same_query_us
              << " us/call (target <= 0.3 us), cross-state dispatch: " << cross_state_us
              << " us/call (target <= 3.0 us)\n";
    UNSCOPED_INFO( "same-state call us/call: " << same_state_us
                   << ", same-state query us/call: " << same_query_us
                   << ", cross-state us/call: " << cross_state_us );

    CHECK( same_state_us > 0.0 );
    CHECK( same_query_us > 0.0 );
    CHECK( cross_state_us > 0.0 );
    CHECK( same_state_us < cross_state_us );
    CHECK( same_query_us < cross_state_us );
    if( same_state_us > 0.3 ) {
        WARN( "same-state call fast-path exceeded 0.3 us Release target: "
              << same_state_us << " us" );
    }
    if( same_query_us > 0.3 ) {
        WARN( "same-state query fast-path exceeded 0.3 us Release target: "
              << same_query_us << " us" );
    }
    if( cross_state_us > 3.0 ) {
        WARN( "cross-state dispatch exceeded 3.0 us Release target: "
              << cross_state_us << " us" );
    }

#if defined(CATCH_CONFIG_ENABLE_BENCHMARKING)
    BENCHMARK( "hooks_same_state_fast_path_x1000" ) {
        return fast_fn( 1000 ).get<std::int64_t>();
    };
    BENCHMARK( "hooks_same_state_query_fast_path_x1000" ) {
        return query_fn( 1000 ).get<std::int64_t>();
    };
    BENCHMARK( "hooks_cross_state_dispatch_x1000" ) {
        return cross_fn( 1000 ).get<std::int64_t>();
    };
#endif
}

TEST_CASE( "lua_platform_incremental_gc_turn_pause_and_determinism",
           "[lua_platform][gc]" )
{
    const auto run_stress = []( int &kb_at_100_out, int &final_kb_out,
                                double &max_gc_step_ms_out ) -> std::int64_t {
        hook_bench_session session;
        const platform_lua_test_directory mod_dir;
        mod_dir.write( std::filesystem::u8path( "mod.lua" ), R"lua(
local ccb = require("ccb")
return ccb.ModDefinition {
    id = "gc_stress",
    name = "Incremental GC Stress",
    version = "0.1.0",
    dependencies = {},
}
)lua" );
        mod_dir.write( std::filesystem::u8path( "main.lua" ), R"lua(
local ring = {}
local checksum = 0

function gc_stress_turn(turn)
    local acc = 0
    for i = 1, 1500 do
        local entry = {
            t = turn,
            idx = i,
            tag = "gc_" .. tostring(turn) .. "_" .. tostring(i % 97),
        }
        acc = (acc + entry.idx + #entry.tag) % 1000003
    end
    local slot = ((turn - 1) % 64) + 1
    ring[slot] = { turn = turn, acc = acc }
    checksum = (checksum * 131 + acc + #ring) % 2147483647
    return checksum
end
)lua" );

        std::string error;
        REQUIRE( platform::prepare_mods( {
            {
                "gc_stress", mod_dir.root, mod_dir.root / "main.lua",
                platform::mod_source_type::mod
            },
        }, error ) );
        INFO( error );
        REQUIRE( platform::apply_prepared_content( error ) );
        REQUIRE( platform::validate_finalized_prepared_content( error ) );
        platform::commit_prepared_mods();

        const restore_on_out_of_scope<bool> restore_test_mode( test_mode );
        const restore_on_out_of_scope<bool> restore_debug_mode( debug_mode );
        test_mode = false;
        debug_mode = false;
        platform::runtime_world_ready( true, &g->runtime() );

        const std::shared_ptr<platform::runtime> rt =
            platform::detail::find_active_runtime( "gc_stress" );
        REQUIRE( rt );
        REQUIRE( rt->lua );
        lua_State *const lua = rt->lua->lua_state();
        REQUIRE( lua_gc( lua, LUA_GCISRUNNING ) == 1 );
        REQUIRE( lua_gc( lua, LUA_GCINC, 0, 0, 0 ) == LUA_GCINC );

        const sol::protected_function turn_fn = ( *rt->lua )["gc_stress_turn"];
        REQUIRE( turn_fn.valid() );

        std::int64_t final_checksum = 0;
        double max_gc_step_ms = 0.0;
        double max_full_turn_ms = 0.0;
        int kb_at_100 = 0;
        int final_kb = 0;
        for( int turn = 1; turn <= 500; ++turn ) {
            const auto full_t0 = std::chrono::steady_clock::now();
            const sol::protected_function_result res = turn_fn( turn );
            REQUIRE( res.valid() );
            final_checksum = res.get<std::int64_t>();
            calendar::turn += 1_turns;
            const auto gc_t0 = std::chrono::steady_clock::now();
            platform::on_turn();
            const auto turn_end = std::chrono::steady_clock::now();
            const double gc_step_ms = std::chrono::duration<double, std::milli>(
                                          turn_end - gc_t0 ).count();
            const double full_turn_ms = std::chrono::duration<double, std::milli>(
                                            turn_end - full_t0 ).count();
            max_gc_step_ms = std::max( max_gc_step_ms, gc_step_ms );
            max_full_turn_ms = std::max( max_full_turn_ms, full_turn_ms );
            if( turn == 100 ) {
                kb_at_100 = lua_gc( lua, LUA_GCCOUNT );
            }
            if( turn == 500 ) {
                final_kb = lua_gc( lua, LUA_GCCOUNT );
            }
        }
        kb_at_100_out = kb_at_100;
        final_kb_out = final_kb;
        max_gc_step_ms_out = max_gc_step_ms;
        // Also verify resume_world_ready_for_tests + runtime_step_incremental_gc auto-configures LUA_GCINC.
        rt->gc_inc_configured = false;
        platform::resume_world_ready_for_tests( &g->runtime() );
        platform::runtime_step_incremental_gc();
        CHECK( rt->gc_inc_configured );
        CHECK( lua_gc( lua, LUA_GCINC, 0, 0, 0 ) == LUA_GCINC );
#if defined(CATA_TEST_HAS_TSAN)
        constexpr double full_turn_budget_ms = 120.0;
#else
        constexpr double full_turn_budget_ms = 30.0;
#endif
        INFO( "max_full_turn_ms=" << max_full_turn_ms );
        CHECK( max_full_turn_ms < full_turn_budget_ms );
        return final_checksum;
    };

    int kb_100_a = 0;
    int kb_500_a = 0;
    double max_step_ms_a = 0.0;
    const std::int64_t checksum_a = run_stress( kb_100_a, kb_500_a, max_step_ms_a );

    int kb_100_b = 0;
    int kb_500_b = 0;
    double max_step_ms_b = 0.0;
    const std::int64_t checksum_b = run_stress( kb_100_b, kb_500_b, max_step_ms_b );

    INFO( "kb_100_a=" << kb_100_a << " kb_500_a=" << kb_500_a
          << " max_step_ms_a=" << max_step_ms_a
          << " kb_100_b=" << kb_100_b << " kb_500_b=" << kb_500_b
          << " max_step_ms_b=" << max_step_ms_b );
#if defined(CATA_TEST_HAS_TSAN)
    constexpr double max_step_budget_ms = 50.0;
#else
    constexpr double max_step_budget_ms = 10.0;
#endif
    CHECK( max_step_ms_a < max_step_budget_ms );
    CHECK( max_step_ms_b < max_step_budget_ms );
    CHECK( kb_500_a < 4 * kb_100_a + 2048 );
    CHECK( kb_500_b < 4 * kb_100_b + 2048 );
    CHECK( checksum_a == checksum_b );
}

#endif // CATA_ENABLE_LUA_PLATFORM
