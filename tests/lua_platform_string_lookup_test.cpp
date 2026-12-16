#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/debug.h"
#include "domains/systems/type_id.h"
#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "game.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "scripting/lua_platform/lua_platform_variables.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/npc/npc.h"
#include "domains/systems/rng.h"
#include "domains/systems/translation.h"
#include "domains/worldgen/weather.h"

namespace cata::lua_platform
{
class runtime;
}  // namespace cata::lua_platform

TEST_CASE( "lua_platform_indirect_string_assignment_matches_native_targets_and_diagnostics",
           "[lua][platform][strings][semantic]" )
{
    namespace platform = cata::lua_platform;
    platform::clear_active_runtimes();
    restore_on_out_of_scope restore_globals( get_globals().get_global_values() );
    const cata_default_random_engine saved_rng = rng_get_engine(); // NOLINT(cata-determinism)
    const on_out_of_scope restore_rng( [&saved_rng]() {
        rng_get_engine() = saved_rng;
    } );
    avatar alpha;
    if( g != nullptr ) {
        alpha.bind_world( &g->runtime() );
    }
    npc beta;
    if( g != nullptr ) {
        beta.bind_world( &g->runtime() );
    }
    alpha.normalize();
    beta.normalize();
    ccb::domains::character::setID( alpha,  character_id( 4841 ), true );
    ccb::domains::character::setID( beta,  character_id( 4842 ), true );
    platform::register_npc_handle_identity( beta );
    const on_out_of_scope retire_beta( [&]() {
        platform::retire_npc_handle_identity( beta );
    } );
    dialogue conversation( get_talker_for( alpha ), get_talker_for( beta ) );
    if( g != nullptr ) {
        conversation.bind_world( &g->runtime() );
    }
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::string );
    sol::table ccb = lua.create_table();
    const auto runtime = platform::make_runtime( "indirect_string_assignment", 4843, lua );
    const on_out_of_scope cleanup_runtime( []() {
        platform::clear_active_runtimes();
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    platform::set_active_runtimes( { runtime } );
    lua["ccb"] = ccb;
    const sol::protected_function_result loaded = lua.safe_script( R"(
local services=ccb.services
local function value(result) assert(result.ok);return result.value end
return function(alpha,beta,data,key,text)
 services.random.native_int(0,0)
 local result=value(services.variables.get_context_string(data,key))
 local name=result.exists==false and '' or result.value
 if string.sub(name,1,2)=='u_' then value(services.variables.set(alpha,string.sub(name,3),text))
 elseif string.sub(name,1,2)=='n_' then value(services.variables.set(beta,string.sub(name,3),text))
 elseif string.sub(name,1,1)=='_' then data[string.sub(name,2)]=text
 else value(services.variables.set_global(name,text)) end
end
)", sol::script_pass_on_error );
    REQUIRE( loaded.valid() );
    const sol::protected_function assign = loaded.get<sol::protected_function>();
    bool completed = false;
    lua.set_function( "accept", [&]( const sol::table & ) {
        const auto handle_for = [&]( Character &actor, const bool is_npc ) {
            return platform::game_handle::from_creature(
                       actor, { is_npc ? "npc" : "avatar", actor.getID().get_value(), 0, 0, 0, {} },
                       platform::detail::runtime_handle_identity( runtime ), platform::runtime_world_generation() );
        };
        const platform::game_handle alpha_handle = handle_for( alpha, false );
        const platform::game_handle beta_handle = handle_for( beta, true );
        const std::string assigned = std::string( "indirect\0assigned",
                                     sizeof( "indirect\0assigned" ) - 1 ) + std::string( 9000, 'a' );
        const std::vector<std::string> keys = {
            "", std::string( "pointer\0key", sizeof( "pointer\0key" ) - 1 ), std::string( 9000, 'p' )
        };
        const diag_array array_pointer( 5000, diag_value( std::string( "u_not_followed" ) ) );
        for( const std::string &key : keys ) {
            talk_effect_t native_assignment;
            native_assignment.set_effect( talk_effect_fun_t(
                                              dialogue_action::set_string(
                                                  var_info( var_type::var, key ),
                                                  { str_or_var( assigned ) }, false ) ) );
            const std::vector<std::optional<diag_value>> pointers = {
                std::nullopt, diag_value{}, diag_value( 42.0 ), diag_value( array_pointer ),
                diag_value( std::string() ), diag_value( std::string( "u_" ) ), diag_value( std::string( "n_" ) ),
                diag_value( std::string( "_" ) ), diag_value( "u_" + key ), diag_value( "n_" + key ),
                diag_value( "_" + key ), diag_value( std::string( "var_u_not_followed" ) ),
                diag_value( key ), diag_value( std::string( "global\0key", sizeof( "global\0key" ) - 1 ) )
            };
            for( const auto &pointer : pointers ) {
                conversation.remove_value( key );
                if( pointer ) {
                    conversation.set_value( key, *pointer );
                }
                // Determine the expected destination without producing a
                // second diagnostic from a wrong-type pointer.
                const std::string pointer_text = pointer && pointer->is_str() ? pointer->str() : std::string();
                const var_info target = process_variable( pointer_text );
                rng_set_engine_seed( 4844 );
                const std::string native_diagnostic = capture_debugmsg_during( [&]() {
                    for( const talk_effect_fun_t &effect : native_assignment.effects ) {
                        effect( conversation );
                    }
                } );
                const cata_default_random_engine native_rng_after = rng_get_engine(); // NOLINT(cata-determinism)
                const std::string native_value = target.type == var_type::context ? conversation.get_value( target.name ).str() :
                                                 target.type == var_type::u ? alpha.get_value( target.name ).str() :
                                                 target.type == var_type::npc ? beta.get_value( target.name ).str() :
                                                 get_globals().get_global_value( target.name ).str();
                REQUIRE( native_value == assigned );
                sol::table data = lua.create_table();
                if( pointer ) {
                    if( pointer->is_str() ) {
                        data.raw_set( key, pointer->str() );
                    } else if( pointer->is_empty() ) {
                        data.raw_set( key, ccb["services"]["types"]["null"].get<sol::object>() );
                    } else if( pointer->is_dbl() ) {
                        data.raw_set( key, 42.0 );
                    } else {
                        sol::table entries = lua.create_table();
                        for( int index = 1; index <= 5000; ++index ) {
                            entries[index] = "u_not_followed";
                        }
                        data.raw_set( key, entries );
                    }
                }
                if( target.type == var_type::u ) {
                    alpha.remove_value( target.name );
                } else if( target.type == var_type::npc ) {
                    beta.remove_value( target.name );
                } else if( target.type == var_type::global ) {
                    get_globals().remove_global_value( target.name );
                }
                rng_set_engine_seed( 4844 );
                const std::string platform_diagnostic = capture_debugmsg_during( [&]() {
                    const sol::protected_function_result result = assign(
                                alpha_handle, beta_handle, data, key, assigned );
                    REQUIRE( result.valid() );
                } );
                CAPTURE( key.size(), pointer_text.size(), target.name.size() );
                CHECK( platform_diagnostic == native_diagnostic );
                CHECK( rng_get_engine() == native_rng_after );
                const std::string actual = target.type == var_type::context ? data.raw_get<std::string>( target.name ) :
                                           target.type == var_type::u ? alpha.get_value( target.name ).str() :
                                           target.type == var_type::npc ? beta.get_value( target.name ).str() :
                                           get_globals().get_global_value( target.name ).str();
                CHECK( actual == native_value );
            }
        }
        completed = true;
    } );
    sol::protected_function_result registered = ccb["runtime"]["handler"]( "accept", lua["accept"] );
    REQUIRE( registered.valid() );
    registered = ccb["runtime"]["on"]( "world_ready", "accept" );
    REQUIRE( registered.valid() );
    platform::runtime_world_ready( true );
    REQUIRE( completed );
}

TEST_CASE( "lua_platform_global_null_is_distinct_from_removal",
           "[lua][platform][strings][semantic]" )
{
    const std::string key = "lua_semantic_null_global";
    struct global_cleanup {
        const std::string &key;
        ~global_cleanup() {
            get_globals().remove_global_value( key );
        }
    } cleanup{ key };
    REQUIRE( get_globals().maybe_get_global_value( key ) == nullptr );
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime{ owner, 1 };
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table services = lua.create_table();
    cata::lua_platform::install_variable_api( services, [runtime]() {
        return runtime;
    }, []() {
        return std::size_t( 1 );
    }, []() {}, []() {}, []() {
        return true;
    } );
    sol::protected_function set = services["variables"]["set_global"];
    sol::protected_function_result write = set( key, sol::nil );
    REQUIRE( write.valid() );
    sol::table result = write;
    REQUIRE( result["ok"].get<bool>() );
    REQUIRE( get_globals().maybe_get_global_value( key ) != nullptr );
    CHECK( get_globals().get_global_value( key ).is_empty() );
    // Global values must retain the same missing/present-null distinction
    // when consumed as dynamic strings by environment conditions.
    lua["services"] = services;
    lua["key"] = key;
    // Global resolution does not use the context.  An explicit table keeps
    // this value test independent of optional-table argument consumption.
    sol::protected_function query = lua.load( R"(
        local result = services.variables.resolve({}, nil, "global", key)
        assert(result.ok)
        local value = result.value
        if value.exists == false then return current == fallback end
        return current == tostring(value.value or "")
    )" );
    dialogue context;
    if( g != nullptr ) {
        context.bind_world( &g->runtime() );
    }
    const bool indirect = GENERATE( false, true );
    context.set_value( "environment_global_ref", key );
    const std::array<std::string, 4> seasons = { "spring", "summer", "autumn", "winter" };
    for( const std::string selector : {
             "is_season", "is_weather"
         } ) {
        const std::string current = selector == "is_season" ?
                                    seasons[season_of_year( calendar::turn )] : get_weather().weather_id.str();
        lua["current"] = current;
        lua["fallback"] = current;
        for( int state = 0; state < 4; ++state ) {
            CAPTURE( selector, state, indirect );
            get_globals().remove_global_value( key );
            if( state == 1 ) {
                get_globals().set_global_value( key, current );
            } else if( state == 2 ) {
                get_globals().set_global_value( key, "unknown" );
            } else if( state == 3 ) {
                get_globals().set_global_value( key, diag_value{} );
            }
            str_or_var native_var;
            native_var.val = var_info( indirect ? var_type::var : var_type::global,
                                       indirect ? "environment_global_ref" : key );
            native_var.default_val = current;
            const sol::protected_function_result actual = query();
            REQUIRE( actual.valid() );
            CHECK( actual.get<bool>() == ( native_var.evaluate( context ) == current ) );
        }
    }
    sol::protected_function copy = services["variables"]["copy"];
    sol::protected_function_result self_copy = copy( sol::nil, key, sol::nil, key );
    REQUIRE( self_copy.valid() );
    sol::table self_result = self_copy;
    REQUIRE( self_result["ok"].get<bool>() );
    sol::table self_metadata = self_result["value"];
    CHECK( self_metadata["source_exists"].get<bool>() );
    CHECK( self_metadata["destination_existed"].get<bool>() );
    CHECK( get_globals().get_global_value( key ).is_empty() );
    sol::protected_function_result missing_copy = copy(
                sol::nil, "lua_semantic_missing_copy_source", sol::nil, key );
    REQUIRE( missing_copy.valid() );
    sol::table missing_result = missing_copy;
    REQUIRE( missing_result["ok"].get<bool>() );
    sol::table missing_metadata = missing_result["value"];
    CHECK_FALSE( missing_metadata["source_exists"].get<bool>() );
    CHECK( get_globals().maybe_get_global_value( key ) != nullptr );
    sol::protected_function remove = services["variables"]["remove_global"];
    sol::protected_function_result erased = remove( key );
    REQUIRE( erased.valid() );
    CHECK( get_globals().maybe_get_global_value( key ) == nullptr );
}

TEST_CASE( "lua_context_string_lookup_matches_native_unrestricted_keys",
           "[lua][platform][strings][semantic]" )
{
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table services = lua.create_table();
    cata::lua_platform::install_value_type_api( lua, services, []() {} );
    sol::table data = lua.create_table();
    lua["data"] = data;
    sol::protected_function read = lua.load( R"(
        local value = data[key]
        if value == nil then return "fallback" end
        if type(value) == "string" then return value end
        return ""
    )" );
    for( const std::string &key : std::vector<std::string> {
    "", std::string( "nul\0key", 7 ), "control\nkey", std::string( 129, 'k' ), "中文键"
    } ) {
        CAPTURE( key.size() );
        std::ostringstream input;
        JsonOut writer( input );
        writer.start_object();
        writer.member( "value" );
        writer.start_object();
        writer.member( "context_val", key );
        writer.member( "default", "fallback" );
        writer.end_object();
        writer.end_object();
        const JsonObject object = json_loader::from_string( input.str() ).get_object();
        str_or_var native;
        native.deserialize( object.get_member( "value" ) );
        dialogue context;
        if( g != nullptr ) {
            context.bind_world( &g->runtime() );
        }
        lua["key"] = key;
        const auto compare = [&]( const std::string & expected ) {
            const sol::protected_function_result actual = read();
            REQUIRE( actual.valid() );
            CHECK( actual.get<std::string>() == expected );
            CHECK( native.evaluate( context ) == expected );
        };
        compare( "fallback" );
        const std::string long_value( 9000, 'v' );
        context.set_value( key, long_value );
        data.raw_set( key, long_value );
        compare( long_value );
        context.set_value( key, diag_value{} );
        data.raw_set( key, services["types"]["null"].get<sol::object>() );
        compare( "" );
        context.set_value( key, diag_value( 42.0 ) );
        data.raw_set( key, 42.0 );
        const std::string diagnostic = capture_debugmsg_during( [&]() {
            compare( "" );
        } );
        CHECK( diagnostic.find( "Type mismatch in diag_value" ) != std::string::npos );
        data.raw_set( key, sol::nil );
    }
}

TEST_CASE( "lua_migration_indirect_string_native_pointer_baseline",
           "[lua][platform][strings][semantic]" )
{
    restore_on_out_of_scope restore_globals( get_globals().get_global_values() );
    const std::string empty_global = std::string( "empty-global" ) + '\0' + "raw suffix";
    get_globals().set_global_value( "", empty_global );
    for( const std::string &key : std::vector<std::string> {
    "", std::string( "pointer\0key", 11 ), "pointer\nkey", std::string( 9000, 'p' )
    } ) {
        CAPTURE( key.size() );
        std::ostringstream input;
        JsonOut writer( input );
        writer.start_object();
        writer.member( "value" );
        writer.start_object();
        writer.member( "var_val", key );
        writer.member( "default", "fallback" );
        writer.end_object();
        writer.end_object();
        const JsonObject object = json_loader::from_string( input.str() ).get_object();
        str_or_var native;
        native.deserialize( object.get_member( "value" ) );
        translation_or_var translated;
        translated.deserialize( object.get_member( "value" ) );
        dialogue context;
        if( g != nullptr ) {
            context.bind_world( &g->runtime() );
        }
        CHECK( native.evaluate( context ) == "fallback" );
        CHECK( translated.evaluate( context ).translated() == to_translation( "fallback" ).translated() );
        context.set_value( key, diag_value{} );
        CHECK( native.evaluate( context ) == empty_global );
        CHECK( translated.evaluate( context ).translated() == empty_global );
        context.set_value( key, "" );
        CHECK( native.evaluate( context ) == empty_global );
        CHECK( translated.evaluate( context ).translated() == empty_global );
        for( const diag_value &pointer : {
                 diag_value( 42.0 ), diag_value( diag_array{ diag_value( "u_key" ) } )
             } ) {
            context.set_value( key, pointer );
            const std::string diagnostic = capture_debugmsg_during( [&]() {
                CHECK( native.evaluate( context ) == empty_global );
                CHECK( translated.evaluate( context ).translated() == empty_global );
            } );
            CHECK( diagnostic.find( "Type mismatch in diag_value" ) != std::string::npos );
        }
        // Prefixes select a scope once; a missing participant is a missing value.
        for( const std::string pointer : {
                 "u_key", "n_key"
             } ) {
            context.set_value( key, pointer );
            const std::string diagnostic = capture_debugmsg_during( [&]() {
                CHECK( native.evaluate( context ) == "fallback" );
                CHECK( translated.evaluate( context ).translated() == to_translation( "fallback" ).translated() );
            } );
            CHECK( diagnostic.find( pointer == "u_key" ?
                                    "Tried to use an invalid alpha talker" :
                                    "Tried to use an invalid beta talker" ) != std::string::npos );
        }
        // A referenced string that itself looks like a pointer is not followed.
        const std::string target = "native_indirect_target";
        context.set_value( target, "u_not_followed" );
        context.set_value( key, "_" + target );
        CHECK( native.evaluate( context ) == "u_not_followed" );
        CHECK( translated.evaluate( context ).translated() == "u_not_followed" );
        const std::string stored_raw = std::string( 10000, 'v' ) + '\0' + "u_not_followed";
        context.set_value( target, stored_raw );
        CHECK( translated.evaluate( context ).translated() == stored_raw );
        context.set_value( target, diag_value{} );
        CHECK( native.evaluate( context ).empty() );
        CHECK( translated.evaluate( context ).translated().empty() );
        context.remove_value( target );
        CHECK( native.evaluate( context ) == "fallback" );
        CHECK( translated.evaluate( context ).translated() == to_translation( "fallback" ).translated() );
        avatar alpha;
        if( g != nullptr ) {
            alpha.bind_world( &g->runtime() );
        }
        npc beta;
        if( g != nullptr ) {
            beta.bind_world( &g->runtime() );
        }
        alpha.normalize();
        beta.normalize();
        alpha.set_value( key, "alpha-value" );
        beta.set_value( key, "beta-value" );
        dialogue participants( get_talker_for( alpha ), get_talker_for( beta ) );
        if( g != nullptr ) {
            participants.bind_world( &g->runtime() );
        }
        participants.set_value( key, "u_" + key );
        CHECK( native.evaluate( participants ) == "alpha-value" );
        CHECK( translated.evaluate( participants ).translated() == "alpha-value" );
        participants.set_value( key, "n_" + key );
        CHECK( native.evaluate( participants ) == "beta-value" );
        CHECK( translated.evaluate( participants ).translated() == "beta-value" );
        get_globals().set_global_value( target, "global-value" );
        participants.set_value( key, target );
        CHECK( native.evaluate( participants ) == "global-value" );
        CHECK( translated.evaluate( participants ).translated() == "global-value" );
    }
}

#endif
