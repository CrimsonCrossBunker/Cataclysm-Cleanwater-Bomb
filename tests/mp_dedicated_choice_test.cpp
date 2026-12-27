#include "cata_catch.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

#include "avatar.h"
#include "activities/actor_defs_tools_medical.h"
#include "domains/character/bionics.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_control.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_command_handlers.h"
#include "domains/game/worldfactory.h"
#include "domains/items/item_location.h"
#include "domains/map/current_map.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/npc/npc.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "mp_test_helpers.h"
#include "player_helpers.h"
#include "protocol/command.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_client_sync_api.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_queue.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_session_state_api.h"
#include "session/multiplayer/mp_turn_sync_api.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/world/choice_session.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_runtime.h"

namespace
{

std::string make_player_create_packet( const std::string &name )
{
    const restore_on_out_of_scope restore_name( get_avatar().identity().name );
    get_avatar().identity().name = name;
    std::ostringstream out;
    JsonOut json( out );
    json.start_object();
    json.member( "action", "player_create" );
    json.member( "player_state" );
    ccb::domains::character::store_player_state( get_avatar(), json );
    json.end_object();
    return out.str();
}

cata_mp::peer_admission spawn_peer( cata_mp::world_session &session, uint64_t peer_id,
                                    const cata_mp::player_credentials &creds,
                                    const std::string &name )
{
    const auto admission = cata_mp::peer_admission::create( peer_id );
    REQUIRE( cata_mp::get_mp_queue().push( {
        cata_mp::mp_event::type::connect, name, "", admission, creds
    } ) );
    cata_mp::process_mp_events();
    REQUIRE( cata_mp::get_mp_queue().push( {
        cata_mp::mp_event::type::action, name, make_player_create_packet( name ), admission
    } ) );
    cata_mp::process_mp_events();
    REQUIRE( session.find_remote( admission ) != nullptr );
    return admission;
}

void push_peer_action( const cata_mp::peer_admission &admission, const std::string &name,
                       const std::string &pkt )
{
    REQUIRE( cata_mp::get_mp_queue().push( {
        cata_mp::mp_event::type::action, name, pkt, admission
    } ) );
    cata_mp::process_mp_events();
}

cata_mp::peer_admission init_choice_peer( cata_mp::world_session &session, uint64_t peer_id,
        const cata_mp::player_credentials &cred, const std::string &name, uint32_t grant_seq )
{
    clear_avatar();
    clear_map_without_vision();
    session.reset();
    session.server_mode = true;
    session.host_mode = true;
    const auto admission = spawn_peer( session, peer_id, cred, name );
    auto *peer = session.find_remote( admission );
    REQUIRE( peer != nullptr );
    peer->turn.grant_seq = grant_seq;
    peer->turn.granted_this_turn = true;
    peer->turn.client_acted_this_turn = false;
    peer->turn.remote_moves = 100;
    return admission;
}

void cleanup_choice_peer( cata_mp::world_session &session, const cata_mp::player_credentials &cred )
{
    ccb::domains::game::register_default_world_commands( g->runtime() );
    session.reset();
    clear_npcs();
    get_creature_tracker().clear();
    cata_mp::get_mp_queue().clear();
    remove_file( PATH_INFO::world_base_save_path() / ( "mp_actor_" + cred.id.str() + ".json" ) );
    remove_file( PATH_INFO::world_base_save_path() / "mp_npc_cleanup.json" );
}

std::string make_world_command_pkt( uint32_t grant_seq, uint64_t action_seq,
                                    const ccb::protocol::WorldCommand &cmd )
{
    return std::string( R"({"type":"action","action":"world_command","grant_seq":)" ) +
           std::to_string( grant_seq ) + R"(,"action_seq":)" + std::to_string( action_seq ) +
           R"(,"command":)" + ccb::protocol::to_json( cmd ) + "}";
}

void bind_two_tick_wait_hooks( cata_mp::world_session &session, int &wait_ticks )
{
    auto should_abort = [&wait_ticks]() {
        return wait_ticks >= 2;
    };
    auto on_tick = [&wait_ticks]() {
        ++wait_ticks;
    };
    cata_mp::mp_set_host_wait_hooks( session, { should_abort, on_tick } );
}

} // namespace

