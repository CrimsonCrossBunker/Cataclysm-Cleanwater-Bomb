#include "session/multiplayer/mp_internal.h"
#include "sim/session/viewport_presentation_port.h"
#include "session/multiplayer/mp_gamestate.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <exception>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/city.h"
#include "domains/items/inventory.h"
#include "domains/map/tileray.h"
#include "domains/vehicles/vehicle.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_pickup.h"
#include "sim/session/session_domain_ops.h"
#include "sim/vehicles/vehicle_ops.h"
#include "sim/world/world_runtime.h"

#include "session/multiplayer/mp_queue.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void send_post_action_state( ccb::sim::WorldRuntime &rt, server &host,
                             remote_player_session &recipient )
{
    if( !recipient.connected || recipient.detach_pending ) {
        return;
    }
    if( rt.multiplayer_session()->has_regions() ) {
        const std::string terrain = build_map_sync( rt, recipient );
        if( !terrain.empty() ) {
            host.post_send( recipient.admission, terrain + "\n" );
        }
    }
    host.post_send( recipient.admission, serialize_remote_player_state( rt, recipient ) + "\n" );
}

void send_remote_state_with_free_flag( const ccb::sim::WorldRuntime &rt,
                                       remote_player_session &recipient )
{
    if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
        std::string state = serialize_remote_player_state( rt, recipient );
        if( recipient.turn.granted_this_turn && !recipient.turn.client_acted_this_turn &&
            !state.empty() && state.back() == '}' ) {
            state.insert( state.size() - 1, ",\"free\":true" );
        }
        server->post_send( recipient.admission, state + "\n" );
    }
}

void finish_remote_world_command_sync( ccb::sim::WorldRuntime &rt,
                                       remote_player_session &recipient )
{
    if( recipient.turn.client_acted_this_turn ) {
        host_broadcast_post_action( rt );
        return;
    }
    if( const auto srv = get_active_server( *rt.multiplayer_session() ) ) {
        for( const auto &entry : rt.multiplayer_session()->remote_players ) {
            if( entry.second && entry.second.get() != &recipient ) {
                send_post_action_state( rt, *srv, *entry.second );
            }
        }
    }
    send_remote_state_with_free_flag( rt, recipient );
}

void send_inventory_activity_observers( const ccb::sim::WorldRuntime &rt,
                                        const remote_player_session &initiator )
{
    cata_mp::world_session &session = *rt.multiplayer_session();
    if( const auto server = get_active_server( session ) ) {
        const auto *patient = session.find_remote( initiator.inventory_activity.healing_patient );
        for( const auto &entry : session.remote_players ) {
            cata_mp::remote_player_session &observer = *entry.second;
            if( &observer != &initiator && observer.connected && !observer.detach_pending &&
                ( initiator.inventory_activity.refresh_observers || &observer == patient ) ) {
                server->post_send( observer.admission, serialize_remote_player_state( rt, observer,
                                   initiator.inventory_activity.changed_tiles ) + "\n" );
            }
        }
    }
}

// End the grant before taking a snapshot, so its owner receives moves=0
// for the current sequence and clears the acknowledgement guard.
void finish_remote_grant( remote_player_session &recipient, const char *action_name )
{
    recipient.turn.client_acted_this_turn = true;
    recipient.turn.remote_moves = 0;
    mp_log( std::string( "[cdda-mp] SRV-ACK: moves=0 (" ) + action_name
            + ") grant_seq=" + std::to_string( recipient.turn.grant_seq ) );
    // The host can still be polling other grants, so update its world view
    // and co-op HUD without waiting for the next simulation turn.
    ccb::sim::session::invalidate_main_ui();
}

void srv_emit_ack( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                   const char *action_name )
{
    finish_remote_grant( recipient, action_name );
    host_broadcast_post_action( rt );
}

void publish_inventory_update( const ccb::sim::WorldRuntime &rt,
                               remote_player_session &recipient )
{
    if( npc *actor = mp_remote_actor( rt, recipient ) ) {
        const std::string message = make_inventory_update( *actor, recipient.pickup );
        if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
            server->post_send( recipient.admission, message + "\n" );
        }
    }
}

