#include "lua_platform_effects_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const activity_id ACT_WAIT( "ACT_WAIT" );
static const itype_id itype_rock( "rock" );

TEST_CASE( "lua_platform_revert_idle_npc_restores_native_state",
           "[lua][platform][activities][semantic]" )
{
    effect_fixture fixture;
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    const auto prepare = []( npc & worker ) {
        worker.normalize();
        worker.set_mission( NPC_MISSION_GUARD );
        worker.set_attitude( NPCATT_FOLLOW );
        worker.mind().backlog.emplace_back( ACT_WAIT, 100 );
    };
    prepare( native );
    prepare( fixture.other );
    REQUIRE_FALSE( fixture.other.mind().activity );
    REQUIRE_FALSE( fixture.other.has_player_activity() );
    REQUIRE_FALSE( fixture.other.mind().backlog.empty() );
    const npc_mission expected_mission = native.get_previous_mission();
    const npc_attitude expected_attitude = native.get_previous_attitude();
    native.revert_after_activity();
    cata::lua_platform::install_activity_api(
    fixture.services, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {
        return true;
    } );
    sol::protected_function restore = fixture.services["activities"]["revert_npc_job"];
    sol::protected_function_result call = restore( fixture.handle( true ) );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    sol::table value = result["value"];
    CHECK( value["restored"].get<bool>() );
    CHECK_FALSE( value["changed"].get<bool>() );
    CHECK( fixture.other.mission == native.mission );
    CHECK( fixture.other.mission == expected_mission );
    CHECK( fixture.other.get_attitude() == native.get_attitude() );
    CHECK( fixture.other.get_attitude() == expected_attitude );
    CHECK( fixture.other.mind().backlog.empty() );
    CHECK_FALSE( fixture.other.mind().activity );
    CHECK( fixture.other.current_activity_id == native.current_activity_id );
    CHECK_FALSE( fixture.other.has_destination() );
}


TEST_CASE( "lua_platform_npc_jobs_match_native_assignment",
           "[lua][platform][activities][semantic]" )
{
    const std::vector<std::pair<std::string, void ( * )( npc & )>> jobs = {
        { "butcher", &talk_function::do_butcher },
        { "chop_planks", &talk_function::do_chop_plank },
        { "chop_trees", &talk_function::do_chop_trees },
        { "construction", &talk_function::do_construction },
        { "farming", &talk_function::do_farming },
        { "fishing", &talk_function::do_fishing },
        { "mining", &talk_function::do_mining },
        { "mopping", &talk_function::do_mopping },
        { "read_repeatedly", &talk_function::do_read_repeatedly },
        { "study", &talk_function::do_study },
        { "sort_loot", &talk_function::sort_loot },
        { "disassembly", &talk_function::do_disassembly },
        { "vehicle_deconstruct", &talk_function::do_vehicle_deconstruct },
        { "vehicle_repair", &talk_function::do_vehicle_repair }
    };
    for( const auto &job : jobs ) {
        CAPTURE( job.first );
        effect_fixture fixture;
        active_activity_npc owned_target( 941733 );
        npc &target = *owned_target.target;
        npc native;
        if( g != nullptr ) {
            native.bind_world( &g->runtime() );
        }
        native.normalize();
        job.second( native );
        cata::lua_platform::install_activity_api(
        fixture.services, [&]() {
            return fixture.runtime;
        },
        [&]() {
            return fixture.world;
        }, []() {}, []() {}, []() {
            return true;
        } );
        sol::protected_function assign = fixture.services["activities"]["assign_npc_job"];
        sol::protected_function_result call = assign( cata::lua_platform::game_handle::from_creature(
                target, { "npc", target.getID().get_value(), 0, 0, 0, {} },
                fixture.runtime, fixture.world ), job.first );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        CHECK( target.mind().activity.id() == native.mind().activity.id() );
        CHECK( target.mind().activity.moves_total == native.mind().activity.moves_total );
        CHECK( target.mind().activity.moves_left == native.mind().activity.moves_left );
        REQUIRE( target.mind().activity.actor );
        REQUIRE( native.mind().activity.actor );
        CHECK( target.mind().activity.actor->get_type() == native.mind().activity.actor->get_type() );
        CHECK( target.mission == native.mission );
        CHECK( target.get_attitude() == native.get_attitude() );
        CHECK( target.current_activity_id == native.current_activity_id );
    }
}


