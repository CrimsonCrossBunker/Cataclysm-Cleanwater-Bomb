#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_log.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>

#include "domains/systems/json.h"
#include "session/multiplayer/mp_queue.h"

namespace cata_mp
{
namespace
{
using clock = std::chrono::steady_clock;
constexpr auto reject_flush_delay = std::chrono::milliseconds( 200 );
constexpr auto probe_join_timeout = std::chrono::seconds( 30 );

bool constant_time_equal( const std::string &a, const std::string &b ) noexcept
{
    if( a.size() != b.size() ) {
        return false;
    }
    unsigned int diff = 0;
    for( size_t i = 0; i < a.size(); ++i ) {
        diff |= static_cast<unsigned char>( a[i] ^ b[i] );
    }
    return diff == 0;
}

std::string field_or_empty( const handshake_message &msg, const std::string &key )
{
    const auto it = msg.fields.find( key );
    return it != msg.fields.end() ? it->second : std::string();
}
} // namespace

void server::send_peer_raw( uint64_t peer_id, const std::string &msg )
{
    impl_->transport.send( peer_id, renet_channel::reliable_ordered, encode_game_packet( msg ) );
}

void server::reject_peer( uint64_t peer_id, reject_code code, const std::string &reason,
                          bool use_v2_reject )
{
    if( use_v2_reject ) {
        send_peer_raw( peer_id, build_reject_json( code, reason ) );
    } else {
        send_peer_raw( peer_id, R"({"type":"error","message":)" + wire_quote( reason ) + "}" );
    }
    const auto found = impl_->peers.find( peer_id );
    if( found != impl_->peers.end() ) {
        // Allow the reliable error/reject to flush before netcode tears down the peer.
        found->second.closing = clock::now() + reject_flush_delay;
    }
}

bool server::validate_handshake_common( uint64_t peer_id, const handshake_message &msg )
{
    impl::peer &peer = impl_->peers.at( peer_id );
    if( msg.protocol_version ) {
        peer.protocol_v2 = ( *msg.protocol_version == mp_protocol_version );
    }
    const bool use_v2_reject = peer.protocol_v2 || msg.protocol_version.has_value();
    const std::string transport = field_or_empty( msg, "transport" );
    if( ( !transport.empty() && transport != "ccb-renet-2" ) ||
        ( transport.empty() && !msg.protocol_version ) ) {
        reject_peer( peer_id, reject_code::protocol_mismatch,
                     "Incompatible multiplayer transport", use_v2_reject );
        return false;
    }
    if( msg.protocol_version && *msg.protocol_version != mp_protocol_version ) {
        reject_peer( peer_id, reject_code::protocol_mismatch,
                     "Protocol version mismatch", true );
        return false;
    }
    const std::string client_version = field_or_empty( msg, "version" );
    if( !version_.empty() && version_commit_id( client_version ) != version_commit_id( version_ ) ) {
        reject_peer( peer_id, reject_code::version_mismatch,
                     "Version mismatch.  Host: " + version_ + " Client: " + client_version,
                     use_v2_reject );
        return false;
    }
    const std::string client_hash = field_or_empty( msg, "content_hash" );
    if( ( msg.has_mods && msg.mods != mods_ ) ||
        ( !client_hash.empty() && client_hash != content_hash_ ) ||
        ( !mods_.empty() && client_hash.empty() && !msg.has_mods ) ) {
        reject_peer( peer_id, reject_code::mod_mismatch,
                     "Mod/content mismatch with server", use_v2_reject );
        return false;
    }
    if( field_or_empty( msg, "password" ) != password_ ) {
        reject_peer( peer_id, reject_code::wrong_password, "Wrong password", use_v2_reject );
        return false;
    }
    const std::string name = field_or_empty( msg, "name" );
    if( name.size() > 256 ) {
        reject_peer( peer_id, reject_code::invalid_credentials,
                     "Player name is too long", use_v2_reject );
        return false;
    }
    return true;
}

bool server::retire_duplicate_session( uint64_t new_peer_id, const player_credentials &credentials,
                                       bool &resumed )
{
    resumed = false;
    for( auto it = impl_->peers.begin(); it != impl_->peers.end(); ++it ) {
        if( it->first == new_peer_id || !it->second.admission.active() ||
            !( it->second.credentials.id == credentials.id ) ) {
            continue;
        }
        if( !constant_time_equal( it->second.credentials.resume_secret, credentials.resume_secret ) ) {
            return false;
        }
        const uint64_t stale_id = it->first;
        impl_->transport.disconnect_peer( stale_id );
        on_disconnected( stale_id );
        resumed = true;
        return true;
    }
    return true;
}

std::string server::build_welcome_packet( uint64_t peer_id, const server_welcome &welcome,
        const std::string &player_id_str, bool is_join, bool resumed ) const
{
    std::string out;
    JsonOut writer( out );
    writer.start_object();
    writer.member( "type", "welcome" );
    writer.member( "transport", "ccb-renet-2" );
    writer.member( "protocol_version", mp_protocol_version );
    writer.member( "player_id", player_id_str );
    writer.member( "peer_id", peer_id );
    writer.member( "world", welcome.world_name );
    writer.member( "world_id", welcome.world.str() );
    writer.member( "host_name", welcome.player_name );
    writer.member( "host_has_avatar", host_has_avatar_ );
    writer.member( "max_players", room_players_ );
    writer.member( "current_turn", welcome.current_turn );
    writer.member( "seed", welcome.seed );
    writer.member( "content_hash", content_hash_ );
    if( welcome.host_omt ) {
        writer.member( "host_omt" );
        writer.write_tripoint_array( ( *welcome.host_omt )[0], ( *welcome.host_omt )[1],
                                     ( *welcome.host_omt )[2] );
    }
    if( welcome.north_america_world ) {
        writer.member( "north_america_world", true );
    }
    if( is_join ) {
        writer.member( "resumed", resumed );
    }
    writer.end_object();
    return out;
}

bool server::reject_if_full( uint64_t peer_id, bool use_v2_reject )
{
    const size_t joined = std::count_if( impl_->peers.begin(), impl_->peers.end(),
    []( const auto & entry ) {
        return entry.second.admission.active();
    } );
    if( joined < static_cast<size_t>( max_remote_players() ) ) {
        return false;
    }
    const std::string full_msg = host_has_avatar_
                                 ? "Server is full (" + std::to_string( room_players_ ) + " players including the host)"
                                 : "Server is full (" + std::to_string( room_players_ ) + " players max)";
    reject_peer( peer_id, reject_code::server_full, full_msg, use_v2_reject );
    return true;
}

bool server::snapshot_valid_welcome( uint64_t peer_id, bool use_v2_reject,
                                     server_welcome &out_welcome )
{
    {
        std::scoped_lock lock( impl_->mutex );
        out_welcome = impl_->welcome;
    }
    if( !out_welcome.world.valid() ) {
        reject_peer( peer_id, reject_code::world_mismatch,
                     "Host world identity is unavailable", use_v2_reject );
        return false;
    }
    return true;
}

void server::handle_probe_msg( uint64_t peer_id, const handshake_message &msg )
{
    impl::peer &peer = impl_->peers.at( peer_id );
    if( peer.admission.active() || !validate_handshake_common( peer_id, msg ) ) {
        return;
    }
    const bool use_v2_reject = peer.protocol_v2 || msg.protocol_version.has_value();
    server_welcome welcome;
    if( reject_if_full( peer_id, use_v2_reject ) ||
        !snapshot_valid_welcome( peer_id, use_v2_reject, welcome ) ) {
        return;
    }
    peer.probed = true;
    peer.probe_deadline = clock::now() + probe_join_timeout;
    send_peer_raw( peer_id, build_welcome_packet( peer_id, welcome, "probe", false, false ) );
}

void server::handle_join_msg( uint64_t peer_id, const handshake_message &msg )
{
    impl::peer &peer = impl_->peers.at( peer_id );
    if( peer.admission.active() || !validate_handshake_common( peer_id, msg ) ) {
        return;
    }
    const bool use_v2_reject = peer.protocol_v2 || msg.protocol_version.has_value();
    player_credentials credentials;
    try {
        credentials = { player_id( field_or_empty( msg, "player_id" ) ),
                        field_or_empty( msg, "resume_secret" )
                      };
        if( !credentials.valid() ) {
            throw std::invalid_argument( "Missing resume capability" );
        }
    } catch( const std::invalid_argument & ) {
        reject_peer( peer_id, reject_code::invalid_credentials,
                     "Persistent player identity required; update the client", use_v2_reject );
        return;
    }
    server_welcome welcome;
    if( !snapshot_valid_welcome( peer_id, use_v2_reject, welcome ) ) {
        return;
    }
    if( field_or_empty( msg, "world_id" ) != welcome.world.str() ) {
        reject_peer( peer_id, reject_code::world_mismatch,
                     "Host world changed; reconnect before joining", use_v2_reject );
        return;
    }
    bool resumed = false;
    if( !retire_duplicate_session( peer_id, credentials, resumed ) ) {
        reject_peer( peer_id, reject_code::duplicate_session,
                     "Player session already active with different credentials", use_v2_reject );
        return;
    }
    if( reject_if_full( peer_id, use_v2_reject ) ) {
        return;
    }
    peer.probed = true;
    peer.probe_deadline = clock::time_point::max();
    const std::string raw_name = field_or_empty( msg, "name" );
    const std::string name = raw_name.empty() ? "player" : raw_name;
    peer.name = name;
    peer.credentials = credentials;
    peer.admission = peer_admission::create( peer_id );
    {
        std::scoped_lock lock( impl_->mutex );
        if( impl_->stopping ) {
            peer.admission.retire();
            return;
        }
        if( !impl_->events->push( { mp_event::type::connect, name, "", peer.admission, credentials } ) ) {
            peer.admission.retire();
            peer.admission = {};
            peer.credentials = {};
            const std::string queue_full_msg =
                "Host incoming queue cannot admit another connection; try again after it drains.";
            if( use_v2_reject ) {
                reject_peer( peer_id, reject_code::server_full, queue_full_msg, true );
            } else {
                send_peer_raw( peer_id, R"({"type":"error","message":)" +
                               wire_quote( queue_full_msg ) + "}" );
                peer.closing = clock::now() + reject_flush_delay;
            }
            return;
        }
        impl_->published[peer_id] = peer.admission;
        impl_->peer_rtt_ms[peer_id] = -1;
    }
    post_broadcast( R"({"type":"player_joined","name":)" + wire_quote( name ) + "}" );
    mp_log_host( "[ccb-mp] peer joined: " + std::to_string( peer_id ) );
    send_peer_raw( peer_id, build_welcome_packet( peer_id, welcome, credentials.id.str(),
                   true, resumed ) );
}
} // namespace cata_mp
