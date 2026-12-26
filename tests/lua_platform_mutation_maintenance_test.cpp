#include "lua_platform_mutations_helpers.h"
#include "domains/character/char_mutations_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const trait_id trait_QUICK( "QUICK" );
static const trait_id trait_RESISTCHILL( "RESISTCHILL" );
static const trait_id trait_SNAIL_TRAIL( "SNAIL_TRAIL" );
static const trait_id trait_STRONGER_VULNERABLEWARM( "STRONGER_VULNERABLEWARM" );
static const trait_id trait_VULNERABLECHILL( "VULNERABLECHILL" );

using ccb_test_mutations::mutation_fixture;

TEST_CASE( "lua_platform_mutations_bulk_removal_matches_legacy_effects",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 2100 );
    mutation_fixture platform( 2200 );
    const bool npc_target = GENERATE( false, true );
    const bool by_type = GENERATE( false, true );
    Character &old_target = legacy.target( npc_target );
    Character &new_target = platform.target( npc_target );
    for( const char *id : {
             "QUICK", "RUMINANT", "VULNERABLECHILL", "STRONGER_VULNERABLEWARM"
         } ) {
        old_target.set_mutation( trait_id( id ) );
        new_target.set_mutation( trait_id( id ) );
        platform.target( !npc_target ).set_mutation( trait_id( id ) );
    }
    const auto untouched = platform.target( !npc_target ).get_mutations();
    for( int attempt = 0; attempt < 2; ++attempt ) {
        if( by_type ) {
            ccb_test_mutations::remove_mutations_of_type( old_target, "ACCLIMATIZATION" );
        } else {
            ccb_test_mutations::remove_mutations_in_category(
                old_target, mutation_category_id( "CATTLE" ) );
        }
        sol::protected_function function = platform.services["mutations"][by_type ? "remove_type" :
                                           "remove_category"];
        sol::protected_function_result call = by_type ?
                                              function( platform.handle( npc_target ), "ACCLIMATIZATION" ) :
                                              function( platform.handle( npc_target ), cata::lua_platform::script_game_id( "mutation_category",
                                                      "CATTLE" ) );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        const auto expected = old_target.get_mutations();
        const auto actual = new_target.get_mutations();
        CHECK( std::set<trait_id>( actual.begin(), actual.end() ) ==
               std::set<trait_id>( expected.begin(), expected.end() ) );
        CHECK( result["value"]["removed_count"].get<int>() == ( attempt == 1 ? 0 : by_type ? 2 : 1 ) );
        CHECK( new_target.has_trait( trait_QUICK ) );
        CHECK( platform.target( !npc_target ).get_mutations() == untouched );
    }
}

TEST_CASE( "lua_platform_mutations_purifiability_write_matches_legacy_effect",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 2700 );
    mutation_fixture platform( 2800 );
    const bool npc_target = GENERATE( false, true );
    const bool present = GENERATE( false, true );
    const trait_id &trait = trait_VULNERABLECHILL;
    if( present ) {
        legacy.target( npc_target ).set_mutation( trait );
        platform.target( npc_target ).set_mutation( trait );
    }
    platform.target( !npc_target ).set_mutation( trait );
    sol::protected_function set = platform.services["mutations"]["set_purifiable"];
    for( const bool desired : {
             false, false, true, true
         } ) {
        const bool before = platform.target( npc_target ).purifiable( trait );
        get_talker_for( legacy.target( npc_target ) )->set_trait_purifiability( trait, desired );
        sol::protected_function_result call = set( platform.handle( npc_target ),
                                              cata::lua_platform::script_game_id( "mutation", trait.str() ), desired );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        const bool after = platform.target( npc_target ).purifiable( trait );
        CHECK( after == legacy.target( npc_target ).purifiable( trait ) );
        CHECK( result["value"]["before"].get<bool>() == before );
        CHECK( result["value"]["after"].get<bool>() == after );
        CHECK( result["value"]["changed"].get<bool>() == ( before != after ) );
        CHECK( result["value"]["present"].get<bool>() == present );
        CHECK( platform.target( !npc_target ).purifiable( trait ) );
    }
}

