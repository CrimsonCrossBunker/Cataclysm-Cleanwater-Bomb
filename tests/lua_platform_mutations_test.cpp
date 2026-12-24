#include "lua_platform_mutations_helpers.h"
#include "domains/character/char_mutations_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const trait_id trait_FELINE_EARS( "FELINE_EARS" );
static const trait_id trait_INTERSTICE_RESONANCE_2( "INTERSTICE_RESONANCE_2" );
static const trait_id trait_QUICK( "QUICK" );
static const trait_id trait_STRONGER_VULNERABLEWARM( "STRONGER_VULNERABLEWARM" );
static const trait_id trait_VULNERABLECHILL( "VULNERABLECHILL" );
static const trait_id trait_VULNERABLEWARM( "VULNERABLEWARM" );

using ccb_test_mutations::mutation_fixture;

TEST_CASE( "lua_platform_mutations_remove_type_targets_exact_character",
           "[lua][platform][mutations]" )
{
    mutation_fixture fixture;
    const bool npc_target = GENERATE( false, true );
    const cata::lua_platform::game_handle target_handle = fixture.handle( npc_target );
    Character &target = npc_target ? static_cast<Character &>( fixture.other ) : fixture.player;
    Character &untouched = npc_target ? static_cast<Character &>( fixture.player ) : fixture.other;
    const trait_id &cold = trait_VULNERABLECHILL;
    const trait_id &heat = trait_STRONGER_VULNERABLEWARM;
    const trait_id &keep = trait_QUICK;
    target.set_mutation( cold );
    target.set_mutation( heat );
    target.set_mutation( keep );
    untouched.set_mutation( cold );
    REQUIRE( target.has_trait( cold ) );
    REQUIRE( target.has_trait( heat ) );

    sol::protected_function_result call = fixture.remove_type()( target_handle,
                                          "ACCLIMATIZATION" );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    sol::table value = result["value"];
    CHECK( value["type"].get<std::string>() == "ACCLIMATIZATION" );
    CHECK( value["removed_count"].get<int>() == 2 );
    sol::table removed = value["removed"];
    std::set<std::string> ids;
    for( const auto &entry : removed ) {
        const cata::lua_platform::script_game_id id = entry.second.as<cata::lua_platform::script_game_id>();
        CHECK( id.kind() == "mutation" );
        ids.insert( id.value() );
    }
    CHECK( ids == std::set<std::string> { cold.str(), heat.str() } );
    CHECK_FALSE( target.has_trait( cold ) );
    CHECK_FALSE( target.has_trait( heat ) );
    CHECK_FALSE( target.has_trait( trait_VULNERABLEWARM ) );
    CHECK( target.has_trait( keep ) );
    CHECK( untouched.has_trait( cold ) );

    // Repeating a removal and requesting an unknown type both succeed unchanged.
    for( const char *type : {
             "ACCLIMATIZATION", "test_unknown_mutation_type"
         } ) {
        sol::protected_function_result again = fixture.remove_type()( target_handle, type );
        REQUIRE( again.valid() );
        sol::table unchanged = again;
        REQUIRE( unchanged["ok"].get<bool>() );
        CHECK( unchanged["value"]["removed_count"].get<int>() == 0 );
        CHECK( unchanged["value"]["removed"].get<sol::table>().size() == 0 );
        CHECK( target.has_trait( keep ) );
    }
}

TEST_CASE( "lua_platform_mutations_remove_type_rejects_invalid_inputs_before_mutating",
           "[lua][platform][mutations]" )
{
    mutation_fixture fixture;
    const trait_id &cold = trait_VULNERABLECHILL;
    fixture.player.set_mutation( cold );
    const cata::lua_platform::game_handle handle = fixture.handle( false );

    SECTION( "invalid_type" ) {
        for( const std::string &type : {
                 std::string(), std::string( 257, 'x' ),
                 std::string( "ACCLIMATIZATION\0ignored", 23 )
             } ) {
            sol::protected_function_result call = fixture.remove_type()( handle, type );
            CHECK_FALSE( call.valid() );
            CHECK( fixture.player.has_trait( cold ) );
        }
    }
    SECTION( "wrong_phase" ) {
        fixture.writable = false;
        sol::protected_function_result call = fixture.remove_type()( handle, "ACCLIMATIZATION" );
        CHECK_FALSE( call.valid() );
    }
    SECTION( "stale_world" ) {
        ++fixture.world;
        sol::protected_function_result call = fixture.remove_type()( handle, "ACCLIMATIZATION" );
        REQUIRE( call.valid() );
        sol::table result = call;
        CHECK_FALSE( result["ok"].get<bool>() );
        CHECK( result["error"]["code"].get<std::string>() == "stale_world" );
    }
    SECTION( "retired_runtime" ) {
        fixture.owner->retire();
        sol::protected_function_result call = fixture.remove_type()( handle, "ACCLIMATIZATION" );
        REQUIRE( call.valid() );
        sol::table result = call;
        CHECK_FALSE( result["ok"].get<bool>() );
        CHECK( result["error"]["code"].get<std::string>() == "stale_runtime" );
    }
    CHECK( fixture.player.has_trait( cold ) );
}

