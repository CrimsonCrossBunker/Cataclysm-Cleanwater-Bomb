#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/calendar.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/point.h"
#include "domains/dialogue/talker.h"
#include <cstddef>
#include <initializer_list>
#include <random>

#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "game.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/rng.h"

TEST_CASE( "lua_platform_random_accepts_native_integer_boundaries",
           "[lua][platform][random_range][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "random_range", 4903, lua );
    on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    lua["ccb"] = ccb;
    lua.set_function( "check", []( const bool value ) {
        CHECK( value );
    } );
    lua.set_function( "native_one_in", []( const double value ) {
        return one_in( static_cast<int>( value ) );
    } );
    const sol::protected_function_result installed = lua.safe_script( R"(
local random = ccb.services.random
ccb.runtime.handler("check_ranges", function()
    local lo, hi = -2147483648, 2147483647
    check(random.int(lo, lo) == lo)
    check(random.int(hi, hi) == hi)
    for i = 1, 8 do
        local value = random.int(lo, hi)
        check(value >= lo and value <= hi and value == math.floor(value))
    end
    for _, denominator in ipairs({lo - 0.9, lo, -1.9, 0, 1, 1.9}) do
        check(random.one_in(denominator) == native_one_in(denominator))
    end
    check(type(random.one_in(hi)) == "boolean")
    check(type(random.one_in(hi + 0.9)) == "boolean")
    check(not pcall(random.int, lo - 1, hi))
    check(not pcall(random.int, lo, hi + 1))
    check(not pcall(random.int, 1, 0))
    for _, denominator in ipairs({lo - 1, hi + 1, math.huge, -math.huge, 0/0}) do
        check(not pcall(random.one_in, denominator))
    end
    done = true
end)
ccb.runtime.on("world_ready", "check_ranges")
)" );
    REQUIRE( installed.valid() );
    runtime_world_ready( true );
    CHECK( lua["done"].get_or( false ) );
    const sol::protected_function_result outside_callback = lua.safe_script(
            "return pcall(ccb.services.random.int, 0, 1)" );
    REQUIRE( outside_callback.valid() );
    CHECK_FALSE( outside_callback.get<bool>() );
}

TEST_CASE( "lua_platform_native_random_int_advances_the_game_rng",
           "[lua][platform][random_range][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    const cata_default_random_engine saved_rng = rng_get_engine(); // NOLINT(cata-determinism)
    const on_out_of_scope restore_rng( [&saved_rng]() {
        rng_get_engine() = saved_rng;
    } );
    const int expected_singleton = rng( 0, 0 );
    const int expected_choice = rng( -9, 11 );
    const int expected_minimum = rng( -2147483648, -2147483648 );
    const int expected_maximum = rng( 2147483647, 2147483647 );
    const int expected_next = rng( -20, 20 );
    rng_get_engine() = saved_rng;

    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "native_random_range", 4904, lua );
    const on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    lua["ccb"] = ccb;
    lua["expected_singleton"] = expected_singleton;
    lua["expected_choice"] = expected_choice;
    lua["expected_minimum"] = expected_minimum;
    lua["expected_maximum"] = expected_maximum;
    const sol::protected_function_result installed = lua.safe_script( R"(
local random = ccb.services.random
ccb.runtime.handler("check_native_rng", function()
    assert(random.native_int(0, 0) == expected_singleton)
    assert(random.native_int(-9, 11) == expected_choice)
    assert(random.native_int(-2147483648, -2147483648) == expected_minimum)
    assert(random.native_int(2147483647, 2147483647) == expected_maximum)
    assert(not pcall(random.native_int, 1, 0))
    assert(not pcall(random.native_int, -2147483649, 0))
    assert(not pcall(random.native_int, 0, 2147483648))
    assert(not pcall(random.native_int, 2147483648, 2147483648))
    assert(not pcall(random.native_int, -2147483648, -2147483649))
    done = true
end)
ccb.runtime.on("world_ready", "check_native_rng")
)" );
    REQUIRE( installed.valid() );
    runtime_world_ready( true );
    CHECK( lua["done"].get_or( false ) );
    CHECK( rng( -20, 20 ) == expected_next );
    const sol::protected_function_result outside_callback = lua.safe_script(
            "return pcall(ccb.services.random.native_int, 0, 1)" );
    REQUIRE( outside_callback.valid() );
    CHECK_FALSE( outside_callback.get<bool>() );
}