TEST_CASE( "lua_platform_mutation_maintenance_matches_native_alpha_fallback_state",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 2900 );
    mutation_fixture platform( 3000 );
    Character &old_npc = legacy.target( true );
    Character &new_npc = platform.target( true );
    for( const trait_id &trait : {
             trait_RESISTCHILL, trait_VULNERABLECHILL,
             trait_STRONGER_VULNERABLEWARM
         } ) {
        old_npc.set_mutation( trait );
        new_npc.set_mutation( trait );
    }
    legacy.player.set_mutation( trait_RESISTCHILL );
    legacy.player.set_mutation( trait_VULNERABLECHILL );
    platform.target( false ).set_mutation( trait_RESISTCHILL );
    platform.target( false ).set_mutation( trait_VULNERABLECHILL );
    const bool avatar_purifiable_before =
        platform.target( false ).purifiable( trait_VULNERABLECHILL );

    dialogue one_actor( get_talker_for( old_npc ), nullptr );
    if( g != nullptr ) {
        one_actor.bind_world( &g->runtime() );
    }
    const std::string purifiability_diagnostic = capture_debugmsg_during( [&]() {
        one_actor.actor( true )->set_trait_purifiability( trait_VULNERABLECHILL, false );
    } );
    CHECK( purifiability_diagnostic.find( "Tried to use an invalid beta talker." ) !=
           std::string::npos );
    sol::protected_function_result purifiability_call =
        platform.services["mutations"]["set_purifiable"](
            platform.handle( true ),
            cata::lua_platform::script_game_id( "mutation", "VULNERABLECHILL" ), false );
    REQUIRE( purifiability_call.valid() );
    sol::table purifiability_result = purifiability_call;
    REQUIRE( purifiability_result["ok"].get<bool>() );
    CHECK( old_npc.purifiable( trait_VULNERABLECHILL ) ==
           new_npc.purifiable( trait_VULNERABLECHILL ) );

    const std::string category_diagnostic = capture_debugmsg_during( [&]() {
        if( Character *fallback = one_actor.actor( true )->get_character() ) {
            ccb_test_mutations::remove_mutations_in_category(
                *fallback, mutation_category_id( "CATTLE" ) );
        }
    } );
    CHECK( category_diagnostic.find( "Tried to use an invalid beta talker." ) !=
           std::string::npos );
    sol::protected_function_result category_call =
        platform.services["mutations"]["remove_category"](
            platform.handle( true ),
            cata::lua_platform::script_game_id( "mutation_category", "CATTLE" ) );
    REQUIRE( category_call.valid() );
    sol::table category_result = category_call;
    REQUIRE( category_result["ok"].get<bool>() );
    const std::vector<trait_id> old_after_category = old_npc.get_mutations();
    const std::vector<trait_id> new_after_category = new_npc.get_mutations();
    CHECK( std::set<trait_id>( old_after_category.begin(), old_after_category.end() ) ==
           std::set<trait_id>( new_after_category.begin(), new_after_category.end() ) );

    const std::string type_diagnostic = capture_debugmsg_during( [&]() {
        if( Character *fallback = one_actor.actor( true )->get_character() ) {
            ccb_test_mutations::remove_mutations_of_type( *fallback, "ACCLIMATIZATION" );
        }
    } );
    CHECK( type_diagnostic.find( "Tried to use an invalid beta talker." ) !=
           std::string::npos );
    sol::protected_function_result type_call =
        platform.services["mutations"]["remove_type"](
            platform.handle( true ), "ACCLIMATIZATION" );
    REQUIRE( type_call.valid() );
    sol::table type_result = type_call;
    REQUIRE( type_result["ok"].get<bool>() );
    const std::vector<trait_id> old_after_type = old_npc.get_mutations();
    const std::vector<trait_id> new_after_type = new_npc.get_mutations();
    CHECK( std::set<trait_id>( old_after_type.begin(), old_after_type.end() ) ==
           std::set<trait_id>( new_after_type.begin(), new_after_type.end() ) );
    CHECK( legacy.player.has_trait( trait_RESISTCHILL ) );
    CHECK( legacy.player.has_trait( trait_VULNERABLECHILL ) );
    CHECK( platform.target( false ).has_trait( trait_RESISTCHILL ) );
    CHECK( platform.target( false ).has_trait( trait_VULNERABLECHILL ) );
    CHECK( platform.target( false ).purifiable( trait_VULNERABLECHILL ) ==
           avatar_purifiable_before );
    CHECK( legacy.player.purifiable( trait_VULNERABLECHILL ) == avatar_purifiable_before );
}