TEST_CASE( "lua_platform_find_mount_no_match_restores_active_npc",
           "[lua][platform][activities][semantic]" )
{
    REQUIRE( g != nullptr );
    g->clear_zombies();
    for( const bool active : {
             false, true
         } ) {
        effect_fixture fixture;
        active_activity_npc owned_target( 941731 );
        npc &target = *owned_target.target;
        npc native;
        if( g != nullptr ) {
            native.bind_world( &g->runtime() );
        }
        const auto prepare = [active]( npc & worker ) {
            worker.normalize();
            worker.set_mission( NPC_MISSION_GUARD );
            worker.set_attitude( NPCATT_FOLLOW );
            if( active ) {
                worker.assign_activity( wait_activity_actor( 100_turns ) );
                worker.set_mission( NPC_MISSION_ACTIVITY );
                worker.set_attitude( NPCATT_ACTIVITY );
            }
        };
        prepare( native );
        prepare( target );
        REQUIRE( target.has_player_activity() == active );
        talk_function::find_mount( native );
        cata::lua_platform::install_activity_api(
        fixture.services, [&]() {
            return fixture.runtime;
        },
        [&]() {
            return fixture.world;
        }, []() {}, []() {}, []() {
            return true;
        } );
        sol::protected_function assign = fixture.services["activities"]["assign_npc_job"];
        sol::protected_function_result call = assign( cata::lua_platform::game_handle::from_creature(
                target, { "npc", target.getID().get_value(), 0, 0, 0, {} },
                fixture.runtime, fixture.world ), "find_mount" );
        REQUIRE( call.valid() );
        sol::table result = call;
        CHECK_FALSE( result["ok"].get<bool>() );
        sol::table error = result["error"];
        CHECK( error["code"].get<std::string>() == "no_match" );
        CHECK( target.mind().activity.id() == native.mind().activity.id() );
        CHECK( target.mission == native.mission );
        CHECK( target.get_attitude() == native.get_attitude() );
        CHECK( target.current_activity_id == native.current_activity_id );
    }
}


TEST_CASE( "lua_platform_seminar_checks_avatar_before_opening_selection",
           "[lua][platform][training]" )
{
    effect_fixture fixture;
    sol::table npcs = fixture.lua.create_table();
    cata::lua_platform::install_npc_domain_services(
    npcs, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {} );
    sol::protected_function start = npcs["training"]["start_selected"];
    for( const std::string &mode : {
             std::string( "player" ), std::string( "seminar" ), std::string( "npc" )
         } ) {
        const cata::lua_platform::game_handle trainer_handle = fixture.handle( true );
        const cata::lua_platform::game_handle student_handle = fixture.handle( true );
        sol::protected_function_result call = start(
                trainer_handle, student_handle, mode );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE_FALSE( result["ok"].get<bool>() );
        sol::table error = result["error"];
        CHECK( error["code"].get<std::string>() != "unsupported_target" );
        CHECK_FALSE( fixture.other.mind().activity );
    }
    const cata::lua_platform::game_handle trainer_handle = fixture.handle( true );
    const cata::lua_platform::game_handle student_handle = fixture.handle( false );
    sol::protected_function_result call = start(
            trainer_handle, student_handle, "unknown" );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE_FALSE( result["ok"].get<bool>() );
    sol::table error = result["error"];
    CHECK( error["code"].get<std::string>() == "unsupported_target" );
}


TEST_CASE( "lua_platform_trade_delegate_option_keeps_buyer_validation",
           "[lua][platform][trade]" )
{
    effect_fixture fixture;
    cata::lua_platform::install_trade_api(
    fixture.services, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {} );
    sol::protected_function open = fixture.services["trade"]["open"];
    for( const int mode : {
             0, 1, 2
         } ) {
        const cata::lua_platform::game_handle seller_handle = fixture.handle( true );
        const cata::lua_platform::game_handle buyer_handle = fixture.handle( true );
        sol::protected_function_result call = mode == 0 ?
                                              open( seller_handle, buyer_handle, 0, "Trade" ) :
                                              open( seller_handle, buyer_handle, 0, "Trade", mode == 2 );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE_FALSE( result["ok"].get<bool>() );
        REQUIRE( result["error"].get<sol::table>().valid() );
    }
}


