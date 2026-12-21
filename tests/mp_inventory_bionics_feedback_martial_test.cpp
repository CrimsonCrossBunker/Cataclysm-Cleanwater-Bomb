#include "mp_inventory_test_helpers.h"
#include "domains/character/char_bionics_ops.h"

using namespace mp_inventory_test;


TEST_CASE( "targeted_bionics_execute_once_on_the_owning_player", "[mp_bionic]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    auto controller = g->player_controls().claim(
                          cata_mp::player_id( std::string( 32, '9' ) ), remote );
    avatar &host = get_avatar();
    map &here = get_map();
    host.setpos( here, tripoint_bub_ms( 65, 60, 0 ) );
    const bionic_id id( GENERATE( "bio_lockpick", "bio_lighter", "bio_emp" ) );
    CAPTURE( id.str() );
    const unsigned int uid = prepare_targeted_bionic( remote, id );
    prepare_targeted_bionic( host, id );
    const tripoint_bub_ms target = remote.pos_bub() + tripoint::east;
    prepare_bionic_target( here, target, id );
    const auto before = remote.get_power_level();
    const std::string wire = bionic_request( fixture, remote, uid, id, here.get_abs( target ) );
    fixture.run( remote, wire );
    CHECK( remote.get_power_level() == before - id->power_activate );
    CHECK( host.get_power_level() == before );
    const auto after_start = rng_get_engine();
    fixture.run( remote, wire );
    CHECK( rng_get_engine() == after_start );
    CHECK( remote.get_power_level() == before - id->power_activate );
    if( id == bionic_id( "bio_lockpick" ) ) {
        REQUIRE( remote.mind().activity.id() == activity_id( "ACT_LOCKPICK" ) );
        save_reload_activity( remote );
        remote.set_moves( 100 );
        remote.mind().activity.moves_left = 1;
        fixture.run( remote, fixture.request( remote, "step" ) );
        CHECK_FALSE( remote.mind().activity );
        CHECK( here.ter( target ) == ter_str_id( "t_door_c" ).id() );
    } else if( id == bionic_id( "bio_lighter" ) ) {
        CHECK( here.get_field( target, fd_fire ) );
        CHECK( remote.get_moves() == 0 );
    } else {
        CHECK( here.furn( target ) == furn_str_id( "f_machinery_electronic" ).id() );
        CHECK( remote.get_moves() == 0 );
    }
}


TEST_CASE( "targeted_bionics_reject_invalid_intents_and_cancel_removed_implants", "[mp_bionic]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    map &here = get_map();
    const bionic_id id( "bio_lockpick" );
    const unsigned int uid = prepare_targeted_bionic( remote, id );
    const tripoint_bub_ms target = remote.pos_bub() + tripoint::east;
    prepare_bionic_target( here, target, id );
    const std::string failure = GENERATE( "far", "power", "shorted", "wrong_uid", "wrong_type",
                                          "removed_after_load" );
    CAPTURE( failure );
    if( failure == "power" ) {
        remote.set_power_level( 0_kJ );
    } else if( failure == "shorted" ) {
        ( *remote.find_bionic_by_uid( uid ) )->incapacitated_time = 1_minutes;
    }
    const auto before_power = remote.get_power_level();
    const auto before_rng = rng_get_engine();
    fixture.run( remote, bionic_request( fixture, remote,
                                         failure == "wrong_uid" ? uid + 100 : uid,
                                         failure == "wrong_type" ? bionic_id( "bio_lighter" ) : id,
                                         here.get_abs( failure == "far" ? target + tripoint::east : target ) ) );
    if( failure == "removed_after_load" ) {
        REQUIRE( remote.mind().activity );
        save_reload_activity( remote );
        remote.remove_bionic( **remote.find_bionic_by_uid( uid ) );
        // Another instance of the same type must not inherit the old work.
        const unsigned int replacement = remote.add_bionic( id );
        REQUIRE( replacement != uid );
        remote.set_moves( 100 );
        remote.mind().activity.moves_left = 1;
        fixture.run( remote, fixture.request( remote, "step" ) );
    } else {
        CHECK( remote.get_power_level() == before_power );
        CHECK( rng_get_engine() == before_rng );
    }
    CHECK_FALSE( remote.mind().activity );
    CHECK( here.ter( target ) == ter_str_id( "t_door_locked" ).id() );
}


TEST_CASE( "bionic_identity_is_not_recycled_after_character_restore", "[mp_bionic][bionics]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    const bionic_id id( "bio_lockpick" );
    const unsigned int uid = prepare_targeted_bionic( who, id );
    who.remove_bionic( **who.find_bionic_by_uid( uid ) );
    const std::string mode = GENERATE( "save", "player_state", "turn_state" );
    CAPTURE( mode );
    std::ostringstream saved;
    JsonOut out( saved );
    if( mode == "save" ) {
        who.serialize( out );
    } else if( mode == "player_state" ) {
        ccb::domains::character::store_player_state( who,  out );
    } else {
        who.store_turn_state( out );
    }
    const JsonObject data = json_loader::from_string( saved.str() ).get_object();
    if( mode == "save" ) {
        npc restored;
        restored.bind_world( &g->runtime() );
        restored.deserialize( data );
        CHECK( restored.add_bionic( id ) > uid );
        return;
    } else if( mode == "player_state" ) {
        who.load_player_state( data );
    } else {
        who.load_turn_state( data );
    }
    CHECK( who.add_bionic( id ) > uid );
}


TEST_CASE( "bionic_menu_and_examine_only_queue_client_requests", "[mp_bionic]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    const bionic_id id( "bio_lockpick" );
    const unsigned int uid = prepare_targeted_bionic( who, id );
    const tripoint_bub_ms target = who.pos_bub() + tripoint::east;
    prepare_bionic_target( here, target, id );
    const auto before_power = who.get_power_level();
    const auto before_rng = rng_get_engine();
    cata_mp::set_client_mode( true );
    SECTION( "native_menu_entry" ) {
        bool close_ui = false;
        const bionic_activation_choices choices{ here.get_abs( target ) };
        REQUIRE( who.activate_bionic( **who.find_bionic_by_uid( uid ), false, &close_ui, &choices ) );
        CHECK( close_ui );
    }
    SECTION( "examine_entry" ) {
        iexamine::locked_object_pickable( who, target );
    }
    CHECK( cata_mp::inventory_activity_view( who.mind().activity ) );
    CHECK( who.mind().activity.execution() == activity_execution::presentation );
    CHECK( who.get_power_level() == before_power );
    CHECK( rng_get_engine() == before_rng );
    CHECK( here.ter( target ) == ter_str_id( "t_door_locked" ).id() );
}


TEST_CASE( "bionic_emp_affects_the_character_at_the_target_tile", "[mp_bionic]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    avatar &host = get_avatar();
    map &here = get_map();
    host.setpos( here, remote.pos_bub() + tripoint::west );
    const bionic_id id( "bio_emp" );
    const unsigned int uid = prepare_targeted_bionic( host, id );
    prepare_targeted_bionic( remote, bionic_id( "bio_lockpick" ) );
    const auto host_power = host.get_power_level();
    const auto remote_power = remote.get_power_level();
    REQUIRE( execute_owned_bionic_action( host, uid, id, { remote.pos_abs() } ) );
    CHECK( host.get_power_level() == host_power - id->power_activate );
    CHECK( remote.get_power_level() < remote_power );
}

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

TEST_CASE( "bionic_native_hooks_keep_lua_state_on_the_acting_character",
           "[mp_bionic][lua][platform]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    reload_fixture fixture;
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const std::string mod = "owned_bionic_hook";
    const auto runtime = platform::make_runtime( mod, 4110, lua );
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    platform::set_active_runtimes( { runtime } );
    platform::runtime_world_ready( true );
    lua["ccb"] = ccb;
    npc &remote = fixture.remote();
    auto controller = g->player_controls().claim(
                          cata_mp::player_id( std::string( 32, '9' ) ), remote );
    avatar &host = get_avatar();
    host.setpos( get_map(), tripoint_bub_ms( 65, 60, 0 ) );
    const bionic_id id( "bio_lockpick" );
    const unsigned int uid = prepare_targeted_bionic( remote, id );
    const unsigned int host_uid = prepare_targeted_bionic( host, id );
    const bool remove_during_hook = GENERATE( false, true );
    lua.set_function( "mutate_native", [&]() {
        if( remove_during_hook ) {
            const auto bio = remote.find_bionic_by_uid( uid );
            if( bio ) {
                remote.remove_bionic( **bio );
            }
        }
    } );
    const auto registered = lua.safe_script( R"lua(
ccb.runtime.handler("activated", function(context)
    local state = ccb.state.character
    state.set("uses", state.get("uses", 0) + 1)
    mutate_native()
end)
ccb.runtime.hook("on_bionic_activated", "activated")
)lua", sol::script_pass_on_error );
    REQUIRE( registered.valid() );
    const auto uses = [&]( Character & who ) {
        const auto &values = who.identity().lua_character_state.for_mod( mod );
        const auto found = values.find( "uses" );
        return found == values.end() ? int64_t( 0 ) : std::get<int64_t>( found->second );
    };
    const tripoint_bub_ms target = remote.pos_bub() + tripoint::east;
    prepare_bionic_target( get_map(), target, id );
    const std::string wire = bionic_request( fixture, remote, uid, id, get_map().get_abs( target ) );
    fixture.run( remote, wire );
    CHECK( uses( remote ) == 1 );
    CHECK( uses( host ) == 0 );
    CHECK( static_cast<bool>( remote.mind().activity ) == !remove_during_hook );
    fixture.run( remote, wire );
    CHECK( uses( remote ) == 1 );
    const tripoint_bub_ms host_target = host.pos_bub() + tripoint::east;
    prepare_bionic_target( get_map(), host_target, id );
    REQUIRE( execute_owned_bionic_action( host, host_uid, id,
    { get_map().get_abs( host_target ) } ) );
    CHECK( uses( host ) == 1 );
    CHECK( uses( remote ) == 1 );
}
#endif