TEST_CASE( "lua_platform_mutations_repeated_activation_is_not_set_active",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 2500 );
    mutation_fixture platform( 2600 );
    const bool npc_target = GENERATE( false, true );
    const bool retrigger = GENERATE( false, true );
    Character &old_target = legacy.target( npc_target );
    Character &new_target = platform.target( npc_target );
    old_target.set_mutation( trait_SNAIL_TRAIL );
    new_target.set_mutation( trait_SNAIL_TRAIL );
    old_target.set_thirst( 0 );
    new_target.set_thirst( 0 );
    old_target.set_stored_kcal( old_target.get_healthy_kcal() );
    new_target.set_stored_kcal( new_target.get_healthy_kcal() );
    sol::protected_function activate = platform.services["mutations"]["set_active"];
    // SNAIL_TRAIL has a 100-second charge period. Repeated native activation
    // advances that charge and eventually pays again; set_active is idempotent.
    for( int attempt = 0; attempt < 101; ++attempt ) {
        old_target.activate_mutation( trait_SNAIL_TRAIL );
        sol::protected_function_result call = activate( platform.handle( npc_target ),
                                              cata::lua_platform::script_game_id( "mutation", "SNAIL_TRAIL" ), true, retrigger );
        REQUIRE( call.valid() );
        REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
    }
    CHECK( old_target.has_active_mutation( trait_SNAIL_TRAIL ) );
    CHECK( new_target.has_active_mutation( trait_SNAIL_TRAIL ) );
    CHECK( new_target.get_thirst() > 0 );
    if( retrigger ) {
        CHECK( old_target.get_thirst() == new_target.get_thirst() );
    } else {
        CHECK( old_target.get_thirst() > new_target.get_thirst() );
    }
}

TEST_CASE( "lua_platform_mutation_action_matches_native_without_permanent_trait",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 2700 );
    mutation_fixture platform( 2800 );
    const bool npc_target = GENERATE( false, true );
    const bool active = GENERATE( false, true );
    const bool present = GENERATE( false, true );
    Character &old_target = legacy.target( npc_target );
    Character &new_target = platform.target( npc_target );
    const trait_id &trait = trait_SNAIL_TRAIL;
    old_target.set_thirst( 0 );
    new_target.set_thirst( 0 );
    old_target.set_stored_kcal( old_target.get_healthy_kcal() );
    new_target.set_stored_kcal( new_target.get_healthy_kcal() );
    if( present ) {
        old_target.set_mutation( trait );
        new_target.set_mutation( trait );
        if( !active ) {
            old_target.activate_mutation( trait );
            new_target.activate_mutation( trait );
        }
    }
    for( int attempt = 0; attempt < 2; ++attempt ) {
        if( active ) {
            old_target.activate_mutation( trait );
        } else {
            old_target.deactivate_mutation( trait );
        }
        const sol::protected_function_result call = platform.services["mutations"]["invoke_activation"](
                    platform.handle( npc_target ),
                    cata::lua_platform::script_game_id( "mutation", trait.str() ), active );
        REQUIRE( call.valid() );
        REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
        CHECK( old_target.has_active_mutation( trait ) == new_target.has_active_mutation( trait ) );
        CHECK( old_target.has_trait( trait ) == new_target.has_trait( trait ) );
        CHECK( ccb::domains::character::has_permanent_trait( old_target,
                trait ) == ccb::domains::character::has_permanent_trait( new_target,  trait ) );
    }
}