TEST_CASE( "lua_platform_native_random_float_matches_game_stream_and_nonfinite_diagnostics",
           "[lua][platform][random_range][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    const cata_default_random_engine saved_rng = rng_get_engine(); // NOLINT(cata-determinism)
    const on_out_of_scope restore_rng( [&saved_rng]() {
        rng_get_engine() = saved_rng;
    } );
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const auto owner = make_runtime( "native_random_float", 4962, lua );
    const on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    const sol::protected_function draw = ccb["services"]["random"]["native_float"];
    // Snapshot the isolated engine to prove a native RNG call leaves it unchanged.
    // NOLINTNEXTLINE(cata-determinism)
    const std::mt19937_64 isolated_before = owner->random_engine;
    CHECK_FALSE( draw( 0.0, 1.0 ).valid() );
    {
        cata::lua_platform::detail::callback_scope callback( *owner );
        CHECK_FALSE( draw( 0.0, 1.0 ).valid() ); // No world yet.
    }
    CHECK( rng_get_engine() == saved_rng );
    runtime_world_ready( true );
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const std::vector<std::pair<double, double>> ranges = {
        { 0, 1 }, { 1, 0 }, { -4.5, 8.25 }, { -4.5, -4.5 },
        { -0.0, 0.0 }, { 0.0, -0.0 }, { 1e300, 1e300 },
        { -1e300, 1e300 }, { 1e-300, 2e-300 },
        { -2147483648.0, 2147483647.0 },
        { inf, 1 }, { 1, inf }, { -inf, 1 }, { 1, -inf },
        { -inf, inf }, { nan, 1 }, { 1, nan }, { nan, nan },
    };
    for( const unsigned int seed : {
             58169u, 58170u
         } ) {
        for( const auto &range : ranges ) {
            CAPTURE( seed, range.first, range.second );
            rng_set_engine_seed( seed );
            const cata_default_random_engine before = rng_get_engine(); // NOLINT(cata-determinism)
            double expected = 0;
            const std::string native_diagnostic = capture_debugmsg_during( [&]() {
                expected = rng_float( range.first, range.second );
            } );
            const cata_default_random_engine after = rng_get_engine(); // NOLINT(cata-determinism)
            const int expected_next = rng( -20, 20 );
            rng_get_engine() = before;
            sol::protected_function_result call;
            const std::string lua_diagnostic = capture_debugmsg_during( [&]() {
                cata::lua_platform::detail::callback_scope callback( *owner );
                call = draw( range.first, range.second );
            } );
            REQUIRE( call.valid() );
            const double actual = call.get<double>();
            CHECK( actual == expected );
            if( expected == 0.0 ) {
                CHECK( std::signbit( actual ) == std::signbit( expected ) );
            }
            CHECK( rng_get_engine() == after );
            CHECK( rng( -20, 20 ) == expected_next );
            CHECK( lua_diagnostic.empty() == native_diagnostic.empty() );
            if( !std::isfinite( range.first ) || !std::isfinite( range.second ) ) {
                CHECK( expected == 0.0 );
                CHECK( after == before );
                CHECK( lua_diagnostic.find( "rng_float called with nan/inf" ) != std::string::npos );
            } else {
                CHECK_FALSE( after == before ); // Includes singleton ranges.
                CHECK( lua_diagnostic.empty() );
            }
        }
    }
    CHECK( owner->random_engine == isolated_before );
    const cata_default_random_engine before_rejection = rng_get_engine(); // NOLINT(cata-determinism)
    CHECK_FALSE( draw( 0.0, 1.0 ).valid() );
    clear_active_runtimes();
    CHECK_FALSE( draw( 0.0, 1.0 ).valid() );
    CHECK( rng_get_engine() == before_rejection );
}

