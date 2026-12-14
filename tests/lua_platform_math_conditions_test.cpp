#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "cata_catch.h"
#include <cstddef>
#include <limits>
#include <string>
#include <vector>
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/units.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "lua_platform_variable_test_helpers.h"

using namespace cata::lua_platform_test;

TEST_CASE( "lua_platform_math_ternaries_match_native_selected_reads_and_failure_boundaries",
           "[lua][platform][semantic][variables][math]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math, sol::lib::string );
    sol::table ccb = lua.create_table();
    const auto owner = make_runtime( "ternary_math", 4961, lua );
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
    struct ternary_case {
        const char *source;
        const char *expression;
    };
    const std::vector<ternary_case> cases = {
        {
            "_choose?_good:_bad", R"lua(
(function() local values = {};
local variable_result;
variable_result = services.variables.get_context_number(context and context.data, "choose", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _choose: " .. variable_result.error.message);
return 0.0 end;
values[1] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[4] = 0.0;
if values[1] > 0.0 then goto math_true_4 end;
goto math_false_4;
::math_true_4::;
variable_result = services.variables.get_context_number(context and context.data, "good", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _good: " .. variable_result.error.message);
return 0.0 end;
values[2] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[4] = values[2];
goto math_end_4;
::math_false_4::;
variable_result = services.variables.get_context_number(context and context.data, "bad", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _bad: " .. variable_result.error.message);
return 0.0 end;
values[3] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[4] = values[3];
::math_end_4::;
return values[4] end)()
)lua"
        },
        {
            "_choose?_bad:_good", R"lua(
(function() local values = {};
local variable_result;
variable_result = services.variables.get_context_number(context and context.data, "choose", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _choose: " .. variable_result.error.message);
return 0.0 end;
values[1] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[4] = 0.0;
if values[1] > 0.0 then goto math_true_4 end;
goto math_false_4;
::math_true_4::;
variable_result = services.variables.get_context_number(context and context.data, "bad", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _bad: " .. variable_result.error.message);
return 0.0 end;
values[2] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[4] = values[2];
goto math_end_4;
::math_false_4::;
variable_result = services.variables.get_context_number(context and context.data, "good", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _good: " .. variable_result.error.message);
return 0.0 end;
values[3] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[4] = values[3];
::math_end_4::;
return values[4] end)()
)lua"
        },
        {
            "(_choose?_good:_bad)+3", R"lua(
(function() local values = {};
local variable_result;
variable_result = services.variables.get_context_number(context and context.data, "choose", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _choose: " .. variable_result.error.message);
return 0.0 end;
values[1] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[4] = 0.0;
if values[1] > 0.0 then goto math_true_4 end;
goto math_false_4;
::math_true_4::;
variable_result = services.variables.get_context_number(context and context.data, "good", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _good: " .. variable_result.error.message);
return 0.0 end;
values[2] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[4] = values[2];
goto math_end_4;
::math_false_4::;
variable_result = services.variables.get_context_number(context and context.data, "bad", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _bad: " .. variable_result.error.message);
return 0.0 end;
values[3] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[4] = values[3];
::math_end_4::;
values[5] = 3.0;
values[6] = values[4] + values[5];
return values[6] end)()
)lua"
        },
        {
            "(_choose?from_celsius(_good):from_celsius(_bad))+3", R"lua(
(function() local values = {};
local variable_result;
local native_float = function(value) return (string.unpack("f", string.pack("f", value))) end;
variable_result = services.variables.get_context_number(context and context.data, "choose", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _choose: " .. variable_result.error.message);
return 0.0 end;
values[1] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[6] = 0.0;
if values[1] > 0.0 then goto math_true_6 end;
goto math_false_6;
::math_true_6::;
variable_result = services.variables.get_context_number(context and context.data, "good", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _good: " .. variable_result.error.message);
return 0.0 end;
values[2] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[3] = native_float(values[2] + native_float(273.150));
values[6] = values[3];
goto math_end_6;
::math_false_6::;
variable_result = services.variables.get_context_number(context and context.data, "bad", {strict=true});
if variable_result.ok == false and variable_result.error and variable_result.error.code == "variable_type_mismatch" then services.diagnostic("Math variable _bad: " .. variable_result.error.message);
return 0.0 end;
values[4] = (function(result) if result.exists == false then return 0.0 end;
return result.value end)(service_value(variable_result));
values[5] = native_float(values[4] + native_float(273.150));
values[6] = values[5];
::math_end_6::;
values[7] = 3.0;
values[8] = values[6] + values[7];
return values[8] end)()
)lua"
        }
    };
    struct condition_case {
        int shape; // 0 absent, 1 null, 2 number, 3 mismatched string.
        double value;
    };
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double epsilon = std::numeric_limits<double>::epsilon() * 100;
    const std::vector<condition_case> conditions = {
        { 0, 0 }, { 1, 0 }, { 2, 0 }, { 2, 1 }, { 2, -1 },
        { 2, epsilon }, { 2, -epsilon }, { 2, inf }, { 2, -inf },
        { 2, nan }, { 3, 0 },
    };
    for( std::size_t row_idx = 0; row_idx < cases.size(); ++row_idx ) {
        const ternary_case &row = cases[row_idx];
        for( const condition_case &condition : conditions ) {
            for( int bad_shape = 0; bad_shape < 6; ++bad_shape ) {
                CAPTURE( row.source, condition.shape, condition.value, bad_shape );
                sol::table data = lua.create_table();
                data["good"] = 5.0;
                if( condition.shape == 1 ) {
                    data["choose"] = ccb["services"]["types"]["null"].get<sol::object>();
                } else if( condition.shape == 2 ) {
                    data["choose"] = condition.value;
                } else if( condition.shape == 3 ) {
                    data["choose"] = "1";
                }
                if( bad_shape == 1 ) {
                    data["bad"] = ccb["services"]["types"]["null"].get<sol::object>();
                } else if( bad_shape == 2 ) {
                    data["bad"] = 7.0;
                } else if( bad_shape == 3 ) {
                    data["bad"] = "7";
                } else if( bad_shape == 4 ) {
                    data["bad"] = lua.create_table();
                } else if( bad_shape == 5 ) {
                    data["bad"] = script_tripoint_coord::from_native(
                                      coords::origin::abs, coords::scale::map_square, tripoint( 1, 2, 3 ) );
                }
                double expected = 0.0;
                bool expect_diag = false;
                if( condition.shape == 3 ) {
                    expect_diag = true;
                } else {
                    const bool choose_true = condition.shape == 2 && condition.value > 0.0;
                    const bool select_bad = ( row_idx == 1 ) ? choose_true : !choose_true;
                    if( select_bad && bad_shape >= 3 ) {
                        expect_diag = true;
                    } else {
                        const double branch_val = select_bad ? ( bad_shape == 2 ? 7.0 : 0.0 ) : 5.0;
                        const double converted = row_idx == 3 ?
                                                 static_cast<double>( units::to_kelvin( units::from_celsius( branch_val ) ) ) :
                                                 branch_val;
                        expected = converted + ( row_idx >= 2 ? 3.0 : 0.0 );
                    }
                }
                sol::table context = lua.create_table();
                context["data"] = data;
                lua["context"] = context;
                sol::protected_function_result call;
                const std::string lua_diagnostic = capture_debugmsg_during( [&]() {
                    cata::lua_platform::detail::callback_scope callback( *owner );
                    call = lua.safe_script( std::string( "return " ) + row.expression, sol::script_pass_on_error );
                } );
                REQUIRE( call.valid() );
                CHECK( call.get<double>() == expected );
                CHECK( lua_diagnostic.empty() == !expect_diag );
                if( expect_diag ) {
                    CHECK( lua_diagnostic.find( "Type mismatch" ) != std::string::npos );
                }
            }
        }
    }
}
TEST_CASE( "lua_platform_pure_math_conditions_match_native_comparison_and_truth",
           "[lua][platform][semantic][variables][math]" )
{
    variable_api_fixture fixture;
    fixture.lua.open_libraries( sol::lib::math, sol::lib::string );
    struct predicate_case {
        const char *source;
        bool expected;
        const char *lua_expression;
    };
    // Verify pure arithmetic/relational expressions in emitted Lua conditionals,
    // including nonzero/NaN truth and numeric comparison subexpressions.
    const std::vector<predicate_case> cases = {
        {
            "2 > 1", true, R"lua(
((function() local values = {};
values[1] = 2.0;
values[2] = 1.0;
values[3] = (values[1] > values[2]) and 1.0 or 0.0;
return values[3] end)() ~= 0.0)
)lua"
        },
        {
            "1.25e2 >= 125", true, R"lua(
((function() local values = {};
values[1] = 125.0;
values[2] = 125.0;
values[3] = (values[1] >= values[2]) and 1.0 or 0.0;
return values[3] end)() ~= 0.0)
)lua"
        },
        {
            "1 >= 0", true, R"lua(
((function() local values = {};
values[1] = 1.0;
values[2] = 0.0;
values[3] = (values[1] >= values[2]) and 1.0 or 0.0;
return values[3] end)() ~= 0.0)
)lua"
        },
        {
            "1 != 0", true, R"lua(
((function() local values = {};
values[1] = 1.0;
values[2] = 0.0;
values[3] = (values[1] ~= values[2]) and 1.0 or 0.0;
return values[3] end)() ~= 0.0)
)lua"
        },
        {
            "1 != 1", false, R"lua(
((function() local values = {};
values[1] = 1.0;
values[2] = 1.0;
values[3] = (values[1] ~= values[2]) and 1.0 or 0.0;
return values[3] end)() ~= 0.0)
)lua"
        },
        {
            "1 + 2 > 0", true, R"lua(
((function() local values = {};
values[1] = 1.0;
values[2] = 2.0;
values[3] = values[1] + values[2];
values[4] = 0.0;
values[5] = (values[3] > values[4]) and 1.0 or 0.0;
return values[5] end)() ~= 0.0)
)lua"
        },
        {
            "1 / 0 > 0", true, R"lua(
((function() local values = {};
values[1] = 1.0;
values[2] = 0.0;
values[3] = values[1] / values[2];
values[4] = 0.0;
values[5] = (values[3] > values[4]) and 1.0 or 0.0;
return values[5] end)() ~= 0.0)
)lua"
        },
        {
            "0 / 0 == 0", false, R"lua(
((function() local values = {};
values[1] = 0.0;
values[2] = 0.0;
values[3] = values[1] / values[2];
values[4] = 0.0;
values[5] = (values[3] == values[4]) and 1.0 or 0.0;
return values[5] end)() ~= 0.0)
)lua"
        },
        {
            "0 / 0 != 0", true, R"lua(
((function() local values = {};
values[1] = 0.0;
values[2] = 0.0;
values[3] = values[1] / values[2];
values[4] = 0.0;
values[5] = (values[3] ~= values[4]) and 1.0 or 0.0;
return values[5] end)() ~= 0.0)
)lua"
        },
        {
            "0 / 0 < 0", false, R"lua(
((function() local values = {};
values[1] = 0.0;
values[2] = 0.0;
values[3] = values[1] / values[2];
values[4] = 0.0;
values[5] = (values[3] < values[4]) and 1.0 or 0.0;
return values[5] end)() ~= 0.0)
)lua"
        },
        {
            "0 / 0", true, R"lua(
((function() local values = {};
values[1] = 0.0;
values[2] = 0.0;
values[3] = values[1] / values[2];
return values[3] end)() ~= 0.0)
)lua"
        },
        {
            "0", false, R"lua(
((function() local values = {};
values[1] = 0.0;
return values[1] end)() ~= 0.0)
)lua"
        },
        {
            "-0", false, R"lua(
((function() local values = {};
values[1] = 0.0;
values[2] = -(values[1]);
return values[2] end)() ~= 0.0)
)lua"
        },
        {
            "-1", true, R"lua(
((function() local values = {};
values[1] = 1.0;
values[2] = -(values[1]);
return values[2] end)() ~= 0.0)
)lua"
        },
        {
            "2 < 1 < 1", true, R"lua(
((function() local values = {};
values[1] = 2.0;
values[2] = 1.0;
values[3] = (values[1] < values[2]) and 1.0 or 0.0;
values[4] = 1.0;
values[5] = (values[3] < values[4]) and 1.0 or 0.0;
return values[5] end)() ~= 0.0)
)lua"
        },
        {
            "2 > 1 == 1", true, R"lua(
((function() local values = {};
values[1] = 2.0;
values[2] = 1.0;
values[3] = (values[1] > values[2]) and 1.0 or 0.0;
values[4] = 1.0;
values[5] = (values[3] == values[4]) and 1.0 or 0.0;
return values[5] end)() ~= 0.0)
)lua"
        },
        {
            "(2 > 1) + (3 != 4) == 2", true, R"lua(
((function() local values = {};
values[1] = 2.0;
values[2] = 1.0;
values[3] = (values[1] > values[2]) and 1.0 or 0.0;
values[4] = 3.0;
values[5] = 4.0;
values[6] = (values[4] ~= values[5]) and 1.0 or 0.0;
values[7] = values[3] + values[6];
values[8] = 2.0;
values[9] = (values[7] == values[8]) and 1.0 or 0.0;
return values[9] end)() ~= 0.0)
)lua"
        },
        {
            "round(-2.5) <= -3", true, R"lua(
((function() local values = {};
values[1] = 2.5;
values[2] = -(values[1]);
values[3] = math.floor(math.abs(values[2])) + 0.0;
if math.abs(values[2]) - values[3] >= 0.5 then values[3] = values[3] + 1.0 end;
if values[2] < 0.0 or 1.0 / values[2] < 0.0 then values[3] = -values[3] end;
values[4] = 3.0;
values[5] = -(values[4]);
values[6] = (values[3] <= values[5]) and 1.0 or 0.0;
return values[6] end)() ~= 0.0)
)lua"
        },
        {
            "max(1,2) == 2", true, R"lua(
((function() local values = {};
values[1] = 1.0;
values[2] = 2.0;
values[3] = values[1];
if values[2] > values[3] then values[3] = values[2] end;
values[4] = 2.0;
values[5] = (values[3] == values[4]) and 1.0 or 0.0;
return values[5] end)() ~= 0.0)
)lua"
        },
        {
            "celsius(from_celsius(37)) == 37", true, R"lua(
((function() local values = {};
values[1] = 37.0;
local native_float = function(value) return (string.unpack("f", string.pack("f", value))) end;
values[2] = native_float(values[1] + native_float(273.150));
values[3] = native_float(native_float(values[2]) - native_float(273.150));
values[4] = 37.0;
values[5] = (values[3] == values[4]) and 1.0 or 0.0;
return values[5] end)() ~= 0.0)
)lua"
        }
    };
    for( const predicate_case &row : cases ) {
        CAPTURE( row.source );
        const sol::protected_function_result call = fixture.lua.safe_script(
                std::string( "return " ) + row.lua_expression, sol::script_pass_on_error );
        REQUIRE( call.valid() );
        CHECK( call.get<bool>() == row.expected );
    }
}

#endif // defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
