#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character_id.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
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

namespace
{

namespace platform = cata::lua_platform;

std::filesystem::path fixture_mod_dir( const std::string &name )
{
    const std::filesystem::path candidate =
        PATH_INFO::base_path().get_unrelative_path() / "tests" / "data" / name;
    if( std::filesystem::exists( candidate ) ) {
        return candidate;
    }
    return std::filesystem::path( __FILE__ ).parent_path() / "data" / name;
}

platform::mod_source load_fixture_source( const std::string &name )
{
    const std::filesystem::path root = fixture_mod_dir( name );
    platform::mod_definition def;
    std::string error;
    const bool ok = platform::read_mod_definition( root, def, error );
    INFO( error );
    REQUIRE( ok );
    return platform::mod_source {
        def.id,
        root,
        root / def.entry,
        platform::mod_source_type::mod
    };
}

struct hook_err_session {
    platform_lua_test_directory temp;
    std::string old_savedir;
    WORLD *old_world = nullptr;
    time_point old_turn = calendar::turn_zero;
    std::shared_ptr<void> old_domain_slot;
    WORLD isolated_world;

    explicit hook_err_session( const std::string &world_suffix ) :
        old_savedir( PATH_INFO::savedir() ),
        old_world( world_generator != nullptr ? world_generator->current_world : nullptr ),
        old_turn( calendar::turn ),
        old_domain_slot( g != nullptr ?
                         g->runtime().domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry ) :
                         nullptr ),
        isolated_world( temp.root.filename().u8string() + "_" + world_suffix ) {
        REQUIRE( g != nullptr );
        REQUIRE( world_generator != nullptr );
        platform::shutdown();
        clear_avatar();
        clear_map_without_vision();
        ccb::domains::character::setID( get_avatar(), character_id( 4702 ), true );
        PATH_INFO::set_savedir( temp.root.u8string() + "/" );
        world_generator->current_world = &isolated_world;
        g->runtime().set_current_world( &isolated_world );
        REQUIRE( std::filesystem::create_directory(
                     isolated_world.folder_path().get_unrelative_path() ) );
    }

    ~hook_err_session() {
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

    void load_world( const std::vector<platform::mod_source> &sources ) {
        platform::shutdown();
        g->runtime().set_domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry, {} );
        std::string error;
        const bool prepared = platform::prepare_mods( sources, error );
        INFO( error );
        REQUIRE( prepared );
        const bool applied = platform::apply_prepared_content( error );
        INFO( error );
        REQUIRE( applied );
        const bool finalized = platform::validate_finalized_prepared_content( error );
        INFO( error );
        REQUIRE( finalized );
        platform::commit_prepared_mods();
        platform::runtime_world_ready( true, &g->runtime() );
    }
};

void exec_lua_ok( const platform::runtime &rt, const std::string &code )
{
    const sol::protected_function_result res = rt.lua->script( code, sol::script_pass_on_error );
    if( !res.valid() ) {
        const sol::error err = res;
        FAIL( err.what() );
    }
}

void prepare_expect_failure( const std::string &mod_id, const std::string &script_body,
                             const std::string &expected_substr )
{
    platform::shutdown();
    const platform_lua_test_directory mod_dir;
    mod_dir.write( std::filesystem::u8path( "main.lua" ), script_body );
    std::string error;
    const bool ok = platform::prepare_mods( {
        { mod_id, mod_dir.root, mod_dir.root / "main.lua" }
    }, error );
    CHECK_FALSE( ok );
    CHECK( error.find( expected_substr ) != std::string::npos );
}

} // namespace