TEST_CASE( "lua_platform_mutations_character_queries_match_legacy_conditions",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture fixture;
    const bool npc_target = GENERATE( false, true );
    Character &target = fixture.target( npc_target );
    Character &observer_char = fixture.target( !npc_target );
    dialogue context = fixture.make_dialogue();
    const talk_predicate has_quick = dialogue_data::has_trait( str_or_var( "QUICK" ), npc_target );
    const talk_predicate any_known = dialogue_data::has_any_trait(
    { str_or_var( "QUICK" ), str_or_var( "FELINE_EARS" ) }, npc_target );
    const talk_predicate any_with_unknown = dialogue_data::has_any_trait(
    { str_or_var( "UNKNOWN_MUTATION" ), str_or_var( "QUICK" ) }, npc_target );
    // Missing, single and multiple traits; evaluate typed predicates against
    // the same live actor as each Lua query rather than assuming their result.
    for( const std::string added : {
             "", "QUICK", "FELINE_EARS"
         } ) {
        if( !added.empty() ) {
            target.set_mutation( trait_id( added ) );
        }
        CAPTURE( npc_target, added );
        const bool lua_has = fixture.query( "has", npc_target, "QUICK" );
        CHECK( lua_has == has_quick( context ) );
        CHECK( fixture.query_id_text( npc_target, "QUICK" ) == lua_has );
        const bool any = fixture.query( "has", npc_target, "QUICK" ) ||
                         fixture.query( "has", npc_target, "FELINE_EARS" );
        CHECK( any == any_known( context ) );
        const bool raw_any = fixture.query_id_text( npc_target, "UNKNOWN_MUTATION" ) ||
                             fixture.query_id_text( npc_target, "QUICK" );
        CHECK( raw_any == any_with_unknown( context ) );
        for( const char *trait : {
                 "QUICK", "FELINE_EARS"
             } ) {
            sol::protected_function visible = fixture.services["mutations"]["is_visible_to"];
            const cata::lua_platform::game_handle subject = fixture.handle( npc_target );
            const cata::lua_platform::game_handle observer = fixture.handle( !npc_target );
            sol::protected_function_result call = visible( subject, observer,
                                                  cata::lua_platform::script_game_id( "mutation", trait ) );
            REQUIRE( call.valid() );
            sol::table result = call;
            REQUIRE( result["ok"].get<bool>() );
            const trait_id tid( trait );
            const bool native_visible = target.has_trait( tid ) &&
                                        tid->visibility > 0 &&
                                        tid->visibility >= ccb::domains::character::get_mutation_visibility_cap( observer_char,  &target );
            CHECK( result["value"].get<bool>() == native_visible );
        }
    }
    target.set_mutation( trait_VULNERABLECHILL );
    observer_char.set_mutation( trait_VULNERABLECHILL );
    for( const bool purifiable : {
             false, true
         } ) {
        context.actor( npc_target )->set_trait_purifiability( trait_VULNERABLECHILL, purifiable );
        CHECK( fixture.query( "is_purifiable", npc_target, "VULNERABLECHILL" ) == purifiable );
        const bool lua_purifiable = fixture.query( "is_purifiable", npc_target, "VULNERABLECHILL" );
        CHECK( lua_purifiable == context.const_actor( npc_target )->is_trait_purifiable(
                   trait_VULNERABLECHILL ) );
        CHECK( fixture.query_purifiable_id_text( npc_target, "VULNERABLECHILL" ) ==
               lua_purifiable );
        CHECK( fixture.query( "is_purifiable", !npc_target, "VULNERABLECHILL" ) );
    }
}

