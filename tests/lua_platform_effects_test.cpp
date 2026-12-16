#include "lua_platform_effects_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/worldgen/weather.h"

static const itype_id itype_rock( "rock" );

TEST_CASE( "lua_platform_first_topic_matches_native_beta_alpha_fallback",
           "[lua][platform][npc][dialogue][semantic]" )
{
    effect_fixture fixture;
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    native.normalize();
    ccb::domains::character::setID( native, character_id( 3199 ), true );
    native.chatbin.first_topic = "TALK_BEFORE";
    fixture.other.chatbin.first_topic = "TALK_BEFORE";

    dialogue native_context( get_talker_for( native ), nullptr );
    if( g != nullptr ) {
        native_context.bind_world( &g->runtime() );
    }
    CHECK( native_context.has_alpha );
    CHECK_FALSE( native_context.has_beta );
    const std::string diagnostic = capture_debugmsg_during( [&]() {
        dialogue_action::set_first_topic( str_or_var( std::string( "TALK_AFTER" ) ) )( native_context );
    } );
    CHECK( diagnostic.find( "Tried to use an invalid beta talker" ) != std::string::npos );

    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );
    const sol::table npcs = fixture.services["npcs"];
    const sol::protected_function set_first_topic = npcs["set_first_topic"];
    const sol::protected_function_result platform_result = set_first_topic(
                fixture.handle( true ), "TALK_AFTER" );
    REQUIRE( platform_result.valid() );
    const sol::table result = platform_result.get<sol::table>();
    REQUIRE( result["ok"].get<bool>() );
    CHECK( result["value"]["before"].get<std::string>() == "TALK_BEFORE" );
    CHECK( result["value"]["after"].get<std::string>() == "TALK_AFTER" );
    CHECK( native.chatbin.first_topic == fixture.other.chatbin.first_topic );
}

