#include "lua_platform_effects_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const efftype_id effect_asked_for_item( "asked_for_item" );
static const efftype_id effect_asked_personal_info( "asked_personal_info" );
static const efftype_id effect_asked_to_follow( "asked_to_follow" );
static const efftype_id effect_asked_to_lead( "asked_to_lead" );
static const efftype_id effect_asked_to_train( "asked_to_train" );
static const efftype_id effect_blind( "blind" );
static const faction_id faction_no_faction( "no_faction" );
static const faction_id faction_your_followers( "your_followers" );
static const itype_id itype_katana( "katana" );
static const mtype_id mon_test_zombie( "mon_test_zombie" );

TEST_CASE( "lua_platform_spawn_upgrade_option_preserves_default_and_explicit_disable",
           "[lua][platform][spawn][semantic]" )
{
    restore_on_out_of_scope restore_random_engine( rng_get_engine() );
    const int mode = GENERATE( 0, 1, 2 ); // omitted, explicit true, explicit false
    clear_map();
    override_option evolution( "EVOLUTION_INVERSE_MULTIPLIER", "4.0" );
    effect_fixture fixture;
    cata::lua_platform::install_game_world_service_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {}, []() {
        return true;
    } );
    const cata::lua_platform::script_tripoint_coord position =
        cata::lua_platform::script_tripoint_coord::from_native(
            coords::origin::abs, coords::scale::map_square,
            get_map().get_abs( tripoint_bub_ms( 61, 60, 0 ) ).raw() );
    sol::protected_function spawn = fixture.services["spawns"]["monster"];
    const cata::lua_platform::script_game_id type( "monster", "mon_test_zombie" );
    rng_set_engine_seed( 58163 );
    monster *native = g->place_critter_at( mon_test_zombie, tripoint_bub_ms( 61, 60, 0 ) );
    REQUIRE( native != nullptr );
    native->try_upgrade( true );
    const mtype_id expected_type = native->type->id;
    const int expected_upgrade_time = native->get_upgrade_time();
    g->clear_zombies();
    rng_set_engine_seed( 58163 );
    sol::protected_function_result call = mode == 0 ? spawn( type, position, 0 ) :
                                          spawn( type, position, 0, mode == 1 );
    REQUIRE( call.valid() );
    sol::table result = call;
    INFO( ( result["ok"].get<bool>() ? "" :
            result["error"].get<sol::table>()["code"].get<std::string>() ) );
    REQUIRE( result["ok"].get<bool>() );
    sol::table value = result["value"];
    const cata::lua_platform::game_handle handle =
        value["handle"].get<cata::lua_platform::game_handle>();
    std::optional<cata::lua_platform::game_handle_error> error;
    monster *actual = cata::lua_platform::resolve_exact_monster(
                          handle, fixture.runtime, fixture.world, error );
    REQUIRE( actual != nullptr );
    if( mode == 2 ) {
        REQUIRE( actual->can_upgrade() );
        CHECK( actual->type->id == mon_test_zombie );
        CHECK( actual->get_upgrade_time() == -1 );
    } else {
        CHECK( actual->type->id == expected_type );
        CHECK( actual->get_upgrade_time() == expected_upgrade_time );
    }
    g->clear_zombies();
}

TEST_CASE( "lua_platform_refusal_cooldowns_match_native_repeated_requests",
           "[lua][platform][npc][semantic]" )
{
    const int index = GENERATE( 0, 1, 2, 3, 4 );
    const std::vector<std::string> requests = { "follow", "lead", "equipment", "training", "personal_info" };
    const std::vector<efftype_id> effects = {
        effect_asked_to_follow, effect_asked_to_lead,
        effect_asked_for_item, effect_asked_to_train,
        effect_asked_personal_info
    };
    const std::vector<void ( * )( npc & )> native_calls = {
        talk_function::deny_follow, talk_function::deny_lead, talk_function::deny_equipment,
        talk_function::deny_train, talk_function::deny_personal_info
    };
    effect_fixture fixture;
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    native.normalize();
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );
    sol::protected_function record = fixture.services["npcs"]["record_refusal"];
    for( int repetition = 0; repetition < 2; ++repetition ) {
        native_calls[index]( native );
        sol::protected_function_result call = record( fixture.handle( true ), requests[index] );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        sol::table value = result["value"];
        CHECK( value["already_active"].get<bool>() == ( repetition != 0 ) );
        CHECK( fixture.other.has_effect( effects[index] ) );
        CHECK( fixture.other.get_effect_dur( effects[index] ) == native.get_effect_dur( effects[index] ) );
        CHECK( fixture.other.get_effect( effects[index] ).is_permanent() ==
               native.get_effect( effects[index] ).is_permanent() );
    }
}