TEST_CASE( "lua_platform_hooks_depth_freeze_and_purity_enforcement",
           "[lua][platform][hooks]" )
{
    hook_err_session session( "err_runtime" );
    const platform::mod_source base = load_fixture_source( "hook_cap_base" );
    const platform::mod_source overlay = load_fixture_source( "hook_cap_overlay" );

    SECTION( "same_state_fast_path_depth_and_purity" ) {
        session.load_world( { base } );
        const std::shared_ptr<platform::runtime> base_rt =
            platform::detail::find_active_runtime( "hook_cap_base" );
        REQUIRE( base_rt );

        exec_lua_ok( *base_rt, R"lua(
            local ccb = require("ccb")
            local hooks = require("ccb_hooks")

            assert(hooks.call("hook_cap_base:cap.ping", { remaining = 63 }) == 63)

            local ok_depth, err_depth = pcall(hooks.call, "hook_cap_base:cap.ping", { remaining = 64 })
            assert(not ok_depth)
            local s_depth = tostring(err_depth)
            assert(s_depth:find("64", 1, true) ~= nil)
            assert(s_depth:find("hook_cap_base:cap.ping -> hook_cap_base:cap.ping", 1, true) ~= nil)

            local ok_def, err_def = pcall(hooks.define, {
                id = "hook_cap_base:cap.late_def",
                kind = "action",
                params = {},
                run = function() end,
            })
            assert(not ok_def and tostring(err_def):find("hooks_frozen", 1, true) ~= nil)

            local ok_ov, err_ov = pcall(hooks.override, "hook_cap_base:cap.compute", {
                run = function() return 0 end,
            })
            assert(not ok_ov and tostring(err_ov):find("hooks_frozen", 1, true) ~= nil)

            local ok_wr, err_wr = pcall(hooks.wrap, "hook_cap_base:cap.compute", function(next_fn, p)
                return next_fn(p)
            end)
            assert(not ok_wr and tostring(err_wr):find("hooks_frozen", 1, true) ~= nil)

            local ok_on, err_on = pcall(hooks.on, "hook_cap_base:cap.on_event", function() end)
            assert(not ok_on and tostring(err_on):find("hooks_frozen", 1, true) ~= nil)

            local ok_rng, err_rng = pcall(hooks.query, "hook_cap_base:cap.impure_rng_query", {})
            assert(not ok_rng and tostring(err_rng):find("impure", 1, true) ~= nil)

            local ok_wrt, err_wrt = pcall(hooks.query, "hook_cap_base:cap.impure_write_query", {})
            assert(not ok_wrt and tostring(err_wrt):find("impure", 1, true) ~= nil)

            local ok_when, err_when = pcall(hooks.query, "hook_cap_base:cap.impure_when_action", {})
            assert(not ok_when and tostring(err_when):find("impure", 1, true) ~= nil)

            local ok_sched, err_sched = pcall(hooks.query, "hook_cap_base:cap.impure_schedule_query", {})
            assert(not ok_sched and tostring(err_sched):find("pure", 1, true) ~= nil)

            local ok_msg, err_msg = pcall(hooks.query, "hook_cap_base:cap.impure_message_query", {})
            assert(not ok_msg and tostring(err_msg):find("impure", 1, true) ~= nil)

            local ok_sran, err_sran = pcall(hooks.query, "hook_cap_base:cap.impure_snippet_random_query", {})
            assert(not ok_sran and tostring(err_sran):find("impure", 1, true) ~= nil)

            local ok_sexp, err_sexp = pcall(hooks.query, "hook_cap_base:cap.impure_snippet_expand_query", {})
            assert(not ok_sexp and tostring(err_sexp):find("impure", 1, true) ~= nil)

            local ok_not, err_not = pcall(hooks.query, "hook_cap_base:cap.impure_notice_query", {})
            assert(not ok_not and tostring(err_not):find("impure", 1, true) ~= nil)

            assert(hooks.query("hook_cap_base:cap.pure_readonly_query", {}) == true)

            assert(ccb.state.world.get("illegal") == nil)
        )lua" );
        CHECK_FALSE( base_rt->hook_registry->is_pure_query_active() );
        CHECK( base_rt->hook_registry->current_depth() == 0 );
    }

    SECTION( "cross_state_ping_pong_depth_and_purity" ) {
        session.load_world( { base, overlay } );
        const std::shared_ptr<platform::runtime> base_rt =
            platform::detail::find_active_runtime( "hook_cap_base" );
        const std::shared_ptr<platform::runtime> overlay_rt =
            platform::detail::find_active_runtime( "hook_cap_overlay" );
        REQUIRE( base_rt );
        REQUIRE( overlay_rt );

        exec_lua_ok( *base_rt, R"lua(
            local hooks = require("ccb_hooks")
            local ok_ping, err_ping = pcall(hooks.call, "hook_cap_base:cap.cross_a", { remaining = 64 })
            assert(not ok_ping)
            local s_ping = tostring(err_ping)
            assert(s_ping:find("64", 1, true) ~= nil)
            assert(s_ping:find("hook_cap_base:cap.cross_a", 1, true) ~= nil)
            assert(s_ping:find("hook_cap_overlay:cap.cross_b", 1, true) ~= nil)
        )lua" );

        exec_lua_ok( *overlay_rt, R"lua(
            local hooks = require("ccb_hooks")
            local ok_rng, err_rng = pcall(hooks.query, "hook_cap_base:cap.impure_rng_query", {})
            assert(not ok_rng and tostring(err_rng):find("impure", 1, true) ~= nil)

            local ok_wrt, err_wrt = pcall(hooks.query, "hook_cap_base:cap.impure_write_query", {})
            assert(not ok_wrt and tostring(err_wrt):find("impure", 1, true) ~= nil)
        )lua" );

        CHECK_FALSE( base_rt->hook_registry->is_pure_query_active() );
        CHECK( base_rt->hook_registry->current_depth() == 0 );
    }
}

