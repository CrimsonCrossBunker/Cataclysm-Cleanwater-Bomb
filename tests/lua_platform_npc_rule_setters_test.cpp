#include "lua_platform_effects_test_helpers.h"
#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const faction_id faction_your_followers( "your_followers" );
static const itype_id itype_rock( "rock" );

TEST_CASE( "lua_platform_npc_rule_setters_match_native_effects",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture fixture;
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );

    struct rule_case {
        std::string family;
        std::string rule;
        int requested_enabled = -1;
    };
    const std::vector<rule_case> cases = {
        { "allies", "allow_sleep", 1 },
        { "allies", "allow_sleep", 0 },
        { "allies", "allow_sleep", -1 },
        { "aim", "AIM_PRECISE" },
        { "engagement", "ENGAGE_ALL" },
        { "cbm_recharge", "CBM_RECHARGE_ALL" },
        { "cbm_reserve", "CBM_RESERVE_ALL" },
    };
    const auto rule_state = [&]() {
        return std::tuple{
            fixture.other.rules.has_flag( ally_rule::allow_sleep, false ),
            fixture.other.rules.aim,
            fixture.other.rules.engagement,
            fixture.other.rules.cbm_recharge,
            fixture.other.rules.cbm_reserve,
        };
    };

    for( const rule_case &entry : cases ) {
        fixture.other.rules = npc_follower_rules();
        dialogue native_context( get_talker_for( fixture.other ),
                                 std::unique_ptr<talker>() );
        if( g != nullptr ) {
            native_context.bind_world( &g->runtime() );
        }
        const std::string native_diagnostic = capture_debugmsg_during( [&]() {
            if( entry.family == "allies" ) {
                const bool enabled = entry.requested_enabled < 0 ?
                                     !native_context.const_actor( true )->has_ai_rule( "ally_rule", entry.rule ) :
                                     entry.requested_enabled != 0;
                dialogue_action::set_ally_rule( str_or_var( entry.rule ), enabled )( native_context );
            } else if( entry.family == "aim" ) {
                native_context.actor( true )->set_ai_rule( "aim_rule", entry.rule );
            } else if( entry.family == "engagement" ) {
                native_context.actor( true )->set_ai_rule( "engagement_rule", entry.rule );
            } else if( entry.family == "cbm_recharge" ) {
                native_context.actor( true )->set_ai_rule( "cbm_recharge_rule", entry.rule );
            } else if( entry.family == "cbm_reserve" ) {
                native_context.actor( true )->set_ai_rule( "cbm_reserve_rule", entry.rule );
            }
        } );
        CHECK( native_diagnostic.find( "Tried to use an invalid beta talker" ) != std::string::npos );
        const auto native_state = rule_state();

        fixture.other.rules = npc_follower_rules();
        if( entry.family == "allies" ) {
            sol::protected_function set_rule = fixture.services["npcs"]["set_ally_rule"];
            sol::protected_function_result call = entry.requested_enabled < 0 ?
                                                  set_rule( fixture.handle( true ), entry.rule, sol::lua_nil ) :
                                                  set_rule( fixture.handle( true ), entry.rule,
                                                          entry.requested_enabled != 0 );
            REQUIRE( call.valid() );
            sol::table result = call;
            REQUIRE( result["ok"].get<bool>() );
        } else {
            sol::protected_function set_policy = fixture.services["npcs"]["set_ai_policy"];
            sol::protected_function_result call = set_policy(
                    fixture.handle( true ), entry.family, entry.rule );
            REQUIRE( call.valid() );
            sol::table result = call;
            REQUIRE( result["ok"].get<bool>() );
        }
        CHECK( rule_state() == native_state );
    }
}

TEST_CASE( "lua_platform_request_talk_repeated_request_has_no_notification",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture fixture;
    fixture.other.set_attitude( NPCATT_TALK );
    fixture.other.chatbin.first_topic = "TALK_TEST";
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );
    Messages::clear_messages();
    sol::protected_function request = fixture.services["npcs"]["request_talk"];
    sol::protected_function_result call = request( fixture.handle( true ) );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    sol::table value = result["value"];
    CHECK_FALSE( value["changed"].get<bool>() );
    CHECK( fixture.other.get_attitude() == NPCATT_TALK );
    CHECK( fixture.other.chatbin.first_topic == "TALK_TEST" );
    CHECK( Messages::recent_messages( 10 ).empty() );
    Messages::clear_messages();
}

