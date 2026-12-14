#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/debug.h"
#include "domains/systems/type_id.h"
#include <array>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <utility>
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

TEST_CASE( "lua_platform_string_variable_owners_match_native_assignment",
           "[lua][platform][strings][semantic]" )
{
    restore_on_out_of_scope restore_weather( get_weather().weather_id );
    avatar player;
    if( g != nullptr ) {
        player.bind_world( &g->runtime() );
    }
    npc partner;
    if( g != nullptr ) {
        partner.bind_world( &g->runtime() );
    }
    player.normalize();
    partner.normalize();
    ccb::domains::character::setID( player,  character_id( 4801 ), true );
    ccb::domains::character::setID( partner,  character_id( 4802 ), true );
    cata::lua_platform::register_npc_handle_identity( partner );
    struct identity_cleanup {
        npc &value;
        ~identity_cleanup() {
            cata::lua_platform::retire_npc_handle_identity( value );
        }
    } cleanup{ partner };
    player.set_value( "string_input", "alpha value" );
    partner.set_value( "string_input", "beta value" );
    const bool source_npc = GENERATE( false, true );
    const bool target_npc = GENERATE( false, true );
    const bool indirect = GENERATE( false, true );
    const std::string source_key = source_npc ? "npc_val" : "u_val";
    const std::string target_key = target_npc ? "npc_val" : "u_val";
    dialogue context( get_talker_for( player ), get_talker_for( partner ) );
    if( g != nullptr ) {
        context.bind_world( &g->runtime() );
    }
    context.set_value( "destination", target_npc ? "n_legacy_output" : "u_legacy_output" );
    str_or_var source_var;
    source_var.val = var_info( source_npc ? var_type::npc : var_type::u, "string_input" );
    const var_info target_var = indirect ? var_info( var_type::var, "destination" )
                                : var_info( target_npc ? var_type::npc : var_type::u, "legacy_output" );
    talk_effect_t legacy;
    legacy.set_effect( talk_effect_fun_t( dialogue_action::set_string( target_var, { source_var },
                                          false ) ) );
    for( const talk_effect_fun_t &effect : legacy.effects ) {
        effect( context );
    }
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime{ owner, 1 };
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table services = lua.create_table();
    cata::lua_platform::install_value_type_api( lua, services, []() {} );
    cata::lua_platform::install_game_handle_api( lua, services, [runtime]() {
        return runtime;
    }, []() {
        return std::size_t( 1 );
    }, []() {} );
    cata::lua_platform::install_variable_api( services, [runtime]() {
        return runtime;
    }, []() {
        return std::size_t( 1 );
    }, []() {}, []() {}, []() {
        return true;
    } );
    const cata::lua_platform::game_handle player_handle =
        cata::lua_platform::game_handle::from_creature(
            player, { "avatar", 4801, 0, 0, 0, {} }, runtime, 1 );
    const cata::lua_platform::game_handle partner_handle =
        cata::lua_platform::game_handle::from_creature(
            partner, { "npc", 4802, 0, 0, 0, {} }, runtime, 1 );
    player.set_value( "array_input", diag_value( diag_array{
        diag_value{}, diag_value( 0.0 ),
        diag_value( diag_array{ diag_value( "nested" ), diag_value{} } ), diag_value{}
    } ) );
    lua.open_libraries( sol::lib::base );
    lua["services"] = services;
    lua["array_owner"] = player_handle;
    const sol::protected_function_result array_read = lua.safe_script( R"(
        local result = services.variables.get(array_owner, "array_input")
        assert(result.ok and result.value.exists)
        local values = result.value.value
        assert(#values == 4)
        assert(values[1] == services.types.null and values[2] == 0)
        assert(#values[3] == 2 and values[3][1] == "nested")
        assert(values[3][2] == services.types.null and values[4] == services.types.null)
        assert(services.variables.set(array_owner, "array_output", values).ok)
        local restored = services.variables.get(array_owner, "array_output").value.value
        assert(#restored == 4 and #restored[3] == 2)
        assert(restored[1] == services.types.null and restored[4] == services.types.null)
        local cycle = {}; cycle[1] = cycle
        for _, invalid in ipairs({{[2]=1}, {bad=1}, cycle, {function() end}}) do
            local ok = pcall(services.variables.set, array_owner, "array_output", invalid)
            assert(not ok)
            local unchanged = services.variables.get(array_owner, "array_output").value.value
            assert(#unchanged == 4 and unchanged[3][1] == "nested")
        end
        -- Variables retain their larger array bound: 511 values plus the root node.
        local wide = {}
        for i = 1, 511 do wide[i] = i end
        assert(services.variables.set(array_owner, "wide_array", wide).ok)
        assert(#services.variables.get(array_owner, "wide_array").value.value == 511)
        wide[512] = 512
        assert(not pcall(services.variables.set, array_owner, "wide_array", wide))
        assert(#services.variables.get(array_owner, "wide_array").value.value == 511)
    )", sol::script_pass_on_error );
    REQUIRE( array_read.valid() );
    sol::table data = lua.create_table();
    sol::protected_function resolve = services["variables"]["resolve"];
    sol::protected_function_result read = resolve(
            data, source_npc ? partner_handle : player_handle,
            source_npc ? "npc" : "u", "string_input" );
    REQUIRE( read.valid() );
    sol::table read_result = read;
    REQUIRE( read_result["ok"].get<bool>() );
    sol::table snapshot = read_result["value"];
    const std::string value = snapshot["value"];
    CHECK( value == ( source_npc ? "beta value" : "alpha value" ) );
    sol::table participants = lua.create_table();
    participants["alpha"] = player_handle;
    participants["beta"] = partner_handle;
    data["participant_reference"] = source_npc ? "n_string_input" : "u_string_input";
    const sol::protected_function_result participant_read = resolve(
                data, player_handle, "var", "participant_reference", participants );
    REQUIRE( participant_read.valid() );
    const sol::table participant_result = participant_read;
    REQUIRE( participant_result["ok"].get<bool>() );
    const sol::table participant_snapshot = participant_result["value"];
    CHECK( participant_snapshot["value"].get<std::string>() == value );
    participants[source_npc ? "beta" : "alpha"] = sol::nil;
    const sol::protected_function_result missing_participant = resolve(
                data, player_handle, "var", "participant_reference", participants );
    REQUIRE( missing_participant.valid() );
    const sol::table missing_result = missing_participant;
    REQUIRE( missing_result["ok"].get<bool>() );
    const sol::table missing_snapshot = missing_result["value"];
    CHECK_FALSE( missing_snapshot["exists"].get<bool>() );
    // Compose the same typed variable read with native environment predicates.
    // A stored null is present and must not select the missing-value fallback.
    const std::array<std::string, 4> seasons = { "spring", "summer", "autumn", "winter" };
    Character &environment_source = source_npc ? static_cast<Character &>( partner ) : player;
    context.set_value( "environment_ref", source_npc ? "n_environment_input" : "u_environment_input" );
    lua["services"] = services;
    lua["data"] = data;
    lua["source"] = source_npc ? partner_handle : player_handle;
    lua["scope"] = source_npc ? "npc" : "u";
    sol::protected_function environment_query = lua.load( R"(
        local result = services.variables.resolve(data, source, scope, "environment_input")
        assert(result.ok)
        local value = result.value
        if value.exists == false then return current == fallback end
        return current == (type(value.value) == "string" and value.value or "")
    )" );
    for( const std::string selector : {
             "is_season", "is_weather"
         } ) {
        const std::string current = selector == "is_season" ?
                                    seasons[season_of_year( calendar::turn )] : get_weather().weather_id.str();
        lua["current"] = current;
        lua["fallback"] = current;
        for( int state = 0; state < 4; ++state ) {
            CAPTURE( selector, source_npc, state );
            environment_source.remove_value( "environment_input" );
            if( state == 1 ) {
                environment_source.set_value( "environment_input", current );
            } else if( state == 2 ) {
                environment_source.set_value( "environment_input", "unknown" );
            } else if( state == 3 ) {
                environment_source.set_value( "environment_input", diag_value{} );
            }
            str_or_var env_var;
            env_var.val = var_info(
                indirect ? var_type::var : ( source_npc ? var_type::npc : var_type::u ),
                indirect ? "environment_ref" : "environment_input" );
            env_var.default_val = current;
            const sol::protected_function_result actual = environment_query();
            if( !actual.valid() ) {
                const sol::error error = actual;
                FAIL( error.what() );
            }
            CHECK( actual.get<bool>() == ( env_var.evaluate( context ) == current ) );
        }
    }
    // Native str_or_var calls diag_value::str(): a number yields an empty
    // string (with a native debug diagnostic), never its formatted digits.
    environment_source.set_value( "environment_input", diag_value( 1.0 ) );
    sol::protected_function numeric_string = lua.load( "return tostring(1.0)" );
    const sol::protected_function_result numeric_result = numeric_string();
    REQUIRE( numeric_result.valid() );
    const std::string numeric_text = numeric_result.get<std::string>();
    get_weather().weather_id = weather_type_id( numeric_text );
    lua["current"] = numeric_text;
    lua["fallback"] = "";
    str_or_var nonstring_var;
    nonstring_var.val = var_info(
        indirect ? var_type::var : ( source_npc ? var_type::npc : var_type::u ),
        indirect ? "environment_ref" : "environment_input" );
    nonstring_var.default_val = std::string();
    const sol::protected_function_result nonstring_actual = environment_query();
    REQUIRE( nonstring_actual.valid() );
    bool native_nonstring_result = false;
    const std::string native_nonstring_diagnostic = capture_debugmsg_during( [&]() {
        native_nonstring_result = ( nonstring_var.evaluate( context ) == numeric_text );
    } );
    CHECK( native_nonstring_diagnostic.find(
               "Type mismatch in diag_value: requested string, got double" ) != std::string::npos );
    CHECK( nonstring_actual.get<bool>() == native_nonstring_result );
    sol::protected_function set = services["variables"]["set_resolved"];
    sol::protected_function_result write = set(
            data, target_npc ? partner_handle : player_handle,
            target_npc ? "npc" : "u", "platform_output", value );
    REQUIRE( write.valid() );
    sol::table write_result = write;
    REQUIRE( write_result["ok"].get<bool>() );
    participants["alpha"] = player_handle;
    participants["beta"] = partner_handle;
    data["write_reference"] = target_npc ? "n_indirect_output" : "u_indirect_output";
    const sol::protected_function_result indirect_write = set(
                data, player_handle, "var", "write_reference", value, participants );
    REQUIRE( indirect_write.valid() );
    const sol::table indirect_result = indirect_write;
    REQUIRE( indirect_result["ok"].get<bool>() );
    const Character &indirect_target = target_npc ? static_cast<Character &>( partner ) : player;
    CHECK( indirect_target.get_value( "indirect_output" ).str() == value );
    participants[target_npc ? "beta" : "alpha"] = sol::nil;
    const sol::protected_function_result absent_write = set(
                data, player_handle, "var", "write_reference", "wrong", participants );
    REQUIRE( absent_write.valid() );
    const sol::table absent_result = absent_write;
    CHECK_FALSE( absent_result["ok"].get<bool>() );
    CHECK( indirect_target.get_value( "indirect_output" ).str() == value );
    const Character &target = target_npc ? static_cast<const Character &>( partner ) : player;
    CHECK( target.get_value( "platform_output" ).str() == target.get_value( "legacy_output" ).str() );
    sol::protected_function_result null_write = set(
                data, target_npc ? partner_handle : player_handle,
                target_npc ? "npc" : "u", "platform_output", sol::nil );
    REQUIRE( null_write.valid() );
    sol::table null_result = null_write;
    REQUIRE( null_result["ok"].get<bool>() );
    REQUIRE( target.maybe_get_value( "platform_output" ) != nullptr );
    CHECK( target.get_value( "platform_output" ).is_empty() );
    sol::protected_function_result null_read = resolve(
                data, target_npc ? partner_handle : player_handle,
                target_npc ? "npc" : "u", "platform_output" );
    REQUIRE( null_read.valid() );
    sol::table null_read_result = null_read;
    REQUIRE( null_read_result["ok"].get<bool>() );
    sol::table null_snapshot = null_read_result["value"];
    CHECK( null_snapshot["exists"].get<bool>() );
    CHECK( null_snapshot["value"].get<sol::object>().get_type() == sol::type::nil );

    diag_value nested;
    nested._deserialize( json_loader::from_string( R"([null,[1,null,"tail"],{"tripoint":[1,2,3]}])" ),
                         false );
    Character &copy_source = source_npc ? static_cast<Character &>( partner ) : player;
    copy_source.set_value( "nested_source", nested );
    sol::protected_function copy = services["variables"]["copy"];
    sol::protected_function_result copied = copy(
            source_npc ? partner_handle : player_handle, "nested_source",
            target_npc ? partner_handle : player_handle, "nested_target" );
    REQUIRE( copied.valid() );
    sol::table copy_result = copied;
    REQUIRE( copy_result["ok"].get<bool>() );
    CHECK( target.get_value( "nested_target" ) == nested );
    copy_source.set_value( "nested_source", "changed after copy" );
    CHECK( target.get_value( "nested_target" ) == nested );
    const cata::lua_platform::game_handle stale_target = cata::lua_platform::game_handle::from_creature(
                player, { "avatar", 4801, 0, 0, 0, {} }, runtime, 2 );
    sol::protected_function_result rejected = copy(
                partner_handle, "string_input", stale_target, "nested_target" );
    REQUIRE( rejected.valid() );
    sol::table error_result = rejected;
    CHECK_FALSE( error_result["ok"].get<bool>() );
    CHECK( target.get_value( "nested_target" ) == nested );

}

TEST_CASE( "lua_platform_string_assignment_lazy_choices_match_native_rng_and_values",
           "[lua][platform][strings][semantic]" )
{
    namespace platform = cata::lua_platform;
    platform::clear_active_runtimes();
    const cata_default_random_engine saved_rng = rng_get_engine(); // NOLINT(cata-determinism)
    const on_out_of_scope restore_rng( [&saved_rng]() {
        rng_get_engine() = saved_rng;
    } );
    avatar player;
    if( g != nullptr ) {
        player.bind_world( &g->runtime() );
    }
    npc partner;
    if( g != nullptr ) {
        partner.bind_world( &g->runtime() );
    }
    player.normalize();
    partner.normalize();
    ccb::domains::character::setID( player,  character_id( 4821 ), true );
    ccb::domains::character::setID( partner,  character_id( 4822 ), true );
    platform::register_npc_handle_identity( partner );
    const on_out_of_scope retire_partner( [&]() {
        platform::retire_npc_handle_identity( partner );
    } );
    dialogue conversation( get_talker_for( player ), get_talker_for( partner ) );
    if( g != nullptr ) {
        conversation.bind_world( &g->runtime() );
    }
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const auto runtime = platform::make_runtime( "string_assignment_values", 4823, lua );
    const on_out_of_scope cleanup_runtime( []() {
        platform::clear_active_runtimes();
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    platform::set_active_runtimes( { runtime } );
    lua["ccb"] = ccb;
    const bool translated = GENERATE( false, true );
    const std::size_t choice_count = GENERATE( std::size_t( 1 ), std::size_t( 3 ), std::size_t( 65 ) );
    const std::string target_scope = GENERATE( "u_val", "npc_val", "context_val" );
    const std::string source_key( "assignment\0source", sizeof( "assignment\0source" ) - 1 );
    const std::vector<std::string> target_keys = {
        "", source_key, std::string( 10000, 'k' )
    };
    const sol::protected_function_result loaded = lua.safe_script( R"(
local services=ccb.services
local function value(result) assert(result.ok);return result.value end
return function(actor,partner,data,key,target_scope,target_key,count,translated)
 local function read(owner,fallback)
  local result=value(services.variables.get_string(owner,key))
  if result.exists==false then
   if translated then return services.translate(fallback) end
   return fallback
  end
  return result.value
 end
 local providers={}
 for i=1,count do
  local kind=(i-1)%3
  if kind==0 then providers[i]=function() return read(actor,'Alpha fallback.') end
  elseif kind==1 then providers[i]=function() return read(partner,'Beta fallback.') end
  else providers[i]=function()
   if translated then return services.translate('Literal candidate.') end
   return 'Literal candidate.'
  end end
 end
 local selected=providers[services.random.native_int(0,#providers-1)+1]()
 if target_scope=='context_val' then data[target_key]=selected
 else value(services.variables.set(target_scope=='u_val' and actor or partner,target_key,selected)) end
 return selected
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
        const platform::game_handle alpha_handle = handle_for( player, false );
        const platform::game_handle beta_handle = handle_for( partner, true );
        for( const std::string &target_key : target_keys ) {
            const var_info dest(
                target_scope == "context_val" ? var_type::context :
                ( target_scope == "u_val" ? var_type::u : var_type::npc ),
                target_key );
            talk_effect_t native_assignment;
            if( translated ) {
                std::vector<translation_or_var> choices;
                choices.reserve( choice_count );
                for( std::size_t index = 0; index < choice_count; ++index ) {
                    if( index % 3 == 2 ) {
                        choices.emplace_back( to_translation( "Literal candidate." ) );
                    } else {
                        translation_or_var item;
                        item.val = var_info( index % 3 == 0 ? var_type::u : var_type::npc, source_key );
                        item.default_val = to_translation(
                            index % 3 == 0 ? "Alpha fallback." : "Beta fallback." );
                        choices.push_back( std::move( item ) );
                    }
                }
                native_assignment.set_effect( talk_effect_fun_t(
                                                  dialogue_action::set_translated_string( dest, std::move( choices ), false ) ) );
            } else {
                std::vector<str_or_var> choices;
                choices.reserve( choice_count );
                for( std::size_t index = 0; index < choice_count; ++index ) {
                    if( index % 3 == 2 ) {
                        choices.emplace_back( "Literal candidate." );
                    } else {
                        str_or_var item;
                        item.val = var_info( index % 3 == 0 ? var_type::u : var_type::npc, source_key );
                        item.default_val = index % 3 == 0 ? "Alpha fallback." : "Beta fallback.";
                        choices.push_back( std::move( item ) );
                    }
                }
                native_assignment.set_effect( talk_effect_fun_t(
                                                  dialogue_action::set_string( dest, std::move( choices ), false ) ) );
            }
            for( int state = 0; state < 4; ++state ) {
                const auto reset_sources = [&]() {
                    player.remove_value( source_key );
                    partner.remove_value( source_key );
                    if( state == 1 ) {
                        player.set_value( source_key, std::string() );
                        partner.set_value( source_key, std::string() );
                    } else if( state == 2 ) {
                        player.set_value( source_key, std::string( 10000, 'a' ) + '\0' + "alpha" );
                        partner.set_value( source_key, std::string( 10000, 'b' ) + '\0' + "beta" );
                    } else if( state == 3 ) {
                        player.set_value( source_key, diag_value{} );
                        partner.set_value( source_key, diag_value{} );
                    }
                };
                for( const unsigned int seed : { 4824U, 4825U } ) {
                    reset_sources();
                    rng_set_engine_seed( seed );
                    for( const talk_effect_fun_t &effect : native_assignment.effects ) {
                        effect( conversation );
                    }
                    const std::string expected = target_scope == "context_val" ?
                                                 conversation.get_value( target_key ).str() :
                                                 ( target_scope == "u_val" ? player : static_cast<Character &>( partner ) ).get_value( target_key ).str();
                    const cata_default_random_engine native_rng_after = rng_get_engine(); // NOLINT(cata-determinism)
                    reset_sources();
                    sol::table data = lua.create_table();
                    rng_set_engine_seed( seed );
                    const sol::protected_function_result result = assign(
                                alpha_handle, beta_handle, data, source_key, target_scope, target_key,
                                choice_count, translated );
                    CAPTURE( target_scope, target_key.size(), choice_count, translated, state, seed );
                    REQUIRE( result.valid() );
                    CHECK( result.get<std::string>() == expected );
                    CHECK( rng_get_engine() == native_rng_after );
                    if( target_scope == "context_val" ) {
                        CHECK( data.raw_get<std::string>( target_key ) == expected );
                    } else {
                        const Character &target = target_scope == "u_val" ? player : static_cast<Character &>( partner );
                        CHECK( target.get_value( target_key ).str() == expected );
                    }
                }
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

#endif