TEST_CASE( "lua_platform_faction_numeric_writes_match_native_fallback",
           "[lua][platform][npc][faction][semantic]" )
{
    effect_fixture fixture;
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    native.normalize();
    ccb::domains::character::setID( native, character_id( 3199 ), true );
    faction *const shared_faction = native.get_faction();
    REQUIRE( shared_faction != nullptr );
    REQUIRE( fixture.other.get_faction() == shared_faction );

    struct faction_restore {
        faction &value;
        int likes;
        int respects;
        int trusts;
        bool lone_wolf;
        ~faction_restore() {
            value.likes_u = likes;
            value.respects_u = respects;
            value.trusts_u = trusts;
            value.lone_wolf_faction = lone_wolf;
        }
    } restore{ *shared_faction, shared_faction->likes_u, shared_faction->respects_u,
               shared_faction->trusts_u, shared_faction->lone_wolf_faction };
    shared_faction->lone_wolf_faction = false;

    dialogue native_context( get_talker_for( native ), nullptr );
    if( g != nullptr ) {
        native_context.bind_world( &g->runtime() );
    }
    CHECK( native_context.has_alpha );
    CHECK_FALSE( native_context.has_beta );
    const auto run_native_rep = [&]( const double delta ) {
        const std::string diagnostic = capture_debugmsg_during( [&]() {
            faction *fac = native_context.actor( true )->get_faction();
            if( fac != nullptr && !fac->lone_wolf_faction ) {
                const int int_delta = static_cast<int>( delta );
                fac->likes_u += int_delta;
                fac->respects_u += int_delta;
                fac->trusts_u += int_delta;
            }
        } );
        CHECK( diagnostic.find( "Tried to use an invalid beta talker" ) != std::string::npos );
    };
    const auto run_native_trust = [&]( const double delta ) {
        const std::string diagnostic = capture_debugmsg_during( [&]() {
            dialogue_action::adjust_faction_trust( dbl_or_var( delta ) )( native_context );
        } );
        CHECK( diagnostic.find( "Tried to use an invalid beta talker" ) != std::string::npos );
    };

    shared_faction->likes_u = 10;
    shared_faction->respects_u = 20;
    shared_faction->trusts_u = 30;
    run_native_rep( -2.9 );
    const int native_likes = shared_faction->likes_u;
    const int native_respects = shared_faction->respects_u;
    const int native_rep_trust = shared_faction->trusts_u;
    CHECK( native_likes == 8 );
    CHECK( native_respects == 18 );
    CHECK( native_rep_trust == 28 );

    shared_faction->likes_u = 10;
    shared_faction->respects_u = 20;
    shared_faction->trusts_u = 30;
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );
    const sol::table npcs = fixture.services["npcs"];
    const sol::protected_function add_rep = npcs["add_faction_rep"];
    const sol::protected_function_result rep_call = add_rep( fixture.handle( true ), -2 );
    REQUIRE( rep_call.valid() );
    REQUIRE( rep_call.get<sol::table>()["ok"].get<bool>() );
    CHECK( shared_faction->likes_u == native_likes );
    CHECK( shared_faction->respects_u == native_respects );
    CHECK( shared_faction->trusts_u == native_rep_trust );

    shared_faction->trusts_u = -10;
    run_native_trust( 5.0 );
    const int native_integral_trust = shared_faction->trusts_u;
    CHECK( native_integral_trust == -5 );
    shared_faction->trusts_u = -10;
    cata::lua_platform::install_creature_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {} );
    const sol::protected_function add_trust =
        fixture.services["characters"]["add_faction_trust"];
    const sol::protected_function_result trust_call = add_trust(
                fixture.handle( true ), 5 );
    REQUIRE( trust_call.valid() );
    REQUIRE( trust_call.get<sol::table>()["ok"].get<bool>() );
    CHECK( shared_faction->trusts_u == native_integral_trust );

    shared_faction->trusts_u = -10;
    run_native_trust( 1.9 );
    const int native_fractional_trust = shared_faction->trusts_u;
    shared_faction->trusts_u = -10;
    const sol::protected_function_result truncated_delta_call = add_trust(
                fixture.handle( true ), 1 );
    REQUIRE( truncated_delta_call.valid() );
    REQUIRE( truncated_delta_call.get<sol::table>()["ok"].get<bool>() );
    CHECK( native_fractional_trust == -8 );
    CHECK( shared_faction->trusts_u == -9 );

    shared_faction->likes_u = 10;
    shared_faction->respects_u = 20;
    shared_faction->trusts_u = 30;
    shared_faction->lone_wolf_faction = true;
    run_native_rep( 4.0 );
    CHECK( shared_faction->likes_u == 10 );
    CHECK( shared_faction->respects_u == 20 );
    CHECK( shared_faction->trusts_u == 30 );
    shared_faction->likes_u = 10;
    shared_faction->respects_u = 20;
    shared_faction->trusts_u = 30;
    const sol::protected_function_result lone_wolf_call = add_rep(
                fixture.handle( true ), 4 );
    REQUIRE( lone_wolf_call.valid() );
    REQUIRE( lone_wolf_call.get<sol::table>()["ok"].get<bool>() );
    CHECK( shared_faction->likes_u == 10 );
    CHECK( shared_faction->respects_u == 20 );
    CHECK( shared_faction->trusts_u == 30 );
}

TEST_CASE( "native_open_dialogue_skips_ui_for_non_avatar_alpha",
           "[lua][platform][npc][dialogue][semantic]" )
{
    npc interlocutor;
    if( g != nullptr ) {
        interlocutor.bind_world( &g->runtime() );
    }
    interlocutor.normalize();
    ccb::domains::character::setID( interlocutor, character_id( 3200 ), true );
    interlocutor.chatbin.first_topic = "TALK_BEFORE";
    dialogue native_context( get_talker_for( interlocutor ), nullptr );
    if( g != nullptr ) {
        native_context.bind_world( &g->runtime() );
    }
    CHECK( native_context.has_alpha );
    CHECK_FALSE( native_context.has_beta );
    CHECK_FALSE( dialogue_action::open_conversation( str_or_var( std::string( "TALK_TEST" ) ) )(
                     native_context ) );
    CHECK( interlocutor.chatbin.first_topic == "TALK_BEFORE" );
}