TEST_CASE( "mp_server_mode_host_has_no_avatar_and_nonblocking_restore",
           "[multiplayer][dedicated_server][mp_dedicated_choice][regression]" )
{
    clear_avatar();
    clear_map_without_vision();
    auto &session = g->multiplayer_session();
    session.reset();
    const cata_mp::player_credentials cred_a{
        cata_mp::player_id( std::string( 32, 'a' ) ), std::string( 64, '1' )
    };
    const cata_mp::player_credentials cred_b{
        cata_mp::player_id( std::string( 32, 'b' ) ), std::string( 64, '2' )
    };
    const auto record_a = PATH_INFO::world_base_save_path() / ( "mp_actor_" + cred_a.id.str() +
                          ".json" );
    const auto record_b = PATH_INFO::world_base_save_path() / ( "mp_actor_" + cred_b.id.str() +
                          ".json" );
    const auto legacy_file = PATH_INFO::world_base_save_path() / "mp_player_legacy_test.json";
    const auto cleanup_file = PATH_INFO::world_base_save_path() / "mp_npc_cleanup.json";
    const on_out_of_scope cleanup( [&]() {
        session.reset();
        clear_npcs();
        get_creature_tracker().clear();
        cata_mp::get_mp_queue().clear();
        remove_file( record_a );
        remove_file( record_b );
        remove_file( legacy_file );
        remove_file( cleanup_file );
    } );

    REQUIRE( cata_mp::mp_request_host_session(
                 session, 0, "", "test-ver", 4, "127.0.0.1", false, { "ccb" } ) );
    CHECK( cata_mp::is_server_mode( session ) );
    REQUIRE( session.pending_host_start.has_value() );
    CHECK_FALSE( session.pending_host_start->host_has_avatar );
    session.pending_host_start.reset();

    write_to_file( legacy_file, []( std::ostream & os ) {
        os << R"({"id":999999,"name":"Legacy"})";
    } );
    const auto restored = ccb::internal::mp_split::mp_restore_player_record( g->runtime(), cred_a );
    CHECK_FALSE( restored.has_value() );

    const auto adm_a = spawn_peer( session, 901, cred_a, "DedicatedAlpha" );
    const auto adm_b = spawn_peer( session, 902, cred_b, "DedicatedBeta" );
    auto *peer_a = session.find_remote( adm_a );
    REQUIRE( peer_a != nullptr );
    const auto roster = cata_mp::mp_get_roster_snapshot( session );
    REQUIRE( roster.size() == 2 );
    for( const auto &entry : roster ) {
        CHECK_FALSE( entry.is_host );
    }
    const std::string wire = cata_mp::serialize_remote_player_state( g->runtime(), *peer_a );
    const JsonValue parsed = json_loader::from_string( wire );
    const JsonObject state_obj = parsed.get_object();
    state_obj.allow_omitted_members();
    CHECK_FALSE( state_obj.get_bool( "host_has_avatar", true ) );
    CHECK( state_obj.get_string( "host_player", "x" ).empty() );
    CHECK( state_obj.get_int( "host_actor_id", 0 ) == -1 );
    CHECK_FALSE( state_obj.has_member( "host_pos" ) );
    CHECK( state_obj.get_array( "players" ).size() == 1 );
    ( void )adm_b;
}

