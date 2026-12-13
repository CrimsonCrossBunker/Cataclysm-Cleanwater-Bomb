#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <filesystem>
#include <memory>
#include <string>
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

struct hook_trans_session {
    platform_lua_test_directory temp;
    std::string old_savedir;
    WORLD *old_world = nullptr;
    time_point old_turn = calendar::turn_zero;
    std::shared_ptr<void> old_domain_slot;
    WORLD isolated_world;

    explicit hook_trans_session( const std::string &world_suffix ) :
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
        ccb::domains::character::setID( get_avatar(), character_id( 4721 ), true );
        PATH_INFO::set_savedir( temp.root.u8string() + "/" );
        world_generator->current_world = &isolated_world;
        g->runtime().set_current_world( &isolated_world );
        REQUIRE( std::filesystem::create_directory(
                     isolated_world.folder_path().get_unrelative_path() ) );
    }

    ~hook_trans_session() {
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
        platform::notify_character_ready( get_avatar(), true );
        platform::runtime_world_ready( true, &g->runtime() );
    }
};

template<typename T>
T eval_lua_one( platform::runtime &rt, const std::string &code )
{
    const platform::detail::callback_scope scope( rt );
    const sol::protected_function_result res = rt.lua->script( code, sol::script_pass_on_error );
    if( !res.valid() ) {
        const sol::error err = res;
        FAIL( err.what() );
    }
    return res.get<T>();
}