TEST_CASE( "lua_platform_emitted_math_random_calls_match_native_rounding_errors_and_game_stream",
           "[lua][platform][random_range][math][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    const cata_default_random_engine saved_rng = rng_get_engine(); // NOLINT(cata-determinism)
    const on_out_of_scope restore_rng( [&saved_rng]() {
        rng_get_engine() = saved_rng;
    } );
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math, sol::lib::string );
    sol::table ccb = lua.create_table();
    const auto owner = make_runtime( "math_random_stream", 4963, lua );
    const on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    runtime_world_ready( true );
    lua["services"] = ccb["services"];
    REQUIRE( lua.safe_script( R"lua(
function service_value(result)
 if not result.ok then error(result.error.message,0) end
 return result.value
end
)lua", sol::script_pass_on_error ).valid() );
    struct random_case {
        const char *source;
        const char *expression;
    };
    const std::vector<random_case> cases = {
        {
            "rand(_bound)", R"lua(
(function() local values = {};
local variable_result;
variable_result = services.variables.get_context_number(context and context.data, "bound", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _bound: " .. variable_result.error.message);
return 0.0 end;
values[1] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[2] = math.floor(math.abs(values[1])) + 0.0;
if math.abs(values[1]) - values[2] >= 0.5 then values[2] = values[2] + 1.0 end;
if values[1] < 0.0 or 1.0 / values[1] < 0.0 then values[2] = -values[2] end;
assert(values[2] == values[2] and values[2] >= -2147483648 and values[2] <= 2147483647, "rand rounded bound is outside the native signed integer range");
values[3] = services.random.native_int(math.tointeger(math.min(0.0,values[2])), math.tointeger(math.max(0.0,values[2]))) + 0.0;
return values[3] end)()
)lua"
        },
        {
            "rng(_lo,_hi)", R"lua(
(function() local values = {};
local variable_result;
variable_result = services.variables.get_context_number(context and context.data, "lo", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _lo: " .. variable_result.error.message);
return 0.0 end;
values[1] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
variable_result = services.variables.get_context_number(context and context.data, "hi", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _hi: " .. variable_result.error.message);
return 0.0 end;
values[2] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[3] = services.random.native_float(values[1], values[2]);
return values[3] end)()
)lua"
        },
        {
            "_choose?rand(_bound):rng(_lo,_hi)", R"lua(
(function() local values = {};
local variable_result;
variable_result = services.variables.get_context_number(context and context.data, "choose", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _choose: " .. variable_result.error.message);
return 0.0 end;
values[1] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[8] = 0.0;
if values[1] > 0.0 then goto math_true_8 end;
goto math_false_8;
::math_true_8::;
variable_result = services.variables.get_context_number(context and context.data, "bound", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _bound: " .. variable_result.error.message);
return 0.0 end;
values[2] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[3] = math.floor(math.abs(values[2])) + 0.0;
if math.abs(values[2]) - values[3] >= 0.5 then values[3] = values[3] + 1.0 end;
if values[2] < 0.0 or 1.0 / values[2] < 0.0 then values[3] = -values[3] end;
assert(values[3] == values[3] and values[3] >= -2147483648 and values[3] <= 2147483647, "rand rounded bound is outside the native signed integer range");
values[4] = services.random.native_int(math.tointeger(math.min(0.0,values[3])), math.tointeger(math.max(0.0,values[3]))) + 0.0;
values[8] = values[4];
goto math_end_8;
::math_false_8::;
variable_result = services.variables.get_context_number(context and context.data, "lo", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _lo: " .. variable_result.error.message);
return 0.0 end;
values[5] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
variable_result = services.variables.get_context_number(context and context.data, "hi", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _hi: " .. variable_result.error.message);
return 0.0 end;
values[6] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[7] = services.random.native_float(values[5], values[6]);
values[8] = values[7];
::math_end_8::;
return values[8] end)()
)lua"
        }
    };
    struct number_case {
        double bound;
        double lower;
        double upper;
        double choose;
    };
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    // rand's rounded bound must be representable before the Native int cast.
    // Its undefined conversions are NOT used as a Native oracle. rng's
    // nonfinite bounds instead have defined diagnostic+zero/no-draw behavior.
    const std::vector<number_case> numbers = {
        { 0, 0, 1, 1 }, { -0.0, 1, 0, 0 },
        { 0.49999999999999994, -2, 3, 1 },
        { -0.49999999999999994, -2, 3, -1 },
        { 0.5, 4, 4, 1 }, { -0.5, 4, 4, 0 },
        { 2.5, -0.0, 0.0, 1 }, { -2.5, -0.0, 0.0, -1 },
        { 2147483647.4, 1e300, 1e300, 1 },
        { -2147483648.4, -1e300, 1e300, 0 },
        { 3, inf, 1, 0 }, { 3, 1, inf, 0 },
        { 3, nan, 1, nan }, { 3, 1, nan, 0 },
    };
    // Snapshot the isolated engine to prove a native RNG call leaves it unchanged.
    // NOLINTNEXTLINE(cata-determinism)
    const std::mt19937_64 isolated_before = owner->random_engine;
    for( const random_case &row : cases ) {
        for( const unsigned int seed : {
                 58171u, 58172u
             } ) {
            for( const number_case &number : numbers ) {
                // Five additional storage shapes use the first valid tuple;
                // this checks missing/null/strict failure before any RNG draw.
                for( int shape = 0; shape < ( &number == &numbers.front() ? 6 : 1 ); ++shape ) {
                    CAPTURE( row.source, seed, number.bound, number.lower, number.upper, number.choose, shape );
                    dialogue conversation;
                    if( g != nullptr ) {
                        conversation.bind_world( &g->runtime() );
                    }
                    sol::table data = lua.create_table();
                    conversation.set_value( "choose", diag_value( number.choose ) );
                    data["choose"] = number.choose;
                    for( const auto &field : std::vector<std::pair<std::string, double>> {
                    { "bound", number.bound }, { "lo", number.lower }, { "hi", number.upper }
                } ) {
                        if( shape == 0 ) {
                            conversation.set_value( field.first, diag_value( field.second ) );
                            data[field.first] = field.second;
                        } else if( shape == 2 ) {
                            conversation.set_value( field.first, diag_value{} );
                            data[field.first] = ccb["services"]["types"]["null"].get<sol::object>();
                        } else if( shape == 3 ) {
                            conversation.set_value( field.first, diag_value( std::string( "3" ) ) );
                            data[field.first] = "3";
                        } else if( shape == 4 ) {
                            conversation.set_value( field.first, diag_value( diag_array{} ) );
                            data[field.first] = lua.create_table();
                        } else if( shape == 5 ) {
                            conversation.set_value( field.first, diag_value( tripoint_abs_ms( 1, 2, 3 ) ) );
                            data[field.first] = script_tripoint_coord::from_native(
                                                    coords::origin::abs, coords::scale::map_square, tripoint( 1, 2, 3 ) );
                        }
                    }
                    sol::table context = lua.create_table();
                    context["data"] = data;
                    lua["context"] = context;
                    rng_set_engine_seed( seed );
                    const cata_default_random_engine before = rng_get_engine(); // NOLINT(cata-determinism)
                    double expected = 0;
                    const std::string native_diagnostic = capture_debugmsg_during( [&]() {
                        if( shape >= 3 ) {
                            const diag_value &wrong = conversation.get_value(
                                row.source == std::string_view( "rng(_lo,_hi)" ) ? "lo" : "bound" );
                            expected = 0.0;
                            static_cast<void>( wrong.dbl() );
                        } else if( row.source == std::string_view( "rng(_lo,_hi)" ) ||
                                   ( row.source != std::string_view( "rand(_bound)" ) && !( number.choose > 0.0 ) ) ) {
                            expected = rng_float( conversation.get_value( "lo" ).dbl(),
                                                  conversation.get_value( "hi" ).dbl() );
                        } else {
                            const double raw = conversation.get_value( "bound" ).dbl();
                            const double mag = std::floor( std::abs( raw ) );
                            const double rounded = ( std::abs( raw ) - mag >= 0.5 ) ? ( mag + 1.0 ) : mag;
                            const int bound_int = static_cast<int>(
                                ( raw < 0.0 || 1.0 / raw < 0.0 ) ? -rounded : rounded );
                            expected = static_cast<double>( rng( std::min( 0, bound_int ),
                                                                 std::max( 0, bound_int ) ) );
                        }
                    } );
                    const cata_default_random_engine after = rng_get_engine(); // NOLINT(cata-determinism)
                    const int expected_next = rng( -20, 20 );
                    rng_get_engine() = before;
                    sol::protected_function_result call;
                    const std::string lua_diagnostic = capture_debugmsg_during( [&]() {
                        cata::lua_platform::detail::callback_scope callback( *owner );
                        call = lua.safe_script( std::string( "return " ) + row.expression, sol::script_pass_on_error );
                    } );
                    if( !call.valid() ) {
                        const sol::error error = call;
                        UNSCOPED_INFO( error.what() );
                    }
                    REQUIRE( call.valid() );
                    CHECK( call.get<double>() == expected );
                    CHECK( rng_get_engine() == after );
                    CHECK( rng( -20, 20 ) == expected_next );
                    CHECK( lua_diagnostic.empty() == native_diagnostic.empty() );
                    if( shape >= 3 ) {
                        CHECK( expected == 0.0 );
                        CHECK( after == before );
                        CHECK( lua_diagnostic.find( "Type mismatch" ) != std::string::npos );
                    }
                }
            }
        }
    }
    CHECK( owner->random_engine == isolated_before );
}

#endif
