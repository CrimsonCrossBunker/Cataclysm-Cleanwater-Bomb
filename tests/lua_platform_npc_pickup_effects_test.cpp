#include "lua_platform_effects_test_helpers.h"
#include "domains/character/char_combat_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const activity_id ACT_WAIT( "ACT_WAIT" );
static const itype_id itype_test_apple( "test_apple" );
static const itype_id itype_test_bitter_almond( "test_bitter_almond" );
static const matec_id tec_none( "tec_none" );

TEST_CASE( "lua_platform_technique_large_blacklist_matches_native",
           "[lua][platform][semantic]" )
{
    struct restore_rng {
        cata_default_random_engine saved = rng_get_engine(); // NOLINT(cata-determinism)
        ~restore_rng() {
            rng_get_engine() = saved;
        }
    } rng_scope;
    effect_fixture fixture;
    cata::lua_platform::install_creature_api(
    fixture.services, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {} );
    std::vector<matec_id> blacklist( 300, tec_none );
    sol::table entries = fixture.lua.create_table();
    for( std::size_t index = 0; index < blacklist.size(); ++index ) {
        entries[index + 1] = blacklist[index].str();
    }
    sol::table options = fixture.lua.create_table();
    options["blacklist"] = entries;
    rng_set_engine_seed( 58163 );
    Character &attacker = fixture.target( false );
    Character &victim = fixture.target( true );
    const auto expected = ccb::domains::character::pick_technique( attacker, 
                              victim, attacker.used_weapon(), false, false, false, blacklist );
    rng_set_engine_seed( 58163 );
    sol::protected_function pick = fixture.services["characters"]["choose_technique"];
    const cata::lua_platform::game_handle attacker_handle = fixture.handle( false );
    const cata::lua_platform::game_handle victim_handle = fixture.handle( true );
    sol::protected_function_result call = pick(
            attacker_handle, victim_handle, options );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    sol::table value = result["value"];
    CHECK( value["technique"].get<cata::lua_platform::script_game_id>().value() ==
           std::get<0>( expected ).str() );
}


TEST_CASE( "lua_platform_cancel_idle_npc_runs_native_backlog_cleanup",
           "[lua][platform][activities][semantic]" )
{
    effect_fixture fixture;
    active_activity_npc live( 3103 );
    npc &target = *live.target;
    const cata::lua_platform::game_handle target_handle =
        cata::lua_platform::game_handle::from_creature(
            target, { "npc", target.getID().get_value(), 0, 0, 0, {} },
            fixture.runtime, fixture.world );
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    native.normalize();
    native.mind().backlog.emplace_back( ACT_WAIT, 100 );
    target.mind().backlog.emplace_back( ACT_WAIT, 100 );
    REQUIRE_FALSE( native.mind().activity );
    REQUIRE_FALSE( target.mind().activity );
    REQUIRE_FALSE( native.has_player_activity() );
    REQUIRE_FALSE( target.has_player_activity() );

    native.cancel_activity();
    cata::lua_platform::install_activity_api(
    fixture.services, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {
        return true;
    } );
    sol::protected_function cancel = fixture.services["activities"]["cancel"];
    sol::protected_function_result call = cancel( target_handle );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    sol::table value = result["value"];
    CHECK( value["changed"].get<bool>() );
    CHECK( target.mind().backlog.size() == native.mind().backlog.size() );
    CHECK( target.mind().backlog.empty() );
    CHECK_FALSE( target.mind().activity );
}


TEST_CASE( "lua_platform_pickup_at_requires_an_active_callback",
           "[lua][platform][activities][semantic]" )
{
    effect_fixture fixture;
    bool picker_called = false;
    cata::lua_platform::activity_pickup_selector picker =
    [&]( const std::set<tripoint_bub_ms> &, Pickup::pick_info & ) {
        picker_called = true;
        return drop_locations();
    };
    cata::lua_platform::install_activity_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {
        return false;
    }, picker );
    const tripoint_bub_ms local( 60, 60, 0 );
    const tripoint_abs_ms absolute = get_map().get_abs( local );
    const cata::lua_platform::script_tripoint_coord target =
        cata::lua_platform::script_tripoint_coord::from_native(
            coords::origin::abs, coords::scale::map_square,
            absolute.raw() );
    sol::protected_function pickup = fixture.services["activities"]["pickup_at"];
    sol::protected_function_result call = pickup( fixture.handle( false ), target );
    CHECK_FALSE( call.valid() );
    CHECK_FALSE( picker_called );
    CHECK_FALSE( fixture.player.mind().activity );
}


