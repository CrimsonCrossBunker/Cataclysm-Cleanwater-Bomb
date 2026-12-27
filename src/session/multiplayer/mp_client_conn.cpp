#define ASIO_STANDALONE
#include "session/multiplayer/mp_client_conn.h"

#include <asio.hpp> // IWYU pragma: keep

#include <atomic>
#include <chrono>
#include <deque>
#include <map>
#include <stdexcept>
#include <thread>
#include <vector>

#include "domains/game/world_identity.h"
#include "domains/systems/json.h"
#include "session/multiplayer/mp_player_identity.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_renet_transport.h"

namespace cata_mp
{
void mp_log( const std::string &msg ); // NOLINT(cata-static-declarations)

struct client_connection::impl {
    renet_context transport;
    bool active = false;
    bool joined = false;
    bool disconnected_reported = false;
    bool host_has_avatar = true;
    int max_players = 4;
    bool resumed = false;
    std::string pending_name;
    std::string pending_password;
    std::string pending_version;
    std::vector<std::string> pending_mods;
    std::string pending_content_hash;
    std::string pending_world_id;
    std::string connect_error;
    std::string reject_code;
    std::string disconnect_reason;
    std::string identity_scope;
    std::string welcome_message;
    std::deque<std::string> incoming;

    void close_client() {
        transport.reset();
        active = false;
        joined = false;
        disconnected_reported = false;
        host_has_avatar = true;
        max_players = 4;
        resumed = false;
        incoming.clear();
        pending_name.clear();
        pending_password.clear();
        pending_version.clear();
        pending_mods.clear();
        pending_content_hash.clear();
        pending_world_id.clear();
        identity_scope.clear();
        welcome_message.clear();
    }

    std::string resolve_server( const std::string &host, uint16_t port ) {
        std::string host_clean = host;
        if( host_clean.size() >= 2 && host_clean.front() == '[' && host_clean.back() == ']' ) {
            host_clean = host_clean.substr( 1, host_clean.size() - 2 );
        }
        asio::error_code addr_err;
        const asio::ip::address direct = asio::ip::make_address( host_clean, addr_err );
        if( !addr_err ) {
            return format_socket_endpoint( direct.to_string(), port );
        }
        // Retain hostname support. Prefer IPv4 when both exist (e.g. localhost -> 127.0.0.1)
        // so local IPv4 hosts stay reachable, while still supporting IPv6-only hostnames.
        asio::io_context io;
        asio::ip::udp::resolver resolver( io );
        asio::error_code error;
        const auto endpoints = resolver.resolve( host_clean, std::to_string( port ), error );
        if( error || endpoints.empty() ) {
            connect_error = "Could not resolve server address: " + error.message();
            return {};
        }
        for( const auto &entry : endpoints ) {
            const asio::ip::address addr = entry.endpoint().address();
            if( addr.is_v4() ) {
                return format_socket_endpoint( addr.to_string(), port );
            }
        }
        return format_socket_endpoint( endpoints.begin()->endpoint().address().to_string(), port );
    }

    std::string build_handshake( const std::string &type, const std::string &name,
                                 const std::string &password, const std::string &version,
                                 const std::vector<std::string> &mods,
                                 const std::string &content_hash,
                                 const std::string &world_id_str = {},
                                 const player_credentials *player = nullptr ) {
        std::string out;
        JsonOut writer( out );
        writer.start_object();
        writer.member( "type", type );
        writer.member( "transport", "ccb-renet-2" );
        writer.member( "protocol_version", mp_protocol_version );
        writer.member( "name", name );
        writer.member( "password", password );
        writer.member( "version", version );
        writer.member( "content_hash", content_hash );
        writer.member( "mods" );
        writer.start_array();
        for( const std::string &mod : mods ) {
            writer.write( mod );
        }
        writer.end_array();
        if( !world_id_str.empty() ) {
            writer.member( "world_id", world_id_str );
        }
        if( player != nullptr ) {
            writer.member( "player_id", player->id.str() );
            writer.member( "resume_secret", player->resume_secret );
        }
        writer.end_object();
        return out;
    }

    void reply_pong( uint64_t seq, uint64_t host_ms ) {
        std::string pong;
        JsonOut writer( pong );
        writer.start_object();
        writer.member( "type", "pong" );
        writer.member( "seq", seq );
        writer.member( "host_ms", host_ms );
        writer.end_object();
        transport.send( 0, renet_channel::unreliable, pong );
    }