TEST_CASE( "lua_platform_wake_and_rule_reset_match_native_orders",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture fixture;
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    const auto prepare = []( npc & worker ) {
        worker.normalize();
        worker.rules.enable_override( ally_rule::allow_sleep );
        worker.rules.set_override( ally_rule::allow_sleep );
        for( const std::string id : {
                 "allow_sleep", "lying_down", "npc_suspend", "sleep"
             } ) {
            worker.add_effect( efftype_id( id ), 10_minutes );
        }
    };
    prepare( native );
    prepare( fixture.other );
    sol::table npcs = fixture.lua.create_table();
    cata::lua_platform::install_npc_domain_services(
    npcs, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {} );
    sol::protected_function run = npcs["orders"]["run"];
    for( const std::string order : {
             "wake", "clear_temporary_rules"
         } ) {
        if( order == "wake" ) {
            talk_function::wake_up( native );
        } else {
            talk_function::clear_overrides( native );
        }
        sol::protected_function_result call = run( fixture.handle( true ), order );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        for( const std::string id : {
                 "allow_sleep", "lying_down", "npc_suspend", "sleep"
             } ) {
            CHECK( fixture.other.has_effect( efftype_id( id ) ) == native.has_effect( efftype_id( id ) ) );
            CHECK_FALSE( fixture.other.has_effect( efftype_id( id ) ) );
        }
        CHECK( fixture.other.rules.has_override_enable( ally_rule::allow_sleep ) ==
               native.rules.has_override_enable( ally_rule::allow_sleep ) );
        CHECK( fixture.other.rules.has_override( ally_rule::allow_sleep ) ==
               native.rules.has_override( ally_rule::allow_sleep ) );
    }
}