TEST_CASE( "lua_platform_mutations_seeded_category_matches_legacy_effect",
           "[lua][platform][mutations][semantic]" )
{
    struct restore_rng {
        // Snapshot the shared engine to restore it after the seeded test.
        cata_default_random_engine saved = rng_get_engine(); // NOLINT(cata-determinism)
        ~restore_rng() {
            rng_get_engine() = saved;
        }
    } rng_scope;
    const override_option no_picker( "SHOW_MUTATION_SELECTOR", "false" );
    mutation_fixture legacy( 2300 );
    mutation_fixture platform( 2400 );
    const bool npc_target = GENERATE( false, true );
    const bool use_vitamins = GENERATE( false, true );
    const bool true_random = GENERATE( false, true );
    const std::string category = GENERATE( "CATTLE", "HUMAN" );
    Character &old_target = legacy.target( npc_target );
    Character &new_target = platform.target( npc_target );
    const auto before = new_target.get_mutations();
    const auto untouched = platform.target( !npc_target ).get_mutations();
    rng_set_engine_seed( 4242 );
    ccb::domains::character::mutate_category( old_target,  mutation_category_id( category ),
            use_vitamins, true_random );
    rng_set_engine_seed( 4242 );
    sol::protected_function function = platform.services["mutations"]["mutate_category"];
    sol::protected_function_result call = function( platform.handle( npc_target ),
                                          cata::lua_platform::script_game_id( "mutation_category", category ), use_vitamins, true_random );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    const auto expected = old_target.get_mutations();
    const auto actual = new_target.get_mutations();
    CAPTURE( npc_target, category, use_vitamins, true_random );
    CHECK( std::set<trait_id>( actual.begin(), actual.end() ) ==
           std::set<trait_id>( expected.begin(), expected.end() ) );
    CHECK( result["value"]["before_count"].get<std::size_t>() == before.size() );
    CHECK( result["value"]["after_count"].get<std::size_t>() == actual.size() );
    CHECK( result["value"]["changed"].get<bool>() == ( actual != before ) );
    CHECK( platform.target( !npc_target ).get_mutations() == untouched );
    // At least this deterministic route must actually mutate: a no-op stub
    // must not pass just because the untargeted actor remained unchanged.
    if( category == "CATTLE" && !use_vitamins && true_random ) {
        CHECK_FALSE( actual.empty() );
    }
}

TEST_CASE( "lua_platform_mutations_alpha_only_npc_fallback_matches_native_state",
           "[lua][platform][mutations][semantic]" )
{
    struct restore_rng {
        cata_default_random_engine saved = rng_get_engine(); // NOLINT(cata-determinism)
        ~restore_rng() {
            rng_get_engine() = saved;
        }
    } rng_scope;
    const override_option no_picker( "SHOW_MUTATION_SELECTOR", "false" );
    mutation_fixture legacy( 4700 );
    mutation_fixture platform( 4800 );
    Character &old_npc = legacy.target( true );
    Character &new_npc = platform.target( true );
    const auto untouched_player = platform.target( false ).get_mutations();
    // One-actor dialogue.actor(true) logs about missing beta and falls back to
    // NPC alpha; compare resulting mutation state only.
    dialogue one_actor( get_talker_for( old_npc ), nullptr );
    if( g != nullptr ) {
        one_actor.bind_world( &g->runtime() );
    }
    const std::string diagnostic = capture_debugmsg_during( [&]() {
        rng_set_engine_seed( 4242 );
        one_actor.actor( true )->mutate_category( mutation_category_id( "CATTLE" ), false, true );
    } );
    CHECK( diagnostic.find( "Tried to use an invalid beta talker." ) != std::string::npos );
    rng_set_engine_seed( 4242 );
    sol::protected_function_result call = platform.services["mutations"]["mutate_category"](
            platform.handle( true ),
            cata::lua_platform::script_game_id( "mutation_category", "CATTLE" ), false, true );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    const auto expected = old_npc.get_mutations();
    const auto actual = new_npc.get_mutations();
    CHECK( std::set<trait_id>( actual.begin(), actual.end() ) ==
           std::set<trait_id>( expected.begin(), expected.end() ) );
    CHECK_FALSE( actual.empty() );
    CHECK( platform.target( false ).get_mutations() == untouched_player );
}

