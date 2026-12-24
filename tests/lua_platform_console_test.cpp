#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "lua_platform_test_support.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "domains/systems/cata_scope_helpers.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "cata_catch.h"
#include "scripting/lua_platform/lua_platform_sol.h"

TEST_CASE( "lua_platform_console_uses_the_selected_mod_and_preserves_errors",
           "[lua][platform][console]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    const platform_lua_test_directory first;
    const platform_lua_test_directory second;
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    first.write( std::filesystem::u8path( "main.lua" ), "console_counter = 3" );
    second.write( std::filesystem::u8path( "main.lua" ), "console_counter = 9" );
    std::string error;
    REQUIRE( platform::prepare_mods( {
        { "console-first", first.root, first.root / std::filesystem::u8path( "main.lua" ) },
        { "console-second", second.root, second.root / std::filesystem::u8path( "main.lua" ) }
    }, error ) );
    REQUIRE( platform::apply_prepared_content( error ) );
    REQUIRE( platform::validate_finalized_prepared_content( error ) );
    platform::commit_prepared_mods();
    platform::runtime_world_ready( true );
    std::string output = "old output";
    REQUIRE_FALSE( platform::execute_console( "missing", "error('must not run')", output, error ) );
    CHECK( output.empty() );
    CHECK( error.find( "missing" ) != std::string::npos );

    REQUIRE( platform::execute_console( "console-first",
                                        "console_counter = console_counter + 1; return console_counter", output, error ) );
    CHECK( output == "4" );
    CHECK( error.empty() );
    REQUIRE( platform::execute_console( "console-second", "return console_counter", output, error ) );
    CHECK( output == "9" );
    REQUIRE( platform::execute_console( "console-first", R"lua(
local ccb = require("ccb")
return ccb.services.characters.recalculate_enchantments(ccb.services.handles.avatar()).ok
)lua", output, error ) );
    CHECK( output == "true" );

    REQUIRE_FALSE( platform::execute_console( "console-first",
            "console_counter = 17; error('console sentinel')", output, error ) );
    CHECK( output.empty() );
    CHECK( error.find( "console-first" ) != std::string::npos );
    CHECK( error.find( "console sentinel" ) != std::string::npos );
    CHECK( platform::detail::find_active_runtime( "console-first" )->callback_depth == 0 );
    REQUIRE( platform::execute_console( "console-first", "return console_counter", output, error ) );
    CHECK( output == "17" ); // Console execution does not promise rollback.
    REQUIRE_FALSE( platform::execute_console( "console-first", "local = invalid", output, error ) );
    CHECK( error.find( "console-first" ) != std::string::npos );

    REQUIRE( platform::execute_console( "console-first", R"lua(
return 9223372036854775807, true, nil, "a\0b", "中文",
    setmetatable({}, { __tostring = function() error("must not stringify") end })
)lua", output, error ) );
    CHECK( output == "9223372036854775807\ntrue\nnil\n\"a\\x00b\"\n\"中文\"\n{}" );
    REQUIRE( platform::execute_console( "console-first", "", output, error ) );
    CHECK( output == "Completed (no return values)" );
}

TEST_CASE( "lua_platform_console_bounds_display_and_rejects_recursive_execution",
           "[lua][platform][console]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    const platform_lua_test_directory files;
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    files.write( std::filesystem::u8path( "main.lua" ), "-- console fixture" );
    std::string error;
    REQUIRE( platform::prepare_mods( {
        { "console-bounds", files.root, files.root / std::filesystem::u8path( "main.lua" ) }
    }, error ) );
    REQUIRE( platform::apply_prepared_content( error ) );
    REQUIRE( platform::validate_finalized_prepared_content( error ) );
    platform::commit_prepared_mods();
    std::string output;
    REQUIRE( platform::execute_console( "console-bounds",
                                        "return string.rep('x', 1025)", output, error ) );
    CHECK( output == "\"" + std::string( 1024, 'x' ) + "\" [truncated]" );
    REQUIRE( platform::execute_console( "console-bounds",
                                        "return 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17", output, error ) );
    CHECK( output.find( "\n16\n[remaining return values omitted]" ) != std::string::npos );
    REQUIRE( platform::execute_console( "console-bounds", R"lua(
local t = { [1] = "one", name = "snapshot" }
t.self = t
return setmetatable(t, {
    __pairs = function() error("must not call __pairs") end,
    __tostring = function() error("must not call __tostring") end
})
)lua", output, error ) );
    CHECK( output.find( "[1] = \"one\"" ) != std::string::npos );
    CHECK( output.find( "[\"name\"] = \"snapshot\"" ) != std::string::npos );
    CHECK( output.find( "[\"self\"] = <table>" ) != std::string::npos );
    REQUIRE( platform::execute_console( "console-bounds", R"lua(
local t = {}
for i = 1, 21 do t[i] = i end
return t
)lua", output, error ) );
    CHECK( output.find( "[remaining fields omitted]" ) != std::string::npos );

    const std::shared_ptr<platform::runtime> owner = platform::detail::find_active_runtime(
            "console-bounds" );
    REQUIRE( owner );
    owner->lua->set_function( "recursive_console", []() {
        std::string nested_output;
        std::string nested_error;
        return platform::execute_console( "console-bounds", "return 1", nested_output, nested_error );
    } );
    owner->lua->set_function( "recursive_reload", []() {
        std::string nested_error;
        return platform::reload_active_mods( nested_error );
    } );
    REQUIRE( platform::execute_console( "console-bounds",
                                        "return recursive_console(), recursive_reload()", output, error ) );
    CHECK( output == "false\nfalse" );
    REQUIRE( platform::execute_console( "console-bounds", R"lua(
print("hello", 42, true, nil)
print("line2")
return { ok = true, nested = { x = 1, y = 2 } }
)lua", output, error ) );
    CHECK( output.find( "hello\t42\ttrue\tnil\nline2\n--- return ---\n" ) == 0 );
    CHECK( output.find( "[\"ok\"] = true" ) != std::string::npos );
    CHECK( output.find( "[\"nested\"] = {" ) != std::string::npos );
    CHECK( output.find( "[\"x\"] = 1" ) != std::string::npos );
    CHECK( output.find( "[\"y\"] = 2" ) != std::string::npos );

    REQUIRE( platform::execute_console( "console-bounds", "print('only stdout')", output, error ) );
    CHECK( output == "only stdout" );

    REQUIRE_FALSE( platform::execute_console( "console-bounds",
                   "print('before error')\nerror('boom')", output, error ) );
    CHECK( output.empty() );
    CHECK( error.find( "boom" ) != std::string::npos );
    CHECK( error.find( "stack traceback:" ) != std::string::npos );
    CHECK( error.find( "before error" ) != std::string::npos );

    const std::vector<platform::mod_runtime_stats> stats = platform::collect_runtime_stats();
    REQUIRE( stats.size() == 1 );
    CHECK( stats[0].mod_id == "console-bounds" );
    CHECK( stats[0].lua_memory_bytes > 0 );
    std::size_t before_bytes = 0;
    std::size_t after_bytes = 0;
    CHECK( platform::run_lua_gc( "console-bounds", false, before_bytes, after_bytes, error ) );
    CHECK( before_bytes > 0 );
    CHECK( platform::run_lua_gc( "*", true, before_bytes, after_bytes, error ) );
    CHECK_FALSE( platform::run_lua_gc( "no-such-mod", true, before_bytes, after_bytes, error ) );

    REQUIRE( platform::execute_console( "console-bounds", "return 42", output, error ) );
    CHECK( output == "42" );
}
#endif
