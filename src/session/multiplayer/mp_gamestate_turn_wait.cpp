#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_gamestate.h"

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "activities/player_activity.h"
#include "domains/character/character.h"
#include "domains/game/do_turn.h"
#include "session/multiplayer/mp_queue.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/session/session_domain_ops.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_runtime.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;

void enforce_peer_wait_timeouts( ccb::sim::WorldRuntime &rt, world_session &session )
{
    if( !is_server_mode( session ) ) {
        return;
    }
    constexpr auto kPeerTurnTimeout = std::chrono::seconds( 120 );
    const auto now = std::chrono::steady_clock::now();
    std::vector<uint64_t> timed_out;
    for( const auto &entry : session.remote_players ) {
        const remote_player_session &peer = *entry.second;
        if( !peer.connected || peer.detach_pending ) {
            continue;
        }
        const bool pending_turn = peer.turn.granted_this_turn && !peer.turn.client_acted_this_turn;
        if( ( pending_turn || peer.pending_choice.has_value() ) &&
            peer.wait_started_at != std::chrono::steady_clock::time_point{} &&
            now - peer.wait_started_at > kPeerTurnTimeout ) {
            timed_out.push_back( entry.first );
        }
    }
    for( uint64_t peer_id : timed_out ) {
        mp_server_kick_peer( rt, peer_id, "Timed out waiting for client turn" );
    }
}

bool server_should_wait( const world_session &session )
{
    if( remote_turns_pending( session ) ) {
        return true;
    }
    if( !is_server_mode( session ) || !is_hosting( session ) ) {
        return false;
    }
    for( const auto &entry : session.remote_players ) {
        const remote_player_session *peer = entry.second.get();
        if( peer != nullptr && peer->connected && !peer->detach_pending &&
            !peer->awaiting_character ) {
            return false;
        }
    }
    return true;
}

void pump_host_wait_ui( ccb::sim::WorldRuntime &rt, world_session &session,
                        std::string &previous_activity )
{
    const std::string activity = rt.u().mind().activity ?
                                 rt.u().mind().activity.id().str() : "";
    if( activity != previous_activity ) {
        host_broadcast_post_action( rt );
        previous_activity = activity;
    }
    ccb::sim::session::pump_input_events();
    handle_key_blocking_activity( 16 );
    ccb::sim::session::ensure_mp_hud();
    ccb::sim::session::pump_input_events();
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    if( std::chrono::duration_cast<std::chrono::milliseconds>(
            now - session.presentation.last_redraw ).count() > 100 ) {
        ccb::sim::session::redraw_viewport();
        session.presentation.last_redraw = now;
    }
}
} // namespace

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void wait_for_client_action( ccb::sim::WorldRuntime &rt )
{
    process_mp_events( rt );
    world_session &session = *rt.multiplayer_session();
    if( !server_should_wait( session ) ) {
        return;
    }
    session.host_waiting_for_clients = true;
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    const bool server_mode = is_server_mode( session );
    std::string previous_activity = !server_mode && rt.u().mind().activity
                                    ? rt.u().mind().activity.id().str() : "";
    const auto *ops = rt.session_domain_ops();
    const auto srv = get_active_server( session );
    const server_wait_hooks hooks = srv ? srv->wait_hooks() : session.hosting.wait_hooks();
    while( ( ops == nullptr || !ops->is_quitting( rt ) ) && server_should_wait( session ) ) {
        if( hooks.should_abort && hooks.should_abort() ) {
            break;
        }
        get_mp_queue( session ).wait_for_event( std::chrono::milliseconds( 16 ) );
        if( hooks.on_wait_tick ) {
            hooks.on_wait_tick();
        }
        if( hooks.should_abort && hooks.should_abort() ) {
            break;
        }
        process_mp_events( rt );
        enforce_peer_wait_timeouts( rt, session );
        if( !server_should_wait( session ) ) {
            break;
        }
        if( !server_mode ) {
            pump_host_wait_ui( rt, session, previous_activity );
        }
    }
    session.host_waiting_for_clients = false;
    session.host_wait_elapsed_ms = static_cast<int>(
                                       std::chrono::duration_cast<std::chrono::milliseconds>(
                                           std::chrono::steady_clock::now() - start ).count() );
    if( !server_mode ) {
        ccb::sim::session::invalidate_main_ui();
        ccb::sim::session::redraw_viewport();
    }
}

} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