TEST_CASE( "bionic_switches_set_only_the_owning_players_native_state", "[mp_bionic_switch]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    avatar &host = get_avatar();
    const bionic_id id( "bio_night_vision" );
    const unsigned int uid = prepare_targeted_bionic( remote, id );
    const unsigned int host_uid = prepare_targeted_bionic( host, id );
    const auto host_power = host.get_power_level();
    const auto before = remote.get_power_level();
    const std::string start = bionic_switch_request( fixture, remote, uid, id, true );
    fixture.run( remote, start );
    CHECK( ccb::domains::character::has_active_bionic( remote,  id ) );
    CHECK( remote.has_flag( json_character_flag( "NIGHT_VISION" ) ) );
    CHECK_FALSE( ccb::domains::character::has_active_bionic( host,  id ) );
    CHECK( host.get_power_level() == host_power );
    CHECK( remote.get_power_level() == before - id->power_activate );
    const auto after_start = rng_get_engine();
    fixture.run( remote, start );
    CHECK( rng_get_engine() == after_start );
    CHECK( remote.get_power_level() == before - id->power_activate );

    const std::string stop = bionic_switch_request( fixture, remote, uid, id, false );
    const std::string result = fixture.run( remote, stop );
    CHECK_FALSE( ccb::domains::character::has_active_bionic( remote,  id ) );
    CHECK_FALSE( remote.has_flag( json_character_flag( "NIGHT_VISION" ) ) );
    CHECK( remote.get_power_level() == before - id->power_activate - id->power_deactivate );
    const auto after_stop = rng_get_engine();
    fixture.run( remote, stop );
    CHECK( rng_get_engine() == after_stop );
    CHECK( remote.get_power_level() == before - id->power_activate - id->power_deactivate );

    // The real reply updates the replica without rerunning native callbacks.
    const auto host_bionic = host.find_bionic_by_uid( host_uid );
    REQUIRE( host_bionic );
    REQUIRE( host.activate_bionic( **host_bionic ) );
    cata_mp::set_client_mode( true );
    player_activity activity{ invoke_item_activity_actor( item_location(), std::string() ) };
    activity.set_execution( activity_execution::presentation );
    host.assign_activity( activity );
    auto &view = g->multiplayer_session().client_inventory_activity;
    view.active = true;
    view.pending_request = fixture.sequence;
    const auto rng_before_reply = rng_get_engine();
    REQUIRE( cata_mp::client_apply_message( result ) );
    REQUIRE( cata_mp::client_apply_message( result ) );
    cata_mp::client_update_inventory_activity_view();
    CHECK_FALSE( host.mind().activity );
    CHECK_FALSE( ccb::domains::character::has_active_bionic( host,  id ) );
    CHECK_FALSE( host.has_flag( json_character_flag( "NIGHT_VISION" ) ) );
    CHECK( host.get_power_level() == remote.get_power_level() );
    CHECK( rng_get_engine() == rng_before_reply );
}


TEST_CASE( "bionic_switches_preserve_exclusion_and_native_periodic_effects", "[mp_bionic_switch]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    avatar &host = get_avatar();
    SECTION( "hearing_and_earplugs" ) {
        const bionic_id hearing( "bio_ears" );
        const unsigned int hearing_uid = prepare_targeted_bionic( remote, hearing );
        prepare_targeted_bionic( host, hearing );
        if( !ccb::domains::character::has_active_bionic( host,  hearing ) ) {
            REQUIRE( host.activate_bionic( **host.find_bionic_by_type( hearing ) ) );
        }
        const bionic_id plugs( "bio_earplugs" );
        const auto plug = remote.find_bionic_by_type( plugs );
        REQUIRE( plug );
        fixture.run( remote, bionic_switch_request( fixture, remote, ( *plug )->get_uid(), plugs, true ) );
        CHECK( remote.has_flag( json_character_flag( "DEAF" ) ) );
        CHECK_FALSE( ccb::domains::character::has_active_bionic( remote,  hearing ) );
        CHECK( ccb::domains::character::has_active_bionic( host,  hearing ) );
        fixture.run( remote, bionic_switch_request( fixture, remote, hearing_uid, hearing, true ) );
        CHECK_FALSE( remote.has_flag( json_character_flag( "DEAF" ) ) );
        CHECK( ccb::domains::character::has_active_bionic( remote,  hearing ) );
    }
    SECTION( "painkiller_tick" ) {
        const bionic_id id( "bio_painkiller" );
        const unsigned int uid = prepare_targeted_bionic( remote, id );
        prepare_targeted_bionic( host, id );
        remote.set_pain( 100 );
        remote.set_painkiller( 0 );
        host.set_painkiller( 0 );
        fixture.run( remote, bionic_switch_request( fixture, remote, uid, id, true ) );
        REQUIRE( ccb::domains::character::has_active_bionic( remote,  id ) );
        const auto before_tick = remote.get_power_level();
        ccb::domains::character::process_bionic( remote,  **remote.find_bionic_by_uid( uid ) );
        CHECK( remote.get_painkiller() == 1 );
        CHECK( remote.get_power_level() == before_tick - id->power_trigger );
        CHECK( host.get_painkiller() == 0 );
    }
    SECTION( "retract_existing_weapon" ) {
        const bionic_id id( "bio_claws" );
        const unsigned int uid = prepare_targeted_bionic( remote, id );
        REQUIRE( remote.activate_bionic( **remote.find_bionic_by_uid( uid ) ) );
        REQUIRE( ccb::domains::character::is_using_bionic_weapon( remote ) );
        host.set_wielded_item( item( itype_id( "hammer" ) ) );
        fixture.run( remote, bionic_switch_request( fixture, remote, uid, id, false ) );
        CHECK_FALSE( ccb::domains::character::has_active_bionic( remote,  id ) );
        CHECK_FALSE( ccb::domains::character::is_using_bionic_weapon( remote ) );
        CHECK_FALSE( remote.get_wielded_item() );
        REQUIRE( host.get_wielded_item() );
        CHECK( host.get_wielded_item()->typeId() == itype_id( "hammer" ) );
    }
    SECTION( "evaporator_uses_its_owners_environment" ) {
        const bionic_id id( "bio_evap" );
        const unsigned int uid = prepare_targeted_bionic( remote, id );
        const bool underwater = GENERATE( true, false );
        ccb::domains::character::set_underwater( remote,  underwater );
        ccb::domains::character::set_underwater( host,  !underwater );
        const restore_on_out_of_scope humidity( get_weather().weather_precise->humidity );
        get_weather().weather_precise->humidity = 80;
        fixture.run( remote, bionic_switch_request( fixture, remote, uid, id, true ) );
        CHECK( ccb::domains::character::has_active_bionic( remote,  id ) == !underwater );
    }
}


TEST_CASE( "bionic_switch_client_entries_do_not_toggle_the_replica", "[mp_bionic_switch]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    const bionic_id id( "bio_night_vision" );
    const unsigned int uid = prepare_targeted_bionic( who, id );
    const bool enabled = GENERATE( true, false );
    if( !enabled ) {
        REQUIRE( who.activate_bionic( **who.find_bionic_by_uid( uid ) ) );
    }
    const auto before_power = who.get_power_level();
    const auto before_rng = rng_get_engine();
    cata_mp::set_client_mode( true );
    if( enabled ) {
        bool close_ui = false;
        REQUIRE( who.activate_bionic( **who.find_bionic_by_uid( uid ), false, &close_ui ) );
        CHECK( close_ui );
    } else {
        REQUIRE( who.deactivate_bionic( **who.find_bionic_by_uid( uid ) ) );
    }
    CHECK( ccb::domains::character::has_active_bionic( who,  id ) == !enabled );
    CHECK( who.get_power_level() == before_power );
    CHECK( rng_get_engine() == before_rng );
    CHECK( cata_mp::inventory_activity_view( who.mind().activity ) );
}