Character *resolve_partner_target( const ccb::sim::WorldRuntime &rt,
                                   remote_player_session &sender, const JsonObject &message )
{
    const player_id requested( message.get_string( "target_player", "" ) );
    npc *actor = mp_remote_actor( rt, sender );
    if( !actor || !requested.valid() || requested == sender.credentials.id ) {
        return nullptr;
    }
    Character *target = nullptr;
    Character &u = rt.u();
    const world_session &session = *rt.multiplayer_session();
    const auto srv = get_active_server( session );
    const bool host_has_avatar = !is_server_mode( session ) && ( !srv || srv->host_has_avatar() );
    if( host_has_avatar && rt.session_domain_ops() != nullptr &&
        requested.str() == rt.session_domain_ops()->get_player_id_str( u ) ) {
        target = &u;
    } else {
        for( const auto &entry : session.remote_players ) {
            cata_mp::remote_player_session &other = *entry.second;
            if( other.connected && !other.detach_pending && requested == other.credentials.id ) {
                target = mp_remote_actor( rt, other );
                break;
            }
        }
    }
    if( !target || target->is_dead_state() || target->posz() != actor->posz() ||
        rl_dist( actor->pos_abs(), target->pos_abs() ) > 1 ) {
        return nullptr;
    }
    return target;
}
} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void host_broadcast_vehicle_step( ccb::sim::WorldRuntime &rt )
{
    cata_mp::world_session &session = *rt.multiplayer_session();
    if( !is_hosting( session ) || session.remote_players.empty() ) {
        return;
    }
    auto srv = get_active_server( session );
    if( !srv ) {
        return;
    }
    map &vmap = rt.current_map();
    std::string vehicles_json = "[";
    bool vfirst = true;
    for( const wrapped_vehicle &wv : vmap.get_vehicles() ) {
        vehicle *v = wv.v;
        if( !v ) {
            continue;
        }
        v->ensure_uid();
        const uint32_t nid = session.replication.entity_ids.assign( *v );
        const tripoint_abs_ms vabs = v->pos_abs();
        const int face_deg     = static_cast<int>( std::lround( to_degrees( v->face.dir() ) ) );
        const int turn_dir_deg = static_cast<int>( std::lround( to_degrees( v->turn_dir ) ) );
        if( !vfirst ) {
            vehicles_json += ',';
        }
        vfirst = false;
        vehicles_json += "{\"nid\":" + std::to_string( nid )
                         + ",\"uid\":" + std::to_string( v->uid().get_value() )
                         + ",\"x\":" + std::to_string( vabs.x() )
                         + ",\"y\":" + std::to_string( vabs.y() )
                         + ",\"z\":" + std::to_string( vabs.z() )
                         + ",\"face\":" + std::to_string( face_deg )
                         + ",\"turn_dir\":" + std::to_string( turn_dir_deg )
                         + ",\"vel\":" + std::to_string( v->velocity )
                         + ",\"cruise\":" + std::to_string( v->cruise_velocity )
                         + ",\"gear\":" + std::to_string( v->transmission_gear )
                         + ",\"manual_shift\":" + ( v->is_manual_transmission() ? "true" : "false" )
                         + ",\"engine_load\":" + format_json_double( v->engine_load )
                         + ",\"is_locked\":" + ( v->is_locked ? "true" : "false" )
                         + ",\"has_elock\":" + ( v->has_electronic_lock ? "true" : "false" )
                         + ",\"last_shift\":" + std::to_string( to_turn<int>( v->last_transmission_shift ) ) + "}";
    }
    vehicles_json += "]";
    // Suppress identical back-to-back broadcasts.  vehproceed() fires this hook
    // once per call even for stationary vehicles whose of_turn is being touched
    // by act_on_map(), which floods the client with dozens of duplicate packets
    // per host turn and stretches the grant→ack cycle to ~500ms.  Same
    // baseline-diff pattern as the cargo broadcast.
    for( const auto &entry : session.remote_players ) {
        cata_mp::remote_player_session &recipient = *entry.second;
        if( !recipient.connected || recipient.detach_pending ||
            ( session.has_regions() && &recipient_map( rt, recipient ) != &vmap ) ||
            vehicles_json == recipient.replication.last_vehicle_step_payload ) {
            continue;
        }
        recipient.replication.last_vehicle_step_payload = vehicles_json;
        srv->post_send( recipient.admission,
                        R"({"type":"vehicle_step","vehicles":)" + vehicles_json + "}\n" );
    }
}