TEST_CASE( "lua_platform_intimidation_reads_exact_live_actor_and_stimulant_change",
           "[lua][platform][character][semantic]" )
{
    effect_fixture fixture;
    cata::lua_platform::install_creature_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {
        FAIL( "Reading intimidation must not enter the write gate" );
    } );
    const bool npc_target = GENERATE( false, true );
    Character &target = npc_target ? static_cast<Character &>( fixture.other ) : fixture.player;
    target.set_stim( 0 );
    const int baseline = ccb::domains::character::intimidation( target );
    const cata::lua_platform::game_handle handle = fixture.handle( npc_target );
    sol::protected_function query = fixture.services["characters"]["intimidation"];
    const auto read = [&]() {
        const sol::protected_function_result call = query( handle );
        REQUIRE( call.valid() );
        const sol::table result = call.get<sol::table>();
        REQUIRE( result["ok"].get<bool>() );
        return result["value"].get<int>();
    };
    CHECK( read() == baseline );
    target.set_stim( 21 );
    CHECK( read() == baseline + 2 );
    target.set_stim( 20 );
    CHECK( read() == baseline );
    ++fixture.world;
    const sol::protected_function_result stale = query( handle );
    REQUIRE( stale.valid() );
    CHECK_FALSE( stale.get<sol::table>()["ok"].get<bool>() );
}

TEST_CASE( "lua_platform_selling_offers_match_native_items_and_prices",
           "[lua][platform][trade][semantic]" )
{
    effect_fixture fixture;
    fixture.other.set_fac( faction_your_followers );
    item stock( itype_rock, calendar::turn );
    stock.set_owner( fixture.other );
    fixture.other.i_add( stock );
    std::vector<item_pricing> expected = npc_trading::init_selling( fixture.other );
    REQUIRE_FALSE( expected.empty() );
    cata::lua_platform::install_trade_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {} );
    sol::protected_function list = fixture.services["trade"]["selling_offers"];
    sol::protected_function_result call = list( fixture.handle( true ) );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    sol::table offers = result["value"];
    REQUIRE( offers.size() == expected.size() );
    for( std::size_t i = 0; i < expected.size(); ++i ) {
        sol::table offer = offers[i + 1];
        const cata::lua_platform::game_handle handle = offer["item"].get<cata::lua_platform::game_handle>();
        const auto resolved = handle.resolve_item( fixture.runtime, fixture.world );
        REQUIRE( resolved );
        CHECK( resolved.value == expected[i].loc.get_item() );
        CHECK( offer["item_name"].get<std::string>() == resolved.value->tname() );
        CHECK( offer["quantity"].get<int>() ==
               ( resolved.value->count_by_charges() ? resolved.value->charges : 1 ) );
        CHECK( offer["price"].get<double>() == expected[i].price );
        CHECK( offer["count"].get<int>() == expected[i].count );
        CHECK( offer["charges"].get<int>() == expected[i].charges );
    }
}

TEST_CASE( "lua_platform_temporary_follow_clears_native_guard_state",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture fixture;
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    const auto prepare = []( npc & worker ) {
        worker.normalize();
        worker.set_mission( NPC_MISSION_GUARD );
        worker.goal = tripoint_abs_omt( 12, 13, 0 );
        worker.set_guard_pos( tripoint_abs_ms( 14, 15, 0 ) );
        worker.set_committed_goal( "guard_test" );
        worker.identity().cash = 123;
        worker.identity().custom_profession = "Retained profession";
    };
    prepare( native );
    prepare( fixture.other );
    const faction_id original_faction = fixture.other.get_fac_id();
    talk_function::follow_only( native );
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );
    sol::protected_function follow = fixture.services["npcs"]["follow_temporarily"];
    sol::protected_function_result call = follow( fixture.handle( true ) );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    CHECK( fixture.other.get_attitude() == native.get_attitude() );
    CHECK( fixture.other.mission == native.mission );
    CHECK( fixture.other.get_previous_mission() == native.get_previous_mission() );
    CHECK( fixture.other.goal == native.goal );
    CHECK( fixture.other.get_guard_post() == native.get_guard_post() );
    CHECK( fixture.other.get_ai_guard_pos() == native.get_ai_guard_pos() );
    CHECK( fixture.other.get_committed_goal() == native.get_committed_goal() );
    CHECK( fixture.other.get_committed_goal().empty() );
    CHECK( fixture.other.get_fac_id() == original_faction );
    CHECK( fixture.other.identity().cash == 123 );
    CHECK( fixture.other.identity().custom_profession == "Retained profession" );
}

#endif // CATA_ENABLE_LUA_PLATFORM