TEST_CASE( "mp_action_seq_deduplication_and_stripped_client_choices",
           "[multiplayer][dedicated_server][mp_dedicated_choice][command_dispatcher][regression]" )
{
    auto &session = g->multiplayer_session();
    const cata_mp::player_credentials cred{
        cata_mp::player_id( std::string( 32, 'c' ) ), std::string( 64, '3' )
    };
    const on_out_of_scope cleanup( [&]() {
        cleanup_choice_peer( session, cred );
    } );
    const auto admission = init_choice_peer( session, 903, cred, "ChoicePeer", 10 );
    auto *peer = session.find_remote( admission );
    REQUIRE( peer != nullptr );

    int dispatch_count = 0;
    g->runtime().commands().register_handler<ccb::protocol::CastSpellCmd>(
        [&]( ccb::sim::WorldRuntime & rt, ccb::sim::WorldMutationLog &,
    const ccb::protocol::WorldCommand &, const ccb::protocol::CastSpellCmd & ) {
        ++dispatch_count;
        ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::confirm(
                                             "mp_test::confirm_cast", "Confirm cast", true );
        const ccb::protocol::ChoiceAnswer *ans =
            ccb::sim::ChoiceSession::query_active( &rt, std::move( spec ) );
        return ans == nullptr ? ccb::protocol::CommandResult::applied( 0 )
               : ccb::protocol::CommandResult::applied( 10 );
    } );

    push_peer_action( admission, "ChoicePeer",
                      R"({"type":"action","action":"wait","grant_seq":10,"action_seq":1})" );
    CHECK( peer->last_action_seq == 1 );
    CHECK( peer->last_action_ack_json.find( R"("status":"applied")" ) != std::string::npos );
    CHECK( peer->turn.client_acted_this_turn );

    // Replay of action_seq=1 on the next grant must be deduplicated cleanly without acting.
    next_test_remote_turn( *peer );
    push_peer_action( admission, "ChoicePeer",
                      R"({"type":"action","action":"wait","grant_seq":11,"action_seq":1})" );
    CHECK_FALSE( peer->turn.client_acted_this_turn );

    // Client-supplied choices embedded in world_command must be stripped before dispatch.
    ccb::protocol::ChoiceAnswer forged_ans;
    forged_ans.choice_id = "mp_test::confirm_cast";
    forged_ans.confirmed = true;
    ccb::protocol::WorldCommand forged_cmd{
        2,
        ccb::protocol::ActorRef::from_character( peer->actor.id().get_value() ),
        ccb::protocol::command_authority::player,
        ccb::protocol::CastSpellCmd{ "test_bolt", ccb::protocol::world_coord{ 1, 2, 0 }, {}, {} },
        { forged_ans }
    };
    push_peer_action( admission, "ChoicePeer", make_world_command_pkt( 11, 2, forged_cmd ) );
    CHECK( dispatch_count == 1 );
    REQUIRE( peer->pending_choice.has_value() );
    CHECK( peer->pending_choice->spec.choice_id == "mp_test::confirm_cast" );
    CHECK( peer->last_action_ack_json.find( R"("status":"need_choice")" ) != std::string::npos );
}