    bool client_recv_pop( std::string &out ) {
        if( !incoming.empty() ) {
            out = std::move( incoming.front() );
            incoming.pop_front();
            return true;
        }
        if( !active ) {
            return false;
        }
        while( true ) {
            const auto batch = transport.drain( 1 );
            if( batch.empty() ) {
                break;
            }
            std::string decoded;
            if( !decode_game_packet( batch[0].payload, decoded ) ) {
                continue;
            }
            handshake_message parsed;
            if( read_handshake_message( decoded, parsed ) ) {
                const std::string &msg_type = parsed.fields["type"];
                if( msg_type == "ping" && parsed.seq && parsed.host_ms ) {
                    reply_pong( *parsed.seq, *parsed.host_ms );
                    continue;
                }
                if( msg_type == "welcome" && parsed.resumed ) {
                    resumed = *parsed.resumed;
                } else if( msg_type == "reject" ) {
                    reject_code = parsed.fields["code"];
                    disconnect_reason = parsed.fields["reason"];
                } else if( msg_type == "server_shutdown" ) {
                    disconnect_reason = parsed.fields["reason"];
                }
            }
            out = std::move( decoded );
            return true;
        }
        if( !transport.status().connected && !disconnected_reported ) {
            disconnected_reported = true;
            const std::string err = transport.last_error();
            if( disconnect_reason.empty() && !err.empty() ) {
                disconnect_reason = err;
            }
            std::string state_msg;
            JsonOut writer( state_msg );
            writer.start_object();
            writer.member( "type", "state" );
            writer.member( "connected", false );
            if( !disconnect_reason.empty() ) {
                writer.member( "reason", disconnect_reason );
            }
            writer.end_object();
            out = std::move( state_msg );
            return true;
        }
        return false;
    }

    bool handle_probe_reply( const std::string &address, const std::string &message,
                             const std::string &name, const std::string &password,
                             const std::string &version, const std::vector<std::string> &mods,
                             const std::string &content_hash, bool &accepted ) {
        accepted = false;
        handshake_message parsed;
        if( !read_handshake_message( message, parsed ) ) {
            return false;
        }
        const std::string &msg_type = parsed.fields["type"];
        if( msg_type == "reject" || msg_type == "error" ) {
            reject_code = parsed.fields["code"];
            connect_error = !parsed.fields["reason"].empty()
                            ? parsed.fields["reason"]
                            : parsed.fields["message"];
            disconnect_reason = connect_error;
            close_client();
            return true;
        }
        if( msg_type != "welcome" || parsed.fields["transport"] != "ccb-renet-2" ) {
            return false;
        }
        if( parsed.protocol_version && *parsed.protocol_version != mp_protocol_version ) {
            reject_code = "protocol_mismatch";
            connect_error = "Incompatible server protocol version";
            close_client();
            return true;
        }
        world_id world;
        try {
            world = world_id( parsed.fields["world_id"] );
        } catch( const std::invalid_argument & ) {
            connect_error = "Host supplied no valid persistent world identity";
            close_client();
            return true;
        }
        host_has_avatar = parsed.host_has_avatar.value_or( true );
        max_players = parsed.max_players.value_or( 4 );
        welcome_message = message;
        pending_name = name;
        pending_password = password;
        pending_version = version;
        pending_mods = mods;
        pending_content_hash = content_hash;
        pending_world_id = world.str();
        identity_scope = address;
        incoming.push_back( message );
        mp_log( "[ccb-mp] Renet host accepted connection to " + address );
        accepted = true;
        return true;
    }

