#include "lua_platform_proficiency_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/rng.h"

#include <cstddef>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

static const proficiency_id proficiency_prof_carving( "prof_carving" );

TEST_CASE( "lua_platform_proficiency_query_matches_native_variable_sources",
           "[lua][platform][proficiencies][semantic]" )
{
    const proficiency_id &carving = proficiency_prof_carving;
    lua_proficiency_semantic_fixture fx( "proficiency_variable_sources", 4325, carving );
    const std::vector<std::string> selectors = { "u", "npc" };

    fx.run_world_ready( [&]() {
        sol::table context_values = fx.lua.create_table();
        const sol::object null_value = fx.services["types"]["null"].get<sol::object>();
        const std::vector<std::string> scopes = { "u_val", "npc_val", "global_val", "context_val" };
        const auto set_scope_value = [&]( const std::string & scope, const std::string & key,
        const diag_value & value, const sol::object & lua_value ) {
            if( scope == "u_val" ) {
                fx.conversation.actor( false )->set_value( key, value );
            } else if( scope == "npc_val" ) {
                fx.conversation.actor( true )->set_value( key, value );
            } else if( scope == "global_val" ) {
                get_globals().set_global_value( key, value );
            } else {
                fx.conversation.set_value( key, value );
                context_values.raw_set( key, lua_value );
            }
        };
        const auto remove_scope_value = [&]( const std::string & scope, const std::string & key ) {
            if( scope == "u_val" ) {
                fx.conversation.actor( false )->remove_value( key );
            } else if( scope == "npc_val" ) {
                fx.conversation.actor( true )->remove_value( key );
            } else if( scope == "global_val" ) {
                get_globals().remove_global_value( key );
            } else {
                fx.conversation.remove_value( key );
                context_values[key] = sol::nil;
            }
        };
        const auto read_scope = [&]( const std::string & scope, const std::string & key ) {
            if( scope == "u_val" ) {
                return fx.value_of( fx.services["variables"]["get_string"], fx.alpha_handle,
                                    key ).as<sol::table>();
            }
            if( scope == "npc_val" ) {
                return fx.value_of( fx.services["variables"]["get_string"], fx.beta_handle,
                                    key ).as<sol::table>();
            }
            if( scope == "global_val" ) {
                return fx.value_of( fx.services["variables"]["get_global_string"],
                                    key ).as<sol::table>();
            }
            return fx.value_of( fx.services["variables"]["get_context_string"], context_values,
                                key ).as<sol::table>();
        };
        const auto make_variable_source = [&]( const std::string & scope, const std::string & key,
        const std::string & default_id, const bool with_default ) {
            std::ostringstream source;
            {
                JsonOut json( source );
                json.start_object();
                json.member( scope, key );
                if( with_default ) {
                    json.member( "default", default_id );
                }
                json.end_object();
            }
            str_or_var result;
            result.deserialize( json_loader::from_string( source.str() ) );
            return result;
        };
        const auto compare_scope = [&]( const std::string & selector, const std::string & scope,
                                        const std::string & key, const std::string & default_id, const bool with_default,
        const bool expect_type_diagnostic = false ) {
            const str_or_var native_source = make_variable_source( scope, key, default_id, with_default );
            bool native = false;
            std::string native_diagnostic;
            if( expect_type_diagnostic ) {
                native_diagnostic = capture_debugmsg_during( [&]() {
                    native = fx.knows_proficiency( selector, native_source.evaluate( fx.conversation ) );
                } );
                CHECK( native_diagnostic.find( "Type mismatch in diag_value" ) != std::string::npos );
            } else {
                native = fx.knows_proficiency( selector, native_source.evaluate( fx.conversation ) );
            }
            sol::table stored;
            std::string platform_diagnostic;
            const auto read = [&]() {
                stored = read_scope( scope, key );
            };
            if( expect_type_diagnostic ) {
                platform_diagnostic = capture_debugmsg_during( read );
                CHECK( platform_diagnostic.find( "Type mismatch in diag_value" ) != std::string::npos );
            } else {
                read();
            }
            const std::string id_text = stored["exists"].get<bool>() ?
                                        stored["value"].get<std::string>() :
                                        ( with_default ? default_id : std::string() );
            const bool platform = fx.value_of( fx.services["proficiencies"]["has_id_text"],
                                               fx.handle_for_selector( selector ), id_text ).as<bool>();
            CAPTURE( selector, scope, key, id_text );
            CHECK( native == platform );
            return native;
        };

        const auto direct_source_key = []( const std::string & selector,
        const std::string & scope ) {
            std::string key = "lua_prof_" + selector + "_" + scope;
            key.push_back( '\0' );
            key += "raw_key";
            return key;
        };
        std::vector<std::pair<std::string, std::string>> direct_source_keys;
        for( const std::string &selector : selectors ) {
            for( const std::string &scope : scopes ) {
                direct_source_keys.emplace_back( scope, direct_source_key( selector, scope ) );
            }
        }
        const on_out_of_scope restore_direct_sources( [&]() {
            for( const std::pair<std::string, std::string> &source : direct_source_keys ) {
                remove_scope_value( source.first, source.second );
            }
        } );

        // Direct native var_info sources are alpha/u, beta/npc, global and
        // dialogue context. Missing reads use default; stored empty/null and
        // wrong-type values remain present and therefore suppress default.
        for( const std::string &selector : selectors ) {
            for( const std::string &scope : scopes ) {
                const std::string key = direct_source_key( selector, scope );
                remove_scope_value( scope, key );
                CHECK( compare_scope( selector, scope, key, carving.str(), true ) );
                CHECK_FALSE( compare_scope( selector, scope, key, carving.str(), false ) );
                set_scope_value( scope, key, diag_value( carving.str() ),
                                 sol::make_object( fx.lua, carving.str() ) );
                CHECK( compare_scope( selector, scope, key, carving.str(), true ) );
                for( const std::string &raw_id : {
                         std::string(), std::string( "raw\0id", sizeof( "raw\0id" ) - 1 ),
                         std::string( 10000, 'x' ), std::string( "无此熟练度" )
                     } ) {
                    set_scope_value( scope, key, diag_value( raw_id ),
                                     sol::make_object( fx.lua, raw_id ) );
                    CHECK_FALSE( compare_scope( selector, scope, key, carving.str(), true ) );
                }
                set_scope_value( scope, key, diag_value( 73 ), sol::make_object( fx.lua, 73 ) );
                CHECK_FALSE( compare_scope( selector, scope, key, carving.str(), true, true ) );
                set_scope_value( scope, key, diag_value{}, null_value );
                // monostate returns empty text without a type diagnostic.
                CHECK_FALSE( compare_scope( selector, scope, key, carving.str(), true ) );
                remove_scope_value( scope, key );
            }
        }

        // var_info chooses the first present source in fixed native order and
        // reports extra unused fields before value_or_var accepts it.
        const std::vector<std::string> provider_scopes = {
            "u_val", "npc_val", "global_val", "var_val", "context_val"
        };
        const std::vector<std::string> default_fragments = {
            "null", "false", "42", "[]", "{}", "\"\"", "\"prof_carving\""
        };
        for( std::size_t index = 0; index < provider_scopes.size(); ++index ) {
            const std::string &scope = provider_scopes[index];
            const std::string key = "lua_prof_provider_priority_" + scope;
            const bool indirect = scope == "var_val";
            const std::string source_scope = indirect ? "u_val" : scope;
            const std::string source_key = indirect ? key + "_target" : key;
            const on_out_of_scope retire_provider_sources( [&]() {
                remove_scope_value( source_scope, source_key );
                if( indirect ) {
                    fx.conversation.remove_value( key );
                }
            } );
            if( indirect ) {
                fx.conversation.set_value( key, diag_value( "u_" + source_key ) );
            }
            for( const std::string &default_fragment : default_fragments ) {
                std::string descriptor = std::string( "{\"" ).append( scope ).append(
                                             "\":\"" ).append( key ).append( "\"" );
                for( std::size_t lower = index + 1; lower < provider_scopes.size(); ++lower ) {
                    descriptor.append( ",\"" ).append( provider_scopes[lower] ).append( "\":false" );
                }
                descriptor += ",\"default\":" + default_fragment +
                              ",\"mutator\":\"valid_technique\",\"blacklist\":[42],"
                              "\"i18n\":true,\"str\":\"not_translated\",\"type\":\"ignored_prefix\"}";
                str_or_var provider;
                if( default_fragment == "false" || default_fragment == "42" ||
                    default_fragment == "[]" || default_fragment == "{}" ) {
                    const std::string invalid_diagnostic = capture_debugmsg_during( [&]() {
                        CHECK_THROWS( provider.deserialize( json_loader::from_string(
                                                                "{\"source\":" + descriptor + "}" ).get_object().get_member( "source" ) ) );
                    } );
                    INFO( invalid_diagnostic );
                    continue;
                }
                const std::string parse_diagnostic = capture_debugmsg_during( [&]() {
                    provider.deserialize( json_loader::from_string(
                                              "{\"source\":" + descriptor + "}" ).get_object().get_member( "source" ) );
                } );
                INFO( parse_diagnostic );
                CHECK( parse_diagnostic.find( "Unread data." ) != std::string::npos );
                for( const std::string &selector : selectors ) {
                    for( int state = 0; state < 3; ++state ) {
                        if( state == 0 ) {
                            remove_scope_value( source_scope, source_key );
                        } else {
                            const std::string text = state == 1 ? std::string() : carving.str();
                            set_scope_value( source_scope, source_key, diag_value( text ),
                                             sol::make_object( fx.lua, text ) );
                        }
                        const sol::table stored = read_scope( source_scope, source_key );
                        const std::string expected = stored["exists"].get<bool>() ?
                                                     stored["value"].get<std::string>() :
                                                     ( default_fragment == "\"prof_carving\"" ? carving.str() : std::string() );
                        const cata_default_random_engine rng_before = rng_get_engine(); // NOLINT(cata-determinism)
                        CAPTURE( scope, default_fragment, selector, state );
                        const std::string evaluated = provider.evaluate( fx.conversation );
                        CHECK( evaluated == expected );
                        CHECK( fx.knows_proficiency( selector, evaluated ) ==
                               fx.value_of( fx.services["proficiencies"]["has_id_text"],
                                            fx.handle_for_selector( selector ), evaluated ).as<bool>() );
                        CHECK( rng_get_engine() == rng_before );
                    }
                }
            }
        }

        const std::string pointer_key( "lua_prof_pointer\0raw", sizeof( "lua_prof_pointer\0raw" ) - 1 );
        const std::string alpha_target_key( "lua_prof_alpha\0target",
                                            sizeof( "lua_prof_alpha\0target" ) - 1 );
        const std::string beta_target_key( "lua_prof_beta\0target", sizeof( "lua_prof_beta\0target" ) - 1 );
        const std::string context_target_key( "lua_prof_context\0target",
                                              sizeof( "lua_prof_context\0target" ) - 1 );
        const std::string global_target_key( "lua_prof_global\0target",
                                             sizeof( "lua_prof_global\0target" ) - 1 );
        const std::string missing_target_key( "lua_prof_missing\0target",
                                              sizeof( "lua_prof_missing\0target" ) - 1 );
        const std::string var_prefixed_key = std::string( "var_" ) + global_target_key;
        const diag_value *previous_empty_global = get_globals().maybe_get_global_value( "" );
        const bool had_empty_global = previous_empty_global != nullptr;
        const diag_value saved_empty_global = had_empty_global ? *previous_empty_global : diag_value{};
        const on_out_of_scope restore_variables( [&]() {
            remove_scope_value( "u_val", alpha_target_key );
            remove_scope_value( "npc_val", beta_target_key );
            remove_scope_value( "context_val", context_target_key );
            remove_scope_value( "global_val", global_target_key );
            get_globals().remove_global_value( var_prefixed_key );
            fx.conversation.remove_value( pointer_key );
            context_values[pointer_key] = sol::nil;
            if( had_empty_global ) {
                get_globals().set_global_value( "", saved_empty_global );
            } else {
                get_globals().remove_global_value( "" );
            }
            get_globals().remove_global_value( missing_target_key );
        } );
        const auto set_pointer = [&]( const diag_value & value, const sol::object & lua_value ) {
            fx.conversation.set_value( pointer_key, value );
            context_values.raw_set( pointer_key, lua_value );
        };
        const auto remove_pointer = [&]() {
            fx.conversation.remove_value( pointer_key );
            context_values[pointer_key] = sol::nil;
        };
        const auto compare_var_val = [&]( const std::string & selector,
                                          const std::string & default_id, const bool expect_pointer_type_diagnostic,
        const bool expect_target_type_diagnostic ) {
            const str_or_var var_source = make_variable_source( "var_val", pointer_key, default_id, true );
            bool native = false;
            if( expect_pointer_type_diagnostic || expect_target_type_diagnostic ) {
                const std::string diagnostic = capture_debugmsg_during( [&]() {
                    native = fx.knows_proficiency( selector, var_source.evaluate( fx.conversation ) );
                } );
                CHECK( diagnostic.find( "Type mismatch in diag_value" ) != std::string::npos );
            } else {
                native = fx.knows_proficiency( selector, var_source.evaluate( fx.conversation ) );
            }
            sol::table pointer;
            const auto read_pointer = [&]() {
                pointer = fx.value_of( fx.services["variables"]["get_context_string"], context_values,
                                       pointer_key ).as<sol::table>();
            };
            if( expect_pointer_type_diagnostic ) {
                const std::string diagnostic = capture_debugmsg_during( read_pointer );
                CHECK( diagnostic.find( "Type mismatch in diag_value" ) != std::string::npos );
            } else {
                read_pointer();
            }
            std::string id_text;
            if( !pointer["exists"].get<bool>() ) {
                id_text = default_id;
            } else {
                const std::string pointer_text = pointer["value"].get<std::string>();
                std::string target_scope = "global_val";
                std::string target_key = pointer_text;
                if( pointer_text.compare( 0, 2, "u_" ) == 0 ) {
                    target_scope = "u_val";
                    target_key = pointer_text.substr( 2 );
                } else if( pointer_text.compare( 0, 2, "n_" ) == 0 ) {
                    target_scope = "npc_val";
                    target_key = pointer_text.substr( 2 );
                } else if( pointer_text.compare( 0, 1, "_" ) == 0 ) {
                    target_scope = "context_val";
                    target_key = pointer_text.substr( 1 );
                }
                sol::table target;
                const auto read_target = [&]() {
                    target = read_scope( target_scope, target_key );
                };
                if( expect_target_type_diagnostic ) {
                    const std::string diagnostic = capture_debugmsg_during( read_target );
                    CHECK( diagnostic.find( "Type mismatch in diag_value" ) != std::string::npos );
                } else {
                    read_target();
                }
                id_text = target["exists"].get<bool>() ?
                          target["value"].get<std::string>() : default_id;
            }
            const bool platform = fx.value_of( fx.services["proficiencies"]["has_id_text"],
                                               fx.handle_for_selector( selector ), id_text ).as<bool>();
            CAPTURE( selector, id_text );
            CHECK( native == platform );
            return native;
        };

        remove_pointer();
        for( const std::string &selector : selectors ) {
            CHECK( compare_var_val( selector, carving.str(), false, false ) );
        }
        set_pointer( diag_value( std::string( "u_" ) + missing_target_key ),
                     sol::make_object( fx.lua, std::string( "u_" ) + missing_target_key ) );
        for( const std::string &selector : selectors ) {
            CHECK( compare_var_val( selector, carving.str(), false, false ) );
        }
        get_globals().set_global_value( "", diag_value( std::string( "prof_unregistered_empty_global" ) ) );
        set_pointer( diag_value( std::string() ), sol::make_object( fx.lua, std::string() ) );
        for( const std::string &selector : selectors ) {
            CHECK_FALSE( compare_var_val( selector, carving.str(), false, false ) );
        }
        set_pointer( diag_value{}, null_value );
        for( const std::string &selector : selectors ) {
            CHECK_FALSE( compare_var_val( selector, carving.str(), false, false ) );
        }
        set_pointer( diag_value( 73 ), sol::make_object( fx.lua, 73 ) );
        for( const std::string &selector : selectors ) {
            CHECK_FALSE( compare_var_val( selector, carving.str(), true, false ) );
        }
        const auto clear_indirect_targets = [&]() {
            remove_scope_value( "u_val", alpha_target_key );
            remove_scope_value( "npc_val", beta_target_key );
            remove_scope_value( "context_val", context_target_key );
            remove_scope_value( "global_val", global_target_key );
            get_globals().remove_global_value( var_prefixed_key );
        };
        const auto compare_indirect_source = [&]( const std::string & pointer_text,
            const std::string & scope, const std::string & key, const std::string & stored_id,
        const std::string & default_id, const bool expected ) {
            clear_indirect_targets();
            set_scope_value( scope, key, diag_value( stored_id ),
                             sol::make_object( fx.lua, stored_id ) );
            set_pointer( diag_value( pointer_text ), sol::make_object( fx.lua, pointer_text ) );
            for( const std::string &selector : selectors ) {
                CHECK( compare_var_val( selector, default_id, false, false ) == expected );
            }
        };
        compare_indirect_source( std::string( "u_" ) + alpha_target_key, "u_val",
                                 alpha_target_key, "prof_unregistered_alpha_target",
                                 carving.str(), false );
        compare_indirect_source( std::string( "n_" ) + beta_target_key, "npc_val",
                                 beta_target_key, "prof_unregistered_beta_target",
                                 carving.str(), false );
        compare_indirect_source( std::string( "_" ) + context_target_key, "context_val",
                                 context_target_key, std::string(), carving.str(), false );
        compare_indirect_source( global_target_key, "global_val", global_target_key,
                                 "prof_unregistered_global_target", carving.str(), false );
        compare_indirect_source( std::string( "u_" ) + alpha_target_key, "u_val",
                                 alpha_target_key, carving.str(), "prof_unregistered_default", true );

        // process_variable recognizes u_, n_ and _ prefixes once; var_ remains global.
        clear_indirect_targets();
        get_globals().set_global_value( global_target_key, diag_value( carving.str() ) );
        get_globals().set_global_value( var_prefixed_key,
                                        diag_value( std::string( "prof_unregistered_var_prefix" ) ) );
        set_pointer( diag_value( var_prefixed_key ),
                     sol::make_object( fx.lua, var_prefixed_key ) );
        for( const std::string &selector : selectors ) {
            CHECK_FALSE( compare_var_val( selector, carving.str(), false, false ) );
        }

        clear_indirect_targets();
        const std::string numeric_target_pointer = std::string( "u_" ) + alpha_target_key;
        set_pointer( diag_value( numeric_target_pointer ),
                     sol::make_object( fx.lua, numeric_target_pointer ) );
        set_scope_value( "u_val", alpha_target_key, diag_value( 73 ),
                         sol::make_object( fx.lua, 73 ) );
        for( const std::string &selector : selectors ) {
            CHECK_FALSE( compare_var_val( selector, carving.str(), false, true ) );
        }
        clear_indirect_targets();
        set_pointer( diag_value( numeric_target_pointer ),
                     sol::make_object( fx.lua, numeric_target_pointer ) );
        set_scope_value( "u_val", alpha_target_key, diag_value{}, null_value );
        for( const std::string &selector : selectors ) {
            CHECK_FALSE( compare_var_val( selector, carving.str(), false, false ) );
        }
    } );
}

#endif // CATA_ENABLE_LUA_PLATFORM