TEST_CASE( "lua_platform_radio_registration_retains_other_representatives",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture fixture;
    fixture.other.faction_representative = false;
    const character_id existing( 9991 );
    fixture.player.identity().faction_representatives.insert( existing );
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );
    sol::protected_function register_rep = fixture.services["npcs"]["set_radio_representative"];
    for( int repetition = 0; repetition < 2; ++repetition ) {
        const cata::lua_platform::game_handle representative_handle = fixture.handle( true );
        const cata::lua_platform::game_handle owner_handle = fixture.handle( false );
        sol::protected_function_result call = register_rep(
                representative_handle, owner_handle, true );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        sol::table value = result["value"];
        CHECK( value["changed"].get<bool>() == ( repetition == 0 ) );
        CHECK( fixture.other.faction_representative );
        CHECK( fixture.player.identity().faction_representatives.count( existing ) == 1 );
        CHECK( fixture.player.identity().faction_representatives.count( fixture.other.getID() ) == 1 );
        CHECK( fixture.player.identity().faction_representatives.size() == 2 );
    }
}

TEST_CASE( "lua_platform_visible_allies_matches_scene_visibility_and_order",
           "[lua][platform][npc][semantic]" )
{
    clear_map();
    clear_avatar();
    const time_point previous_turn = calendar::turn;
    struct cleanup_scene {
        time_point turn;
        ~cleanup_scene() {
            get_avatar().remove_effect( effect_blind );
            clear_npcs();
            calendar::turn = turn;
            ccb::domains::character::recalc_sight_limits( get_avatar() );
        }
    } cleanup{ previous_turn };
    calendar::turn = calendar::turn_zero + 12_hours;
    avatar &player = get_avatar();
    ccb::domains::character::recalc_sight_limits( player );
    npc &first = spawn_npc( player.pos_bub().xy() + point( 2, 0 ), "test_talker" );
    npc &second = spawn_npc( player.pos_bub().xy() + point( 0, 2 ), "test_talker" );
    npc &stranger = spawn_npc( player.pos_bub().xy() + point( -2, 0 ), "test_talker" );
    first.set_fac( faction_your_followers );
    second.set_fac( faction_your_followers );
    stranger.set_fac( faction_no_faction );
    REQUIRE_FALSE( stranger.is_player_ally() );
    ccb::domains::maps::build_map_cache( get_map(),  player.pos_bub().z() );
    REQUIRE( get_player_view().sees( get_map(), first ) );
    REQUIRE( get_player_view().sees( get_map(), second ) );
    std::vector<int> expected;
    for( npc &candidate : g->all_npcs() ) {
        if( candidate.is_player_ally() && get_player_view().sees( get_map(), candidate ) ) {
            expected.push_back( candidate.getID().get_value() );
        }
    }
    REQUIRE( expected.size() == 2 );
    effect_fixture fixture;
    bool readable = true;
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, [&]() {
        if( !readable ) {
            throw std::runtime_error( "read denied" );
        }
    }, []() {}, []() {} );
    sol::protected_function query = fixture.services["npcs"]["visible_allies"];
    sol::protected_function_result call = query();
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    sol::table items = result["value"];
    REQUIRE( items.size() == expected.size() );
    for( std::size_t i = 0; i < expected.size(); ++i ) {
        sol::table entry = items[i + 1];
        CHECK( entry["id"].get<int>() == expected[i] );
        const cata::lua_platform::game_handle handle =
            entry["handle"].get<cata::lua_platform::game_handle>();
        CHECK_FALSE( handle.validation_error( fixture.runtime, fixture.world ).has_value() );
    }
    player.add_effect( effect_blind, 1_hours );
    // Direct fixture mutations must refresh the cache normally updated by a turn.
    ccb::domains::character::recalc_sight_limits( player );
    REQUIRE_FALSE( get_player_view().sees( get_map(), first ) );
    REQUIRE_FALSE( get_player_view().sees( get_map(), second ) );
    sol::protected_function_result blind_call = query();
    REQUIRE( blind_call.valid() );
    sol::table blind_result = blind_call;
    REQUIRE( blind_result["ok"].get<bool>() );
    CHECK( blind_result["value"].get<sol::table>().size() == 0 );
    CHECK( items.size() == expected.size() ); // Detached snapshot remains unchanged.
    readable = false;
    CHECK_FALSE( query().valid() );
}