void verify_mod_b_routes_to_mod_a_hook( platform::runtime &a_rt,
                                        platform::runtime &b_rt,
                                        const int expected_a_index )
{
    CHECK( eval_lua_one<std::string>( b_rt, R"lua(
        local api = require("hook_trans_b_api")
        local r = api.inspect_transition("run")
        return r and r.mode or ""
    )lua" ) == "hook" );
    CHECK( eval_lua_one<std::string>( b_rt, R"lua(
        local api = require("hook_trans_b_api")
        local r = api.inspect_transition("test")
        return (r and r.mode == "hook") and r.hook_id or ""
    )lua" ) == "hook_trans_a:tr.eoc_x_query" );
    CHECK( eval_lua_one<int>( b_rt, R"lua(
        local api = require("hook_trans_b_api")
        local r = api.inspect_transition("schedule")
        return (r and r.mode == "hook") and r.load_index or -1
    )lua" ) == expected_a_index );

    CHECK( eval_lua_one<bool>( b_rt, R"lua(
        return require("hook_trans_b_api").call_run(42) == true
    )lua" ) );
    CHECK( eval_lua_one<int>( a_rt, R"lua(
        return tonumber(require("ccb").state.world.get("trans_a_calls")) or 0
    )lua" ) == 1 );
    CHECK( eval_lua_one<int>( a_rt, R"lua(
        return tonumber(require("ccb").state.world.get("trans_a_last_amount")) or 0
    )lua" ) == 42 );
    CHECK( eval_lua_one<bool>( a_rt, R"lua(
        return require("ccb").state.world.get("trans_a_has_actor") == true
    )lua" ) );
    CHECK( eval_lua_one<bool>( a_rt, R"lua(
        return require("ccb").state.world.get("trans_a_has_target") == true
    )lua" ) );
    CHECK( eval_lua_one<double>( a_rt, R"lua(
        local ccb = require("ccb")
        local av = ccb.services.characters.avatar()
        local r = ccb.services.variables.get(av, "trans_a_actor_amount")
        return (r.ok and r.value.exists and tonumber(r.value.value)) or 0
    )lua" ) == 42.0 );

    CHECK( eval_lua_one<bool>( b_rt, R"lua(
        return require("hook_trans_b_api").call_test(15) == true
    )lua" ) );
    CHECK( eval_lua_one<bool>( b_rt, R"lua(
        return require("hook_trans_b_api").call_test(5) == false
    )lua" ) );

    CHECK( eval_lua_one<int>( b_rt, R"lua(
        return tonumber(require("hook_trans_b_api").call_schedule(1, 7)) or 0
    )lua" ) > 0 );
    calendar::turn += 1_turns;
    platform::runtime_process_tasks();

    CHECK( eval_lua_one<int>( a_rt, R"lua(
        return tonumber(require("ccb").state.world.get("trans_a_calls")) or 0
    )lua" ) == 2 );
    CHECK( eval_lua_one<int>( a_rt, R"lua(
        return tonumber(require("ccb").state.world.get("trans_a_last_amount")) or 0
    )lua" ) == 7 );
}

} // namespace

TEST_CASE( "lua_platform_hooks_cross_state_transition_bridge_routes_to_hook",
           "[lua][platform][hooks][transition]" )
{
    hook_trans_session session( "trans_hook" );
    const platform::mod_source mod_a = load_fixture_source( "hook_trans_a" );
    const platform::mod_source mod_b = load_fixture_source( "hook_trans_b" );
    session.load_world( { mod_a, mod_b } );

    const std::shared_ptr<platform::runtime> a_rt =
        platform::detail::find_active_runtime( "hook_trans_a" );
    const std::shared_ptr<platform::runtime> b_rt =
        platform::detail::find_active_runtime( "hook_trans_b" );
    REQUIRE( a_rt );
    REQUIRE( b_rt );
    REQUIRE( a_rt->lua != b_rt->lua );

    CHECK( eval_lua_one<int>( *b_rt, R"lua(
        return require("ccb").runtime.mod_load_index("hook_trans_a")
    )lua" ) == 0 );
    CHECK( eval_lua_one<int>( *b_rt, R"lua(
        return require("ccb").runtime.mod_load_index("hook_trans_b")
    )lua" ) == 1 );

    verify_mod_b_routes_to_mod_a_hook( *a_rt, *b_rt, 0 );
}

TEST_CASE( "lua_platform_hooks_cross_state_transition_bridge_load_order_precedence",
           "[lua][platform][hooks][transition]" )
{
    hook_trans_session session( "trans_legacy" );
    const platform::mod_source mod_a = load_fixture_source( "hook_trans_a" );
    const platform::mod_source mod_b = load_fixture_source( "hook_trans_b" );
    const platform::mod_source mod_c = load_fixture_source( "hook_trans_c" );

    SECTION( "later loaded unmigrated legacy mod overrides earlier migrated hook" ) {
        session.load_world( { mod_a, mod_b, mod_c } );

        const std::shared_ptr<platform::runtime> a_rt =
            platform::detail::find_active_runtime( "hook_trans_a" );
        const std::shared_ptr<platform::runtime> b_rt =
            platform::detail::find_active_runtime( "hook_trans_b" );
        const std::shared_ptr<platform::runtime> c_rt =
            platform::detail::find_active_runtime( "hook_trans_c" );
        REQUIRE( a_rt );
        REQUIRE( b_rt );
        REQUIRE( c_rt );

        CHECK( eval_lua_one<int>( *b_rt, R"lua(
            return require("ccb").runtime.mod_load_index("hook_trans_a")
        )lua" ) == 0 );
        CHECK( eval_lua_one<int>( *b_rt, R"lua(
            return require("ccb").runtime.mod_load_index("hook_trans_c")
        )lua" ) == 2 );

        CHECK( eval_lua_one<std::string>( *b_rt, R"lua(
            local r = require("hook_trans_b_api").inspect_transition("run")
            return r and (r.mode .. ":" .. r.mod_id .. ":" .. r.handler_id) or ""
        )lua" ) == "legacy:hook_trans_c:eoc:EOC_X_TRANSITION_TEST" );
        CHECK( eval_lua_one<std::string>( *b_rt, R"lua(
            local r = require("hook_trans_b_api").inspect_transition("test")
            return r and (r.mode .. ":" .. r.mod_id .. ":" .. r.handler_id) or ""
        )lua" ) == "legacy:hook_trans_c:eoc_test:EOC_X_TRANSITION_TEST" );
        CHECK( eval_lua_one<int>( *b_rt, R"lua(
            local r = require("hook_trans_b_api").inspect_transition("schedule")
            return (r and r.mode == "legacy") and r.load_index or -1
        )lua" ) == 2 );

        CHECK( eval_lua_one<bool>( *b_rt, R"lua(
            return require("hook_trans_b_api").call_run(42) == true
        )lua" ) );
        CHECK( eval_lua_one<int>( *c_rt, R"lua(
            return tonumber(require("ccb").state.world.get("trans_c_calls")) or 0
        )lua" ) == 1 );
        CHECK( eval_lua_one<int>( *c_rt, R"lua(
            return tonumber(require("ccb").state.world.get("trans_c_last_amount")) or 0
        )lua" ) == 42 );
        CHECK( eval_lua_one<bool>( *c_rt, R"lua(
            return require("ccb").state.world.get("trans_c_has_u") == true
        )lua" ) );
        CHECK( eval_lua_one<bool>( *c_rt, R"lua(
            return require("ccb").state.world.get("trans_c_has_npc") == true
        )lua" ) );
        CHECK( eval_lua_one<double>( *c_rt, R"lua(
            local ccb = require("ccb")
            local av = ccb.services.characters.avatar()
            local r = ccb.services.variables.get(av, "trans_c_actor_amount")
            return (r.ok and r.value.exists and tonumber(r.value.value)) or 0
        )lua" ) == 42.0 );

        CHECK_FALSE( eval_lua_one<bool>( *b_rt, R"lua(
            return require("hook_trans_b_api").call_test(15)
        )lua" ) );
        CHECK( eval_lua_one<bool>( *b_rt, R"lua(
            return require("hook_trans_b_api").call_test(150) == true
        )lua" ) );
        CHECK( eval_lua_one<int>( *c_rt, R"lua(
            return tonumber(require("ccb").state.world.get("trans_c_cond_calls")) or 0
        )lua" ) == 2 );

        CHECK( eval_lua_one<int>( *b_rt, R"lua(
            return tonumber(require("hook_trans_b_api").call_schedule(1, 9)) or 0
        )lua" ) > 0 );
        calendar::turn += 1_turns;
        platform::runtime_process_tasks();

        CHECK( eval_lua_one<int>( *c_rt, R"lua(
            return tonumber(require("ccb").state.world.get("trans_c_calls")) or 0
        )lua" ) == 2 );
        CHECK( eval_lua_one<int>( *c_rt, R"lua(
            return tonumber(require("ccb").state.world.get("trans_c_last_amount")) or 0
        )lua" ) == 9 );
        CHECK( eval_lua_one<int>( *a_rt, R"lua(
            return tonumber(require("ccb").state.world.get("trans_a_calls")) or 0
        )lua" ) == 0 );
    }

    SECTION( "earlier loaded legacy mod yields to later loaded migrated hook" ) {
        session.load_world( { mod_c, mod_a, mod_b } );

        const std::shared_ptr<platform::runtime> a_rt =
            platform::detail::find_active_runtime( "hook_trans_a" );
        const std::shared_ptr<platform::runtime> b_rt =
            platform::detail::find_active_runtime( "hook_trans_b" );
        const std::shared_ptr<platform::runtime> c_rt =
            platform::detail::find_active_runtime( "hook_trans_c" );
        REQUIRE( a_rt );
        REQUIRE( b_rt );
        REQUIRE( c_rt );

        CHECK( eval_lua_one<int>( *b_rt, R"lua(
            return require("ccb").runtime.mod_load_index("hook_trans_c")
        )lua" ) == 0 );
        CHECK( eval_lua_one<int>( *b_rt, R"lua(
            return require("ccb").runtime.mod_load_index("hook_trans_a")
        )lua" ) == 1 );

        verify_mod_b_routes_to_mod_a_hook( *a_rt, *b_rt, 1 );
        CHECK( eval_lua_one<int>( *c_rt, R"lua(
            return tonumber(require("ccb").state.world.get("trans_c_calls")) or 0
        )lua" ) == 0 );
        CHECK( eval_lua_one<int>( *c_rt, R"lua(
            return tonumber(require("ccb").state.world.get("trans_c_cond_calls")) or 0
        )lua" ) == 0 );
    }
}

#endif // CATA_ENABLE_LUA_PLATFORM