TEST_CASE( "bionic_switches_reject_missing_choices_and_invalid_stops", "[mp_bionic_switch]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    SECTION( "missing_remote_choice" ) {
        const bionic_id id( "bio_remote" );
        const unsigned int uid = prepare_targeted_bionic( remote, id );
        const auto power = remote.get_power_level();
        const auto rng = rng_get_engine();
        fixture.run( remote, bionic_switch_request( fixture, remote, uid, id, true ) );
        CHECK_FALSE( ccb::domains::character::has_active_bionic( remote,  id ) );
        CHECK( remote.get_power_level() == power );
        CHECK( rng_get_engine() == rng );
    }
    SECTION( "shorted_or_wrong_identity" ) {
        const bionic_id id( "bio_night_vision" );
        const unsigned int uid = prepare_targeted_bionic( remote, id );
        REQUIRE( remote.activate_bionic( **remote.find_bionic_by_uid( uid ) ) );
        const bool shorted = GENERATE( true, false );
        if( shorted ) {
            ( *remote.find_bionic_by_uid( uid ) )->incapacitated_time = 1_minutes;
        }
        const auto power = remote.get_power_level();
        const auto rng = rng_get_engine();
        fixture.run( remote, bionic_switch_request( fixture, remote, shorted ? uid : uid + 100, id,
                false ) );
        CHECK( ( *remote.find_bionic_by_uid( uid ) )->powered );
        CHECK( remote.get_power_level() == power );
        CHECK( rng_get_engine() == rng );
    }
}

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM


TEST_CASE( "bionic_switch_hooks_retain_owned_activities_and_safe_deactivation",
           "[mp_bionic_switch][lua][platform]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    reload_fixture fixture;
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const std::string mod = "owned_bionic_switch";
    const auto runtime = platform::make_runtime( mod, 4111, lua );
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    platform::set_active_runtimes( { runtime } );
    platform::runtime_world_ready( true );
    lua["ccb"] = ccb;
    npc &remote = fixture.remote();
    auto controller = g->player_controls().claim(
                          cata_mp::player_id( std::string( 32, '9' ) ), remote );
    const bionic_id id( "bio_night_vision" );
    const unsigned int uid = prepare_targeted_bionic( remote, id );
    const bool remove_on_stop = GENERATE( false, true );
    lua.set_function( "begin_native_work", [&]() {
        remote.assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
    } );
    lua.set_function( "stop_native", [&]() {
        if( remove_on_stop ) {
            const auto bio = remote.find_bionic_by_uid( uid );
            if( bio ) {
                remote.remove_bionic( **bio );
            }
        }
    } );
    const auto registered = lua.safe_script( R"lua(
ccb.runtime.handler("on", function(context)
    local state = ccb.state.character
    state.set("started", state.get("started", 0) + 1)
    begin_native_work()
end)
ccb.runtime.handler("off", function(context)
    local state = ccb.state.character
    state.set("stopped", state.get("stopped", 0) + 1)
    stop_native()
end)
ccb.runtime.hook("on_bionic_activated", "on")
ccb.runtime.hook("on_bionic_deactivated", "off")
)lua", sol::script_pass_on_error );
    REQUIRE( registered.valid() );
    const auto value = [&]( Character & who, const std::string & key ) {
        const auto &values = who.identity().lua_character_state.for_mod( mod );
        const auto found = values.find( key );
        return found == values.end() ? int64_t( 0 ) : std::get<int64_t>( found->second );
    };
    const auto before = remote.get_power_level();
    fixture.run( remote, bionic_switch_request( fixture, remote, uid, id, true ) );
    CHECK( remote.get_power_level() == before - id->power_activate );
    CHECK( ccb::domains::character::has_active_bionic( remote,  id ) );
    REQUIRE( remote.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    CHECK( remote.mind().activity.execution() == activity_execution::authoritative );
    CHECK( value( remote, "started" ) == 1 );
    CHECK( value( get_avatar(), "started" ) == 0 );
    remote.cancel_activity();
    remote.set_moves( 100 );
    const std::string stop = bionic_switch_request( fixture, remote, uid, id, false );
    fixture.run( remote, stop );
    CHECK_FALSE( ccb::domains::character::has_active_bionic( remote,  id ) );
    CHECK( remote.find_bionic_by_uid( uid ).has_value() == !remove_on_stop );
    CHECK( value( remote, "stopped" ) == 1 );
    CHECK( value( get_avatar(), "stopped" ) == 0 );
    fixture.run( remote, stop );
    CHECK( value( remote, "stopped" ) == 1 );
}
#endif


TEST_CASE( "native_player_feedback_keeps_private_and_observer_messages_separate", "[mp_feedback]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    auto &recipient = bind_feedback_player( remote, 'a', 701 );
    npc &other = spawn_npc( { 62, 60 }, "test_talker" );
    auto &other_recipient = bind_feedback_player( other, 'b', 702 );
    avatar &host = get_avatar();
    host.setpos( get_map(), tripoint_bub_ms( 61, 60, 0 ) );
    ccb::domains::maps::build_map_cache( get_map(),  0 );
    REQUIRE( get_player_view().sees( get_map(), remote ) );
    Messages::clear_messages();

    remote.add_msg_if_player( m_bad, "private owner failure" );
    REQUIRE( recipient.feedback.pending.size() == 1 );
    CHECK( recipient.feedback.pending.front().params.type == m_bad );
    CHECK( other_recipient.feedback.pending.empty() );
    CHECK( Messages::size() == 0 );
    remote.add_msg_player_or_npc( m_good, "owner success", "<npcname> succeeds" );
    REQUIRE( recipient.feedback.pending.size() == 2 );
    REQUIRE( Messages::size() == 1 );
    CHECK( Messages::recent_messages( 1 ).front().second.find( "succeeds" ) != std::string::npos );
    CHECK( Messages::recent_messages_for_player( 1, recipient.credentials.id ).empty() );
    CHECK( Messages::recent_messages_for_player( 1, other_recipient.credentials.id ).size() == 1 );
    remote.add_msg_player_or_say( m_warning, "owner instruction", "NPC-only speech" );
    CHECK( recipient.feedback.pending.back().text == "owner instruction" );
    CHECK( Messages::size() == 1 );

    // Same displayed text with a different audience must not coalesce.
    const auto observer = Messages::recent_messages( 1 ).front().second;
    Messages::add_msg( m_good, observer );
    CHECK( Messages::size() == 2 );
    CHECK( Messages::recent_messages_for_player( 2, recipient.credentials.id ).size() == 1 );
    Messages::add_observer_msg( m_good, observer, recipient.credentials.id );
    CHECK( Messages::recent_messages_for_player( 1, recipient.credentials.id ).empty() );

    // Tags and copied numeric IDs alone cannot route private messages.
    npc impostor;
    ccb::domains::character::setID( impostor,  remote.getID() );
    impostor.set_value( "mp_proxy", std::string( "1" ) );
    impostor.set_value( "mp_player_id", recipient.credentials.id.str() );
    const auto before = recipient.feedback.sequence;
    impostor.add_msg_if_player( "must not be delivered" );
    CHECK( recipient.feedback.sequence == before );
    recipient.admission.retire();
    remote.add_msg_if_player( "disconnected" );
    CHECK( recipient.feedback.sequence == before );
    CHECK( cata_mp::take_player_feedback( recipient ) == "[]" );
    CHECK( recipient.feedback.pending.empty() );
}


TEST_CASE( "native_feedback_survives_full_logs_and_replays_without_advancing_gameplay_rng",
           "[mp_feedback]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    auto &recipient = bind_feedback_player( remote, 'a', 701 );
    const override_option options( "MESSAGE_LIMIT", "20" );
    Messages::clear_messages();
    for( int i = 0; i < 40; ++i ) {
        Messages::add_msg( "host log " + std::to_string( i ) );
    }
    const size_t host_size = Messages::size();
    for( int i = 0; i < 140; ++i ) {
        remote.add_msg_if_player( game_message_params( m_bad, gmf_bypass_cooldown ),
                                  "owner repeated message" );
    }
    CHECK( Messages::size() == host_size );
    REQUIRE( recipient.feedback.pending.size() == cata_mp::player_feedback_queue::max_pending );
    CHECK( recipient.feedback.pending.front().sequence == 13 );
    CHECK( recipient.feedback.pending.back().sequence == 140 );
    remote.add_msg_if_player( std::string( 8191, 'x' ) + "汽油" );
    CHECK( recipient.feedback.pending.back().text == std::string( 8191, 'x' ) );
    const std::string wire = "{\"player_feedback\":" + cata_mp::take_player_feedback( recipient ) + "}";
    CHECK( recipient.feedback.pending.empty() );
    const JsonValue value = json_loader::from_string( wire );
    const JsonObject data = value.get_object();
    get_avatar().add_effect( efftype_id( "weed_high" ), 3_hours );
    const auto rng_before = rng_get_engine();
    cata_mp::apply_player_feedback( data );
    CHECK( rng_get_engine() == rng_before );
    CHECK( g->multiplayer_session().client_feedback_sequence == 141 );
    CHECK_FALSE( Messages::recent_messages( Messages::size() ).empty() );
    const auto first = Messages::recent_messages( Messages::size() );
    cata_mp::apply_player_feedback( data );
    CHECK( Messages::recent_messages( Messages::size() ) == first );
    CHECK( rng_get_engine() == rng_before );

    g->multiplayer_session().reset();
    CHECK( g->multiplayer_session().client_feedback_sequence == 0 );
    cata_mp::apply_player_feedback( data );
    CHECK( g->multiplayer_session().client_feedback_sequence == 141 );
}


TEST_CASE( "informational_bionics_report_the_owning_body_without_host_input", "[mp_feedback]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    auto &recipient = bind_feedback_player( remote, 'a', 701 );
    const bionic_id id( GENERATE( "bio_geiger", "bio_blood_anal", "bio_meteorologist" ) );
    const unsigned int uid = prepare_targeted_bionic( remote, id );
    remote.set_rad( 53 );
    get_avatar().set_rad( 11 );
    remote.add_effect( efftype_id( "poison" ), 1_hours );
    const auto power = remote.get_power_level();
    const std::string request = bionic_switch_request( fixture, remote, uid, id, true );
    Messages::clear_messages();
    fixture.run( remote, request );
    REQUIRE_FALSE( recipient.feedback.pending.empty() );
    CHECK( remote.get_power_level() == power - id->power_activate );
    const int64_t sequence = recipient.feedback.sequence;
    fixture.run( remote, request );
    CHECK( recipient.feedback.sequence == sequence );
    std::string report;
    for( const auto &entry : recipient.feedback.pending ) {
        report += entry.text + "\n";
    }
    if( id == bionic_id( "bio_geiger" ) ) {
        CHECK( report.find( "53" ) != std::string::npos );
        CHECK( report.find( "11" ) == std::string::npos );
    } else if( id == bionic_id( "bio_blood_anal" ) ) {
        CHECK( report.find( "Blood Test Results" ) != std::string::npos );
        CHECK( report.find( "Poison" ) != std::string::npos );
    } else {
        CHECK( report.find( "Temperature:" ) != std::string::npos );
        CHECK( report.find( "Relative Humidity:" ) != std::string::npos );
        CHECK( report.find( "Wind Direction:" ) != std::string::npos );
    }
    const std::string last_line = recipient.feedback.pending.back().text;
    // The actual state producer includes the private channel, then drains it.
    const std::string state = cata_mp::serialize_remote_player_state( recipient );
    const JsonValue state_value = json_loader::from_string( state );
    const JsonObject data = state_value.get_object();
    data.allow_omitted_members();
    REQUIRE( data.has_array( "player_feedback" ) );
    CHECK_FALSE( data.get_array( "player_feedback" ).empty() );
    CHECK( recipient.feedback.pending.empty() );
    Messages::clear_messages();
    cata_mp::apply_player_feedback( data );
    const auto displayed = Messages::recent_messages( Messages::size() );
    REQUIRE_FALSE( displayed.empty() );
    CHECK( displayed.back().second == last_line );
}


TEST_CASE( "observer_message_specs_render_locally_per_observer_without_rng_advance",
           "[mp_feedback][multiplayer]" )
{
    reload_fixture fixture;
    npc &actor = fixture.remote();
    actor.identity().name = "Alen";
    auto &actor_peer = bind_feedback_player( actor, 'a', 701 );
    npc &observer = spawn_npc( { 61, 60 }, "test_talker" );
    observer.identity().name = "Bryn";
    auto &observer_peer = bind_feedback_player( observer, 'b', 702 );
    Messages::clear_messages();

    ccb::sim::WorldMutationLog log;
    ccb::sim::MessageSpec spec;
    spec.template_id = "combat_hit_test";
    spec.severity = ccb::sim::MessageSeverity::good;
    spec.subject = ccb::protocol::entity_ref::from_character( actor.getID().get_value() );
    spec.location = ccb::protocol::world_coord{
        actor.pos_abs().x(), actor.pos_abs().y(), actor.pos_abs().z()
    };
    spec.first_person_template = "You strike {monster}.";
    spec.third_person_template = "{subject} strikes {monster}.";
    spec.args.push_back( { "monster", "zombie" } );
    log.emit_message( std::move( spec ), 1 );
    cata_mp::publish_mutation_log( g->runtime(), log );

    REQUIRE( actor_peer.observer_messages.pending.size() == 1 );
    REQUIRE( observer_peer.observer_messages.pending.size() == 1 );

    const std::string actor_wire = cata_mp::serialize_remote_player_state( actor_peer );
    const std::string observer_wire = cata_mp::serialize_remote_player_state( observer_peer );
    CHECK( actor_peer.observer_messages.pending.empty() );
    CHECK( observer_peer.observer_messages.pending.empty() );

    const JsonValue actor_val = json_loader::from_string( actor_wire );
    const JsonObject actor_data = actor_val.get_object();
    actor_data.allow_omitted_members();
    REQUIRE( actor_data.has_array( "message_specs" ) );
    CHECK( actor_data.get_array( "message_specs" ).size() == 1 );

    const JsonValue observer_val = json_loader::from_string( observer_wire );
    const JsonObject observer_data = observer_val.get_object();
    observer_data.allow_omitted_members();
    REQUIRE( observer_data.has_array( "message_specs" ) );
    CHECK( observer_data.get_array( "message_specs" ).size() == 1 );

    const auto rng_before = rng_get_engine();
    Messages::clear_messages();
    cata_mp::apply_observer_messages( actor_data );
    CHECK( rng_get_engine() == rng_before );
    const auto actor_msgs = Messages::recent_messages( Messages::size() );
    REQUIRE( actor_msgs.size() == 1 );
    CHECK( actor_msgs.front().second == "You strike zombie." );

    // Replaying the same state packet is idempotent.
    cata_mp::apply_observer_messages( actor_data );
    CHECK( Messages::recent_messages( Messages::size() ).size() == 1 );
    CHECK( rng_get_engine() == rng_before );

    // On a bystander client, the identical MessageSpec renders locally in third person.
    g->multiplayer_session().client_observer_message_sequence = 0;
    Messages::clear_messages();
    cata_mp::apply_observer_messages( observer_data );
    CHECK( rng_get_engine() == rng_before );
    const auto observer_msgs = Messages::recent_messages( Messages::size() );
    REQUIRE( observer_msgs.size() == 1 );
    CHECK( observer_msgs.front().second == "Alen strikes zombie." );
}


TEST_CASE( "martial_style_choices_apply_native_effects_only_to_the_owner", "[mp_martial]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    bind_feedback_player( remote, 'a', 701 );
    avatar &host = get_avatar();
    const matype_id karate( "style_karate" );
    const matype_id none( "style_none" );
    const martial_style_choice choice{ martial_style_action::select, karate };
    remote.progression().martial_arts_data->add_martialart( karate );
    REQUIRE_FALSE( karate->static_buffs.empty() );
    const efftype_id stance = karate->static_buffs.front()->get_effect_id();
    const int moves = remote.get_moves();
    const std::string request = martial_choice_request( fixture, remote, choice );
    const std::string result = fixture.run( remote, request );
    CHECK( remote.progression().martial_arts_data->selected_style() == karate );
    CHECK( remote.has_effect( stance ) );
    CHECK( remote.get_moves() == moves );
    CHECK( host.progression().martial_arts_data->selected_style() == none );
    CHECK_FALSE( host.has_effect( stance ) );
    const auto rng = rng_get_engine();
    fixture.run( remote, request );
    CHECK( rng_get_engine() == rng );

    host.progression().martial_arts_data->add_martialart( karate );
    host.set_moves( 100 );
    cata_mp::set_client_mode( true );
    REQUIRE( cata_mp::client_select_martial_style( choice ) );
    CHECK( host.progression().martial_arts_data->selected_style() == none );
    CHECK_FALSE( host.has_effect( stance ) );
    CHECK( host.mind().activity.execution() == activity_execution::presentation );
    g->multiplayer_session().client_inventory_activity.pending_request = fixture.sequence;
    const auto before_apply = rng_get_engine();
    REQUIRE( cata_mp::client_apply_message( result ) );
    REQUIRE( cata_mp::client_apply_message( result ) );
    cata_mp::client_update_inventory_activity_view();
    CHECK( host.progression().martial_arts_data->selected_style() == karate );
    CHECK( host.has_effect( stance ) );
    CHECK( rng_get_engine() == before_apply );
    CHECK_FALSE( host.mind().activity );
}


TEST_CASE( "martial_preferences_are_owned_replay_safe_and_survive_save", "[mp_martial]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    auto controller = g->player_controls().claim( player_id( std::string( 32, 'a' ) ), remote );
    auto &arts = *remote.progression().martial_arts_data;
    const matype_id style( "test_style_ma1" );
    const matype_id none( "style_none" );
    arts.add_martialart( style );
    remote.set_wielded_item( item( itype_id( "test_weapon1" ) ) );
    REQUIRE( style->weapon_valid( remote.get_wielded_item() ) );
    const martial_style_choice automatic{ martial_style_action::toggle_auto, matype_id() };
    const std::string auto_request = martial_choice_request( fixture, remote, automatic );
    fixture.run( remote, auto_request );
    fixture.run( remote, auto_request );
    CHECK( arts.auto_style );
    CHECK( arts.selected_style() == style );
    fixture.run( remote, martial_choice_request( fixture, remote,
    { martial_style_action::select, none } ) );
    CHECK( arts.selected_style() == none );
    const std::string hands = martial_choice_request( fixture, remote,
    { martial_style_action::toggle_hands_free, matype_id() } );
    fixture.run( remote, hands );
    fixture.run( remote, hands );
    CHECK( arts.keep_hands_free );
    CHECK_FALSE( get_avatar().progression().martial_arts_data->auto_style );
    CHECK_FALSE( get_avatar().progression().martial_arts_data->keep_hands_free );

    std::ostringstream saved;
    JsonOut out( saved );
    remote.serialize( out );
    npc restored;
    restored.bind_world( &g->runtime() );
    restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    REQUIRE( restored.progression().martial_arts_data->auto_style );
    REQUIRE( restored.progression().martial_arts_data->keep_hands_free );
    restored.set_wielded_item( item( itype_id( "test_weapon2" ) ) );
    CHECK( restored.progression().martial_arts_data->selected_style() == style );
    restored.set_wielded_item( item( itype_id( "test_weapon1" ) ) );
    CHECK( restored.progression().martial_arts_data->selected_style() == none );
}


TEST_CASE( "cqb_choice_uses_installed_styles_and_preserves_native_cancellation_cost",
           "[mp_martial]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    auto controller = g->player_controls().claim( player_id( std::string( 32, 'a' ) ), remote );
    const bionic_id id( "bio_cqb" );
    const matype_id karate( "style_karate" );
    const unsigned int uid = prepare_targeted_bionic( remote, id );
    const auto before = remote.get_power_level();
    const auto styles = available_martial_styles( remote, uid );
    REQUIRE( std::find( styles.begin(), styles.end(), karate ) != styles.end() );
    CHECK_FALSE( ccb::domains::character::has_active_bionic( remote,  id ) );
    CHECK_FALSE( remote.progression().martial_arts_data->has_martialart( karate ) );
    CHECK( remote.get_power_level() == before );
    const martial_style_action action = GENERATE( martial_style_action::select,
        martial_style_action::cancel, martial_style_action::toggle_hands_free );
    const martial_style_choice choice{ action, action == martial_style_action::select ? karate : matype_id() };
    const std::string request = cqb_choice_request( fixture, remote, uid, choice );
    const std::string result = fixture.run( remote, request );
    CHECK( ccb::domains::character::has_active_bionic( remote,  id ) == ( action != martial_style_action::cancel ) );
    CHECK( remote.get_power_level() == before - id->power_activate );
    CHECK_FALSE( remote.progression().martial_arts_data->has_martialart( karate ) );
    if( action == martial_style_action::select ) {
        CHECK( remote.progression().martial_arts_data->selected_style() == karate );
        CHECK( remote.has_effect( karate->static_buffs.front()->get_effect_id() ) );
    } else if( action == martial_style_action::toggle_hands_free ) {
        CHECK( remote.progression().martial_arts_data->keep_hands_free );
    }
    const auto after = rng_get_engine();
    fixture.run( remote, request );
    CHECK( remote.get_power_level() == before - id->power_activate );
    CHECK( rng_get_engine() == after );

    avatar &host = get_avatar();
    const unsigned int local_uid = prepare_targeted_bionic( host, id );
    const auto local_power = host.get_power_level();
    bionic_activation_choices input;
    input.martial_style = choice;
    cata_mp::set_client_mode( true );
    REQUIRE( host.activate_bionic( **host.find_bionic_by_uid( local_uid ), false, nullptr, &input ) );
    CHECK_FALSE( ccb::domains::character::has_active_bionic( host,  id ) );
    CHECK( host.get_power_level() == local_power );
    CHECK_FALSE( host.progression().martial_arts_data->keep_hands_free );
    g->multiplayer_session().client_inventory_activity.pending_request = fixture.sequence;
    REQUIRE( cata_mp::client_apply_message( result ) );
    cata_mp::client_update_inventory_activity_view();
    CHECK( ccb::domains::character::has_active_bionic( host,  id ) == ccb::domains::character::has_active_bionic( remote,  id ) );
    CHECK( host.get_power_level() == remote.get_power_level() );
    CHECK( host.progression().martial_arts_data->selected_style() == remote.progression().martial_arts_data->selected_style() );
    CHECK( host.progression().martial_arts_data->keep_hands_free == remote.progression().martial_arts_data->keep_hands_free );
}


TEST_CASE( "martial_and_cqb_choices_reject_unavailable_or_wrong_action_data", "[mp_martial]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    const matype_id karate( "style_karate" );
    const matype_id none( "style_none" );
    const martial_style_choice choose{ martial_style_action::select, karate };
    fixture.run( remote, martial_choice_request( fixture, remote, choose ) );
    CHECK( remote.progression().martial_arts_data->selected_style() == none );
    remote.progression().martial_arts_data->add_martialart( karate );
    fixture.run( remote, martial_choice_request( fixture, remote, choose ), false );
    CHECK( remote.progression().martial_arts_data->selected_style() == none );
    fixture.run( remote, martial_choice_request( fixture, remote,
    { martial_style_action::toggle_hands_free, karate } ) );
    CHECK_FALSE( remote.progression().martial_arts_data->keep_hands_free );
    const bionic_id id( "bio_cqb" );
    const unsigned int uid = prepare_targeted_bionic( remote, id );
    const auto power = remote.get_power_level();
    fixture.run( remote, cqb_choice_request( fixture, remote, uid,
    { martial_style_action::select, matype_id( "not_a_real_style" ) } ) );
    CHECK_FALSE( ccb::domains::character::has_active_bionic( remote,  id ) );
    CHECK( remote.get_power_level() == power );
    bionic_activation_choices extra;
    extra.martial_style = choose;
    const bionic_id ordinary( "bio_night_vision" );
    const unsigned int ordinary_uid = prepare_targeted_bionic( remote, ordinary );
    CHECK_FALSE( execute_owned_bionic_action( remote, ordinary_uid, ordinary, extra ) );
    CHECK_FALSE( execute_owned_bionic_action( remote, uid, id, extra, bionic_action::deactivate ) );
}


TEST_CASE( "martial_turn_projection_rejects_unknown_styles_without_partial_changes",
           "[mp_martial]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    remote.progression().martial_arts_data->add_martialart( matype_id( "style_karate" ) );
    std::ostringstream stream;
    JsonOut out( stream );
    remote.store_turn_state( out );
    std::string invalid = stream.str();
    const size_t position = invalid.find( "style_karate" );
    REQUIRE( position != std::string::npos );
    invalid.replace( position, std::string( "style_karate" ).size(), "nonexistent_martial_style" );
    avatar &host = get_avatar();
    const matype_id judo( "style_judo" );
    host.progression().martial_arts_data->add_martialart( judo );
    host.progression().martial_arts_data->set_style( judo );
    host.set_rad( 73 );
    const auto rng = rng_get_engine();
    const JsonValue value = json_loader::from_string( invalid );
    REQUIRE_THROWS_AS( host.load_turn_state( value.get_object() ), JsonError );
    CHECK( host.progression().martial_arts_data->selected_style() == judo );
    CHECK( host.get_rad() == 73 );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "world_bionics_spare_the_activator_and_project_affected_players", "[mp_world_bionic]" )
{
    reload_fixture fixture;
    const override_option animations( "ANIMATIONS", "false" );
    map &here = get_map();
    avatar &host = get_avatar();
    npc &remote = fixture.remote();
    bind_feedback_player( remote, 'a', 701 );
    npc &other = spawn_npc( { 60, 62 }, "test_talker" );
    clear_character( other, true );
    auto &observer = bind_feedback_player( other, 'b', 702 );
    const bionic_id id( GENERATE( "bio_flashbang", "bio_shockwave" ) );
    const bool local = GENERATE( false, true );
    CAPTURE( id, local );
    const tripoint_bub_ms origin( 60, 60, 0 );
    host.setpos( here, local ? origin : origin + tripoint( 2, 0, 0 ) );
    remote.setpos( here, local ? origin + tripoint( 2, 0, 0 ) : origin );
    other.setpos( here, origin + tripoint( 0, 2, 0 ) );
    Character &activator = local ? static_cast<Character &>( host ) : remote;
    Character &bystander = local ? static_cast<Character &>( remote ) : host;
    const unsigned int uid = prepare_targeted_bionic( activator, id );
    ccb::domains::character::set_max_power_level( activator,  500_kJ );
    activator.set_power_level( 500_kJ );
    ccb::domains::maps::build_map_cache( here,  0 );
    const tripoint_abs_ms other_before = other.pos_abs();
    const tripoint_abs_ms bystander_before = bystander.pos_abs();
    const std::string request = bionic_switch_request( fixture, remote, uid, id, true );
    if( local ) {
        REQUIRE( activator.activate_bionic( **activator.find_bionic_by_uid( uid ) ) );
    } else {
        fixture.run( remote, request );
        CHECK( fixture.reload.refresh_observers );
    }
    CHECK( activator.get_power_level() == 500_kJ - id->power_activate );
    CHECK( activator.get_moves() == 0 );
    CHECK( activator.pos_bub() == origin );
    CHECK_FALSE( activator.has_effect( efftype_id( "deaf" ) ) );
    CHECK_FALSE( activator.has_effect( efftype_id( "blind" ) ) );
    CHECK_FALSE( activator.has_effect( efftype_id( "stunned" ) ) );
    const efftype_id affected( id == bionic_id( "bio_flashbang" ) ? "deaf" : "stunned" );
    CHECK( bystander.has_effect( affected ) );
    CHECK( other.has_effect( affected ) );
    if( id == bionic_id( "bio_shockwave" ) ) {
        CHECK( other.pos_abs() != other_before );
        CHECK( bystander.pos_abs() != bystander_before );
    }
    if( !local ) {
        const auto after_rng = rng_get_engine();
        const auto after_pos = other.pos_abs();
        fixture.run( remote, request );
        CHECK_FALSE( fixture.reload.refresh_observers );
        CHECK( remote.get_power_level() == 500_kJ - id->power_activate );
        CHECK( other.pos_abs() == after_pos );
        CHECK( rng_get_engine() == after_rng );
    }

    // The same per-recipient producer used by observer delivery carries both
    // knockback coordinates and body effects. Loading its body is effect-free.
    const std::string state = cata_mp::serialize_remote_player_state( observer );
    const JsonValue encoded = json_loader::from_string( state );
    const JsonObject data = encoded.get_object();
    data.allow_omitted_members();
    const JsonObject position = data.get_object( "pos" );
    CHECK( position.get_int( "x" ) == other.pos_abs().x() );
    CHECK( position.get_int( "y" ) == other.pos_abs().y() );
    CHECK( position.get_int( "z" ) == other.pos_abs().z() );
    host.clear_effects();
    CHECK_FALSE( host.has_effect( affected ) );
    const auto before_apply = rng_get_engine();
    host.load_turn_state( data.get_object( "character_turn" ) );
    CHECK( host.has_effect( affected ) );
    CHECK( rng_get_engine() == before_apply );
}


TEST_CASE( "client_world_bionics_do_not_execute_area_effects_locally", "[mp_world_bionic]" )
{
    reload_fixture fixture;
    const override_option animations( "ANIMATIONS", "false" );
    avatar &host = get_avatar();
    npc &other = fixture.remote();
    host.setpos( get_map(), tripoint_bub_ms( 62, 60, 0 ) );
    const bionic_id id( GENERATE( "bio_flashbang", "bio_shockwave", "bio_resonator", "bio_magnet" ) );
    const unsigned int uid = prepare_targeted_bionic( host, id );
    ccb::domains::character::set_max_power_level( host,  500_kJ );
    host.set_power_level( 500_kJ );
    const auto position = other.pos_abs();
    const auto rng = rng_get_engine();
    cata_mp::set_client_mode( true );
    REQUIRE( host.activate_bionic( **host.find_bionic_by_uid( uid ) ) );
    CHECK( g->multiplayer_session().client_inventory_activity.active );
    CHECK( host.mind().activity.execution() == activity_execution::presentation );
    CHECK( host.get_power_level() == 500_kJ );
    CHECK( other.pos_abs() == position );
    CHECK_FALSE( other.has_effect( efftype_id( "deaf" ) ) );
    CHECK_FALSE( other.has_effect( efftype_id( "stunned" ) ) );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "world_bionic_requests_require_ownership_and_native_power", "[mp_world_bionic]" )
{
    reload_fixture fixture;
    const override_option animations( "ANIMATIONS", "false" );
    npc &remote = fixture.remote();
    bind_feedback_player( remote, 'a', 701 );
    avatar &host = get_avatar();
    host.setpos( get_map(), tripoint_bub_ms( 62, 60, 0 ) );
    const bionic_id id( GENERATE( "bio_flashbang", "bio_shockwave", "bio_resonator", "bio_magnet" ) );
    const unsigned int uid = prepare_targeted_bionic( remote, id );
    const std::string failure = GENERATE( "unauthorized", "power", "wrong_uid" );
    CAPTURE( id, failure );
    ccb::domains::character::set_max_power_level( remote,  500_kJ );
    remote.set_power_level( failure == "power" ? 0_kJ : 500_kJ );
    const auto power = remote.get_power_level();
    const auto position = host.pos_abs();
    const auto rng = rng_get_engine();
    fixture.run( remote, bionic_switch_request( fixture, remote,
            failure == "wrong_uid" ? uid + 10 : uid, id, true ), failure != "unauthorized" );
    CHECK( remote.get_power_level() == power );
    CHECK( remote.get_moves() == 100 );
    CHECK( host.pos_abs() == position );
    CHECK_FALSE( host.has_effect( efftype_id( "deaf" ) ) );
    CHECK_FALSE( host.has_effect( efftype_id( "stunned" ) ) );
    CHECK( rng_get_engine() == rng );
    if( failure == "unauthorized" ) {
        CHECK_FALSE( fixture.reload.refresh_observers );
    }
}


TEST_CASE( "remote_player_bracing_protects_from_shockwave_like_local_bracing", "[mp_world_bionic]" )
{
    reload_fixture fixture;
    const override_option animations( "ANIMATIONS", "false" );
    npc &remote = fixture.remote();
    bind_feedback_player( remote, 'a', 701 );
    avatar &host = get_avatar();
    host.setpos( get_map(), tripoint_bub_ms( 62, 60, 0 ) );
    const trait_id brace( "LEG_TENT_BRACE" );
    remote.set_mutation( brace );
    host.set_mutation( brace );
    REQUIRE( ccb::domains::character::is_barefoot( remote ) );
    REQUIRE( ccb::domains::character::is_barefoot( host ) );
    const auto host_position = host.pos_abs();
    const auto remote_position = remote.pos_abs();
    explosion_handler::shockwave( tripoint_bub_ms( 61, 60, 0 ), 3, 4, 2, 8 );
    CHECK( host.pos_abs() == host_position );
    CHECK( remote.pos_abs() == remote_position );
    CHECK_FALSE( host.has_effect( efftype_id( "stunned" ) ) );
    CHECK_FALSE( remote.has_effect( efftype_id( "stunned" ) ) );
}


TEST_CASE( "owned_resonator_changes_terrain_once_and_projects_the_delta", "[mp_world_bionic]" )
{
    reload_fixture fixture;
    const override_option animations( "ANIMATIONS", "false" );
    map &here = get_map();
    avatar &host = get_avatar();
    npc &remote = fixture.remote();
    bind_feedback_player( remote, 'a', 701 );
    npc &other = spawn_npc( { 64, 62 }, "test_talker" );
    auto &observer = bind_feedback_player( other, 'b', 702 );
    const bool local = GENERATE( false, true );
    const tripoint_bub_ms origin( 60, 60, 0 );
    host.setpos( here, local ? origin : tripoint_bub_ms( 30, 30, 0 ) );
    remote.setpos( here, local ? tripoint_bub_ms( 30, 30, 0 ) : origin );
    Character &activator = local ? static_cast<Character &>( host ) : remote;
    const bionic_id id( "bio_resonator" );
    const unsigned int uid = prepare_targeted_bionic( activator, id );
    const tripoint_bub_ms door = origin + tripoint::east;
    here.ter_set( door, ter_str_id( "t_door_c" ) );
    const tripoint_abs_ms absolute = here.get_abs( door );
    cata_mp::serialize_remote_player_state( observer );
    std::string request;
    if( local ) {
        REQUIRE( activator.activate_bionic( **activator.find_bionic_by_uid( uid ) ) );
    } else {
        request = bionic_switch_request( fixture, remote, uid, id, true );
        fixture.run( remote, request );
        CHECK( fixture.reload.refresh_observers );
    }
    CHECK( activator.get_power_level() == 200_kJ - id->power_activate );
    CHECK( activator.get_moves() == 0 );
    CHECK( here.ter( door ) != ter_str_id( "t_door_c" ).id() );
    CHECK( here.passable( door ) );
    const ter_id destroyed = here.ter( door );
    if( !local ) {
        const auto rng = rng_get_engine();
        fixture.run( remote, request );
        CHECK_FALSE( fixture.reload.refresh_observers );
        CHECK( activator.get_power_level() == 200_kJ - id->power_activate );
        CHECK( here.ter( door ) == destroyed );
        CHECK( rng_get_engine() == rng );
    }
    const JsonValue state = json_loader::from_string( cata_mp::serialize_remote_player_state(
            observer ) );
    const JsonObject data = state.get_object();
    data.allow_omitted_members();
    bool found = false;
    for( const JsonValue &entry : data.get_array( "tile_changes" ) ) {
        const JsonObject tile = entry.get_object();
        tile.allow_omitted_members();
        if( tile.get_int( "x" ) == absolute.x() && tile.get_int( "y" ) == absolute.y() &&
            tile.get_int( "z" ) == absolute.z() ) {
            found = true;
            CHECK( tile.get_string( "ter" ) == destroyed.id().str() );
        }
    }
    CHECK( found );
}


TEST_CASE( "owned_magnet_preserves_item_counts_and_projects_source_and_landing",
           "[mp_world_bionic]" )
{
    reload_fixture fixture;
    const override_option animations( "ANIMATION_PROJECTILES", "false" );
    map &here = get_map();
    avatar &host = get_avatar();
    npc &remote = fixture.remote();
    bind_feedback_player( remote, 'a', 701 );
    npc &other = spawn_npc( { 64, 65 }, "test_talker" );
    auto &observer = bind_feedback_player( other, 'b', 702 );
    const bool local = GENERATE( false, true );
    const tripoint_bub_ms origin( 60, 60, 0 );
    host.setpos( here, local ? origin : tripoint_bub_ms( 30, 30, 0 ) );
    remote.setpos( here, local ? tripoint_bub_ms( 30, 30, 0 ) : origin );
    Character &activator = local ? static_cast<Character &>( host ) : remote;
    const bionic_id id( "bio_magnet" );
    const unsigned int uid = prepare_targeted_bionic( activator, id );
    const tripoint_bub_ms source = origin + tripoint( 4, 0, 0 );
    const tripoint_bub_ms landing = origin + tripoint::east;
    const tripoint_bub_ms sealed = origin + tripoint( 0, 4, 0 );
    const tripoint_bub_ms distant = origin + tripoint( 12, 0, 0 );
    here.furn_set( sealed, furn_str_id( "f_crate_c" ) );
    REQUIRE( here.has_flag( ter_furn_flag::TFLAG_SEALED, sealed ) );
    for( const auto &p : {
             source, source, sealed, distant, origin
         } ) {
        add_magnet_test_item( here, p );
    }
    const tripoint_bub_ms nonmetal = origin + tripoint( 4, 2, 0 );
    here.add_item( nonmetal, item( itype_id( "rock" ) ) );
    activator.set_wielded_item( item( itype_id( "pipe" ) ) );
    const int64_t wielded_uid = activator.get_wielded_item()->uid().get_value();
    REQUIRE( count_magnet_test_items( here, origin ) == 5 );
    cata_mp::serialize_remote_player_state( observer );
    std::string request;
    if( local ) {
        REQUIRE( activator.activate_bionic( **activator.find_bionic_by_uid( uid ) ) );
    } else {
        request = bionic_switch_request( fixture, remote, uid, id, true );
        fixture.run( remote, request );
        CHECK( fixture.reload.refresh_observers );
    }
    CHECK( activator.get_power_level() == 200_kJ - id->power_activate );
    CHECK( activator.get_moves() == 0 );
    CHECK( activator.get_wielded_item()->uid().get_value() == wielded_uid );
    CHECK( count_magnet_test_items( here, origin ) == 5 );
    for( const auto &p : {
             source, landing, sealed, distant, origin, nonmetal
         } ) {
        CHECK( here.i_at( p ).size() == 1 );
    }
    if( !local ) {
        const auto rng = rng_get_engine();
        fixture.run( remote, request );
        CHECK_FALSE( fixture.reload.refresh_observers );
        CHECK( activator.get_power_level() == 200_kJ - id->power_activate );
        CHECK( here.i_at( source ).size() == 1 );
        CHECK( here.i_at( landing ).size() == 1 );
        CHECK( count_magnet_test_items( here, origin ) == 5 );
        CHECK( rng_get_engine() == rng );
    }
    const JsonValue state = json_loader::from_string( cata_mp::serialize_remote_player_state(
            observer ) );
    const JsonObject data = state.get_object();
    data.allow_omitted_members();
    int found = 0;
    for( const JsonValue &entry : data.get_array( "tile_changes" ) ) {
        const JsonObject tile = entry.get_object();
        tile.allow_omitted_members();
        for( const auto &p : {
                 source, landing
             } ) {
            const tripoint_abs_ms absolute = here.get_abs( p );
            if( tile.get_int( "x" ) == absolute.x() && tile.get_int( "y" ) == absolute.y() &&
                tile.get_int( "z" ) == absolute.z() ) {
                ++found;
                CHECK( tile.get_array( "items" ).size() == 1 );
            }
        }
    }
    CHECK( found == 2 );
}


TEST_CASE( "magnetic_attraction_restores_unlaunched_items_when_a_hit_retires_the_operator",
           "[mp_world_bionic]" )
{
    reload_fixture fixture;
    const override_option animations( "ANIMATION_PROJECTILES", "false" );
    map &here = get_map();
    npc &remote = fixture.remote();
    bind_feedback_player( remote, 'a', 701 );
    avatar &victim = get_avatar();
    victim.setpos( here, tripoint_bub_ms( 58, 60, 0 ) );
    ccb::domains::character::set_dodges_left( victim,  0 );
    ccb::domains::character::set_free_dodges_left( victim,  0 );
    victim.set_mutation( trait_id( "HUGE" ) );
    const bionic_id id( "bio_magnet" );
    const unsigned int uid = prepare_targeted_bionic( remote, id );
    const tripoint_bub_ms origin = remote.pos_bub();
    for( int x = 52; x <= 56; ++x ) {
        add_magnet_test_item( here, tripoint_bub_ms( x, 60, 0 ) );
    }
    REQUIRE( count_magnet_test_items( here, origin ) == 5 );
    class retire_on_damage : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            character_id source;
            character_id target;
            bool retired = false;
            retire_on_damage( character_id source, character_id target ) : source( source ), target( target ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( !retired && event.type() == event_type::character_takes_damage &&
                    event.get<character_id>( "character" ) == target && event.get<int>( "damage" ) > 0 ) {
                    retired = true;
                    g->remove_npc( source );
                }
            }
    } events( remote.getID(), victim.getID() );
    fixture.run( remote, bionic_switch_request( fixture, remote, uid, id, true ) );
    REQUIRE( events.retired );
    CHECK( fixture.reload.refresh_observers );
    CHECK( count_magnet_test_items( here, origin ) == 5 );
    int returned = 0;
    for( int x = 52; x <= 56; ++x ) {
        returned += here.i_at( tripoint_bub_ms( x, 60, 0 ) ).size();
    }
    CHECK( returned > 0 );
    CHECK( returned < 5 );
}