TEST_CASE( "lua_platform_rule_menus_reject_wrong_or_stale_targets_before_ui",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture fixture;
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );
    sol::protected_function rules = fixture.services["npcs"]["open_rules"];
    sol::protected_function pickup = fixture.services["npcs"]["orders"]["open_pickup_rules"];
    for( const sol::protected_function &menu : {
             rules, pickup
         } ) {
        sol::protected_function_result call = menu( fixture.handle( false ) );
        REQUIRE( call.valid() );
        sol::table result = call;
        CHECK_FALSE( result["ok"].get<bool>() );
        CHECK( result["error"]["code"].get<std::string>() == "wrong_subtype" );
    }
    const cata::lua_platform::game_handle stale = fixture.handle( true );
    ++fixture.world;
    for( const sol::protected_function &menu : {
             rules, pickup
         } ) {
        sol::protected_function_result call = menu( stale );
        REQUIRE( call.valid() );
        sol::table result = call;
        CHECK_FALSE( result["ok"].get<bool>() );
    }
}

TEST_CASE( "lua_platform_player_services_reject_a_different_avatar",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture fixture;
    REQUIRE( &fixture.player != &get_avatar() );
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );
    sol::protected_function repair = fixture.services["npcs"]["medical"]["repair_bionic_limbs"];
    const int moves_before = get_avatar().get_moves();
    const int debt_before = fixture.other.op_of_u.owed;
    const cata::lua_platform::game_handle healer_handle = fixture.handle( true );
    const cata::lua_platform::game_handle patient_handle = fixture.handle( false );
    sol::protected_function_result call = repair( healer_handle, patient_handle );
    REQUIRE( call.valid() );
    sol::table result = call;
    CHECK_FALSE( result["ok"].get<bool>() );
    CHECK( result["error"]["code"].get<std::string>() == "invalid_patient" );
    CHECK( get_avatar().get_moves() == moves_before );
    CHECK( fixture.other.op_of_u.owed == debt_before );
    const auto rejected = []( sol::protected_function_result call ) {
        REQUIRE( call.valid() );
        sol::table result = call;
        CHECK_FALSE( result["ok"].get<bool>() );
        CHECK( result["error"]["code"].get<std::string>() == "invalid_patient" );
    };
    sol::protected_function training = fixture.services["npcs"]["training"]["start_selected"];
    for( const std::string mode : {
             "player", "npc", "seminar"
         } ) {
        const cata::lua_platform::game_handle trainer_handle = fixture.handle( true );
        const cata::lua_platform::game_handle student_handle = fixture.handle( false );
        rejected( training( trainer_handle, student_handle, mode ) );
    }
    sol::protected_function aid = fixture.services["npcs"]["medical"]["provide_aid"];
    for( const std::string level : {
             "basic", "advanced"
         } ) {
        for( const bool allies : {
                 false, true
             } ) {
            const cata::lua_platform::game_handle provider_handle = fixture.handle( true );
            const cata::lua_platform::game_handle recipient_handle = fixture.handle( false );
            rejected( aid( provider_handle, recipient_handle, level, allies ) );
        }
    }
    sol::protected_function style = fixture.services["npcs"]["grooming"]["open_style"];
    for( const std::string area : {
             "hair", "beard"
         } ) {
        const cata::lua_platform::game_handle stylist_handle = fixture.handle( true );
        const cata::lua_platform::game_handle recipient_handle = fixture.handle( false );
        rejected( style( stylist_handle, recipient_handle, area ) );
    }
    sol::protected_function groom = fixture.services["npcs"]["grooming"]["provide"];
    for( const std::string kind : {
             "haircut", "shave"
         } ) {
        const cata::lua_platform::game_handle groomer_handle = fixture.handle( true );
        const cata::lua_platform::game_handle recipient_handle = fixture.handle( false );
        rejected( groom( groomer_handle, recipient_handle, kind ) );
    }
    CHECK( get_avatar().get_moves() == moves_before );
    CHECK( fixture.other.op_of_u.owed == debt_before );
}