TEST_CASE( "lua_platform_drop_weapon_matches_native_player_effect",
           "[lua][platform][character][semantic]" )
{
    clear_map();
    clear_avatar();
    Messages::clear_messages();
    struct cleanup_scene {
        ~cleanup_scene() {
            clear_map();
            clear_avatar();
            Messages::clear_messages();
        }
    } cleanup;

    avatar &player = get_avatar();
    ccb::domains::maps::build_map_cache( get_map(), player.pos_bub().z() );
    effect_fixture fixture;
    bool write_called = false;
    cata::lua_platform::install_creature_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, [&]() {
        write_called = true;
    } );
    const sol::protected_function drop = fixture.services["characters"]["drop_weapon"];
    const sol::protected_function avatar_handle_fn = fixture.services["characters"]["avatar"];
    const auto count_rocks_at_player = [&]() {
        int count = 0;
        for( const item &entry : get_map().i_at( player.pos_bub() ) ) {
            if( entry.typeId() == itype_rock ) {
                ++count;
            }
        }
        return count;
    };

    const int empty_count = count_rocks_at_player();
    const std::uint64_t empty_epoch = cata::lua_platform::item_holder_mutation_generation();
    const sol::protected_function_result empty_avatar_handle = avatar_handle_fn();
    REQUIRE( empty_avatar_handle.valid() );
    const sol::protected_function_result empty_avatar = drop(
                empty_avatar_handle.get<cata::lua_platform::game_handle>() );
    REQUIRE( empty_avatar.valid() );
    const sol::table empty_result = empty_avatar.get<sol::table>();
    REQUIRE( empty_result["ok"].get<bool>() );
    const sol::table empty_value = empty_result["value"];
    CHECK_FALSE( empty_value["dropped"].get<bool>() );
    CHECK_FALSE( player.get_wielded_item() );
    CHECK( count_rocks_at_player() == empty_count );
    CHECK( cata::lua_platform::item_holder_mutation_generation() == empty_epoch );

    for( const cata::lua_platform::game_handle &wrong_target : {
             fixture.handle( false ), fixture.handle( true )
         } ) {
        const sol::protected_function_result wrong = drop( wrong_target );
        REQUIRE( wrong.valid() );
        const sol::table wrong_result = wrong.get<sol::table>();
        CHECK_FALSE( wrong_result["ok"].get<bool>() );
        CHECK( wrong_result["error"]["code"].get<std::string>() == "wrong_target" );
    }

    const sol::protected_function_result stale_avatar_handle = avatar_handle_fn();
    REQUIRE( stale_avatar_handle.valid() );
    const cata::lua_platform::game_handle &stale_player_handle =
        stale_avatar_handle.get<cata::lua_platform::game_handle>();
    const int stale_count = count_rocks_at_player();
    const std::uint64_t stale_epoch = cata::lua_platform::item_holder_mutation_generation();
    ++fixture.world;
    const sol::protected_function_result stale_player = drop( stale_player_handle );
    REQUIRE( stale_player.valid() );
    CHECK_FALSE( stale_player.get<sol::table>()["ok"].get<bool>() );
    CHECK_FALSE( player.get_wielded_item() );
    CHECK( count_rocks_at_player() == stale_count );
    CHECK( cata::lua_platform::item_holder_mutation_generation() == stale_epoch );

    item weapon( itype_rock, calendar::turn_zero );
    REQUIRE( player.Character::wield( weapon, std::nullopt, false ) );
    item_location wielded = player.get_wielded_item();
    REQUIRE( wielded );
    const tripoint_abs_ms position = player.pos_abs();
    const cata::lua_platform::game_handle old_item_handle =
        cata::lua_platform::game_handle::from_item(
    *wielded, {
        "character_wielded", wielded->uid().get_value(),
        position.x(), position.y(), position.z(), {}
    },
    fixture.runtime, fixture.world );
    const std::uint64_t item_epoch = cata::lua_platform::item_holder_mutation_generation();
    const int armed_count = count_rocks_at_player();
    const sol::protected_function_result armed_avatar_handle = avatar_handle_fn();
    REQUIRE( armed_avatar_handle.valid() );
    const sol::protected_function_result armed = drop(
                armed_avatar_handle.get<cata::lua_platform::game_handle>() );
    REQUIRE( armed.valid() );
    const sol::table armed_result = armed.get<sol::table>();
    REQUIRE( armed_result["ok"].get<bool>() );
    const sol::table armed_value = armed_result["value"];
    CHECK( armed_value["dropped"].get<bool>() );
    CHECK_FALSE( player.get_wielded_item() );
    CHECK( count_rocks_at_player() == armed_count + 1 );
    CHECK( old_item_handle.validation_error( fixture.runtime, fixture.world ) );
    CHECK( cata::lua_platform::item_holder_mutation_generation() > item_epoch );
    CHECK( write_called );
}

