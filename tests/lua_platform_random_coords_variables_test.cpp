#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/calendar.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/point.h"
#include <cstddef>
#include <initializer_list>
#include <array>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "game.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/rng.h"

TEST_CASE( "lua_platform_duration_ranges_match_native_value_pair_and_rng_state",
           "[lua][platform][random_range][time][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    const cata_default_random_engine saved_rng = rng_get_engine(); // NOLINT(cata-determinism)
    global_variables::impl_t saved_globals = get_globals().get_global_values();
    const on_out_of_scope restore_state( [&]() {
        rng_get_engine() = saved_rng;
        get_globals().set_global_values( std::move( saved_globals ) );
    } );
    const std::vector<std::string> sources = {
        "[0,0]", "[-3,5]", "[2147483647,-2147483648]", R"(["infinite","infinite"])",
        R"([{"context_val":"left","default":"infinite"},{"global_val":"right","default":"-3 turns"}])"
    };
    dialogue conversation;
    if( g != nullptr ) {
        conversation.bind_world( &g->runtime() );
    }
    conversation.set_value( "left", -3.9 );
    get_globals().set_global_value( "right", 2.9 );
    constexpr unsigned int seed = 58168;
    CAPTURE( seed );
    rng_set_engine_seed( seed );
    std::vector<int> expected;
    for( const std::string &source : sources ) {
        duration_or_var native;
        native.deserialize( json_loader::from_string( source ) );
        expected.push_back( to_turns<int>( native.evaluate( conversation ) ) );
    }
    const int expected_next = rng( -100, 100 );
    const cata_default_random_engine expected_rng = rng_get_engine(); // NOLINT(cata-determinism)
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "native_duration_range", 4906, lua );
    const on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    lua["ccb"] = ccb;
    const sol::protected_function_result installed = lua.safe_script( R"(
ccb.runtime.handler("duration_ranges", function()
    local services=ccb.services
    local function draw(lower,upper)
        lower=services.time.duration_from_turns(lower)
        upper=services.time.duration_from_turns(upper)
        return services.time.duration(services.random.native_int(
            math.min(lower.turns,upper.turns),math.max(lower.turns,upper.turns)),"turn").turns
    end
    results={draw(0,0),draw(-3,5),draw(2147483647,-2147483648),draw(21474836,21474836)}
    local left=services.variables.get_context_number({left=-3.9},"left")
    local right=services.variables.get_global_number("right")
    assert(left.ok and right.ok and left.value.exists and right.value.exists)
    results[5]=draw(left.value.value,right.value.value)
    following_draw=services.random.native_int(-100,100)
    done=true
end)
ccb.runtime.on("world_ready","duration_ranges")
)" );
    REQUIRE( installed.valid() );
    rng_set_engine_seed( seed );
    runtime_world_ready( true );
    REQUIRE( lua["done"].get_or( false ) );
    const sol::table actual = lua["results"];
    for( std::size_t i = 0; i < expected.size(); ++i ) {
        CHECK( actual[i + 1].get<int>() == expected[i] );
    }
    CHECK( lua["following_draw"].get<int>() == expected_next );
    CHECK( rng_get_engine() == expected_rng );
}