TEST_CASE( "lua_platform_mutations_is_purifiable_id_text_matches_native_lookup",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture fixture;
    const bool npc_target = GENERATE( false, true );
    Character &target = fixture.target( npc_target );
    target.set_mutation( trait_INTERSTICE_RESONANCE_2 );
    CHECK( target.purifiable( trait_INTERSTICE_RESONANCE_2 ) );
    CHECK( fixture.query_purifiable_id_text(
               npc_target, "INTERSTICE_RESONANCE_2" ) );

    // Purifiability follows the loaded definition, including loader defaults.
    target.set_mutation( trait_VULNERABLECHILL );
    CHECK( target.purifiable( trait_VULNERABLECHILL ) == trait_VULNERABLECHILL->purifiable );
    CHECK( fixture.query_purifiable_id_text( npc_target, "VULNERABLECHILL" ) ==
           target.purifiable( trait_VULNERABLECHILL ) );

    get_talker_for( target )->set_trait_purifiability( trait_INTERSTICE_RESONANCE_2, false );
    CHECK_FALSE( target.purifiable( trait_INTERSTICE_RESONANCE_2 ) );
    CHECK_FALSE( fixture.query_purifiable_id_text(
                     npc_target, "INTERSTICE_RESONANCE_2" ) );

    get_talker_for( target )->set_trait_purifiability( trait_INTERSTICE_RESONANCE_2, true );
    CHECK( target.purifiable( trait_INTERSTICE_RESONANCE_2 ) );
    CHECK( fixture.query_purifiable_id_text(
               npc_target, "INTERSTICE_RESONANCE_2" ) );

    const std::vector<std::string> unknown_ids = {
        "UNKNOWN_MUTATION", std::string( 300, 'x' ),
        std::string( "UNKNOWN\x01", 8 ), std::string( "UNKNOWN\0", 8 ), ""
    };
    for( const std::string &text : unknown_ids ) {
        CAPTURE( npc_target, text );
        bool native_result = false;
        const std::string native_diagnostic = capture_debugmsg_during( [&]() {
            native_result = target.purifiable( trait_id( text ) );
        } );
        CHECK_FALSE( native_result );
        CHECK( native_diagnostic.find( "invalid trait id" ) != std::string::npos );
        bool platform_result = false;
        const std::string platform_diagnostic = capture_debugmsg_during( [&]() {
            platform_result = fixture.query_purifiable_id_text( npc_target, text );
        } );
        CHECK( platform_result == native_result );
        CHECK( platform_diagnostic == native_diagnostic );
    }
}

TEST_CASE( "lua_platform_mutations_has_id_text_matches_native_lookup",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture fixture;
    const bool npc_target = GENERATE( false, true );
    Character &target = fixture.target( npc_target );
    target.set_mutation( trait_QUICK );
    for( const std::string &text : {
             std::string( "QUICK" ), std::string( "FELINE_EARS" ),
             std::string( "UNKNOWN_MUTATION" ), std::string( 300, 'x' ),
             std::string( "UNKNOWN\x01", 8 ), std::string( "UNKNOWN\0", 8 ), std::string()
         } ) {
        CAPTURE( npc_target, text );
        CHECK( fixture.query_id_text( npc_target, text ) ==
               target.has_trait( trait_id( text ) ) );
    }
}

TEST_CASE( "lua_platform_mutations_query_variable_owners_and_list_boundaries",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture fixture;
    fixture.player.set_mutation( trait_QUICK );
    fixture.other.set_mutation( trait_FELINE_EARS );
    fixture.player.set_value( "trait", "QUICK" );
    fixture.other.set_value( "trait", "FELINE_EARS" );
    dialogue context = fixture.make_dialogue();
    context.set_value( "trait", "FELINE_EARS" );
    const bool npc_target = GENERATE( false, true );
    for( const var_type scope : {
             var_type::u, var_type::npc, var_type::context
         } ) {
        const std::string id = scope == var_type::u ? "QUICK" : "FELINE_EARS";
        CAPTURE( npc_target, static_cast<int>( scope ) );
        str_or_var trait_var;
        trait_var.val = var_info( scope, "trait" );
        const talk_predicate legacy = dialogue_data::has_trait( trait_var, npc_target );
        CHECK( legacy( context ) == fixture.query( "has", npc_target, id ) );
        CHECK( legacy( context ) == ( npc_target == ( scope != var_type::u ) ) );
    }
    CHECK_FALSE( dialogue_data::has_any_trait( {}, npc_target )( context ) );
    std::vector<str_or_var> traits_65;
    for( int i = 0; i < 64; ++i ) {
        traits_65.emplace_back( "QUICK" );
    }
    traits_65.emplace_back( "FELINE_EARS" );
    CHECK( dialogue_data::has_any_trait( traits_65, npc_target )( context ) );
    CHECK( ( fixture.query( "has", npc_target, "QUICK" ) ||
             fixture.query( "has", npc_target, "FELINE_EARS" ) ) );
}

#endif