TEST_CASE( "lua_platform_add_wet_matches_native_dialogue_actor_selection",
           "[lua][platform][wetness][semantic]" )
{
    struct restore_rng {
        cata_default_random_engine saved = rng_get_engine(); // NOLINT(cata-determinism)
        ~restore_rng() {
            rng_get_engine() = saved;
        }
    } rng_scope;
    struct restore_turn {
        time_point saved = calendar::turn;
        ~restore_turn() {
            calendar::turn = saved;
        }
    } turn_scope;
    const int mode = GENERATE( 0, 1, 2 );
    effect_fixture legacy( 8100 );
    effect_fixture modern( 8200 );
    const bool npc_selector = mode != 0;
    const bool alpha_npc_fallback = mode == 2;
    Character &legacy_target = mode == 0 ?
                               static_cast<Character &>( legacy.player ) :
                               static_cast<Character &>( legacy.other );
    Character &modern_target = mode == 0 ?
                               static_cast<Character &>( modern.player ) :
                               static_cast<Character &>( modern.other );
    ccb::domains::character::clear_worn( legacy_target );
    legacy_target.set_wielded_item( item() );
    ccb::domains::character::clear_worn( modern_target );
    modern_target.set_wielded_item( item() );

    Character &legacy_alpha = alpha_npc_fallback ?
                              static_cast<Character &>( legacy.other ) :
                              static_cast<Character &>( legacy.player );
    std::unique_ptr<talker> legacy_beta;
    if( !alpha_npc_fallback ) {
        legacy_beta = get_talker_for( legacy.other );
    }
    dialogue native_dialogue( get_talker_for( legacy_alpha ), std::move( legacy_beta ) );
    if( g != nullptr ) {
        native_dialogue.bind_world( &g->runtime() );
    }

    cata::lua_platform::install_creature_api(
    modern.services, [&]() {
        return modern.runtime;
    }, [&]() {
        return modern.world;
    }, []() {}, []() {} );

    calendar::turn = calendar::turn_zero + 12_hours;
    rng_set_engine_seed( 58163 );
    const std::string native_diagnostic = capture_debugmsg_during( [&]() {
        Character *ch = native_dialogue.actor( npc_selector )->get_character();
        REQUIRE( ch != nullptr );
        wet_character( *ch, 100 );
    } );
    if( alpha_npc_fallback ) {
        CHECK( native_diagnostic.find( "Tried to use an invalid beta talker" ) != std::string::npos );
    } else {
        CHECK( native_diagnostic.empty() );
    }
    calendar::turn = calendar::turn_zero + 12_hours;
    rng_set_engine_seed( 58163 );
    sol::protected_function add_wet = modern.services["characters"]["add_wet"];
    sol::protected_function_result call = add_wet( modern.handle( mode != 0 ), 100 );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    CHECK( result["value"].get<bool>() );

    for( const bodypart_id &part : legacy_target.get_all_body_parts() ) {
        CHECK( legacy_target.get_part_wetness( part ) ==
               modern_target.get_part_wetness( part ) );
    }
    CHECK( legacy_target.get_part_wetness( body_part_torso ) > 0 );
}

#endif // CATA_ENABLE_LUA_PLATFORM