TEST_CASE( "water_extraction_keeps_one_activation_across_containers_and_save", "[mp_bionic_water]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    avatar &host = get_avatar();
    const auto uid = prepare_targeted_bionic( who, bionic_id( "bio_water_extractor" ) );
    prepare_targeted_bionic( host, bionic_id( "bio_water_extractor" ) );
    host.set_moves( 517 );
    const auto corpse = extraction_corpse( who, 7 );
    const auto source = capture_item_source( who, corpse );
    const auto start = water_start_request( fixture, who, uid, source );
    fixture.run( who, start );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_BIONIC_WATER" ) );
    CHECK( who.get_power_level() == 180_kJ );
    fixture.run( who, start );
    CHECK( who.get_power_level() == 180_kJ );
    save_reload_activity( who );
    ccb::domains::character::process_activity( who );
    CHECK( who.get_moves() == 0 );
    CHECK( corpse->get_var( "remaining_water", -1 ) == 7 );
    who.set_moves( 100 );

    who.set_wielded_item( item( itype_id( "bottle_plastic" ) ) );
    item_location bottle = who.get_wielded_item();
    item water( itype_id( "water_clean" ), calendar::turn, 7 );
    const int capacity = ccb::domains::items::get_remaining_capacity_for_liquid( *(bottle),  water, true );
    REQUIRE( capacity > 0 );
    REQUIRE( capacity < 7 );
    unload_liquid_choice choice;
    choice.source = corpse->uid().get_value();
    choice.kind = LD_ITEM;
    choice.container = capture_item_source( who, bottle );
    const auto pour = water_choice_request( fixture, who, choice );
    fixture.run( who, pour );
    CHECK( fixture.reload.refresh_observers );
    REQUIRE_FALSE( ccb::domains::items::is_container_empty( *(bottle) ) );
    CHECK( ccb::domains::items::legacy_front( *(bottle) ).charges == capacity );
    CHECK( corpse->get_var( "remaining_water", -1 ) == 7 - capacity );
    CHECK( who.get_moves() == 0 );
    CHECK( who.get_power_level() == 180_kJ );
    const auto rng = rng_get_engine();
    fixture.run( who, pour );
    CHECK_FALSE( fixture.reload.refresh_observers );
    CHECK( rng_get_engine() == rng );
    CHECK( corpse->get_var( "remaining_water", -1 ) == 7 - capacity );
    save_reload_activity( who );

    const auto landing = who.pos_bub() + tripoint::east;
    choice.kind = LD_GROUND;
    choice.position = get_map().get_abs( landing );
    who.set_moves( 100 );
    fixture.run( who, water_choice_request( fixture, who, choice ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( corpse->get_var( "remaining_water", -1 ) == 0 );
    int spilled = 0;
    for( const item &entry : get_map().i_at( landing ) ) {
        if( entry.typeId() == itype_id( "water_clean" ) ) {
            spilled += entry.charges;
        }
    }
    CHECK( spilled == 7 - capacity );
    CHECK( who.get_power_level() == 180_kJ );
    CHECK( host.get_power_level() == 200_kJ );
    CHECK( host.get_moves() == 517 );
    CHECK_FALSE( host.mind().activity );
}


TEST_CASE( "water_extraction_cancel_refunds_only_unused_activation", "[mp_bionic_water]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    const auto uid = prepare_targeted_bionic( who, bionic_id( "bio_water_extractor" ) );
    const auto corpse = extraction_corpse( who, 4 );
    fixture.run( who, water_start_request( fixture, who, uid, capture_item_source( who, corpse ) ) );
    const bool extracted = GENERATE( false, true );
    if( extracted ) {
        who.set_wielded_item( item( itype_id( "bottle_plastic" ) ) );
        unload_liquid_choice choice;
        choice.source = corpse->uid().get_value();
        choice.kind = LD_ITEM;
        choice.container = capture_item_source( who, who.get_wielded_item() );
        fixture.run( who, water_choice_request( fixture, who, choice ) );
        REQUIRE( corpse->get_var( "remaining_water", -1 ) < 4 );
    }
    REQUIRE( who.mind().activity );
    save_reload_activity( who );
    const auto cancel = fixture.request( who, "cancel" );
    fixture.run( who, cancel );
    fixture.run( who, cancel );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.get_power_level() == ( extracted ? 180_kJ : 200_kJ ) );
    if( !extracted ) {
        CHECK( corpse->get_var( "remaining_water", -1 ) == 4 );
    }
}


TEST_CASE( "water_extraction_revalidates_corpse_and_destination_identity", "[mp_bionic_water]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    const bionic_id type( "bio_water_extractor" );
    const auto uid = prepare_targeted_bionic( who, type );
    auto corpse = extraction_corpse( who, 4 );
    const auto source = capture_item_source( who, corpse );
    fixture.run( who, water_start_request( fixture, who, uid, source ) );
    save_reload_activity( who );
    unload_liquid_choice choice;
    choice.source = source.path.front();
    choice.kind = LD_GROUND;
    choice.position = who.pos_abs();
    const std::string failure = GENERATE( "replaced_corpse", "moved", "removed_bionic",
                                          "host_container", "far_destination", "wrong_corpse", "unauthorized" );
    CAPTURE( failure );
    if( failure == "replaced_corpse" ) {
        corpse.remove_item();
        extraction_corpse( who, 4 );
    } else if( failure == "moved" ) {
        who.setpos( get_map(), who.pos_bub() + tripoint::east );
    } else if( failure == "removed_bionic" ) {
        who.remove_bionic( **who.find_bionic_by_uid( uid ) );
    } else if( failure == "host_container" ) {
        get_avatar().set_wielded_item( item( itype_id( "bottle_plastic" ) ) );
        choice.kind = LD_ITEM;
        choice.container = capture_item_source( get_avatar(), get_avatar().get_wielded_item() );
    } else if( failure == "far_destination" ) {
        choice.position += tripoint( 4, 0, 0 );
    } else if( failure == "wrong_corpse" ) {
        ++choice.source;
    }
    fixture.run( who, water_choice_request( fixture, who, choice ), failure != "unauthorized" );
    if( corpse ) {
        CHECK( corpse->get_var( "remaining_water", -1 ) == 4 );
    }
    if( who.mind().activity ) {
        fixture.run( who, fixture.request( who, "cancel" ) );
    }
    CHECK_FALSE( who.mind().activity );
    CHECK( who.get_power_level() == 200_kJ );
    for( const item &entry : get_map().i_at( get_map().get_bub( source.position ) ) ) {
        CHECK( entry.typeId() != itype_id( "water_clean" ) );
    }
}


TEST_CASE( "water_extraction_drinks_as_owner_and_survives_callback_cancellation",
           "[mp_bionic_water]" )
{
    consumption_fixture fixture;
    npc &who = fixture.remote();
    const auto uid = prepare_targeted_bionic( who, bionic_id( "bio_water_extractor" ) );
    const auto corpse = extraction_corpse( who, 4 );
    fixture.run( who, water_start_request( fixture, who, uid, capture_item_source( who, corpse ) ) );
    class cancel_on_drink : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            Character &who;
            item_location corpse;
            int count = 0;
            cancel_on_drink( Character &who, item_location corpse ) : who( who ), corpse( corpse ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( event.type() == event_type::character_consumes_item ) {
                    ++count;
                    CHECK( event.get<character_id>( "character" ) == who.getID() );
                    CHECK( corpse->get_var( "remaining_water", -1 ) == 0 );
                    who.cancel_activity();
                }
            }
    } observer( who, corpse );
    consumption_events consumption;
    const auto stomach = who.metabolism().stomach.contains();
    const auto host_stomach = get_avatar().metabolism().stomach.contains();
    unload_liquid_choice choice;
    choice.source = corpse->uid().get_value();
    choice.kind = LD_CONSUME;
    const auto request = water_choice_request( fixture, who, choice );
    fixture.run( who, request );
    REQUIRE( observer.count == 1 );
    CHECK( consumption.actors == std::vector<character_id> { who.getID() } );
    CHECK_FALSE( who.mind().activity );
    CHECK( corpse->get_var( "remaining_water", -1 ) == 3 );
    CHECK( who.get_power_level() == 180_kJ );
    CHECK( who.metabolism().stomach.contains() > stomach );
    CHECK( get_avatar().metabolism().stomach.contains() == host_stomach );
    CHECK( who.get_moves() < 100 );
    const auto rng = rng_get_engine();
    fixture.run( who, request );
    CHECK( observer.count == 1 );
    CHECK( rng_get_engine() == rng );
    CHECK( corpse->get_var( "remaining_water", -1 ) == 3 );
}