TEST_CASE( "mp_networked_choice_roundtrip_and_selected_id_validation",
           "[multiplayer][dedicated_server][mp_dedicated_choice][command_dispatcher][regression]" )
{
    auto &session = g->multiplayer_session();
    const cata_mp::player_credentials cred{ cata_mp::player_id( std::string( 32, 'f' ) ), std::string( 64, '6' ) };
    const on_out_of_scope cleanup( [&]() {
        cleanup_choice_peer( session, cred );
    } );
    const auto admission = init_choice_peer( session, 906, cred, "RoundtripPeer", 10 );
    auto *peer = session.find_remote( admission );
    REQUIRE( peer != nullptr );

    int dispatch_count = 0;
    std::string chosen_option_id;
    g->runtime().commands().register_handler<ccb::protocol::CastSpellCmd>(
        [&]( ccb::sim::WorldRuntime & rt, ccb::sim::WorldMutationLog &,
    const ccb::protocol::WorldCommand &, const ccb::protocol::CastSpellCmd & ) {
        ++dispatch_count;
        ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::select_one(
        "mp_test::spell_mode", "Choose mode", {
            ccb::protocol::ChoiceOption{ "bolt", "Bolt", true },
            ccb::protocol::ChoiceOption{ "disabled_opt", "Disabled", false }
        }, true );
        const ccb::protocol::ChoiceAnswer *ans =
            ccb::sim::ChoiceSession::query_active( &rt, std::move( spec ) );
        if( ans == nullptr ) {
            return ccb::protocol::CommandResult::applied( 0 );
        }
        chosen_option_id = ans->selected_id;
        return ccb::protocol::CommandResult::applied( 15 );
    } );

    const ccb::protocol::WorldCommand spell_cmd{
        2,
        ccb::protocol::ActorRef::from_character( peer->actor.id().get_value() ),
        ccb::protocol::command_authority::player,
        ccb::protocol::CastSpellCmd{ "test_bolt", ccb::protocol::world_coord{ 1, 2, 0 }, {}, {} }
    };
    push_peer_action( admission, "RoundtripPeer", make_world_command_pkt( 10, 2, spell_cmd ) );
    REQUIRE( peer->pending_choice.has_value() );
    const uint64_t req_seq = peer->pending_choice->request_seq;

    // Disabled option and selected_id mismatch on select_one must both be rejected.
    for( const auto &[idx, sid] : std::vector<std::pair<int, std::string>> {
    { 1, "disabled_opt" }, { 0, "wrong_id" }
} ) {
        ccb::protocol::ChoiceAnswer bad;
        bad.choice_id = "mp_test::spell_mode";
        bad.selected_index = idx;
        bad.selected_id = sid;
        push_peer_action( admission, "RoundtripPeer", cata_mp::serialize_choice_response( req_seq, bad ) );
        REQUIRE( peer->pending_choice.has_value() );
        CHECK( peer->last_action_ack_json.find( R"("reason":"invalid_choice_option")" ) !=
               std::string::npos );
        CHECK( dispatch_count == 1 );
    }

    // Real client try_apply_choice_request_msg -> serialize_choice_response -> host round-trip.
    const std::string wire_req = cata_mp::serialize_choice_request( req_seq,
                                 peer->pending_choice->spec );
    ccb::protocol::ChoiceAnswer resolved;
    session.host_mode = false;
    session.server_mode = false;
    cata_mp::set_client_mode( session, true );
    session.client_choice_resolver = [&]( const ccb::protocol::ChoiceSpec & spec ) {
        resolved.choice_id = spec.choice_id;
        resolved.selected_index = 0;
        resolved.selected_id = spec.options.front().id;
        return resolved;
    };
    CHECK( cata_mp::client_apply_message( g->runtime(), wire_req ) );
    session.client_choice_resolver = nullptr;
    cata_mp::set_client_mode( session, false );
    session.server_mode = true;
    session.host_mode = true;

    push_peer_action( admission, "RoundtripPeer", cata_mp::serialize_choice_response( req_seq,
                      resolved ) );
    CHECK( dispatch_count == 2 );
    CHECK( chosen_option_id == "bolt" );
    CHECK_FALSE( peer->pending_choice.has_value() );
    CHECK( peer->last_action_ack_json.find( R"("status":"applied")" ) != std::string::npos );
}

