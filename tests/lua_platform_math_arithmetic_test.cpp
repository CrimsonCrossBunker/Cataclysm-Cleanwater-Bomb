#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "cata_catch.h"
#include <cmath>
#include <limits>
#include <string>
#include <vector>
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/debug.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "lua_platform_variable_test_helpers.h"

using namespace cata::lua_platform_test;

TEST_CASE( "lua_platform_literal_arithmetic_matches_native_parser_binding_and_double_precision",
           "[lua][platform][semantic][coords][math]" )
{
    variable_api_fixture fixture;
    fixture.lua.open_libraries( sol::lib::math );
    struct arithmetic_case {
        const char *source;
        double expected;
        const char *lua_expression;
    };
    // These ordinary Lua expressions are captured migration output. Tool
    // regressions execute the current emitter; this oracle checks its Native
    // operator semantics without exposing the legacy parser to Mod authors.
    const std::vector<arithmetic_case> cases = {
        {
            "1 +2 * 3", 7.0, R"lua(
(function() local values = {};
values[1] = 1.0;
values[2] = 2.0;
values[3] = 3.0;
values[4] = values[2] * values[3];
values[5] = values[1] + values[4];
return values[5] end)()
)lua"
        },
        {
            "(1 + 2) * 3", 9.0, R"lua(
(function() local values = {};
values[1] = 1.0;
values[2] = 2.0;
values[3] = values[1] + values[2];
values[4] = 3.0;
values[5] = values[3] * values[4];
return values[5] end)()
)lua"
        },
        {
            "-2^2", 4.0, R"lua(
(function() local values = {};
values[1] = 2.0;
values[2] = -(values[1]);
values[3] = 2.0;
values[4] = values[2] ^ values[3];
return values[4] end)()
)lua"
        },
        {
            "-(2^2)", -4.0, R"lua(
(function() local values = {};
values[1] = 2.0;
values[2] = 2.0;
values[3] = values[1] ^ values[2];
values[4] = -(values[3]);
return values[4] end)()
)lua"
        },
        {
            "2^-2", 0.25, R"lua(
(function() local values = {};
values[1] = 2.0;
values[2] = 2.0;
values[3] = -(values[2]);
values[4] = values[1] ^ values[3];
return values[4] end)()
)lua"
        },
        {
            "2^3^2", 512.0, R"lua(
(function() local values = {};
values[1] = 2.0;
values[2] = 3.0;
values[3] = 2.0;
values[4] = values[2] ^ values[3];
values[5] = values[1] ^ values[4];
return values[5] end)()
)lua"
        },
        {
            "-5%2", -1.0, R"lua(
(function() local values = {};
values[1] = 5.0;
values[2] = -(values[1]);
values[3] = 2.0;
values[4] = math.fmod(values[2], values[3]);
return values[4] end)()
)lua"
        },
        {
            "5%-2", 1.0, R"lua(
(function() local values = {};
values[1] = 5.0;
values[2] = 2.0;
values[3] = -(values[2]);
values[4] = math.fmod(values[1], values[3]);
return values[4] end)()
)lua"
        },
        {
            "14%6%4", 0.0, R"lua(
(function() local values = {};
values[1] = 14.0;
values[2] = 6.0;
values[3] = 4.0;
values[4] = math.fmod(values[2], values[3]);
values[5] = math.fmod(values[1], values[4]);
return values[5] end)()
)lua"
        },
        {
            "14%6*4", 14.0, R"lua(
(function() local values = {};
values[1] = 14.0;
values[2] = 6.0;
values[3] = 4.0;
values[4] = values[2] * values[3];
values[5] = math.fmod(values[1], values[4]);
return values[5] end)()
)lua"
        },
        {
            "14*6%4", 0.0, R"lua(
(function() local values = {};
values[1] = 14.0;
values[2] = 6.0;
values[3] = values[1] * values[2];
values[4] = 4.0;
values[5] = math.fmod(values[3], values[4]);
return values[5] end)()
)lua"
        },
        {
            "+2--3", 5.0, R"lua(
(function() local values = {};
values[1] = 2.0;
values[2] = values[1];
values[3] = 3.0;
values[4] = -(values[3]);
values[5] = values[2] - values[4];
return values[5] end)()
)lua"
        },
        {
            ".5 + 1.e1", 10.5, R"lua(
(function() local values = {};
values[1] = 0.5;
values[2] = 10.0;
values[3] = values[1] + values[2];
return values[3] end)()
)lua"
        },
        {
            "1\v+\f2", 3.0, R"lua(
(function() local values = {};
values[1] = 1.0;
values[2] = 2.0;
values[3] = values[1] + values[2];
return values[3] end)()
)lua"
        },
        {
            "9007199254740993 + 1", 9007199254740992.0, R"lua(
(function() local values = {};
values[1] = 9007199254740992.0;
values[2] = 1.0;
values[3] = values[1] + values[2];
return values[3] end)()
)lua"
        },
        {
            "(1e300 + 1e300) / 1e300", 2.0, R"lua(
(function() local values = {};
values[1] = 1.0000000000000001e+300;
values[2] = 1.0000000000000001e+300;
values[3] = values[1] + values[2];
values[4] = 1.0000000000000001e+300;
values[5] = values[3] / values[4];
return values[5] end)()
)lua"
        }
    };
    for( const arithmetic_case &row : cases ) {
        CAPTURE( row.source );
        const sol::protected_function_result call = fixture.lua.safe_script(
                std::string( "return " ) + row.lua_expression, sol::script_pass_on_error );
        REQUIRE( call.valid() );
        CHECK( call.get<double>() == row.expected );
    }
}
TEST_CASE( "lua_platform_math_not_matches_native_epsilon_boundaries_and_nonfinite_values",
           "[lua][platform][semantic][variables][math]" )
{
    variable_api_fixture fixture;
    fixture.lua["services"] = fixture.services;
    REQUIRE( fixture.lua.safe_script( R"lua(
function service_value(result)
 if not result.ok then error(result.error.message,0) end
 return result.value
end
function evaluate_not()
 return (function() local values = {}; local variable_result;
 variable_result = services.variables.get_context_number(context and context.data,"value",{strict=true});
 if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then
  services.diagnostic("Math variable _value: " .. variable_result.error.message); return 0.0
 end;
 values[1] = (function(result) if result.exists == false then return 0.0 end;
  return result.value end)(service_value(variable_result));
 values[2] = (values[1] + 2.220446049250313e-14 >= 0.0 and 2.220446049250313e-14 >= values[1]) and 1.0 or 0.0;
 return values[2] end)()
end
)lua", sol::script_pass_on_error ).valid() );
    const double epsilon = std::numeric_limits<double>::epsilon() * 100;
    const double infinity = std::numeric_limits<double>::infinity();
    const std::vector<double> values = {
        0.0, -0.0, 1.0, -1.0, epsilon, -epsilon,
        std::nextafter( epsilon, 0.0 ), std::nextafter( epsilon, infinity ),
        std::nextafter( -epsilon, 0.0 ), std::nextafter( -epsilon, -infinity ),
        1e-14, -1e-14, std::numeric_limits<double>::min(),
        -std::numeric_limits<double>::min(), std::numeric_limits<double>::denorm_min(),
        -std::numeric_limits<double>::denorm_min(), std::numeric_limits<double>::max(),
        -std::numeric_limits<double>::max(), infinity, -infinity,
        std::numeric_limits<double>::quiet_NaN(),
    };
    const sol::protected_function evaluate = fixture.lua["evaluate_not"];
    for( const double value : values ) {
        CAPTURE( value );
        const double expected = ( value >= -epsilon && value <= epsilon ) ? 1.0 : 0.0;
        sol::table data = fixture.lua.create_table();
        data["value"] = value;
        sol::table context = fixture.lua.create_table();
        context["data"] = data;
        fixture.lua["context"] = context;
        const sol::protected_function_result call = evaluate();
        REQUIRE( call.valid() );
        CHECK( call.get<double>() == expected );
    }
}
TEST_CASE( "lua_platform_math_clamp_matches_native_limits_signed_zero_and_diagnostics",
           "[lua][platform][semantic][variables][math]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math, sol::lib::string );
    sol::table ccb = lua.create_table();
    const auto owner = make_runtime( "clamp_math", 4951, lua );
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
function evaluate_clamp()
 return (function() local values = {};
 local variable_result;
 variable_result = services.variables.get_context_number(context and context.data, "value", {strict=true});
 if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _value: " .. variable_result.error.message);
 return 0.0 end;
 values[1] = (function(result) if result.exists == false then return 0.0 end;
 return result.value end)(service_value(variable_result));
 variable_result = services.variables.get_context_number(context and context.data, "lo", {strict=true});
 if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _lo: " .. variable_result.error.message);
 return 0.0 end;
 values[2] = (function(result) if result.exists == false then return 0.0 end;
 return result.value end)(service_value(variable_result));
 variable_result = services.variables.get_context_number(context and context.data, "hi", {strict=true});
 if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _hi: " .. variable_result.error.message);
 return 0.0 end;
 values[3] = (function(result) if result.exists == false then return 0.0 end;
 return result.value end)(service_value(variable_result));
 values[4] = values[1];
 if values[3] < values[2] then services.diagnostic(string.format("clamp called with hi < lo (%f < %f)", values[3], values[2]));
 elseif values[1] < values[2] then values[4] = values[2];
 elseif values[3] < values[1] then values[4] = values[3] end;
 return values[4] end)()
end
)lua", sol::script_pass_on_error ).valid() );
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    struct clamp_case {
        double value;
        double lower;
        double upper;
    };
    const std::vector<clamp_case> cases = {
        { 5, 1, 10 }, { -2, 1, 10 }, { 12, 1, 10 }, { 5, 3, 3 },
        { 5, 10, 1 }, { -0.0, 0.0, 1 }, { 0.0, -0.0, 1 },
        { -1, -0.0, 0.0 }, { 1, 0.0, -0.0 },
        { 5, nan, 3 }, { -1, 0, nan }, { 5, nan, nan }, { nan, 1, 2 },
        { 5, inf, -inf }, { inf, 1, 2 }, { -inf, 1, 2 },
        { 5, -inf, inf }, { inf, -inf, inf }, { nan, 10, 1 },
        { std::numeric_limits<double>::max(), -1, 1 },
        { std::numeric_limits<double>::denorm_min(), 0, 1 },
    };
    const sol::protected_function evaluate = lua["evaluate_clamp"];
    for( const clamp_case &row : cases ) {
        CAPTURE( row.value, row.lower, row.upper );
        double expected = row.value;
        const bool inverted_bounds = row.upper < row.lower;
        if( !inverted_bounds ) {
            if( row.value < row.lower ) {
                expected = row.lower;
            } else if( row.upper < row.value ) {
                expected = row.upper;
            }
        }
        sol::table data = lua.create_table();
        data["value"] = row.value;
        data["lo"] = row.lower;
        data["hi"] = row.upper;
        sol::table context = lua.create_table();
        context["data"] = data;
        lua["context"] = context;
        sol::protected_function_result call;
        const std::string lua_diagnostic = capture_debugmsg_during( [&]() {
            cata::lua_platform::detail::callback_scope callback( *owner );
            call = evaluate();
        } );
        REQUIRE( call.valid() );
        const double actual = call.get<double>();
        if( std::isnan( expected ) ) {
            CHECK( std::isnan( actual ) );
        } else {
            CHECK( actual == expected );
            if( expected == 0.0 ) {
                CHECK( std::signbit( actual ) == std::signbit( expected ) );
            }
        }
        CHECK( lua_diagnostic.empty() == !inverted_bounds );
        if( inverted_bounds ) {
            CHECK( lua_diagnostic.find( "clamp called with hi < lo" ) != std::string::npos );
        }
    }
}

#endif // defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
