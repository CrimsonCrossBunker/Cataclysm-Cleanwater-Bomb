#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/character/pimpl.h"
#include "domains/dialogue/talker.h"
#include <cstddef>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "cata_catch.h"
#include "game.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/dialogue/dialogue_predicates.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/global_vars.h"
#include "item.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/systems/magic.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/skill.h"
#include "domains/systems/type_id.h"
#include "sim/world/world_runtime.h"

static const itype_id itype_longsword( "longsword" );
static const itype_id itype_test_hazmat_shirt( "test_hazmat_shirt" );

static const matype_id style_judo( "style_judo" );
static const matype_id style_karate( "style_karate" );

static const proficiency_id proficiency_prof_carving( "prof_carving" );

static const skill_id skill_fabrication( "fabrication" );
static const skill_id skill_social( "social" );

static const spell_id spell_test_spell_lava( "test_spell_lava" );
static const spell_id spell_test_spell_pew( "test_spell_pew" );

TEST_CASE( "lua_platform_knowledge_semantics_match_both_dialogue_participants",
           "[lua][platform][skills][training][semantic]" )
{
    cata::lua_platform::clear_active_runtimes();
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
    ccb::domains::character::setID( player, character_id( 4301 ), true );
    ccb::domains::character::setID( partner, character_id( 4302 ), true );
    partner.assign_activity( wait_activity_actor( 100_turns ) );
    partner.mind().omt_path.emplace_back( 4, 5, 0 );
    cata::lua_platform::register_npc_handle_identity( partner );
    const on_out_of_scope retire( [&]() {
        cata::lua_platform::retire_npc_handle_identity( partner );
    } );
    dialogue conversation( get_talker_for( player ), get_talker_for( partner ) );
    if( g != nullptr ) {
        conversation.bind_world( &g->runtime() );
    }
    sol::state lua;
    sol::table ccb = lua.create_table();
    const auto runtime = cata::lua_platform::make_runtime( "knowledge_semantics", 4303, lua );
    const on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( runtime, lua, ccb );
    cata::lua_platform::set_active_runtimes( { runtime } );
    bool completed = false;
    lua.set_function( "accept", [&]( const sol::table & ) {
        const auto handle_for = [&]( Character & actor, bool is_npc ) {
            return cata::lua_platform::game_handle::from_creature(
                       actor, { is_npc ? "npc" : "avatar", actor.getID().get_value(), 0, 0, 0, {} },
                       cata::lua_platform::detail::runtime_handle_identity( runtime ),
                       cata::lua_platform::runtime_world_generation() );
        };
        sol::table services = ccb["services"];
        const auto value_of = [&]( const sol::protected_function & function, const auto & ...args ) {
            sol::protected_function_result call = function( args... );
            REQUIRE( call.valid() );
            sol::table result = call;
            REQUIRE( result["ok"].get<bool>() );
            return result["value"].get<sol::object>();
        };
        const cata::lua_platform::game_handle avatar_handle = handle_for( player, false );
        const cata::lua_platform::game_handle beta_handle = handle_for( partner, true );
        const sol::table avatar_snapshot = value_of(
                                               services["characters"]["snapshot"], avatar_handle ).as<sol::table>();
        const sol::table beta_snapshot = value_of(
                                             services["characters"]["snapshot"], beta_handle ).as<sol::table>();
        // The Exodii device handoff uses the display name 'social' as a skill
        // ID (the registered ID is 'speech').  Both paths must evaluate that
        // native ID fallback through skills.level; skills.get rejects the invalid ID.
        for( const int level : {
                 0, 2, 3, 5, 9
             } ) {
            player.set_skill_level( skill_social, level );
            const double native_level = value_of(
                                            services["skills"]["level"], avatar_handle,
                                            skill_social.str() ).as<double>();
            const bool below_value = native_level < 3;
            const bool above_value = native_level > 2;
            CAPTURE( level, below_value, above_value );
            CHECK( ( player.get_skill_level( skill_social ) < 3 ) == below_value );
            CHECK( ( player.get_skill_level( skill_social ) > 2 ) == above_value );
        }
        const sol::table avatar_activity = value_of(
                                               services["activities"]["snapshot"], avatar_handle ).as<sol::table>();
        const sol::table beta_activity = value_of(
                                             services["activities"]["snapshot"], beta_handle ).as<sol::table>();
        const talk_predicate avatar_has_activity_condition =
            dialogue_data::actor_state( "has_activity", false );
        const talk_predicate beta_has_activity_condition =
            dialogue_data::actor_state( "has_activity", true );
        // The native predicate uses the talker's current player_activity,
        // not npc::has_activity()'s mission/attitude status.
        const bool avatar_has_activity = avatar_activity["active"].get<bool>();
        const bool beta_has_activity = beta_activity["active"].get<bool>();
        const bool avatar_is_travelling =
            avatar_snapshot["travel"]["has_path"].get<bool>();
        const bool beta_is_travelling =
            beta_snapshot["travel"]["has_path"].get<bool>();
        CHECK_FALSE( avatar_has_activity );
        CHECK( beta_has_activity );
        CHECK( avatar_has_activity_condition( conversation ) ==
               avatar_has_activity );
        CHECK( beta_has_activity_condition( conversation ) ==
               beta_has_activity );
        CHECK_FALSE( avatar_is_travelling );
        CHECK( beta_is_travelling );
        CHECK( ( !player.mind().omt_path.empty() ) == avatar_is_travelling );
        CHECK( ( !partner.mind().omt_path.empty() ) == beta_is_travelling );
        overmapbuffer *const omb = g != nullptr ? g->runtime().overmaps() : nullptr;
        const bool avatar_safe_space =
            avatar_snapshot["environment"]["safe_space"].get<bool>();
        const bool beta_safe_space =
            beta_snapshot["environment"]["safe_space"].get<bool>();
        CHECK( ( omb != nullptr && omb->is_safe( player.pos_abs_omt() ) &&
                 player.is_in_safe_space() ) == avatar_safe_space );
        CHECK( ( omb != nullptr && omb->is_safe( partner.pos_abs_omt() ) &&
                 partner.is_safe() ) == beta_safe_space );
        for( const bool is_npc : {
                 false, true
             } ) {
            Character &teacher = is_npc ? static_cast<Character &>( partner ) : player;
            Character &student = is_npc ? static_cast<Character &>( player ) : partner;
            const cata::lua_platform::game_handle teacher_handle = handle_for( teacher, is_npc );
            const cata::lua_platform::game_handle student_handle = handle_for( student, !is_npc );
            const std::string prefix = is_npc ? "npc_" : "u_";
            CAPTURE( prefix );
            const auto knows_prof = [&]( const std::string & id ) {
                const proficiency_id pid( id );
                return pid.is_valid() && conversation.const_actor( is_npc )->knows_proficiency( pid );
            };
            // Teaching depends on student knowledge, not training enabled or practical level.
            for( const Skill &definition : Skill::skills ) {
                teacher.set_skill_level( definition.ident(), 0 );
                student.set_skill_level( definition.ident(), 0 );
                teacher.set_knowledge_level( definition.ident(), 0 );
                student.set_knowledge_level( definition.ident(), 0 );
            }
            // The invalid native ID above is stored outside Skill::skills.
            teacher.set_skill_level( skill_social, 0 );
            student.set_skill_level( skill_social, 0 );
            teacher.set_knowledge_level( skill_social, 0 );
            student.set_knowledge_level( skill_social, 0 );
            const skill_id &fabrication = skill_fabrication;
            const talk_predicate train_skills_cond =
                dialogue_data::actor_state( "offers_skill_training", is_npc );
            for( const int teacher_level : {
                     0, 3
                 } ) {
                teacher.set_skill_level( fabrication, teacher_level );
                for( const int student_knowledge : {
                         0, 3, 4
                     } ) {
                    student.set_skill_level( fabrication, 0 );
                    student.set_knowledge_level( fabrication, student_knowledge );
                    sol::table offered = value_of( services["skills"]["offered"],
                                                   teacher_handle, student_handle );
                    const bool expected = teacher_level > student_knowledge;
                    CHECK( train_skills_cond( conversation ) == expected );
                    CHECK( ( offered["total"].get<int>() > 0 ) == expected );
                    CHECK( offered["returned"].get<int>() == ( expected ? 1 : 0 ) );
                    CHECK_FALSE( offered["truncated"].get<bool>() );
                    if( expected ) {
                        const cata::lua_platform::script_game_id id = offered["items"][1];
                        CHECK( id.kind() == "skill" );
                        CHECK( id.value() == "fabrication" );
                    }
                }
            }
            player.progression().martial_arts_data->clear_styles();
            partner.progression().martial_arts_data->clear_styles();
            const matype_id &training_style = is_npc ? style_judo : style_karate;
            teacher.progression().martial_arts_data->add_martialart( training_style );
            const spell_id &training_spell = is_npc ? spell_test_spell_lava : spell_test_spell_pew;
            teacher.progression().magic->learn_spell( training_spell, teacher, true );
            const talk_predicate styles_condition =
                dialogue_data::actor_state( "offers_style_training", is_npc );
            const talk_predicate spells_condition =
                dialogue_data::actor_state( "offers_spell_training", is_npc );
            const auto compare_training_offers = [&]() {
                const bool native_styles = styles_condition( conversation );
                const bool native_spells = spells_condition( conversation );
                const std::vector<matype_id> style_offers =
                    ccb::domains::character::styles_offered_to( teacher,  &student );
                const std::vector<spell_id> spell_offers =
                    ccb::domains::character::spells_offered_to( teacher,  &student );
                const sol::table offers = value_of(
                                              services["characters"]["training_offers"],
                                              teacher_handle, student_handle ).as<sol::table>();
                const sol::table npc_offers = value_of(
                                                  services["npcs"]["training"]["offerings"],
                                                  teacher_handle, student_handle ).as<sol::table>();
                CHECK( native_styles == !style_offers.empty() );
                CHECK( native_spells == !spell_offers.empty() );
                CHECK( native_styles == ( offers["style_count"].get<int>() > 0 ) );
                CHECK( native_spells == ( offers["spell_count"].get<int>() > 0 ) );
                CHECK( native_styles == ( npc_offers["style_count"].get<int>() > 0 ) );
                CHECK( offers["style_count"].get<int>() ==
                       static_cast<int>( style_offers.size() ) );
                CHECK( offers["spell_count"].get<int>() ==
                       static_cast<int>( spell_offers.size() ) );
                CHECK( npc_offers["style_count"].get<int>() ==
                       static_cast<int>( style_offers.size() ) );
                CHECK( npc_offers["spell_count"].get<int>() ==
                       offers["spell_count"].get<int>() );
            };
            compare_training_offers();
            CHECK( styles_condition( conversation ) );
            CHECK( spells_condition( conversation ) );
            for( const matype_id &offered : ccb::domains::character::styles_offered_to( teacher,  &student ) ) {
                student.progression().martial_arts_data->add_martialart( offered );
            }
            for( const spell_id &offered : ccb::domains::character::spells_offered_to( teacher,  &student ) ) {
                student.progression().magic->learn_spell( offered, student, true );
            }
            compare_training_offers();
            CHECK_FALSE( styles_condition( conversation ) );
            CHECK_FALSE( spells_condition( conversation ) );
            REQUIRE( teacher.wear_item( item( itype_test_hazmat_shirt ), false ).has_value() );
            for( const auto &part_expected : std::vector<std::pair<std::string, bool>> {
            { "torso", true }, { "head", false }
        } ) {
                const std::string &body_part = part_expected.first;
                const bool expected = part_expected.second;
                const bool native_value = conversation.const_actor( is_npc )->worn_with_flag(
                                              flag_WATERPROOF, bodypart_id( body_part ) );
                const bool new_value = value_of(
                                           services["inventory"]["has_worn_flag"], teacher_handle,
                                           cata::lua_platform::script_game_id( "json_flag", "WATERPROOF" ),
                                           cata::lua_platform::script_game_id( "body_part", body_part ) ).as<bool>();
                CAPTURE( prefix, body_part );
                CHECK( native_value == new_value );
                CHECK( native_value == expected );
            }
            const proficiency_id &carving = proficiency_prof_carving;
            ccb::domains::character::lose_proficiency( teacher,  carving );
            for( const bool known : {
                     false, true
                 } ) {
                if( known ) {
                    teacher.add_proficiency( carving, true );
                }
                sol::table proficiency = value_of( services["proficiencies"]["get"], teacher_handle,
                                                   cata::lua_platform::script_game_id( "proficiency", carving.str() ) );
                const bool native_known = knows_prof( carving.str() );
                const bool platform_known = value_of(
                                                services["proficiencies"]["has_id_text"],
                                                teacher_handle, carving.str() ).as<bool>();
                CHECK( native_known == known );
                CHECK( platform_known == native_known );
                CHECK( proficiency["known"].get<bool>() == known );
            }
            for( const std::string &unknown_id : {
                     std::string(),
                     std::string( "prof_unregistered_condition_test" ),
                     std::string( 257, 'x' ),
                     std::string( 1024, 'x' ),
                     std::string( "无此熟练度" )
                 } ) {
                CAPTURE( prefix, unknown_id );
                REQUIRE_FALSE( proficiency_id( unknown_id ).is_valid() );
                const bool native_known = knows_prof( unknown_id );
                CHECK_FALSE( native_known );
                CHECK( value_of(
                           services["proficiencies"]["has_id_text"],
                           teacher_handle, unknown_id ).as<bool>() == native_known );
            }
            const std::string variable_name = "lua_proficiency_variable_" + prefix;
            REQUIRE( get_globals().maybe_get_global_value( variable_name ) == nullptr );
            on_out_of_scope restore_proficiency_variables( [&]() {
                conversation.remove_value( variable_name );
                get_globals().remove_global_value( variable_name );
            } );
            for( const std::string &scope : {
                     std::string( "global" ), std::string( "context" )
                 } ) {
                std::ostringstream var_source;
                {
                    JsonOut json( var_source );
                    json.start_object();
                    json.member( scope + "_val", variable_name );
                    json.member( "default", carving.str() );
                    json.end_object();
                }
                str_or_var native_variable_source;
                native_variable_source.deserialize( json_loader::from_string( var_source.str() ) );
                sol::table context_values = lua.create_table();
                const auto compare_variable_query = [&]( const bool type_mismatch = false ) {
                    sol::table resolved;
                    const auto read_query = [&]() {
                        resolved = scope == "global" ?
                                   value_of( services["variables"]["get_global_string"],
                                             variable_name ).as<sol::table>() :
                                   value_of( services["variables"]["get_context_string"],
                                             context_values,
                                             variable_name ).as<sol::table>();
                    };
                    if( type_mismatch ) {
                        const std::string diagnostic = capture_debugmsg_during( read_query );
                        CHECK( diagnostic.find( "Type mismatch in diag_value" ) !=
                               std::string::npos );
                    } else {
                        read_query();
                    }
                    const sol::object stored = resolved["value"];
                    const std::string raw_id = !resolved["exists"].get<bool>() ? carving.str() :
                                               stored.is<std::string>() ? stored.as<std::string>() : std::string();
                    bool native_known = false;
                    if( type_mismatch ) {
                        const std::string diagnostic = capture_debugmsg_during( [&]() {
                            native_known = knows_prof( native_variable_source.evaluate( conversation ) );
                        } );
                        CHECK( diagnostic.find( "Type mismatch in diag_value" ) != std::string::npos );
                    } else {
                        native_known = knows_prof( native_variable_source.evaluate( conversation ) );
                    }
                    CHECK( value_of( services["proficiencies"]["has_id_text"],
                                     teacher_handle, raw_id ).as<bool>() == native_known );
                    return native_known;
                };
                // Keep a different value in the other scope to detect accidental
                // owner/scope substitution in the native and Platform readers.
                conversation.set_value( variable_name, "prof_unregistered_condition_test" );
                context_values[variable_name] = "prof_unregistered_condition_test";
                get_globals().set_global_value( variable_name, "prof_unregistered_condition_test" );
                if( scope == "global" ) {
                    get_globals().remove_global_value( variable_name );
                } else {
                    conversation.remove_value( variable_name );
                    context_values[variable_name] = sol::nil;
                }
                CHECK( compare_variable_query() );
                for( const std::string &stored_id : {
                         std::string(), carving.str(), std::string( 10000, 'x' ),
                         std::string( "无此熟练度" ), std::string( "\0" "12", 3 )
                     } ) {
                    if( scope == "global" ) {
                        get_globals().set_global_value( variable_name, stored_id );
                    } else {
                        conversation.set_value( variable_name, stored_id );
                        context_values[variable_name] = stored_id;
                    }
                    CAPTURE( scope, stored_id );
                    CHECK( compare_variable_query() == ( stored_id == carving.str() ) );
                }
                if( scope == "global" ) {
                    get_globals().set_global_value( variable_name, 73 );
                } else {
                    conversation.set_value( variable_name, 73 );
                    context_values[variable_name] = 73;
                }
                CHECK_FALSE( compare_variable_query( true ) );
            }
            teacher.remove_weapon();
            for( const bool wielded : {
                     false, true
                 } ) {
                if( wielded ) {
                    item weapon( itype_longsword );
                    weapon.set_flag( flag_WATERPROOF );
                    teacher.set_wielded_item( weapon );
                }
                const bool native_flag =
                    conversation.const_actor( is_npc )->wielded_with_flag( flag_WATERPROOF );
                const bool new_flag = value_of(
                                          services["inventory"]["wielded_matches"], teacher_handle,
                                          cata::lua_platform::script_game_id( "json_flag", "WATERPROOF" ) ).as<bool>();
                CHECK( native_flag == new_flag );
                CHECK( native_flag == wielded );
                for( const auto &criterion : std::vector<std::pair<std::string, std::string>> {
                { "skill", "cutting" }, { "skill", "pistol" },
                { "weapon_category", "LONG_SWORDS" }, { "weapon_category", "KNIVES" }
            } ) {
                    CAPTURE( wielded, criterion );
                    const bool native_match = criterion.first == "skill" ?
                                              conversation.const_actor( is_npc )->wielded_with_weapon_skill(
                                                  skill_id( criterion.second ) ) :
                                              conversation.const_actor( is_npc )->wielded_with_weapon_category(
                                                  weapon_category_id( criterion.second ) );
                    const bool new_value = value_of( services["inventory"]["wielded_matches"], teacher_handle,
                                                     cata::lua_platform::script_game_id( criterion.first, criterion.second ) ).as<bool>();
                    CHECK( new_value == native_match );
                    CHECK( new_value == ( wielded && ( criterion.second == "cutting" ||
                                                       criterion.second == "LONG_SWORDS" ) ) );
                }
            }
        }
        completed = true;
    } );
    sol::protected_function_result registered = ccb["runtime"]["handler"]( "accept", lua["accept"] );
    REQUIRE( registered.valid() );
    registered = ccb["runtime"]["on"]( "world_ready", "accept" );
    REQUIRE( registered.valid() );
    cata::lua_platform::runtime_world_ready( true );
    if( !completed ) {
        for( const auto &message : Messages::recent_messages_with_formatting( 10 ) ) {
            UNSCOPED_INFO( message.second );
        }
    }
    REQUIRE( completed );
}

#endif // CATA_ENABLE_LUA_PLATFORM