TEST_CASE( "local_water_extraction_preserves_synchronous_pour_and_cancel", "[mp_bionic_water]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    const auto uid = prepare_targeted_bionic( who, bionic_id( "bio_water_extractor" ) );
    const auto corpse = extraction_corpse( who, 4 );
    bionic_activation_choices choices;
    choices.water_corpse = capture_item_source( who, corpse );
    const bool pour = GENERATE( true, false );
    const restore_on_out_of_scope restore( test_mode_spilling_action );
    test_mode_spilling_action = pour ? test_mode_spilling_action_t::spill_all :
                                test_mode_spilling_action_t::cancel_spill;
    CHECK( who.activate_bionic( **who.find_bionic_by_uid( uid ), false, nullptr, &choices ) == pour );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.get_power_level() == ( pour ? 180_kJ : 200_kJ ) );
    CHECK( corpse->get_var( "remaining_water", -1 ) == ( pour ? 0 : 4 ) );
}


TEST_CASE( "client_water_selection_is_presentation_only_and_receives_remaining_water",
           "[mp_bionic_water]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    const bionic_id id( "bio_water_extractor" );
    const auto uid = prepare_targeted_bionic( who, id );
    const auto corpse = extraction_corpse( who, 4 );
    const auto result = fixture.run( who, water_start_request( fixture, who, uid,
        capture_item_source( who, corpse ) ) );
    avatar &local = get_avatar();
    local.setpos( get_map(), tripoint_bub_ms( 62, 60, 0 ) );
    const auto local_uid = prepare_targeted_bionic( local, id );
    const auto local_corpse = extraction_corpse( local, 5 );
    bionic_activation_choices choices;
    choices.water_corpse = capture_item_source( local, local_corpse );
    cata_mp::set_client_mode( true );
    const auto rng = rng_get_engine();
    REQUIRE( local.activate_bionic( **local.find_bionic_by_uid( local_uid ), false, nullptr,
                                    &choices ) );
    CHECK( local.get_power_level() == 200_kJ );
    CHECK( local_corpse->get_var( "remaining_water", -1 ) == 5 );
    CHECK( rng_get_engine() == rng );
    auto &view = g->multiplayer_session().client_inventory_activity;
    view.pending_request = fixture.sequence;
    REQUIRE( cata_mp::client_apply_message( result ) );
    CHECK( local.mind().activity.execution() == activity_execution::presentation );
    CHECK( view.liquid_source_uid == corpse->uid().get_value() );
    REQUIRE( view.preview );
    CHECK( view.preview->typeId() == itype_id( "water_clean" ) );
    CHECK( view.preview->charges == 4 );
    CHECK( local.get_power_level() == 180_kJ );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "water_extraction_never_duplicates_frozen_water", "[mp_bionic_water]" )
{
    consumption_fixture fixture;
    npc &who = fixture.remote();
    const auto uid = prepare_targeted_bionic( who, bionic_id( "bio_water_extractor" ) );
    auto corpse = extraction_corpse( who, 4 );
    ccb::domains::items::set_item_temperature( *(corpse),  units::from_celsius( -20 ) );
    fixture.run( who, water_start_request( fixture, who, uid, capture_item_source( who, corpse ) ) );
    const auto *actor = dynamic_cast<bionic_water_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    const auto preview = actor->preview( who );
    REQUIRE( preview );
    REQUIRE_FALSE( preview->made_of( phase_id::LIQUID ) );
    who.set_wielded_item( item( itype_id( "bottle_plastic" ) ) );
    const auto stomach = who.metabolism().stomach.contains();
    consumption_events events;
    unload_liquid_choice choice;
    choice.source = corpse->uid().get_value();
    choice.kind = GENERATE( LD_ITEM, LD_GROUND, LD_CONSUME );
    choice.container = capture_item_source( who, who.get_wielded_item() );
    choice.position = who.pos_abs();
    fixture.run( who, water_choice_request( fixture, who, choice ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.get_power_level() == 200_kJ );
    CHECK( who.get_moves() == 100 );
    CHECK( corpse->get_var( "remaining_water", -1 ) == 4 );
    CHECK( ccb::domains::items::is_container_empty( *(who.get_wielded_item()) ) );
    CHECK( who.charges_of( itype_id( "water_clean" ) ) == 0 );
    CHECK( who.metabolism().stomach.contains() == stomach );
    CHECK( events.actors.empty() );
    for( const item &entry : get_map().i_at( who.pos_bub() ) ) {
        CHECK( entry.typeId() != itype_id( "water_clean" ) );
    }
}