TEST_CASE( "mp_inventory_activity_need_choice_reverts_request_and_replays",
           "[multiplayer][dedicated_server][mp_dedicated_choice][regression]" )
{
    auto &session = g->multiplayer_session();
    const cata_mp::player_credentials cred{
        cata_mp::player_id( std::string( 32, '0' ) ), std::string( 64, '7' )
    };
    const on_out_of_scope cleanup( [&]() {
        cleanup_choice_peer( session, cred );
    } );
    const auto admission = init_choice_peer( session, 907, cred, "InvChoicePeer", 10 );
    auto *peer = session.find_remote( admission );
    REQUIRE( peer != nullptr );

    npc *remote = ccb::internal::mp_split::mp_remote_actor( g->runtime(), *peer );
    REQUIRE( remote != nullptr );

    // Direct Blocker 1 guard: pending ChoiceSession reverts state.last_request on exit.
    {
        ccb::sim::ChoiceSession cs;
        cs.request_choice( ccb::protocol::ChoiceSpec::confirm( "inv::direct", "Direct", true ) );
        const ccb::sim::ScopedChoiceSession bind_cs( g->runtime(), &cs );
        JsonValue jv = json_loader::from_string( R"({"operation":"nop","request":1})" );
        jv.bind_world( &g->runtime() );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        cata_mp::execute_inventory_activity_request(
            *remote, get_map(), jo, peer->inventory_activity, peer->pickup, true );
        CHECK( peer->inventory_activity.last_request == 0 );
    }

    int inv_dispatches = 0;
    g->runtime().commands().register_handler<ccb::protocol::InventoryActivityCmd>(
        [&]( ccb::sim::WorldRuntime & rt, ccb::sim::WorldMutationLog &,
    const ccb::protocol::WorldCommand &, const ccb::protocol::InventoryActivityCmd & inv ) {
        ++inv_dispatches;
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                    &rt, ccb::protocol::ChoiceSpec::confirm( "mp_test::inv_wait", "Confirm wait?", true ) );
        if( ans == nullptr ) {
            return ccb::protocol::CommandResult::applied( 0 );
        }
        JsonValue jv = json_loader::from_string( inv.raw_request_json );
        jv.bind_world( &rt );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        auto *ctx = ccb::sim::active_world_command_exec_context( rt );
        REQUIRE( ctx != nullptr );
        ctx->raw_response = cata_mp::execute_inventory_activity_request(
                                *ctx->actor_override, rt.current_map(), jo,
                                *ctx->inventory_activity_state, *ctx->pickup_state, ctx->authorized );
        return ccb::protocol::CommandResult::applied( 0 );
    } );

    std::ostringstream pos_stream;
    JsonOut pos_out( pos_stream );
    remote->pos_abs().serialize( pos_out );
    const std::string inv_pkt =
        R"({"type":"action","action":"inventory_activity","operation":"start","request":1,"activity":"wait","inventory_revision":)"
        +
        std::to_string( peer->pickup.revision ) +
        R"(,"grant_seq":10,"action_seq":4,"kind":"wait","wait":{"origin":)" +
        pos_stream.str() + R"(,"target":"duration","duration":"20 seconds","alarm":false}})";
    push_peer_action( admission, "InvChoicePeer", inv_pkt );
    CHECK( inv_dispatches == 1 );
    REQUIRE( peer->pending_choice.has_value() );
    CHECK( peer->pending_choice->is_inventory_activity );
    CHECK( peer->inventory_activity.last_request == 0 );
    CHECK( peer->last_action_ack_json.find( R"("status":"need_choice")" ) != std::string::npos );

    ccb::protocol::ChoiceAnswer confirm_ans;
    confirm_ans.choice_id = "mp_test::inv_wait";
    confirm_ans.confirmed = true;
    push_peer_action( admission, "InvChoicePeer",
                      cata_mp::serialize_choice_response( peer->pending_choice->request_seq, confirm_ans ) );
    CHECK( inv_dispatches == 2 );
    CHECK_FALSE( peer->pending_choice.has_value() );
    CHECK( peer->inventory_activity.last_request == 1 );
    CHECK( cata_mp::owns_inventory_activity( *remote ) );
    CHECK( peer->last_action_ack_json.find( R"("status":"applied")" ) != std::string::npos );
}