TEST_CASE( "lua_platform_bionic_service_preserves_native_patient_domain",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture fixture;
    fixture.other.set_fac( faction_no_faction );
    REQUIRE_FALSE( fixture.other.is_player_ally() );
    REQUIRE( fixture.other.num_bionics() == 0 );
    REQUIRE( fixture.player.num_bionics() == 0 );
    bool writable = true;
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, [&]() {
        if( !writable ) {
            throw std::runtime_error( "write denied" );
        }
    }, []() {} );
    sol::protected_function service = fixture.services["npcs"]["medical"]["open_bionic_service"];
    // No installed bionics: native removal shows a notice and returns without
    // a selection menu. Popup is noninteractive in test_mode.
    for( const bool npc_patient : {
             false, true
         } ) {
        const int moves = fixture.target( npc_patient ).get_moves();
        const cata::lua_platform::game_handle provider_handle = fixture.handle( true );
        const cata::lua_platform::game_handle patient_handle = fixture.handle( npc_patient );
        sol::protected_function_result call = service(
                provider_handle, "remove", patient_handle );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        CHECK_FALSE( result["value"]["changed"].get<bool>() );
        CHECK( fixture.target( npc_patient ).num_bionics() == 0 );
        CHECK( fixture.target( npc_patient ).get_moves() == moves );
    }
    const cata::lua_platform::game_handle stale = fixture.handle( true );
    ++fixture.world;
    sol::protected_function_result stale_call = service( stale, "remove", fixture.handle( false ) );
    REQUIRE( stale_call.valid() );
    sol::table stale_result = stale_call;
    CHECK_FALSE( stale_result["ok"].get<bool>() );
    writable = false;
    const cata::lua_platform::game_handle provider_handle = fixture.handle( true );
    const cata::lua_platform::game_handle patient_handle = fixture.handle( true );
    CHECK_FALSE( service( provider_handle, "remove", patient_handle ).valid() );
}

TEST_CASE( "lua_platform_copy_rules_does_not_re_equip_or_spend_moves",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture target;
    effect_fixture source( 3200 );
    target.other.remove_weapon();
    target.other.inventory_state().inv->add_item( item( itype_katana, calendar::turn ), false, false, false );
    REQUIRE_FALSE( target.other.get_wielded_item() );
    // The old wrapper called wield_better_weapon after copying, even on self-copy.
    REQUIRE( target.other.evaluate_best_weapon() != &null_item_reference() );
    source.other.rules.set_flag( ally_rule::allow_sleep );
    target.other.rules.clear_flag( ally_rule::allow_sleep );
    cata::lua_platform::install_npc_api(
    target.services, [&]() {
        return target.runtime;
    }, [&]() {
        return target.world;
    }, []() {}, []() {}, []() {} );
    const cata::lua_platform::game_handle source_handle =
        cata::lua_platform::game_handle::from_creature(
            source.other,
    { "npc", source.other.getID().get_value(), 0, 0, 0, {} },
    target.runtime, target.world );
    sol::protected_function copy = target.services["npcs"]["copy_ai_rules"];
    const int moves_before = target.other.get_moves();
    for( const cata::lua_platform::game_handle &from : {
             source_handle, target.handle( true )
         } ) {
        sol::protected_function_result call = copy( target.handle( true ), from );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        CHECK( target.other.rules.has_flag( ally_rule::allow_sleep ) );
        CHECK_FALSE( target.other.get_wielded_item() );
        CHECK( target.other.get_moves() == moves_before );
    }
}

TEST_CASE( "lua_platform_ally_rule_toggle_uses_effective_override_state",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture fixture;
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );
    sol::protected_function toggle = fixture.services["npcs"]["set_ally_rule"];
    const ally_rule rule = ally_rule::allow_sleep;

    for( const auto &[base_before, override_value] : {
             std::pair{ true, false }, std::pair{ false, true }
         } ) {
        fixture.other.rules = npc_follower_rules();
        if( base_before ) {
            fixture.other.rules.set_flag( rule );
        } else {
            fixture.other.rules.clear_flag( rule );
        }
        fixture.other.rules.enable_override( rule );
        if( override_value ) {
            fixture.other.rules.set_override( rule );
        } else {
            fixture.other.rules.clear_override( rule );
        }
        const bool effective_before = fixture.other.rules.has_flag( rule );
        const bool expected_base_after = !effective_before;

        sol::protected_function_result call = toggle(
                fixture.handle( true ), "allow_sleep", sol::lua_nil );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        sol::table value = result["value"];

        const bool base_after = fixture.other.rules.has_flag( rule, false );
        CHECK( base_after == expected_base_after );
        CHECK( fixture.other.rules.has_flag( rule ) == effective_before );
        CHECK( value["before"].get<bool>() == base_before );
        CHECK( value["after"].get<bool>() == base_after );
        CHECK( value["changed"].get<bool>() == ( base_before != base_after ) );
    }
}


#endif // CATA_ENABLE_LUA_PLATFORM