    bool client_connect( const std::string &host, uint16_t port, const std::string &name,
                         const std::string &password, const std::string &version,
                         const std::vector<std::string> &mods ) {
        close_client();
        connect_error.clear();
        reject_code.clear();
        disconnect_reason.clear();
        if( !transport.available() ) {
            connect_error = transport.last_error();
            close_client();
            return false;
        }
        const std::string address = resolve_server( host, port );
        if( address.empty() ) {
            close_client();
            return false;
        }
        if( !transport.start_client( address, 0 ) ) {
            connect_error = transport.last_error();
            close_client();
            return false;
        }
        active = true;
        const std::string hash = compute_content_hash( mods );
        const std::string probe = build_handshake( "version_probe", name, password, version,
                                  mods, hash );
        if( probe.size() > 65536 ||
            !transport.send( 0, renet_channel::reliable_ordered, encode_game_packet( probe ) ) ) {
            connect_error = "Could not send multiplayer handshake";
            close_client();
            return false;
        }
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 5 );
        while( std::chrono::steady_clock::now() < deadline ) {
            for( const renet_packet &packet : transport.drain( 32 ) ) {
                std::string message;
                if( !decode_game_packet( packet.payload, message ) ) {
                    continue;
                }
                bool accepted = false;
                if( handle_probe_reply( address, message, name, password, version, mods,
                                        hash, accepted ) ) {
                    return accepted;
                }
            }
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
        }
        connect_error = "Timed out waiting for UDP host response (5 seconds). Check address and UDP port.";
        close_client();
        return false;
    }

    void client_send_join( const player_credentials &player ) {
        if( !active || joined || pending_world_id.empty() ) {
            return;
        }
        if( !player.valid() ) {
            connect_error = "Persistent player identity is required";
            return;
        }
        const std::string join = build_handshake( "join", pending_name, pending_password,
                                 pending_version, pending_mods,
                                 pending_content_hash, pending_world_id, &player );
        joined = transport.send( 0, renet_channel::reliable_ordered, encode_game_packet( join ) );
        if( joined ) {
            pending_world_id.clear();
            pending_password.clear();
        }
    }

    void client_send( const std::string &json ) {
        if( active ) {
            const std::string packet = encode_game_packet( json );
            if( packet.empty() || !transport.send( 0, renet_channel_for_payload( json ), packet ) ) {
                mp_log( "[ccb-mp] could not queue gameplay message; closing connection" );
                transport.reset();
            }
        }
    }
};

client_connection::client_connection() = default;
client_connection::~client_connection()
{
    reset();
}

bool client_connection::enabled() const
{
    return enabled_;
}

void client_connection::set_enabled( bool value )
{
    if( !value ) {
        reset();
    } else {
        enabled_ = true;
    }
}

void client_connection::close_transport()
{
    if( impl_ ) {
        impl_->close_client();
    }
}

void client_connection::reset()
{
    close_transport();
    enabled_ = false;
    impl_.reset();
}

bool client_connection::pending_admission() const
{
    return enabled() && impl_ && impl_->active && !impl_->joined &&
           !impl_->pending_world_id.empty();
}

bool client_connection::transport_running() const
{
    return impl_ && impl_->transport.status().running;
}

bool client_connection::connected() const
{
    return impl_ && impl_->transport.status().connected;
}

void client_connection::prepare_for_world_load()
{
    // A menu probe has no references to the old world. A joined connection
    // does; it cannot survive replacing that world's actors or map.
    if( !pending_admission() ) {
        reset();
    }
}

bool client_connection::connect( const std::string &host, uint16_t port,
                                 const std::string &name, const std::string &password,
                                 const std::string &version, const std::vector<std::string> &mods )
{
    if( !impl_ ) {
        impl_ = std::make_unique<impl>();
    }
    return impl_->client_connect( host, port, name, password, version, mods );
}

std::string client_connection::error() const
{
    return impl_ ? impl_->connect_error : std::string();
}

std::string client_connection::reject_code() const
{
    return impl_ ? impl_->reject_code : std::string();
}

std::string client_connection::disconnect_reason() const
{
    return impl_ ? impl_->disconnect_reason : std::string();
}

std::string client_connection::identity_scope() const
{
    return impl_ ? impl_->identity_scope : std::string();
}

std::string client_connection::welcome() const
{
    return impl_ ? impl_->welcome_message : std::string();
}

bool client_connection::host_has_avatar() const
{
    return impl_ ? impl_->host_has_avatar : true;
}

int client_connection::max_players() const
{
    return impl_ ? impl_->max_players : 4;
}

bool client_connection::resumed() const
{
    return impl_ && impl_->resumed;
}

void client_connection::send_join( const player_credentials &player )
{
    if( impl_ ) {
        impl_->client_send_join( player );
    }
}

bool client_connection::join_is_sent() const
{
    return impl_ && impl_->joined;
}

void client_connection::send( const std::string &json )
{
    if( impl_ ) {
        impl_->client_send( json );
    }
}

bool client_connection::recv_pop( std::string &out )
{
    return impl_ && impl_->client_recv_pop( out );
}
} // namespace cata_mp