TEST_CASE( "lua_platform_single_axis_location_ranges_match_native_coordinates_and_rng",
           "[lua][platform][random_range][coords][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    const cata_default_random_engine saved_rng = rng_get_engine(); // NOLINT(cata-determinism)
    global_variables::impl_t saved_globals = get_globals().get_global_values();
    const on_out_of_scope restore_state( [&]() {
        rng_get_engine() = saved_rng;
        get_globals().set_global_values( std::move( saved_globals ) );
    } );
    struct location_range_case {
        int axis;
        double lower;
        double upper;
        bool overmap;
        bool paired_z = false;
        bool singleton_y = false;
    };
    std::vector<location_range_case> cases;
    for( int axis = 0; axis < 3; ++axis ) {
        for( const auto &bounds : std::vector<std::pair<double, double>> {
        { -2.7, 3.9 }, { 3.9, -2.7 }, { 0.9, 0.1 },
        { 2147483647.9, 2147483647.1 }, { -2147483648.9, -2147483648.1 },
        { -2147483648.0, 2147483647.0 }
    } ) {
            cases.push_back( { axis, bounds.first, bounds.second, false } );
            if( axis < 2 ) {
                cases.push_back( { axis, bounds.first, bounds.second, false, true } );
            }
            if( bounds.first >= -3 && bounds.first <= 4 && bounds.second >= -3 && bounds.second <= 4 ) {
                cases.push_back( { axis, bounds.first, bounds.second, true } );
            }
        }
    }
    // Both XY ranges are fixed after truncation: their values and
    // shared RNG consumption are independent of argument evaluation order.
    cases.push_back( { 0, 3.9, 3.1, false, true, true } );
    cases.push_back( { 0, 3.9, 3.1, true, true, true } );
    constexpr unsigned int seed = 58169;
    CAPTURE( seed );
    const tripoint_abs_ms origin = tripoint_abs_ms::zero;
    get_globals().set_global_value( "location_range_source", origin );
    rng_set_engine_seed( seed );
    const int omt_ms_step = project_to<coords::ms>( tripoint_abs_omt( 1, 0, 0 ) ).x();
    std::vector<tripoint> expected;
    for( const location_range_case &range : cases ) {
        const int lo = static_cast<int>( range.lower );
        const int hi = static_cast<int>( range.upper );
        tripoint offset = tripoint::zero;
        const int drawn = rng( std::min( lo, hi ), std::max( lo, hi ) );
        if( range.axis == 0 ) {
            offset.x = drawn;
        } else if( range.axis == 1 ) {
            offset.y = drawn;
        } else {
            offset.z = drawn;
        }
        if( range.singleton_y ) {
            offset.y = rng( 7, 7 );
        }
        if( range.overmap ) {
            if( range.axis < 2 ) {
                if( range.axis == 0 ) {
                    offset.x *= omt_ms_step;
                } else {
                    offset.y *= omt_ms_step;
                }
            }
            if( range.singleton_y ) {
                offset.y *= omt_ms_step;
            }
        }
        if( range.paired_z ) {
            offset.z = rng( 7, 9 );
        }
        expected.push_back( ( origin + offset ).raw() );
    }
    const int expected_next = rng( -100, 100 );
    const cata_default_random_engine expected_rng = rng_get_engine(); // NOLINT(cata-determinism)
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math, sol::lib::table );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "single_axis_location_ranges", 4913, lua );
    const on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    lua["ccb"] = ccb;
    sol::table inputs = lua.create_table();
    for( std::size_t index = 0; index < cases.size(); ++index ) {
        const location_range_case &range = cases[index];
        sol::table row = lua.create_table();
        row["axis"] = range.axis + 1;
        row["lower"] = static_cast<int>( range.lower );
        row["upper"] = static_cast<int>( range.upper );
        row["overmap"] = range.overmap;
        row["paired_z"] = range.paired_z;
        row["singleton_y"] = range.singleton_y;
        inputs[index + 1] = row;
    }
    lua["inputs"] = inputs;
    REQUIRE( lua.safe_script( R"(
        ccb.runtime.handler('single_axis_ranges', function()
            local services = ccb.services
            local read = services.variables.get_global_tripoint('location_range_source')
            assert(read.ok and read.value.exists)
            results = {}
            for index, input in ipairs(inputs) do
                local offset = {0, 0, 0}
                offset[input.axis] = services.random.native_int(
                    math.min(input.lower, input.upper), math.max(input.lower, input.upper))
                if input.singleton_y then offset[2] = services.random.native_int(7, 7) end
                if input.overmap and input.axis < 3 then
                    offset[input.axis] = offset[input.axis] * services.coords.tripoint_rel_omt(1, 0, 0):to('ms').x
                end
                if input.singleton_y and input.overmap then
                    offset[2] = offset[2] * services.coords.tripoint_rel_omt(1, 0, 0):to('ms').x
                end
                if input.paired_z then offset[3] = services.random.native_int(7, 9) end
                results[index] = read.value.value:add(services.coords.tripoint_rel_ms(
                    offset[1], offset[2], offset[3]))
            end
            following_draw = services.random.native_int(-100, 100)
            done = true
        end)
        ccb.runtime.on('world_ready', 'single_axis_ranges')
    )", sol::script_pass_on_error ).valid() );
    rng_set_engine_seed( seed );
    runtime_world_ready( true );
    REQUIRE( lua["done"].get_or( false ) );
    const sol::table actual = lua["results"];
    for( std::size_t index = 0; index < expected.size(); ++index ) {
        CAPTURE( index );
        CHECK( actual[index + 1].get<script_tripoint_coord>().to_native() == expected[index] );
    }
    CHECK( lua["following_draw"].get<int>() == expected_next );
    CHECK( rng_get_engine() == expected_rng );
}