TEST_CASE( "lua_platform_npc_drop_weapon_matches_native_talk_effect",
           "[lua][platform][npc][item][semantic]" )
{
    clear_map();
    ccb::domains::maps::build_map_cache( get_map(),  0 );
    struct cleanup_scene {
        ~cleanup_scene() {
            clear_map();
        }
    } cleanup;

    effect_fixture fixture;
    const tripoint_bub_ms npc_position( 60, 60, 0 );
    fixture.other.spawn_at_precise( get_map().get_abs( npc_position ) );
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    native.normalize();
    ccb::domains::character::setID( native,  character_id( 9100 ), true );
    native.spawn_at_precise( get_map().get_abs( tripoint_bub_ms( 62, 60, 0 ) ) );

    const auto count_rocks_at = []( const tripoint_bub_ms & position ) {
        int count = 0;
        for( const item &entry : get_map().i_at( position ) ) {
            if( entry.typeId() == itype_rock ) {
                ++count;
            }
        }
        return count;
    };
    const auto count_items_at = []( const tripoint_bub_ms & position ) {
        return get_map().i_at( position ).size();
    };

    const JsonValue native_effect_json = json_loader::from_string(
            R"({"effect":"drop_weapon"})" );
    talk_effect_t native_effect(
        native_effect_json.get_object(), "effect", "npc_drop_weapon_test" );
    dialogue native_dialogue(
        get_talker_for( fixture.player ), get_talker_for( native ) );
    if( g != nullptr ) {
        native_dialogue.bind_world( &g->runtime() );
    }
    const std::size_t native_empty_before = count_items_at( native.pos_bub() );
    const int native_before = count_rocks_at( native.pos_bub() );
    native_effect.apply( native_dialogue );
    CHECK_FALSE( native.get_wielded_item() );
    CHECK( count_rocks_at( native.pos_bub() ) == native_before );
    const std::size_t native_empty_delta =
        count_items_at( native.pos_bub() ) - native_empty_before;

    item native_weapon( itype_rock, calendar::turn_zero );
    REQUIRE( native.Character::wield( native_weapon, std::nullopt, false ) );
    native_effect.apply( native_dialogue );
    CHECK_FALSE( native.get_wielded_item() );
    CHECK( count_rocks_at( native.pos_bub() ) == native_before + 1 );

    sol::table npcs = fixture.lua.create_table();
    cata::lua_platform::install_npc_domain_services(
    npcs, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {} );
    sol::protected_function drop = npcs["drop_weapon"];
    sol::protected_function orders = npcs["orders"]["run"];

    const std::uint64_t empty_epoch =
        cata::lua_platform::item_holder_mutation_generation();
    const std::size_t platform_empty_before =
        count_items_at( fixture.other.pos_bub() );
    const int empty_rocks_before = count_rocks_at( fixture.other.pos_bub() );
    const sol::protected_function_result empty = drop( fixture.handle( true ) );
    REQUIRE( empty.valid() );
    const sol::table empty_result = empty.get<sol::table>();
    REQUIRE( empty_result["ok"].get<bool>() );
    CHECK_FALSE( empty_result["value"]["dropped"].get<bool>() );
    CHECK( count_items_at( fixture.other.pos_bub() ) - platform_empty_before ==
           native_empty_delta );
    CHECK( count_rocks_at( fixture.other.pos_bub() ) == empty_rocks_before );
    CHECK( cata::lua_platform::item_holder_mutation_generation() > empty_epoch );
    const std::size_t guarded_order_before =
        count_items_at( fixture.other.pos_bub() );
    const sol::protected_function_result guarded_order = orders(
                fixture.handle( true ), "drop_weapon" );
    REQUIRE( guarded_order.valid() );
    CHECK_FALSE( guarded_order.get<sol::table>()["ok"].get<bool>() );
    CHECK( guarded_order.get<sol::table>()["error"]["code"].get<std::string>() ==
           "unarmed" );
    CHECK( count_items_at( fixture.other.pos_bub() ) == guarded_order_before );

    item platform_weapon( itype_rock, calendar::turn_zero );
    REQUIRE( fixture.other.Character::wield(
                 platform_weapon, std::nullopt, false ) );
    item_location wielded = fixture.other.get_wielded_item();
    REQUIRE( wielded );
    const tripoint_abs_ms position = fixture.other.pos_abs();
    const cata::lua_platform::game_handle old_item_handle =
        cata::lua_platform::game_handle::from_item(
    *wielded, {
        "character_wielded", wielded->uid().get_value(),
        position.x(), position.y(), position.z(), {}
    },
    fixture.runtime, fixture.world );
    fixture.other.hallucination = true;
    const int hallucination_before = count_rocks_at( fixture.other.pos_bub() );
    const std::size_t hallucination_items_before =
        count_items_at( fixture.other.pos_bub() );
    const std::uint64_t hallucination_epoch =
        cata::lua_platform::item_holder_mutation_generation();
    const sol::protected_function_result ignored = drop( fixture.handle( true ) );
    REQUIRE( ignored.valid() );
    const sol::table ignored_result = ignored.get<sol::table>();
    REQUIRE( ignored_result["ok"].get<bool>() );
    CHECK_FALSE( ignored_result["value"]["dropped"].get<bool>() );
    CHECK( fixture.other.get_wielded_item() );
    CHECK( count_rocks_at( fixture.other.pos_bub() ) == hallucination_before );
    CHECK( count_items_at( fixture.other.pos_bub() ) == hallucination_items_before );
    CHECK_FALSE( old_item_handle.validation_error( fixture.runtime, fixture.world ) );
    CHECK( cata::lua_platform::item_holder_mutation_generation() == hallucination_epoch );

    fixture.other.hallucination = false;
    const int platform_before = count_rocks_at( fixture.other.pos_bub() );
    const std::uint64_t platform_epoch =
        cata::lua_platform::item_holder_mutation_generation();
    const sol::protected_function_result dropped = drop( fixture.handle( true ) );
    REQUIRE( dropped.valid() );
    const sol::table dropped_result = dropped.get<sol::table>();
    REQUIRE( dropped_result["ok"].get<bool>() );
    CHECK( dropped_result["value"]["dropped"].get<bool>() );
    CHECK_FALSE( fixture.other.get_wielded_item() );
    CHECK( count_rocks_at( fixture.other.pos_bub() ) == platform_before + 1 );
    CHECK( old_item_handle.validation_error( fixture.runtime, fixture.world ) );
    CHECK( cata::lua_platform::item_holder_mutation_generation() > platform_epoch );

    const sol::protected_function_result wrong_target = drop( fixture.handle( false ) );
    REQUIRE( wrong_target.valid() );
    CHECK_FALSE( wrong_target.get<sol::table>()["ok"].get<bool>() );
    CHECK( wrong_target.get<sol::table>()["error"]["code"].get<std::string>() ==
           "wrong_subtype" );
}



#endif // CATA_ENABLE_LUA_PLATFORM