void host_broadcast_vehicle_step( ccb::sim::WorldRuntime &rt,
                                  const ccb::sim::WorldMutationLog &mutation_log )
{
    if( ccb::sim::vehicles::collect_dirty_vehicle_uids( mutation_log ).empty() ) {
        return;
    }
    host_broadcast_vehicle_step( rt );
}

namespace
{
void process_single_mp_event( ccb::sim::WorldRuntime &rt, cata_mp::world_session &session,
                              const mp_event &event, std::set<uint64_t> &acted_peers,
                              bool state_sync )
{
    remote_player_session *recipient = session.find_remote( event.admission );
    if( event.evt_type != mp_event::type::connect && !recipient ) {
        return;
    }
    if( event.evt_type == mp_event::type::action ) {
        mp_log( "[cdda-mp] process_mp_events: " + event.data.substr( 0, 60 ) );
    }
    switch( event.evt_type ) {
        case mp_event::type::connect:
            if( event.admission.active() ) {
                try {
                    spawn_remote_player( rt, event.display_name, event.admission, event.player );
                } catch( const std::exception & ) {
                    if( const auto server = get_active_server( session ) ) {
                        server->post_reject_code(
                            event.admission, reject_code::invalid_credentials,
                            "Could not restore player identity; host must check the saved character" );
                    }
                    ccb::sim::messages::push(
                        &rt, m_bad,
                        _( "Multiplayer join rejected: identity, saved character, or legacy association failed.  No saved character was replaced." ) );
                }
            }
            break;
        case mp_event::type::disconnect:
            remove_remote_player( rt, *recipient );
            break;
        case mp_event::type::action:
            handle_remote_action( rt, *recipient, event.display_name, event.data );
            if( !state_sync ) {
                acted_peers.insert( event.admission.peer_id() );
            }
            break;
    }
    refresh_resident_regions( rt );
}
} // namespace

void host_broadcast_post_action( ccb::sim::WorldRuntime &rt )
{
    cata_mp::world_session &session = *rt.multiplayer_session();
    if( const auto srv = get_active_server( session ) ) {
        for( const auto &entry : session.remote_players ) {
            send_post_action_state( rt, *srv, *entry.second );
        }
    }
}

void process_mp_events( ccb::sim::WorldRuntime &rt )
{
    cata_mp::world_session &session = *rt.multiplayer_session();
    map &here = rt.current_map();
    if( session.refreshing_regions ||
        ( is_hosting( session ) && here.world() != nullptr && !here.is_reality_bubble() ) ) {
        return;
    }
    mp_start_pending_host( rt );
    mp_drain_pending_omsync( rt );
    mp_world_marker_update( rt );
    refresh_resident_regions( rt );

    mp_event event;
    std::set<uint64_t> acted_peers;
    bool state_sync = false;
    size_t drained_events = 0;
    size_t drained_bytes = 0;
    constexpr size_t max_drain_events = 64;
    constexpr size_t max_drain_bytes = 1024 * 1024;
    const auto can_drain = [&]( const mp_event & queued ) {
        if( drained_events >= max_drain_events ||
            ( drained_events > 0 &&
              queued.data.size() > max_drain_bytes - std::min( drained_bytes, max_drain_bytes ) ) ) {
            return false;
        }
        state_sync = false;
        if( queued.evt_type != mp_event::type::action ||
            !session.accepts_remote_event( queued.admission ) ) {
            return true;
        }
        state_sync = is_state_sync_message( queued.data );
        return acted_peers.count( queued.admission.peer_id() ) == 0 || state_sync;
    };
    while( get_mp_queue( session ).pop_if( event, can_drain ) ) {
        ++drained_events;
        drained_bytes += event.data.size();
        process_single_mp_event( rt, session, event, acted_peers, state_sync );
    }
}

void process_session_turn( ccb::sim::WorldRuntime &rt )
{
    process_mp_events( rt );

    cata_mp::world_session &session = *rt.multiplayer_session();
    if( is_client_mode( session ) ) {
        client_process_incoming( rt );
    }

    if( is_hosting( session ) ) {
        grant_client_turn( rt );
    }

    if( !is_server_mode( session ) && ( is_client_mode( session ) || is_host_mode( session ) ) ) {
        ccb::sim::session::ensure_mp_hud();
    }
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