TEST_CASE( "mp_rejected_and_partial_move_free_flag_restores_client_moves",
           "[multiplayer][dedicated_server][mp_dedicated_choice][regression]" )
{
    auto &session = g->multiplayer_session();
    const cata_mp::player_credentials cred{ cata_mp::player_id( std::string( 32, '1' ) ), std::string( 64, '8' ) };
    const on_out_of_scope cleanup( [&]() {
        cleanup_choice_peer( session, cred );
    } );
    const auto admission = init_choice_peer( session, 908, cred, "FreeFlagPeer", 10 );
    auto *peer = session.find_remote( admission );
    REQUIRE( peer != nullptr );

    int mode = 0; // 0=reject, 1=partial move (25), 2=cancelled zero-cost choice
    g->runtime().commands().register_handler<ccb::protocol::CastSpellCmd>(
        [&]( ccb::sim::WorldRuntime & rt, ccb::sim::WorldMutationLog &,
    const ccb::protocol::WorldCommand &, const ccb::protocol::CastSpellCmd & ) {
        if( mode == 0 ) {
            return ccb::protocol::CommandResult::rejected( "blocked", "Cannot cast" );
        }
        if( mode == 1 ) {
            ccb::internal::mp_split::mp_remote_actor( rt, *peer )->mod_moves( -25 );
            return ccb::protocol::CommandResult::applied( 25 );
        }
        const auto *ans = ccb::sim::ChoiceSession::query_active(
                              &rt, ccb::protocol::ChoiceSpec::confirm( "mp_test::cancel_free", "Cancel?", true ) );
        return ans == nullptr || ans->cancelled ? ccb::protocol::CommandResult::applied( 0 )
               : ccb::protocol::CommandResult::applied( 10 );
    } );

    const ccb::protocol::WorldCommand cmd{ 1, ccb::protocol::ActorRef::from_character( peer->actor.id().get_value() ),
                                           ccb::protocol::command_authority::player,
                                           ccb::protocol::CastSpellCmd{ "test_bolt", ccb::protocol::world_coord{ 1, 2, 0 }, {}, {} } };
    push_peer_action( admission, "FreeFlagPeer", make_world_command_pkt( 10, 1, cmd ) );
    CHECK( peer->last_action_ack_json.find( R"("status":"rejected")" ) != std::string::npos );
    CHECK( peer->turn.remote_moves == 100 );
    CHECK_FALSE( peer->turn.client_acted_this_turn );

    mode = 1;
    push_peer_action( admission, "FreeFlagPeer", make_world_command_pkt( 10, 2, cmd ) );
    CHECK( peer->turn.remote_moves == 75 );
    CHECK_FALSE( peer->turn.client_acted_this_turn );

    mode = 2;
    push_peer_action( admission, "FreeFlagPeer", make_world_command_pkt( 10, 3, cmd ) );
    REQUIRE( peer->pending_choice.has_value() );
    ccb::protocol::ChoiceAnswer cancel_ans;
    cancel_ans.choice_id = "mp_test::cancel_free";
    cancel_ans.cancelled = true;
    push_peer_action( admission, "FreeFlagPeer", cata_mp::serialize_choice_response(
                          peer->pending_choice->request_seq, cancel_ans ) );
    CHECK( peer->turn.remote_moves == 75 );
    CHECK_FALSE( peer->turn.client_acted_this_turn );

    session.host_mode = false;
    session.server_mode = false;
    cata_mp::set_client_mode( session, true );
    session.client_turn.client_last_grant_seq = 10;
    session.client_turn.client_waiting_for_ack = true;
    session.client_inventory_activity.active = true;
    session.client_inventory_activity.pending_request = 4;
    get_avatar().set_moves( 0 );
    CHECK( cata_mp::client_apply_message(
               g->runtime(),
               R"({"type":"action_ack","action_seq":1,"status":"rejected","reason":"Cannot cast"})" ) );
    CHECK_FALSE( session.client_turn.client_waiting_for_ack );
    CHECK( session.client_inventory_activity.pending_request == 0 );
    CHECK_FALSE( session.client_inventory_activity.active );

    session.client_turn.client_waiting_for_ack = true;
    CHECK( cata_mp::client_apply_message( g->runtime(),
                                          R"({"type":"state","grant_seq":10,"moves":75})" ) );
    CHECK( get_avatar().get_moves() == 0 );
    CHECK( cata_mp::client_apply_message( g->runtime(),
                                          R"({"type":"state","grant_seq":10,"moves":75,"free":true})" ) );
    CHECK_FALSE( session.client_turn.client_waiting_for_ack );
    CHECK( get_avatar().get_moves() == 75 );
}