TEST_CASE( "lua_platform_hooks_registration_prefix_schema_and_pre_freeze_errors",
           "[lua][platform][hooks]" )
{
    hook_err_session session( "err_reg" );

    prepare_expect_failure( "alpha_mod", R"lua(
        local hooks = require("ccb_hooks")
        hooks.define {
            id = "other_mod:ns.act",
            kind = "action",
            params = {},
            run = function() end,
        }
    )lua", "does not match defining mod prefix" );

    for( const std::string &bad_id : std::vector<std::string> {
        "nocolon",
        "alpha_mod:single",
        "Alpha_Mod:ns.act",
        "alpha_mod:a:b.c",
        "alpha_mod:ns.act.",
    } ) {
        prepare_expect_failure( "alpha_mod", std::string( R"lua(
            local hooks = require("ccb_hooks")
            hooks.define {
                id = ")lua" ) + bad_id + R"lua(",
                kind = "action",
                params = {},
                run = function() end,
            }
        )lua", "invalid hook id" );
    }

    prepare_expect_failure( "alpha_mod", R"lua(
        local hooks = require("ccb_hooks")
        hooks.define {
            id = "alpha_mod:ns.no_params",
            kind = "action",
            run = function() end,
        }
    )lua", "params" );

    prepare_expect_failure( "alpha_mod", R"lua(
        local hooks = require("ccb_hooks")
        hooks.define { id = "alpha_mod:ns.dup", kind = "action", params = {}, run = function() end }
        hooks.define { id = "alpha_mod:ns.dup", kind = "action", params = {}, run = function() end }
    )lua", "duplicate hook definition" );

    prepare_expect_failure( "alpha_mod", R"lua(
        local hooks = require("ccb_hooks")
        hooks.define {
            id = "alpha_mod:ns.bad_event",
            kind = "event",
            params = {},
            run = function() end,
        }
    )lua", "event hook" );

    prepare_expect_failure( "alpha_mod", R"lua(
        local hooks = require("ccb_hooks")
        hooks.define {
            id = "alpha_mod:ns.early",
            kind = "action",
            params = {},
            run = function() return 1 end,
        }
        hooks.call("alpha_mod:ns.early", {})
    )lua", "hooks_frozen" );

    SECTION( "freeze_rejects_missing_targets_and_invalid_event_overrides" ) {
        const auto run_freeze_failure = [&]( const std::string & script,
                                             const std::string & expected_substr ) {
            platform::shutdown();
            g->runtime().set_domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry, {} );
            const platform_lua_test_directory mod_dir;
            mod_dir.write( std::filesystem::u8path( "main.lua" ), script );
            std::string error;
            REQUIRE( platform::prepare_mods( {
                { "freeze_err", mod_dir.root, mod_dir.root / "main.lua" }
            }, error ) );
            REQUIRE( platform::apply_prepared_content( error ) );
            REQUIRE( platform::validate_finalized_prepared_content( error ) );
            platform::commit_prepared_mods();
            REQUIRE_THROWS_WITH(
                platform::runtime_world_ready( true, &g->runtime() ),
                Catch::Matchers::Contains( expected_substr ) );
            platform::shutdown();
        };

        run_freeze_failure( R"lua(
            local hooks = require("ccb_hooks")
            hooks.override("freeze_err:ns.missing", { run = function() end })
        )lua", "is not defined" );

        run_freeze_failure( R"lua(
            local hooks = require("ccb_hooks")
            hooks.define { id = "freeze_err:ns.act", kind = "action", params = {}, run = function() end }
            hooks.on("freeze_err:ns.act", function() end)
        )lua", "is not an event hook" );

        run_freeze_failure( R"lua(
            local hooks = require("ccb_hooks")
            hooks.define { id = "freeze_err:ns.ev", kind = "event", params = {} }
            hooks.override("freeze_err:ns.ev", { when = function() return true end })
        )lua", "cannot be overridden with 'when'" );
    }
}

#endif // CATA_ENABLE_LUA_PLATFORM
