#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_log.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <exception>
#include <map>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

#include "domains/game/world_identity.h"
#include "domains/systems/json.h"
#include "session/multiplayer/mp_admission.h"
#include "session/multiplayer/mp_player_identity.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_queue.h"
#include "session/multiplayer/mp_renet_transport.h"

namespace cata_mp
{
namespace
{
using clock = std::chrono::steady_clock;
constexpr auto keepalive_ping_interval = std::chrono::milliseconds( 2000 );
constexpr auto reject_flush_delay = std::chrono::milliseconds( 200 );

uint64_t now_steady_ms() noexcept
{
    return static_cast<uint64_t>( std::chrono::duration_cast<std::chrono::milliseconds>(
                                      clock::now().time_since_epoch() ).count() );
}
} // namespace

server::server( uint16_t port, std::string password, std::string version,
                std::shared_ptr<event_queue> events, server_welcome welcome, int room_players,
                std::string bind_ip, bool host_has_avatar, std::vector<std::string> mods,
                std::string content_hash )
    : port_( port ), room_players_( room_players ), host_has_avatar_( host_has_avatar ),
      bind_ip_( normalize_bind_ip( bind_ip ) ), password_( std::move( password ) ),
      version_( std::move( version ) ), mods_( std::move( mods ) ),
      content_hash_( content_hash.empty() ? compute_content_hash( mods_ ) : std::move( content_hash ) ),
      impl_( std::make_unique<impl>( std::move( events ), std::move( welcome ) ) )
{
    if( !valid_room_size( room_players_ ) ) {
        throw std::invalid_argument( "Invalid multiplayer room size" );
    }
    const std::string bind_endpoint = format_socket_endpoint( bind_ip_, port_ );
    if( !impl_->transport.start_host( bind_endpoint ) ) {
        throw std::runtime_error( impl_->transport.last_error() );
    }
}

server::~server() = default;

void server::stop()
{
    std::scoped_lock lock( impl_->mutex );
    impl_->end();
}

void server::set_wait_hooks( server_wait_hooks hooks )
{
    std::scoped_lock lock( impl_->mutex );
    impl_->wait_hooks = std::move( hooks );
}

server_wait_hooks server::wait_hooks() const
{
    std::scoped_lock lock( impl_->mutex );
    return impl_->wait_hooks;
}

void server::post( const peer_admission *admission, const std::string &msg, bool close )
{
    std::scoped_lock lock( impl_->mutex );
    if( impl_->stopping ) {
        return;
    }
    std::vector<peer_admission> recipients;
    if( admission != nullptr ) {
        const auto found = impl_->published.find( admission->peer_id() );
        if( !admission->active() || found == impl_->published.end() ||
            !found->second.matches( *admission ) ) {
            return;
        }
        recipients.push_back( *admission );
    } else {
        for( const auto &entry : impl_->published ) {
            if( entry.second.active() ) {
                recipients.push_back( entry.second );
            }
        }
    }
    if( msg.size() > 8 * 1024 * 1024 ) {
        mp_log_host( "[ccb-mp] oversized outgoing packet; ending session" );
        impl_->end();
        return;
    }
    if( recipients.empty() ) {
        return;
    }
    const size_t bytes = msg.size() + sizeof( impl::delivery ) +
                         recipients.size() * sizeof( peer_admission );
    if( bytes > 64 * 1024 * 1024 - impl_->outgoing_bytes ) {
        mp_log_host( "[ccb-mp] host outgoing queue exhausted; ending session" );
        impl_->end();
        return;
    }
    impl_->outgoing.push_back( { std::move( recipients ), msg, close } );
    impl_->outgoing_bytes += bytes;
}

void server::post_send( const peer_admission &admission, const std::string &msg )
{
    post( &admission, msg, false );
}

void server::broadcast( const std::string &msg )
{
    post_broadcast( msg );
}

void server::post_reject( const peer_admission &admission, const std::string &reason )
{
    post( &admission, R"({"type":"error","message":)" + wire_quote( reason ) + "}", true );
}

void server::post_reject_code( const peer_admission &admission, reject_code code,
                               const std::string &reason )
{
    post( &admission, build_reject_json( code, reason ), true );
}

void server::post_server_shutdown( const std::string &reason )
{
    std::string msg;
    JsonOut writer( msg );
    writer.start_object();
    writer.member( "type", "server_shutdown" );
    writer.member( "reason", reason );
    writer.end_object();
    post_broadcast( msg );
}

void server::post_broadcast( const std::string &msg )
{
    post( nullptr, msg, false );
}

int server::peer_ping_ms( uint64_t peer_id ) const
{
    std::scoped_lock lock( impl_->mutex );
    const auto it = impl_->peer_rtt_ms.find( peer_id );
    return it != impl_->peer_rtt_ms.end() ? it->second : -1;
}

std::map<uint64_t, int> server::peer_pings() const
{
    std::scoped_lock lock( impl_->mutex );
    return impl_->peer_rtt_ms;
}

void server::handle_action_msg( uint64_t peer_id, const std::string &raw_msg )
{
    impl::peer &peer = impl_->peers.at( peer_id );
    if( !impl_->events->push( { mp_event::type::action, peer.name, raw_msg, peer.admission } ) ) {
        send_peer_raw( peer_id, R"({"type":"error","message":)" +
                       wire_quote( "Host incoming action queue is full; this message was not accepted.  Reconnect to resynchronize." )
                       +
                       "}" );
        peer.closing = clock::now() + reject_flush_delay;
    }
}

void server::handle_choice_response_msg( uint64_t peer_id, const std::string &raw_msg )
{
    impl::peer &peer = impl_->peers.at( peer_id );
    if( !peer.admission.active() ) {
        reject_peer( peer_id, reject_code::protocol_mismatch,
                     "Join required before gameplay messages", peer.protocol_v2 );
        return;
    }
    handle_action_msg( peer_id, raw_msg );
}

void server::handle_pong_msg( uint64_t peer_id, const handshake_message &msg )
{
    impl::peer &peer = impl_->peers.at( peer_id );
    if( !peer.admission.active() || !msg.host_ms ) {
        return;
    }
    const uint64_t now_ms = now_steady_ms();
    if( now_ms < *msg.host_ms ) {
        return;
    }
    const double sample = static_cast<double>( now_ms - *msg.host_ms );
    peer.ping_ms_ema = peer.ping_ms_ema < 0.0 ? sample : ( 0.7 * peer.ping_ms_ema + 0.3 * sample );
    const int rounded = static_cast<int>( std::lround( peer.ping_ms_ema ) );
    std::scoped_lock lock( impl_->mutex );
    impl_->peer_rtt_ms[peer_id] = rounded;
}

void server::handle_quit_msg( uint64_t peer_id )
{
    impl::peer &peer = impl_->peers.at( peer_id );
    send_peer_raw( peer_id, R"({"type":"goodbye"})" );
    peer.closing = clock::now() + std::chrono::milliseconds( 100 );
}

void server::on_disconnected( uint64_t id )
{
    const auto found = impl_->peers.find( id );
    if( found == impl_->peers.end() ) {
        return;
    }
    const impl::peer peer = found->second;
    impl_->peers.erase( found );
    if( peer.admission.peer_id() != 0 ) {
        peer.admission.retire();
        {
            std::scoped_lock lock( impl_->mutex );
            impl_->published.erase( id );
            impl_->peer_rtt_ms.erase( id );
        }
        if( !impl_->events->push( { mp_event::type::disconnect, peer.name, "", peer.admission } ) ) {
            throw std::runtime_error( "Missing reserved multiplayer disconnect event" );
        }
        post_broadcast( R"({"type":"player_left","name":)" + wire_quote( peer.name ) + "}" );
    }
}

void server::on_message( uint64_t id, const std::string &msg )
{
    const auto found = impl_->peers.find( id );
    if( found == impl_->peers.end() || found->second.closing != clock::time_point::max() ) {
        return;
    }
    handshake_message parsed;
    if( !read_handshake_message( msg, parsed ) ) {
        if( found->second.admission.active() ) {
            handle_action_msg( id, msg );
        } else {
            reject_peer( id, reject_code::protocol_mismatch, "Invalid handshake",
                         found->second.protocol_v2 );
        }
        return;
    }
    const std::string &type = parsed.fields["type"];
    if( type == "version_probe" ) {
        handle_probe_msg( id, parsed );
    } else if( type == "join" ) {
        handle_join_msg( id, parsed );
    } else if( type == "pong" ) {
        handle_pong_msg( id, parsed );
    } else if( type == "quit" ) {
        handle_quit_msg( id );
    } else if( type == "choice_response" ) {
        handle_choice_response_msg( id, msg );
    } else if( found->second.admission.active() ) {
        handle_action_msg( id, msg );
    } else {
        reject_peer( id, reject_code::protocol_mismatch,
                     "Join required before gameplay messages",
                     found->second.protocol_v2 || parsed.protocol_version.has_value() );
    }
}

void server::check_peers_and_keepalive()
{
    const auto connected = impl_->transport.connected_peers();
    for( uint64_t id : connected ) {
        impl_->peers.try_emplace( id );
    }
    const clock::time_point now = clock::now();
    std::vector<uint64_t> removed;
    for( auto &entry : impl_->peers ) {
        impl::peer &peer = entry.second;
        if( std::find( connected.begin(), connected.end(), entry.first ) == connected.end() ) {
            removed.push_back( entry.first );
        } else if( now >= peer.closing ||
                   ( !peer.probed && now - peer.created > std::chrono::seconds( 10 ) ) ||
                   ( !peer.admission.active() && peer.probed && now >= peer.probe_deadline ) ) {
            impl_->transport.disconnect_peer( entry.first );
            removed.push_back( entry.first );
        } else if( peer.admission.active() && peer.closing == clock::time_point::max() &&
                   now - peer.last_ping_sent >= keepalive_ping_interval ) {
            peer.last_ping_sent = now;
            std::string ping;
            JsonOut writer( ping );
            writer.start_object();
            writer.member( "type", "ping" );
            writer.member( "seq", peer.next_ping_seq++ );
            writer.member( "host_ms", now_steady_ms() );
            writer.end_object();
            impl_->transport.send( entry.first, renet_channel::unreliable, ping );
        }
    }
    for( uint64_t id : removed ) {
        on_disconnected( id );
    }
}

void server::poll_transport_step()
{
    for( size_t packet_index = 0; packet_index < 128; ++packet_index ) {
        const auto packets = impl_->transport.drain( 1 );
        check_peers_and_keepalive();
        for( const renet_packet &packet : packets ) {
            std::string msg;
            if( decode_game_packet( packet.payload, msg ) ) {
                on_message( packet.peer_id, msg );
            }
        }
        if( packets.empty() ) {
            break;
        }
    }
}

void server::flush_outgoing_step()
{
    std::deque<impl::delivery> outgoing;
    {
        std::scoped_lock lock( impl_->mutex );
        outgoing.swap( impl_->outgoing );
        impl_->outgoing_bytes = 0;
    }
    for( const impl::delivery &message : outgoing ) {
        const std::string packet = encode_game_packet( message.message );
        if( packet.empty() ) {
            mp_log_host( "[ccb-mp] invalid or oversized outgoing packet; ending session" );
            stop();
            break;
        }
        for( const peer_admission &admission : message.recipients ) {
            const auto found = impl_->peers.find( admission.peer_id() );
            if( found == impl_->peers.end() || !admission.active() ||
                !found->second.admission.matches( admission ) ||
                found->second.closing != clock::time_point::max() ) {
                continue;
            }
            if( !impl_->transport.send( admission.peer_id(),
                                        renet_channel_for_payload( message.message ), packet ) ) {
                mp_log_host( "[ccb-mp] failed to queue reliable gameplay packet; ending session" );
                stop();
            }
            if( message.close ) {
                found->second.closing = clock::now() + reject_flush_delay;
            }
        }
    }
}

void server::run()
{
    mp_log_host( "[ccb-mp] Renet UDP host listening on " +
                 format_socket_endpoint( bind_ip_, port_ ) );
    try {
        while( !impl_->stopping ) {
            poll_transport_step();
            flush_outgoing_step();
            std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
        }
    } catch( ... ) {
        stop();
        impl_->transport.reset();
        throw;
    }
    stop();
    impl_->transport.reset();
}

bool server::running() const
{
    return !impl_->stopping;
}

void server::update_welcome( server_welcome welcome )
{
    std::scoped_lock lock( impl_->mutex );
    if( !impl_->stopping ) {
        impl_->welcome = std::move( welcome );
    }
}

host_session::host_session( size_t event_limit, size_t byte_limit ) :
    events_( std::make_shared<event_queue>( event_limit, byte_limit ) )
{
}

host_session::~host_session()
{
    stop();
}

bool host_session::running() const
{
    return instance_ && instance_->running();
}

std::shared_ptr<server> host_session::active_server() const
{
    return running() ? instance_ : nullptr;
}

event_queue &host_session::events()
{
    if( !events_ ) {
        events_ = std::make_shared<event_queue>();
    }
    return *events_;
}

void host_session::update_welcome( server_welcome welcome )
{
    if( instance_ ) {
        instance_->update_welcome( std::move( welcome ) );
    }
}

void host_session::set_wait_hooks( server_wait_hooks hooks )
{
    wait_hooks_ = std::move( hooks );
    if( instance_ ) {
        instance_->set_wait_hooks( wait_hooks_ );
    }
}

void host_session::stop()
{
    if( instance_ ) {
        instance_->stop();
    }
    if( worker_.joinable() ) {
        worker_.join();
    }
    instance_.reset();
    if( events_ ) {
        events_->clear();
    }
}

void host_session::shutdown_gracefully( const std::string &reason, int flush_ms )
{
    if( instance_ && instance_->running() ) {
        instance_->post_server_shutdown( reason );
        if( flush_ms > 0 ) {
            std::this_thread::sleep_for( std::chrono::milliseconds( std::min( flush_ms, 500 ) ) );
        }
    }
    stop();
}

bool host_session::start( uint16_t port, const std::string &password,
                          const std::string &version, server_welcome welcome, int room_players,
                          const std::string &bind_ip, bool host_has_avatar,
                          std::vector<std::string> mods, std::string content_hash )
{
    stop();
    error_.clear();
    try {
        events();
        instance_ = std::make_shared<server>( port, password, version, events_, std::move( welcome ),
                                              room_players, bind_ip, host_has_avatar,
                                              std::move( mods ), std::move( content_hash ) );
        instance_->set_wait_hooks( wait_hooks_ );
        worker_ = std::thread( [instance = instance_]() {
            try {
                instance->run();
            } catch( const std::exception &error ) {
                mp_log_host( std::string( "[ccb-mp] SERVER-ERROR: " ) + error.what() );
            } catch( ... ) {
                mp_log_host( "[ccb-mp] SERVER-ERROR: unknown worker failure" );
            }
        } );
        return true;
    } catch( const std::exception &error ) {
        error_ = error.what();
        stop();
        return false;
    }
}
} // namespace cata_mp
