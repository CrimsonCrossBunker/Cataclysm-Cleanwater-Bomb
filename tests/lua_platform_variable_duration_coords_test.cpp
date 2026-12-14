#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "cata_catch.h"
#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "avatar.h"
#include "domains/character/character_id.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/dialogue/talker.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/math_parser_diag_value.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "lua_platform_variable_test_helpers.h"

using namespace cata::lua_platform_test;
using cata::lua_platform::game_handle;

TEST_CASE( "lua_platform_numeric_variable_duration_matches_native_presence_and_conversion",
           "[lua][platform][semantic][variables][time]" )
{
    global_values_restore restore_global_values;
    variable_api_fixture fixture;
    const sol::protected_function read_global = fixture.variables["get_global_number"];
    const sol::protected_function read_context = fixture.variables["get_context_number"];
    const sol::protected_function duration = fixture.services["time"]["duration_from_turns"];
    const std::string key = std::string( 300, 'k' ) + '\0' + "tail";
    const std::vector<std::optional<diag_value>> values = {
        std::nullopt, diag_value{}, diag_value( 0.0 ), diag_value( 3.9 ), diag_value( -3.9 ),
        diag_value( 2147483647.75 ), diag_value( -2147483648.75 ),
        diag_value( std::string( "3.9" ) ), diag_value( diag_array( 5000, diag_value( 4.0 ) ) ),
        diag_value( tripoint_abs_ms( 3, 4, 5 ) ),
        diag_value( diag_value::legacy_value( "-3.9" ) ),
        diag_value( diag_value::legacy_value( "not-a-number" ) ),
    };
    for( const bool context_scope : {
             false, true
         } ) {
        for( const int fallback : {
                 0, 7, calendar::INDEFINITELY_LONG
             } ) {
            for( std::size_t i = 0; i < values.size(); ++i ) {
                if( context_scope && i >= 10 ) {
                    continue; // Lua callback values do not have a legacy-string type.
                }
                CAPTURE( context_scope, fallback, i );
                dialogue conversation;
                if( g != nullptr ) {
                    conversation.bind_world( &g->runtime() );
                }
                get_globals().remove_global_value( key );
                if( values[i] ) {
                    if( context_scope ) {
                        conversation.set_value( key, *values[i] );
                    } else {
                        get_globals().set_global_value( key, *values[i] );
                    }
                }
                std::ostringstream input;
                JsonOut writer( input );
                writer.start_object();
                writer.member( context_scope ? "context_val" : "global_val", key );
                writer.member( "default", fallback );
                writer.end_object();
                duration_or_var native;
                native.deserialize( json_loader::from_string( input.str() ) );
                time_duration expected;
                const std::string native_diagnostic = capture_debugmsg_during( [&]() {
                    expected = native.evaluate( conversation );
                } );
                sol::table data = fixture.lua.create_table();
                if( context_scope && values[i] ) {
                    if( i == 1 ) {
                        data.raw_set( key, fixture.services["types"]["null"].get<sol::object>() );
                    } else if( values[i]->is_dbl() ) {
                        data.raw_set( key, values[i]->dbl() );
                    } else if( values[i]->is_str() ) {
                        data.raw_set( key, values[i]->str() );
                    } else if( values[i]->is_array() ) {
                        sol::table oversized = fixture.lua.create_table();
                        for( int entry = 1; entry <= 5000; ++entry ) {
                            oversized[entry] = 4.0;
                        }
                        data.raw_set( key, oversized );
                    } else {
                        data.raw_set( key, cata::lua_platform::script_tripoint_coord::from_native(
                                          coords::origin::abs, coords::scale::map_square,
                                          values[i]->tripoint().raw() ) );
                    }
                } else if( !context_scope && values[i] ) {
                    // Reset the legacy conversion cache before the second path.
                    get_globals().set_global_value( key, *values[i] );
                }
                time_duration actual;
                const std::string platform_diagnostic = capture_debugmsg_during( [&]() {
                    const sol::table result = context_scope ? require_value( read_context( data, key ) ) :
                                              require_value( read_global( key ) );
                    CHECK( result["exists"].get<bool>() == values[i].has_value() );
                    if( !result["exists"].get<bool>() ) {
                        CHECK( result["value"].get<sol::object>().get_type() == sol::type::nil );
                        actual = time_duration::from_turns( fallback );
                    } else {
                        const sol::protected_function_result converted = duration( result["value"].get<double>() );
                        REQUIRE( converted.valid() );
                        actual = converted.get<cata::lua_platform::script_time_duration>().to_native();
                    }
                } );
                CHECK( actual == expected );
                CHECK( platform_diagnostic == native_diagnostic );
            }
        }
    }
    sol::table data = fixture.lua.create_table();
    data.raw_set( key, true );
    CHECK( require_value( read_context( data,
                                        key ) )["value"].get<double>() == diag_value( true ).dbl() );
    data.raw_set( key, false );
    CHECK( require_value( read_context( data,
                                        key ) )["value"].get<double>() == diag_value( false ).dbl() );
    const sol::table missing = require_value( read_context( sol::nil, key ) );
    CHECK_FALSE( missing["exists"].get<bool>() );
    for( const double bad : {
             std::numeric_limits<double>::infinity(),
             -std::numeric_limits<double>::infinity(),
             std::numeric_limits<double>::quiet_NaN(), 2147483648.0, -2147483649.0
         } ) {
        CAPTURE( bad );
        const sol::protected_function_result rejected = duration( bad );
        CHECK_FALSE( rejected.valid() );
    }
}
TEST_CASE( "lua_platform_coordinate_variable_reads_match_native_types_presence_and_projection",
           "[lua][platform][semantic][variables][coords]" )
{
    global_values_restore restore_global_values;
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
    ccb::domains::character::setID( alpha,  character_id( 4925 ), true );
    ccb::domains::character::setID( beta,  character_id( 4926 ), true );
    variable_api_fixture fixture;
    const game_handle alpha_handle = game_handle::from_creature(
                                         alpha, { "avatar", alpha.getID().get_value(), 0, 0, 0, {} }, fixture.runtime, 1 );
    const game_handle beta_handle = game_handle::from_creature(
                                        beta, { "avatar", beta.getID().get_value(), 0, 0, 0, {} }, fixture.runtime, 1 );
    const sol::protected_function read_owner = fixture.variables["get_tripoint"];
    const sol::protected_function read_global = fixture.variables["get_global_tripoint"];
    const sol::protected_function read_context = fixture.variables["get_context_tripoint"];
    const tripoint negative( -25, 49, -3 );
    const std::vector<std::optional<diag_value>> values = {
        std::nullopt, diag_value{}, diag_value( tripoint_abs_ms( negative ) ),
        diag_value( tripoint_abs_ms( std::numeric_limits<int>::min(),
                                     std::numeric_limits<int>::max(), 0 ) ),
        diag_value( 3.9 ), diag_value( true ), diag_value( negative.to_string() ),
        diag_value( diag_array( 5000, diag_value( 4.0 ) ) ),
        diag_value( diag_value::legacy_value( negative.to_string() ) ),
        diag_value( diag_value::legacy_value( "not-a-coordinate" ) ),
    };
    for( const var_type scope : {
             var_type::u, var_type::npc, var_type::global, var_type::context
         } ) {
        for( const std::string &key : {
                 std::string{}, std::string( "raw\0tail", 8 ),
                 std::string( 10000, 'k' ), std::string( "坐标" )
             } ) {
            for( std::size_t index = 0; index < values.size(); ++index ) {
                if( scope == var_type::context && index >= 8 ) {
                    continue; // Callback Lua strings do not have a legacy storage type.
                }
                CAPTURE( scope, key.size(), index );
                dialogue conversation( get_talker_for( alpha ), get_talker_for( beta ) );
                if( g != nullptr ) {
                    conversation.bind_world( &g->runtime() );
                }
                sol::table data = fixture.lua.create_table();
                const auto reset_storage = [&]() {
                    alpha.remove_value( key );
                    beta.remove_value( key );
                    get_globals().remove_global_value( key );
                    if( values[index] ) {
                        switch( scope ) {
                            case var_type::u:
                                alpha.set_value( key, *values[index] );
                                break;
                            case var_type::npc:
                                beta.set_value( key, *values[index] );
                                break;
                            case var_type::global:
                                get_globals().set_global_value( key, *values[index] );
                                break;
                            default:
                                conversation.set_value( key, *values[index] );
                                break;
                        }
                    }
                };
                reset_storage();
                const var_info info{ scope, key };
                tripoint_abs_ms expected;
                const std::string native_diagnostic = capture_debugmsg_during( [&]() {
                    expected = read_var_value( info, conversation ).tripoint();
                } );
                reset_storage(); // Do not reuse a Native legacy conversion cache as evidence.
                if( scope == var_type::context && values[index] ) {
                    if( index == 1 ) {
                        data.raw_set( key, fixture.services["types"]["null"].get<sol::object>() );
                    } else if( index == 5 ) {
                        data.raw_set( key, true );
                    } else if( values[index]->is_dbl() ) {
                        data.raw_set( key, values[index]->dbl() );
                    } else if( values[index]->is_str() ) {
                        data.raw_set( key, values[index]->str() );
                    } else if( values[index]->is_array() ) {
                        sol::table oversized = fixture.lua.create_table();
                        for( int entry = 1; entry <= 5000; ++entry ) {
                            oversized[entry] = 4.0;
                        }
                        data.raw_set( key, oversized );
                    } else {
                        data.raw_set( key, cata::lua_platform::script_tripoint_coord::from_native(
                                          coords::origin::abs, coords::scale::map_square, values[index]->tripoint().raw() ) );
                    }
                }
                tripoint actual;
                const std::string platform_diagnostic = capture_debugmsg_during( [&]() {
                    const sol::table result = scope == var_type::context ? require_value( read_context( data, key ) ) :
                                              scope == var_type::global ? require_value( read_global( key ) ) :
                                              require_value( read_owner( scope == var_type::u ? alpha_handle : beta_handle, key ) );
                    CHECK( result["exists"].get<bool>() == values[index].has_value() );
                    if( result["exists"].get<bool>() ) {
                        const cata::lua_platform::script_tripoint_coord coordinate =
                            result["value"].get<cata::lua_platform::script_tripoint_coord>();
                        CHECK( coordinate.native_origin() == coords::origin::abs );
                        CHECK( coordinate.native_scale() == coords::scale::map_square );
                        actual = coordinate.to_native();
                        CHECK( coordinate.project_to( "omt" ).to_native() ==
                               project_to<coords::omt>( expected ).raw() );
                    } else {
                        CHECK( result["value"].get<sol::object>().get_type() == sol::type::nil );
                        actual = tripoint::zero; // Native read_var_value missing -> monostate -> zero.
                    }
                } );
                CHECK( actual == expected.raw() );
                CHECK( platform_diagnostic == native_diagnostic );
            }
        }
    }
    sol::table invalid = fixture.lua.create_table();
    for( const cata::lua_platform::script_tripoint_coord &coordinate : {
             cata::lua_platform::script_tripoint_coord::from_native(
                 coords::origin::abs, coords::scale::overmap_terrain, negative ),
             cata::lua_platform::script_tripoint_coord::from_native(
                 coords::origin::relative, coords::scale::map_square, negative )
         } ) {
        invalid["key"] = coordinate;
        CHECK_FALSE( read_context( invalid, "key" ).valid() );
    }
    const sol::table missing = require_value( read_context( sol::nil, "key" ) );
    CHECK_FALSE( missing["exists"].get<bool>() );
}
TEST_CASE( "lua_platform_indirect_numeric_duration_matches_native_participants_and_pointer_types",
           "[lua][platform][semantic][variables][time]" )
{
    global_values_restore restore_global_values;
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
    ccb::domains::character::setID( alpha,  character_id( 4921 ), true );
    ccb::domains::character::setID( beta,  character_id( 4922 ), true );
    variable_api_fixture fixture;
    fixture.lua.open_libraries( sol::lib::string );
    fixture.lua["services"] = fixture.services;
    fixture.lua["alpha"] = game_handle::from_creature(
                               alpha, { "avatar", alpha.getID().get_value(), 0, 0, 0, {} }, fixture.runtime, 1 );
    fixture.lua["beta"] = game_handle::from_creature(
                              beta, { "avatar", beta.getID().get_value(), 0, 0, 0, {} }, fixture.runtime, 1 );
    // The migration tool tests execute the generated expression. Here the
    // same one-pass operation calls real registered APIs against Native
    // duration_or_var, including diagnostics and unrelated large arrays.
    const sol::protected_function_result loaded = fixture.lua.safe_script( R"(
        local function value(result) assert(result.ok); return result.value end
        function read_duration(data, pointer_key, fallback)
            local pointer = value(services.variables.get_context_string(data, pointer_key))
            if pointer.exists == false then return services.time.duration(fallback, "turn") end
            local text, result = pointer.value
            if string.sub(text, 1, 2) == "u_" then
                result = value(services.variables.get_number(alpha, string.sub(text, 3)))
            elseif string.sub(text, 1, 2) == "n_" then
                result = value(services.variables.get_number(beta, string.sub(text, 3)))
            elseif string.sub(text, 1, 1) == "_" then
                result = value(services.variables.get_context_number(data, string.sub(text, 2)))
            else
                result = value(services.variables.get_global_number(text))
            end
            if result.exists == false then return services.time.duration(fallback, "turn") end
            return services.time.duration_from_turns(result.value)
        end
    )", sol::script_pass_on_error );
    REQUIRE( loaded.valid() );
    const sol::protected_function read_duration = fixture.lua["read_duration"];
    const std::string pointer_key = std::string( "pointer\0", 8 ) + std::string( 300, 'p' );
    const std::string raw_key = std::string( "raw\0tail", 8 );
    const std::vector<std::optional<diag_value>> pointers = {
        std::nullopt, diag_value{}, diag_value( 12.0 ),
        diag_value( diag_array( 5000, diag_value( 4.0 ) ) ),
        diag_value( "u_key" ), diag_value( "n_key" ), diag_value( "_key" ), diag_value( "key" ),
        diag_value( "u_" ), diag_value( "n_" ), diag_value( "_" ), diag_value( "" ),
        diag_value( "var_next" ), diag_value( "u_" + raw_key ),
        diag_value( std::string( 10000, 'k' ) ),
    };
    for( std::size_t index = 0; index < pointers.size(); ++index ) {
        for( const bool present : {
                 false, true
             } ) {
            for( const int fallback : {
                     -7, calendar::INDEFINITELY_LONG
                     } ) {
                CAPTURE( index, present, fallback );
                dialogue conversation( get_talker_for( alpha ), get_talker_for( beta ) );
                if( g != nullptr ) {
                    conversation.bind_world( &g->runtime() );
                }
                sol::table data = fixture.lua.create_table();
                for( const std::string &key : {
                         std::string( "key" ), std::string{}, raw_key,
                         std::string( "var_next" ), std::string( 10000, 'k' )
                     } ) {
                    alpha.remove_value( key );
                    beta.remove_value( key );
                    get_globals().remove_global_value( key );
                    if( present ) {
                        // Distinct values detect accidental scope/owner fallback.
                        alpha.set_value( key, diag_value( 3.9 ) );
                        beta.set_value( key, diag_value( -4.9 ) );
                        conversation.set_value( key, diag_value( 5.9 ) );
                        data.raw_set( key, 5.9 );
                        get_globals().set_global_value( key, diag_value( -6.9 ) );
                    }
                }
                if( pointers[index] ) {
                    conversation.set_value( pointer_key, *pointers[index] );
                    if( index == 1 ) {
                        data.raw_set( pointer_key, fixture.services["types"]["null"].get<sol::object>() );
                    } else if( pointers[index]->is_dbl() ) {
                        data.raw_set( pointer_key, pointers[index]->dbl() );
                    } else if( pointers[index]->is_array() ) {
                        sol::table oversized = fixture.lua.create_table();
                        for( int entry = 1; entry <= 5000; ++entry ) {
                            oversized[entry] = 4.0;
                        }
                        data.raw_set( pointer_key, oversized );
                    } else {
                        data.raw_set( pointer_key, pointers[index]->str() );
                    }
                }
                std::ostringstream input;
                JsonOut writer( input );
                writer.start_object();
                writer.member( "var_val", pointer_key );
                writer.member( "default", fallback );
                writer.end_object();
                duration_or_var native;
                native.deserialize( json_loader::from_string( input.str() ) );
                time_duration expected;
                const std::string native_diagnostic = capture_debugmsg_during( [&]() {
                    expected = native.evaluate( conversation );
                } );
                time_duration actual;
                const std::string platform_diagnostic = capture_debugmsg_during( [&]() {
                    const sol::protected_function_result converted = read_duration( data, pointer_key, fallback );
                    REQUIRE( converted.valid() );
                    actual = converted.get<cata::lua_platform::script_time_duration>().to_native();
                } );
                CHECK( actual == expected );
                CHECK( platform_diagnostic == native_diagnostic );
            }
        }
    }
}

#endif // defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