TEST_CASE( "lua_platform_pickup_at_rejects_invalid_options_before_selection",
           "[lua][platform][activities][semantic]" )
{
    effect_fixture fixture;
    bool picker_called = false;
    cata::lua_platform::activity_pickup_selector picker =
    [&]( const std::set<tripoint_bub_ms> &, Pickup::pick_info & ) {
        picker_called = true;
        return drop_locations();
    };
    cata::lua_platform::install_activity_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {
        return true;
    }, picker );
    const tripoint_bub_ms local( 60, 60, 0 );
    const tripoint_abs_ms absolute = get_map().get_abs( local );
    const cata::lua_platform::script_tripoint_coord target =
        cata::lua_platform::script_tripoint_coord::from_native(
            coords::origin::abs, coords::scale::map_square,
            absolute.raw() );
    sol::protected_function pickup = fixture.services["activities"]["pickup_at"];
    const std::vector<std::pair<std::string, double>> invalid_options = {
        { "extra_moves_per_item", 1.5 },
        {
            "extra_moves_per_item",
            static_cast<double>( std::numeric_limits<int>::max() ) + 1.0
        },
        {
            "max_volume_ml",
            static_cast<double>( std::numeric_limits<int>::max() ) + 1.0
        },
        { "max_mass_g", 1e300 },
        { "unknown_option", 1.0 },
    };
    for( const auto &invalid_option : invalid_options ) {
        sol::table options = fixture.lua.create_table();
        options[invalid_option.first] = invalid_option.second;
        sol::protected_function_result call = pickup(
                fixture.handle( false ), target, options );
        CHECK_FALSE( call.valid() );
    }
    const cata::lua_platform::script_tripoint_coord relative_target =
        cata::lua_platform::script_tripoint_coord::from_native(
            coords::origin::relative, coords::scale::map_square,
            absolute.raw() );
    sol::protected_function_result bad_frame_call = pickup(
                fixture.handle( false ), relative_target );
    CHECK_FALSE( bad_frame_call.valid() );
    CHECK_FALSE( picker_called );
    CHECK_FALSE( fixture.player.mind().activity );
}


TEST_CASE( "lua_platform_pickup_at_empty_native_selection_keeps_activity",
           "[lua][platform][activities][semantic]" )
{
    clear_avatar();
    effect_fixture fixture;
    avatar &player = get_avatar();
    const on_out_of_scope cleanup( []() {
        clear_avatar();
    } );
    player.assign_activity( wait_activity_actor( 100_turns ) );
    const cata::lua_platform::game_handle player_handle =
        cata::lua_platform::game_handle::from_creature(
            player, { "avatar", player.getID().get_value(), 0, 0, 0, {} },
            fixture.runtime, fixture.world );
    const std::string previous_activity = player.mind().activity.id().str();
    const int previous_moves = player.mind().activity.moves_total;
    const tripoint_bub_ms local( 60, 60, 0 );
    const tripoint_abs_ms absolute = get_map().get_abs( local );
    bool received_target = false;
    bool received_options = false;
    cata::lua_platform::activity_pickup_selector picker =
    [&]( const std::set<tripoint_bub_ms> &targets, Pickup::pick_info & info ) {
        received_target = targets == std::set<tripoint_bub_ms> { local };
        received_options = info.extra_moves_per_distance == 11 &&
                           info.max_volume == units::from_milliliter( 1250 ) &&
                           info.max_mass == units::from_milligram( std::int64_t{ 2500 } );
        return drop_locations();
    };
    cata::lua_platform::install_activity_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {
        return true;
    }, picker );
    sol::table options = fixture.lua.create_table();
    options["extra_moves_per_item"] = 11;
    options["max_volume_ml"] = 1250.9;
    options["max_mass_g"] = 2.5;
    const cata::lua_platform::script_tripoint_coord target =
        cata::lua_platform::script_tripoint_coord::from_native(
            coords::origin::abs, coords::scale::map_square,
            absolute.raw() );
    sol::protected_function pickup = fixture.services["activities"]["pickup_at"];
    sol::protected_function_result call = pickup(
            player_handle, target, options );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    const sol::table value = result["value"];
    CHECK( received_target );
    CHECK( received_options );
    CHECK_FALSE( value["scheduled"].get<bool>() );
    CHECK( value["selected_count"].get<std::int64_t>() == 0 );
    CHECK( player.mind().activity.id().str() == previous_activity );
    CHECK( player.mind().activity.moves_total == previous_moves );
}