TEST_CASE( "lua_platform_variable_numeric_ranges_match_native_presence_types_and_rng",
           "[lua][platform][random_range][variables][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    const cata_default_random_engine saved_rng = rng_get_engine(); // NOLINT(cata-determinism)
    global_variables::impl_t saved_globals = get_globals().get_global_values();
    const on_out_of_scope restore_state( [&]() {
        rng_get_engine() = saved_rng;
        get_globals().set_global_values( std::move( saved_globals ) );
    } );
    avatar alpha;
    if( g != nullptr ) {
        alpha.bind_world( &g->runtime() );
    }
    avatar beta;
    if( g != nullptr ) {
        beta.bind_world( &g->runtime() );
    }
    alpha.normalize();
    beta.normalize();
    ccb::domains::character::setID( alpha,  character_id( 4914 ), true );
    ccb::domains::character::setID( beta,  character_id( 4915 ), true );
    struct bound_case {
        const char *scope_name;
        var_type scope;
        std::string key;
        int mode;
    };
    const std::array<std::pair<const char *, var_type>, 5> scopes = {{
            { "u_val", var_type::u }, { "npc_val", var_type::npc },
            { "global_val", var_type::global }, { "context_val", var_type::context },
            { "var_val", var_type::var }
        }
    };
    std::vector<bound_case> cases;
    for( const auto &scope : scopes ) {
        for( const std::string &key : {
                 std::string{}, std::string( "raw\0bound", 9 ),
                 std::string( 10000, 'k' )
             } ) {
            for( int mode = 0; mode < 7; ++mode ) {
                if( scope.second != var_type::context || mode != 6 ) {
                    // Lua callback strings are ordinary strings, not legacy values.
                    cases.push_back( { scope.first, scope.second, key, mode } );
                }
            }
        }
    }
    const auto lower_value = []( int mode ) -> std::optional<diag_value> {
        switch( mode )
    {
        case 0:
            return std::nullopt;
        case 1:
            return diag_value{};
        case 2:
            return diag_value( -3.9 );
            case 3:
                return diag_value( diag_array( 5000, diag_value( 4.0 ) ) );
            case 4:
                return diag_value( std::string( "-3.9" ) );
            case 5:
                return diag_value( true );
            default:
                return diag_value( diag_value::legacy_value( "7.9" ) );
        }
    };
    const auto reset_case = [&]( const bound_case & bound, dialogue & conversation ) {
        alpha.remove_value( bound.key );
        beta.remove_value( bound.key );
        get_globals().remove_global_value( bound.key );
        get_globals().set_global_value( "numeric_range_upper", bound.mode == 1 ? 0.9 : 4.9 );
        if( bound.scope == var_type::var ) {
            conversation.set_value( bound.key, diag_value( "n_" + bound.key ) );
        }
        if( const auto value = lower_value( bound.mode ) ) {
            write_var_value( bound.scope == var_type::var ? var_type::npc : bound.scope,
                             bound.key, &conversation, *value );
        }
    };
    constexpr unsigned int seed = 58170;
    CAPTURE( seed );
    rng_set_engine_seed( seed );
    std::vector<int> expected;
    std::vector<std::string> expected_diagnostics;
    for( const bound_case &bound : cases ) {
        dialogue conversation( get_talker_for( alpha ), get_talker_for( beta ) );
        if( g != nullptr ) {
            conversation.bind_world( &g->runtime() );
        }
        reset_case( bound, conversation );
        std::ostringstream input;
        {
            JsonOut writer( input );
            writer.start_array();
            writer.start_object();
            writer.member( bound.scope_name, bound.key );
            writer.member( "default", -2.7 );
            writer.end_object();
            writer.start_object();
            writer.member( "global_val", "numeric_range_upper" );
            writer.end_object();
            writer.end_array();
        }
        dbl_or_var native;
        native.deserialize( json_loader::from_string( input.str() ) );
        expected_diagnostics.push_back( capture_debugmsg_during( [&]() {
            expected.push_back( static_cast<int>( native.evaluate( conversation ) ) );
        } ) );
    }
    const int expected_next = rng( -100, 100 );
    const cata_default_random_engine expected_rng = rng_get_engine(); // NOLINT(cata-determinism)
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math, sol::lib::string );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "variable_numeric_ranges", 4916, lua );
    const on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    lua["ccb"] = ccb;
    sol::table inputs = lua.create_table();
    for( std::size_t index = 0; index < cases.size(); ++index ) {
        sol::table row = lua.create_table();
        row["scope"] = cases[index].scope_name;
        row["key"] = cases[index].key;
        inputs[index + 1] = row;
    }
    lua["inputs"] = inputs;
    lua.set_function( "prepare_bound", [&]( std::size_t index ) {
        const std::size_t world_generation = cata::lua_platform::detail::runtime_world_generation_storage();
        lua["alpha"] = game_handle::from_creature( alpha, { "avatar", 4914, 0, 0, 0, {} },
                       owner->handle_runtime(), world_generation );
        lua["beta"] = game_handle::from_creature( beta, { "avatar", 4915, 0, 0, 0, {} },
                      owner->handle_runtime(), world_generation );
        const bound_case &bound = cases.at( index - 1 );
        dialogue conversation( get_talker_for( alpha ), get_talker_for( beta ) );
        if( g != nullptr ) {
            conversation.bind_world( &g->runtime() );
        }
        reset_case( bound, conversation ); // Construct a fresh legacy value, with no conversion cache.
        sol::table data = lua.create_table();
        if( bound.scope == var_type::var ) {
            data.raw_set( bound.key, "n_" + bound.key );
        } else if( bound.scope == var_type::context && bound.mode != 0 ) {
            if( bound.mode == 1 ) {
                data.raw_set( bound.key, ccb["services"]["types"]["null"].get<sol::object>() );
            } else if( bound.mode == 2 ) {
                data.raw_set( bound.key, -3.9 );
            } else if( bound.mode == 3 ) {
                sol::table array = lua.create_table();
                for( int entry = 1; entry <= 5000; ++entry ) {
                    array[entry] = 4.0;
                }
                data.raw_set( bound.key, array );
            } else if( bound.mode == 4 ) {
                data.raw_set( bound.key, std::string( "-3.9" ) );
            } else {
                data.raw_set( bound.key, true );
            }
        }
        return data;
    } );
    std::vector<std::string> actual_diagnostics;
    lua.set_function( "capture_bound_draw", [&]( const sol::protected_function & draw ) {
        int value = 0;
        actual_diagnostics.push_back( capture_debugmsg_during( [&]() {
            const sol::protected_function_result call = draw();
            INFO( ( call.valid() ? "" : call.get<sol::error>().what() ) );
            REQUIRE( call.valid() );
            value = call.get<int>();
        } ) );
        return value;
    } );
    REQUIRE( lua.safe_script( R"(
        ccb.runtime.handler('variable_ranges', function()
            local variables = ccb.services.variables
            local function value(result) assert(result.ok); return result.value end
            local function read(scope, key, data)
                if scope == 'var_val' then
                    local pointer = value(variables.get_context_string(data, key))
                    if not pointer.exists then return pointer end
                    local text = pointer.value
                    if string.sub(text, 1, 2) == 'u_' then scope, key = 'u_val', string.sub(text, 3)
                    elseif string.sub(text, 1, 2) == 'n_' then scope, key = 'npc_val', string.sub(text, 3)
                    elseif string.sub(text, 1, 1) == '_' then scope, key = 'context_val', string.sub(text, 2)
                    else scope, key = 'global_val', text end
                end
                if scope == 'global_val' then return value(variables.get_global_number(key)) end
                if scope == 'context_val' then return value(variables.get_context_number(data, key)) end
                return value(variables.get_number(scope == 'u_val' and alpha or beta, key))
            end
            results = {}
            for index, input in ipairs(inputs) do
                local data = prepare_bound(index)
                results[index] = capture_bound_draw(function()
                    local lower = read(input.scope, input.key, data)
                    local upper = read('global_val', 'numeric_range_upper', data)
                    lower = math.modf(lower.exists and lower.value or -2.7)
                    upper = math.modf(upper.exists and upper.value or 0)
                    return ccb.services.random.native_int(math.min(lower, upper), math.max(lower, upper))
                end)
            end
            following_draw = ccb.services.random.native_int(-100, 100)
            done = true
        end)
        ccb.runtime.on('world_ready', 'variable_ranges')
    )", sol::script_pass_on_error ).valid() );
    rng_set_engine_seed( seed );
    runtime_world_ready( true );
    REQUIRE( lua["done"].get_or( false ) );
    const sol::table actual = lua["results"];
    REQUIRE( actual_diagnostics.size() == cases.size() );
    for( std::size_t index = 0; index < expected.size(); ++index ) {
        CAPTURE( index );
        CHECK( actual[index + 1].get<int>() == expected[index] );
        CHECK( actual_diagnostics[index] == expected_diagnostics[index] );
    }
    CHECK( lua["following_draw"].get<int>() == expected_next );
    CHECK( rng_get_engine() == expected_rng );
}

#endif