TEST_CASE( "lua_platform_mutate_and_towards_match_seeded_native_effects",
           "[lua][platform][mutations][semantic]" )
{
    struct restore_rng {
        cata_default_random_engine saved = rng_get_engine(); // NOLINT(cata-determinism)
        ~restore_rng() {
            rng_get_engine() = saved;
        }
    } rng_scope;
    const override_option no_picker( "SHOW_MUTATION_SELECTOR", "false" );
    const bool npc_target = GENERATE( false, true );

    SECTION( "random chance mutation" ) {
        mutation_fixture legacy( 4900 );
        mutation_fixture platform( 5000 );
        rng_set_engine_seed( 4311 );
        legacy.target( npc_target ).mutate( 1, false );
        rng_set_engine_seed( 4311 );
        sol::protected_function_result call = platform.services["mutations"]["mutate"](
                platform.handle( npc_target ), 1, false );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        const auto expected = legacy.target( npc_target ).get_mutations();
        const auto actual = platform.target( npc_target ).get_mutations();
        CHECK( std::set<trait_id>( actual.begin(), actual.end() ) ==
               std::set<trait_id>( expected.begin(), expected.end() ) );
        CHECK_FALSE( actual.empty() );
        CHECK( platform.target( !npc_target ).get_mutations().empty() );
    }

    SECTION( "directed mutation" ) {
        mutation_fixture legacy( 5100 );
        mutation_fixture platform( 5200 );
        legacy.target( npc_target ).unset_mutation( trait_VULNERABLECHILL );
        platform.target( npc_target ).unset_mutation( trait_VULNERABLECHILL );
        rng_set_engine_seed( 4322 );
        legacy.target( npc_target ).mutate_towards(
            trait_VULNERABLECHILL, mutation_category_id( "ANY" ), nullptr, false );
        rng_set_engine_seed( 4322 );
        sol::protected_function_result call = platform.services["mutations"]["mutate_towards"](
                platform.handle( npc_target ),
                cata::lua_platform::script_game_id( "mutation", "VULNERABLECHILL" ),
                cata::lua_platform::script_game_id( "mutation_category", "ANY" ), false );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        const auto expected = legacy.target( npc_target ).get_mutations();
        const auto actual = platform.target( npc_target ).get_mutations();
        CHECK( std::set<trait_id>( actual.begin(), actual.end() ) ==
               std::set<trait_id>( expected.begin(), expected.end() ) );
        CHECK( platform.target( npc_target ).has_trait( trait_VULNERABLECHILL ) );
        CHECK( platform.target( !npc_target ).get_mutations().empty() );
    }
}

TEST_CASE( "lua_platform_mutation_definitions_native_order", "[lua][mutations]" )
{
    mutation_fixture fixture;
    sol::protected_function definitions = fixture.services["mutations"]["definitions"];
    const auto &native = mutation_branch::get_all();
    REQUIRE( native.size() > 2 );
    sol::table options = fixture.lua.create_table();
    options["order"] = "native";
    options["offset"] = 1;
    options["limit"] = 2;
    sol::protected_function_result call = definitions( options );
    REQUIRE( call.valid() );
    sol::table page = call;
    sol::table items = page["items"];
    REQUIRE( items.size() == 2 );
    for( std::size_t index = 1; index <= 2; ++index ) {
        sol::table entry = items[index];
        CHECK( entry["id"].get<cata::lua_platform::script_game_id>().value() == native[index].id.str() );
    }
    std::vector<std::string> sorted_ids;
    sorted_ids.reserve( native.size() );
    for( const mutation_branch &definition : native ) {
        sorted_ids.push_back( definition.id.str() );
    }
    std::sort( sorted_ids.begin(), sorted_ids.end() );
    for( const bool explicit_order : {
             false, true
         } ) {
        options["order"] = sol::nil;
        if( explicit_order ) {
            options["order"] = "id";
        }
        sol::protected_function_result sorted_call = definitions( options );
        REQUIRE( sorted_call.valid() );
        sol::table sorted_page = sorted_call;
        sol::table sorted_items = sorted_page["items"];
        for( std::size_t index = 1; index <= 2; ++index ) {
            sol::table entry = sorted_items[index];
            CHECK( entry["id"].get<cata::lua_platform::script_game_id>().value() == sorted_ids[index] );
        }
    }
    options["order"] = "invalid";
    CHECK_FALSE( definitions( options ).valid() );
    options["order"] = 1;
    CHECK_FALSE( definitions( options ).valid() );
}

#endif
