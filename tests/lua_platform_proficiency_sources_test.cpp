#include "lua_platform_proficiency_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/martialarts.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/debug.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/options.h"
#include "domains/systems/translation.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>
#include "domains/character/char_progression_social_ops.h"

static const matec_id tech_base_headbutt( "tech_base_headbutt" );
static const mtype_id mon_null( "mon_null" );
static const mtype_id mon_zombie( "mon_zombie" );
static const proficiency_id proficiency_prof_carving( "prof_carving" );

TEST_CASE( "lua_platform_proficiency_query_matches_literal_and_registry_sources",
           "[lua][platform][proficiencies][semantic]" )
{
    const proficiency_id &carving = proficiency_prof_carving;
    lua_proficiency_semantic_fixture fx( "proficiency_literal_sources", 4323, carving );
    const std::vector<std::string> selectors = { "u", "npc" };
    const std::string nul_id( "unknown\0proficiency", sizeof( "unknown\0proficiency" ) - 1 );
    const std::vector<std::string> literal_ids = {
        carving.str(), std::string(), std::string( "prof_unregistered_raw_test" ),
        std::string( 10000, 'x' ), std::string( "无此熟练度" ), nul_id
    };

    fx.run_world_ready( [&]() {
        const auto compare_id = [&]( const std::string & selector, const std::string & id_text ) {
            const bool native = fx.knows_proficiency( selector, id_text );
            const bool platform = fx.value_of(
                                      fx.services["proficiencies"]["has_id_text"],
                                      fx.handle_for_selector( selector ), id_text ).as<bool>();
            CAPTURE( selector, id_text );
            CHECK( native == platform );
            return native;
        };
        const sol::protected_function translate = fx.services["translate"];
        const auto translated_text = [&]( const std::string & text ) {
            const sol::protected_function_result result = translate( text );
            REQUIRE( result.valid() );
            return result.get<std::string>();
        };
        sol::table gameplay_options = fx.services["gameplay"]["options"];
        const sol::protected_function get_option_string = gameplay_options["get_string"];
        REQUIRE( get_option_string.valid() );

        for( const std::string &selector : selectors ) {
            for( const std::string &id_text : literal_ids ) {
                CHECK( compare_id( selector, id_text ) == ( id_text == carving.str() ) );
            }
        }

        const std::vector<std::string> i18n_texts = {
            std::string(), carving.str(), "prof_unregistered_i18n_test", "无此熟练度",
            std::string( 9000, 'x' ), std::string( 1, '\0' ),
            carving.str() + '\0' + "suffix", nul_id
        };
        for( const std::string &selector : selectors ) {
            for( const std::string &text : i18n_texts ) {
                const std::string translated_id = text.empty() ? std::string() :
                                                  translated_text( text );
                CHECK( translated_id == to_translation( text ).translated() );
                CAPTURE( selector, text, translated_id );
                CHECK( compare_id( selector, translated_id ) == ( translated_id == carving.str() ) );
            }
        }

        const auto compare_game_option = [&]( const std::string & selector,
        const std::string & option_id ) {
            std::string native_value;
            const std::string native_diagnostic = capture_debugmsg_during( [&]() {
                native_value = ::get_option<std::string>( option_id );
            } );
            std::string platform_value;
            const std::string platform_diagnostic = capture_debugmsg_during( [&]() {
                const sol::protected_function_result result = get_option_string( option_id );
                REQUIRE( result.valid() );
                platform_value = result.get<std::string>();
            } );
            CHECK( platform_value == native_value );
            CHECK( platform_diagnostic == native_diagnostic );
            bool expects_diagnostic = true;
            if( get_options().has_option( option_id ) ) {
                const std::string type = get_options().get_option( option_id ).getType();
                expects_diagnostic = type != "string_select" && type != "string_input";
            }
            if( expects_diagnostic ) {
                CHECK_FALSE( native_diagnostic.empty() );
            } else {
                CHECK( native_diagnostic.empty() );
            }
            compare_id( selector, platform_value );
        };

        const options_manager::options_container raw_options = get_options().get_raw_options();
        const std::vector<std::string> required_option_types = {
            "string_select", "string_input", "bool", "int", "float"
        };
        std::vector<std::pair<std::string, std::string>> typed_option_ids;
        for( const std::string &type : required_option_types ) {
            std::string option_id;
            for( const auto &entry : raw_options ) {
                if( entry.second.getType() == type &&
                    // NOLINTNEXTLINE(cata-use-localized-sorting)
                    ( option_id.empty() || entry.first < option_id ) ) {
                    option_id = entry.first;
                }
            }
            CAPTURE( type, option_id );
            REQUIRE_FALSE( option_id.empty() );
            CHECK( get_options().has_option( option_id ) );
            CHECK( raw_options.at( option_id ).getType() == type );
            typed_option_ids.emplace_back( type, option_id );
        }
        for( const std::pair<std::string, std::string> &typed_option : typed_option_ids ) {
            for( const std::string &selector : selectors ) {
                compare_game_option( selector, typed_option.second );
            }
        }

        const std::string nul_option_id( "CCB_LUA_OPTION\0missing",
                                         sizeof( "CCB_LUA_OPTION\0missing" ) - 1 );
        const std::vector<std::string> unknown_option_ids = {
            std::string(), "CCB_LUA_PLATFORM_UNKNOWN_OPTION_83D2A1", nul_option_id,
            std::string( 300, 'x' )
        };
        for( const std::string &option_id : unknown_option_ids ) {
            CAPTURE( option_id );
            CHECK_FALSE( get_options().has_option( option_id ) );
            for( const std::string &selector : selectors ) {
                compare_game_option( selector, option_id );
            }
        }

        const sol::protected_function monster_faction =
            fx.services["registry"]["monster_default_faction"];
        REQUIRE( monster_faction.valid() );
        const std::string nul_monster_id( "mon_zombie\0missing",
                                          sizeof( "mon_zombie\0missing" ) - 1 );
        const std::vector<std::string> monster_ids = {
            "mon_zombie", "mon_null", std::string(), "mon_lua_unregistered_faction_test",
            nul_monster_id, "无此怪物", std::string( 10000, 'x' )
        };
        REQUIRE( mon_zombie.is_valid() );
        REQUIRE( mon_null.is_valid() );
        for( const std::string &id_text : monster_ids ) {
            std::string native_faction;
            const std::string native_diagnostic = capture_debugmsg_during( [&]() {
                native_faction = mtype_id( id_text )->default_faction.str();
            } );
            std::string platform_faction;
            const std::string platform_diagnostic = capture_debugmsg_during( [&]() {
                const sol::protected_function_result result = monster_faction( id_text );
                REQUIRE( result.valid() );
                platform_faction = result.get<std::string>();
            } );
            CAPTURE( id_text, native_faction, platform_faction );
            CHECK( native_faction == platform_faction );
            CHECK( native_diagnostic == platform_diagnostic );
            CHECK( native_diagnostic.empty() == mtype_id( id_text ).is_valid() );
            for( const std::string &selector : selectors ) {
                compare_id( selector, platform_faction );
            }
        }

        const std::string nul_technique_id( "tec_none\0missing",
                                            sizeof( "tec_none\0missing" ) - 1 );
        const std::vector<std::string> technique_ids = {
            "tec_none", "tech_base_headbutt", std::string(), "tec_lua_unregistered_text_test",
            nul_technique_id, "无此招式", std::string( 10000, 'x' )
        };
        REQUIRE( tec_none.is_valid() );
        REQUIRE( tech_base_headbutt.is_valid() );
        CHECK( tec_none->description.translated().empty() );
        CHECK_FALSE( tech_base_headbutt->description.translated().empty() );
        for( const bool use_name : {
                 true, false
             } ) {
            const std::string method = use_name ? "technique_name" : "technique_description";
            const sol::protected_function read_text = fx.services["martial_arts"][method];
            REQUIRE( read_text.valid() );
            for( const std::string &id_text : technique_ids ) {
                std::string native_text;
                const std::string native_diagnostic = capture_debugmsg_during( [&]() {
                    const ma_technique &definition = matec_id( id_text ).obj();
                    native_text = ( use_name ? definition.name : definition.description ).translated();
                } );
                std::string platform_text;
                const std::string platform_diagnostic = capture_debugmsg_during( [&]() {
                    const sol::protected_function_result result = read_text( id_text );
                    REQUIRE( result.valid() );
                    platform_text = result.get<std::string>();
                } );
                CAPTURE( id_text, method, native_text, platform_text );
                CHECK( platform_text == native_text );
                CHECK( platform_diagnostic == native_diagnostic );
                CHECK( native_diagnostic.empty() == matec_id( id_text ).is_valid() );
                for( const std::string &selector : selectors ) {
                    compare_id( selector, platform_text );
                }
            }
        }

        const cata::lua_platform::game_handle_runtime runtime_identity =
            cata::lua_platform::detail::runtime_handle_identity( fx.runtime );
        const std::size_t world_generation = cata::lua_platform::runtime_world_generation();
        cata::lua_platform::dialogue::begin_session(
            fx.conversation, runtime_identity, world_generation );
        const cata::lua_platform::dialogue::dialogue_session_ptr topic_session =
            cata::lua_platform::dialogue::session_for(
                fx.conversation, "TALK_PROFICIENCY_TOPIC", runtime_identity, world_generation );
        cata::lua_platform::dialogue::context topic_context(
            fx.lua.lua_state(), fx.conversation, "TALK_PROFICIENCY_TOPIC", false,
            "proficiency topic context is stale", {}, topic_session,
            runtime_identity, world_generation );
        REQUIRE( topic_context.valid() );
        sol::protected_function_result loaded = fx.lua.safe_script(
                "return function(context) return context:topic_item() end", sol::script_pass_on_error );
        REQUIRE( loaded.valid() );
        const sol::protected_function read_topic_item = loaded.get<sol::protected_function>();

        ccb::domains::character::lose_proficiency( fx.partner,  carving );
        for( const std::string &id_text : literal_ids ) {
            fx.conversation.cur_item = itype_id( id_text );
            const sol::protected_function_result topic_result = read_topic_item( topic_context );
            REQUIRE( topic_result.valid() );
            const std::string platform_item = topic_result.get<std::string>();
            CAPTURE( id_text, platform_item );
            CHECK( platform_item == id_text );
            for( const std::string &selector : selectors ) {
                CHECK( compare_id( selector, platform_item ) ==
                       ( selector == "u" && id_text == carving.str() ) );
                const_dialogue frame = fx.conversation;
                CHECK( frame.cur_item.str() == id_text );
                CHECK( fx.conversation.cur_item.str() == id_text );
            }
        }
        fx.partner.add_proficiency( carving, true );
        fx.conversation.cur_item = itype_id();

        loaded = fx.lua.safe_script(
                     "return function(context, method, key) return context[method](context, key) end",
                     sol::script_pass_on_error );
        REQUIRE( loaded.valid() );
        const sol::protected_function read_dialogue_string = loaded.get<sol::protected_function>();
        const std::vector<std::string> dialogue_string_methods = {
            "get_string", "speaker_variable_string", "interlocutor_variable_string"
        };
        const std::string nul_key( "dialogue\0string", sizeof( "dialogue\0string" ) - 1 );
        const std::vector<std::string> dialogue_keys = {
            "", "live_string", nul_key, std::string( 10000, 'k' )
        };
        const std::vector<diag_value> dialogue_values = {
            diag_value(), diag_value( std::string() ), diag_value( carving.str() ),
            diag_value( nul_id ), diag_value( std::string( 10000, 'v' ) ), diag_value( 73 ),
            diag_value( diag_array( 5000, diag_value( 1 ) ) )
        };
        for( const std::string &method : dialogue_string_methods ) {
            talker *const variable_actor = method == "get_string" ? nullptr :
                                           fx.conversation.actor( method == "interlocutor_variable_string" );
            for( const std::string &key : dialogue_keys ) {
                CAPTURE( method, key );
                if( variable_actor ) {
                    variable_actor->remove_value( key );
                } else {
                    fx.conversation.remove_value( key );
                }
                const sol::protected_function_result missing =
                    read_dialogue_string( topic_context, method, key );
                REQUIRE( missing.valid() );
                CHECK( missing.get<sol::object>().get_type() == sol::type::nil );
                for( const diag_value &value : dialogue_values ) {
                    if( variable_actor ) {
                        variable_actor->set_value( key, value );
                    } else {
                        fx.conversation.set_value( key, value );
                    }
                    std::string native_text;
                    const std::string native_diagnostic = capture_debugmsg_during( [&]() {
                        const diag_value *stored = variable_actor ?
                                                   variable_actor->maybe_get_value( key ) :
                                                   fx.conversation.maybe_get_value( key );
                        REQUIRE( stored != nullptr );
                        native_text = stored->str();
                    } );
                    std::string platform_text;
                    const std::string platform_diagnostic = capture_debugmsg_during( [&]() {
                        const sol::protected_function_result result =
                            read_dialogue_string( topic_context, method, key );
                        REQUIRE( result.valid() );
                        REQUIRE( result.get<sol::object>().get_type() == sol::type::string );
                        platform_text = result.get<std::string>();
                    } );
                    CHECK( platform_text == native_text );
                    CHECK( platform_diagnostic == native_diagnostic );
                }
                if( variable_actor ) {
                    variable_actor->remove_value( key );
                } else {
                    fx.conversation.remove_value( key );
                }
            }
        }
        cata::lua_platform::dialogue::end_session( fx.conversation );
        CHECK_FALSE( topic_context.valid() );
        const sol::protected_function_result stale_topic = read_topic_item( topic_context );
        CHECK_FALSE( stale_topic.valid() );
        for( const std::string &method : dialogue_string_methods ) {
            const sol::protected_function_result stale_string =
                read_dialogue_string( topic_context, method, "" );
            CHECK_FALSE( stale_string.valid() );
        }

        // Alpha and beta participants have distinct learned proficiency sets.
        ccb::domains::character::lose_proficiency( fx.partner,  carving );
        CHECK( compare_id( "u", carving.str() ) );
        CHECK_FALSE( compare_id( "npc", carving.str() ) );
        ccb::domains::character::lose_proficiency( fx.player,  carving );
        fx.partner.add_proficiency( carving, true );
        CHECK_FALSE( compare_id( "u", carving.str() ) );
        CHECK( compare_id( "npc", carving.str() ) );
        fx.player.add_proficiency( carving, true );
        fx.partner.add_proficiency( carving, true );
    } );
}

#endif // CATA_ENABLE_LUA_PLATFORM