TEST_CASE( "mp_awaiting_character_wait_and_client_bionic_filtering",
           "[multiplayer][dedicated_server][mp_dedicated_choice][regression]" )
{
    auto &session = g->multiplayer_session();
    const cata_mp::player_credentials cred{
        cata_mp::player_id( std::string( 32, '2' ) ), std::string( 64, '9' )
    };
    const on_out_of_scope cleanup( [&]() {
        cleanup_choice_peer( session, cred );
    } );
    clear_avatar();
    clear_map_without_vision();
    session.reset();
    REQUIRE( cata_mp::mp_request_host_session(
                 session, 0, "", "test-ver", 4, "127.0.0.1", false, { "ccb" } ) );
    ccb::internal::mp_split::mp_start_pending_host( g->runtime() );
    REQUIRE( cata_mp::is_hosting( session ) );

    const auto adm = cata_mp::peer_admission::create( 909 );
    REQUIRE( cata_mp::get_mp_queue().push( {
        cata_mp::mp_event::type::connect, "WaitPeer", "", adm, cred
    } ) );
    cata_mp::process_mp_events();
    REQUIRE( session.find_remote( adm ) != nullptr );
    REQUIRE( session.find_remote( adm )->awaiting_character );

    int wait_ticks = 0;
    bind_two_tick_wait_hooks( session, wait_ticks );
    cata_mp::wait_for_client_action( g->runtime() );
    CHECK( wait_ticks >= 2 );
    CHECK_FALSE( session.host_waiting_for_clients );
    session.hosting.stop();

    session.host_mode = false;
    session.server_mode = false;
    cata_mp::set_client_mode( session, true );
    session.next_action_seq = 5;
    get_avatar().set_moves( 100 );
    const bionic passive_bio( bionic_id( "test_bio_purifier" ), 'a', 77 );
    const std::optional<bool> bio_res = cata_mp::client_activate_bionic( g->runtime(), passive_bio );
    REQUIRE( bio_res.has_value() );
    CHECK_FALSE( *bio_res );
    CHECK( session.next_action_seq == 5 );
    CHECK( get_avatar().get_moves() == 100 );

    REQUIRE( ccb::internal::mp_split::begin_client_inventory_activity(
                 g->runtime(),
                 player_activity( invoke_item_activity_actor( item_location(), std::string() ) ) ) );
    ccb::internal::mp_split::send_inventory_activity( g->runtime(), "start", []( JsonOut & out ) {
        out.member( "kind", "wait" );
    } );
    CHECK( session.next_action_seq == 6 );
    CHECK( session.client_inventory_activity.pending_request == 1 );
    CHECK( get_avatar().get_moves() == 0 );
}

TEST_CASE( "mp_server_wait_hooks_kick_peer_and_shutdown_session",
           "[multiplayer][dedicated_server][mp_dedicated_choice][regression]" )
{
    auto &session = g->multiplayer_session();
    const cata_mp::player_credentials cred_a{
        cata_mp::player_id( std::string( 32, 'd' ) ), std::string( 64, '4' )
    };
    const cata_mp::player_credentials cred_b{
        cata_mp::player_id( std::string( 32, 'e' ) ), std::string( 64, '5' )
    };
    const auto record_b = PATH_INFO::world_base_save_path() / ( "mp_actor_" + cred_b.id.str() +
                          ".json" );
    const on_out_of_scope cleanup( [&]() {
        cleanup_choice_peer( session, cred_a );
        remove_file( record_b );
    } );
    const auto adm_a = init_choice_peer( session, 904, cred_a, "HookPeerA", 1 );
    const auto adm_b = spawn_peer( session, 905, cred_b, "HookPeerB" );

    int wait_ticks = 0;
    bind_two_tick_wait_hooks( session, wait_ticks );
    cata_mp::wait_for_client_action( g->runtime() );
    CHECK( wait_ticks >= 2 );
    CHECK_FALSE( session.host_waiting_for_clients );

    CHECK( cata_mp::mp_server_kick_peer( g->runtime(), adm_a.peer_id(), "Admin kick" ) );
    CHECK( session.find_remote( adm_a ) == nullptr );
    CHECK_FALSE( g->player_controls().is_reserved( cred_a.id ) );
    CHECK( session.find_remote( adm_b ) != nullptr );

    CHECK( cata_mp::mp_shutdown_host_session( g->runtime(), "Test shutdown" ) );
    CHECK( session.remote_players.empty() );
    CHECK_FALSE( cata_mp::is_hosting( session ) );
    CHECK( file_exist( record_b ) );
}