TEST_CASE( "lua_platform_pickup_at_schedules_native_batch_for_exact_character",
           "[lua][platform][activities][semantic]" )
{
    for( const bool npc_target : {
             false, true
         } ) {
        clear_map();
        clear_avatar();
        effect_fixture fixture;
        active_activity_npc owned_npc( 941734 );
        avatar &player = get_avatar();
        Character &selected_actor = npc_target ? static_cast<Character &>( *owned_npc.target ) : player;
        Character &other = npc_target ? player : static_cast<Character &>( *owned_npc.target );
        const cata::lua_platform::game_handle actor_handle = cata::lua_platform::game_handle::from_creature(
                    selected_actor, { npc_target ? "npc" : "avatar", selected_actor.getID().get_value(), 0, 0, 0, {} },
                    fixture.runtime, fixture.world );
        const on_out_of_scope cleanup( [&player]() {
            player.cancel_activity();
        } );
        map &here = get_map();
        const tripoint_bub_ms local( 60, 60, 0 );
        const tripoint_abs_ms absolute = here.get_abs( local );
        here.add_item_or_charges( local, item( itype_test_apple ) );
        here.add_item_or_charges( local, item( itype_test_bitter_almond ) );
        map_stack stack = here.i_at( local );
        REQUIRE( stack.size() == 2 );
        auto entry = stack.begin();
        item &first = *entry++;
        item &second = *entry;
        drop_locations selected;
        selected.emplace_back( item_location( map_cursor( here, absolute ), &first ), 1 );
        selected.emplace_back( item_location( map_cursor( here, absolute ), &second ), 1 );
        bool got_native_target = false;
        bool got_native_limits = false;
        cata::lua_platform::activity_pickup_selector picker =
            [ &, selected]( const std::set<tripoint_bub_ms> &targets,
        Pickup::pick_info & info ) {
            // The production selector is game_menus::inv::pickup, whose native
            // implementation adds both vehicle and map items for each target.
            // This seam checks its inputs and selected batch without opening UI.
            got_native_target = targets == std::set<tripoint_bub_ms> { local };
            got_native_limits = info.extra_moves_per_distance == -4 &&
                                info.max_volume == units::from_milliliter( -2 ) &&
                                info.max_mass == units::from_milligram( std::int64_t{ -2 } );
            return selected;
        };
        cata::lua_platform::install_activity_api(
        fixture.services, [&]() {
            return fixture.runtime;
        }, [&]() {
            return fixture.world;
        }, []() {}, []() {}, []() {
            return true;
        }, picker );
        sol::table options = fixture.lua.create_table();
        options["extra_moves_per_item"] = -4;
        options["max_volume_ml"] = -2.9;
        options["max_mass_g"] = -0.0029;
        const cata::lua_platform::script_tripoint_coord target =
            cata::lua_platform::script_tripoint_coord::from_native(
                coords::origin::abs, coords::scale::map_square,
                absolute.raw() );
        sol::protected_function pickup = fixture.services["activities"]["pickup_at"];
        sol::protected_function_result call = pickup(
                actor_handle, target, options );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        const sol::table value = result["value"];
        CHECK( got_native_target );
        CHECK( got_native_limits );
        CHECK( value["scheduled"].get<bool>() );
        CHECK( value["selected_count"].get<std::int64_t>() == 2 );
        REQUIRE( selected_actor.mind().activity );
        CHECK( selected_actor.mind().activity.id().str() == "ACT_PICKUP" );
        CHECK_FALSE( other.mind().activity );

        std::ostringstream serialized;
        JsonOut output( serialized );
        selected_actor.mind().activity.serialize( output );
        JsonValue activity_value = json_loader::from_string( serialized.str() );
        const JsonObject activity = activity_value.get_object();
        // Inspect selected actor fields; this is not a full activity deserialization.
        activity.allow_omitted_members();
        const JsonObject actor_wrapper = activity.get_object( "actor" );
        actor_wrapper.allow_omitted_members();
        const JsonObject actor = actor_wrapper.get_object( "actor_data" );
        actor.allow_omitted_members();
        std::vector<int> quantities;
        actor.read( "quantities", quantities );
        CHECK( quantities == std::vector<int> { 1, 1 } );
        Pickup::pick_info activity_info;
        activity_info.deserialize( actor.get_object( "info" ) );
        CHECK( activity_info.extra_moves_per_distance == 0 );
        CHECK( activity_info.max_volume == units::from_milliliter( -1 ) );
        CHECK( activity_info.max_mass == units::from_milligram( std::int64_t{ -1000 } ) );
    }
    clear_map();
}


TEST_CASE( "lua_platform_cancel_idle_npc_clears_native_auto_resume_guard",
           "[lua][platform][activities][semantic]" )
{
    effect_fixture fixture;
    active_activity_npc live( 3103 );
    npc &target = *live.target;
    const cata::lua_platform::game_handle target_handle =
        cata::lua_platform::game_handle::from_creature(
            target, { "npc", target.getID().get_value(), 0, 0, 0, {} },
            fixture.runtime, fixture.world );
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    native.normalize();
    native.mind().backlog.emplace_back( ACT_WAIT, 100 );
    target.mind().backlog.emplace_back( ACT_WAIT, 100 );
    native.mind().backlog.front().auto_resume = true;
    target.mind().backlog.front().auto_resume = true;
    REQUIRE_FALSE( native.mind().activity );
    REQUIRE_FALSE( target.mind().activity );

    native.cancel_activity();
    cata::lua_platform::install_activity_api(
    fixture.services, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {
        return true;
    } );
    sol::protected_function cancel = fixture.services["activities"]["cancel"];
    sol::protected_function_result call = cancel( target_handle );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    sol::table value = result["value"];
    CHECK( value["changed"].get<bool>() );
    REQUIRE( target.mind().backlog.size() == 1 );
    REQUIRE( native.mind().backlog.size() == 1 );
    CHECK_FALSE( target.mind().backlog.front().auto_resume );
    CHECK( target.mind().backlog.front().auto_resume ==
           native.mind().backlog.front().auto_resume );
}



#endif // CATA_ENABLE_LUA_PLATFORM
