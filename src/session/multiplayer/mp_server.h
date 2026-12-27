#pragma once
#ifndef CATA_SRC_MP_SERVER_H
#define CATA_SRC_MP_SERVER_H

#include <stdint.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "domains/game/world_identity.h"
#include "session/multiplayer/mp_admission.h"
#include "session/multiplayer/mp_player_identity.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_renet_transport.h"

namespace cata_mp
{
class event_queue;
struct player_credentials;
struct world_session;

inline constexpr int default_room_players = 4;
inline constexpr int maximum_room_players =
    32; // Includes the simulation host when host_has_avatar=true.

constexpr bool valid_room_size( int players )
{
    return players >= 2 && players <= maximum_room_players;
}

struct server_wait_hooks {
    std::function<bool()> should_abort;
    std::function<void()> on_wait_tick;
};

// Published as one value by the simulation owner. The network worker never
// reads the game, the current world, or another session's metadata.
struct server_welcome {
    std::string world_name;
    std::string player_name;
    unsigned int seed = 0;
    std::optional<std::array<int, 3>> host_omt;
    world_id world;
    bool north_america_world = false;
    int current_turn = 0;
};

class server
{
    public:
        server( uint16_t port, std::string password, std::string version,
                std::shared_ptr<event_queue> events, server_welcome welcome,
                int room_players, std::string bind_ip = "0.0.0.0",
                bool host_has_avatar = true, std::vector<std::string> mods = {},
                std::string content_hash = {} );
        ~server();

        // Start listening. Blocks until stop() is called.
        void run();

        // Signal the server to stop accepting connections and shut down.
        void stop();
        bool running() const;
        void update_welcome( server_welcome welcome );

        void set_wait_hooks( server_wait_hooks hooks );
        server_wait_hooks wait_hooks() const;

        // Thread-safe delivery bound to the exact authenticated admission.
        void post_send( const peer_admission &admission, const std::string &msg );
        void broadcast( const std::string &msg );
        void post_broadcast( const std::string &msg );
        // Owner-side admission failed. Queue a reason and close on the worker.
        void post_reject( const peer_admission &admission, const std::string &reason );
        void post_reject_code( const peer_admission &admission, reject_code code,
                               const std::string &reason );
        void post_server_shutdown( const std::string &reason );

        int peer_ping_ms( uint64_t peer_id ) const;
        std::map<uint64_t, int> peer_pings() const;

        uint16_t port() const {
            return port_;
        }
        const std::string &bind_ip() const {
            return bind_ip_;
        }
        bool host_has_avatar() const {
            return host_has_avatar_;
        }
        int room_players() const {
            return room_players_;
        }
        int max_remote_players() const {
            return host_has_avatar_ ? ( room_players_ - 1 ) : room_players_;
        }
        const std::string &content_hash() const {
            return content_hash_;
        }
        const std::vector<std::string> &mods() const {
            return mods_;
        }

    private:
        void post( const peer_admission *admission, const std::string &msg, bool close );
        void send_peer_raw( uint64_t peer_id, const std::string &msg );
        void reject_peer( uint64_t peer_id, reject_code code, const std::string &reason,
                          bool use_v2_reject );
        bool validate_handshake_common( uint64_t peer_id, const handshake_message &msg );
        bool reject_if_full( uint64_t peer_id, bool use_v2_reject );
        bool snapshot_valid_welcome( uint64_t peer_id, bool use_v2_reject,
                                     server_welcome &out_welcome );
        bool retire_duplicate_session( uint64_t new_peer_id, const player_credentials &credentials,
                                       bool &resumed );
        std::string build_welcome_packet( uint64_t peer_id, const server_welcome &welcome,
                                          const std::string &player_id_str, bool is_join,
                                          bool resumed ) const;
        void handle_probe_msg( uint64_t peer_id, const handshake_message &msg );
        void handle_join_msg( uint64_t peer_id, const handshake_message &msg );
        void handle_action_msg( uint64_t peer_id, const std::string &raw_msg );
        void handle_choice_response_msg( uint64_t peer_id, const std::string &raw_msg );
        void handle_pong_msg( uint64_t peer_id, const handshake_message &msg );
        void handle_quit_msg( uint64_t peer_id );
        void poll_transport_step();
        void check_peers_and_keepalive();
        void flush_outgoing_step();
        void on_disconnected( uint64_t peer_id );
        void on_message( uint64_t peer_id, const std::string &msg );

        uint16_t port_;
        int room_players_;
        bool host_has_avatar_;
        std::string bind_ip_;
        std::string password_;
        std::string version_;
        std::vector<std::string> mods_;
        std::string content_hash_;

        struct impl;
        std::unique_ptr<impl> impl_;
};

struct server::impl {
    using clock = std::chrono::steady_clock;

    renet_context transport;
    std::shared_ptr<event_queue> events;
    server_welcome welcome;
    server_wait_hooks wait_hooks;
    explicit impl( std::shared_ptr<event_queue> queue, server_welcome metadata ) :
        events( std::move( queue ) ), welcome( std::move( metadata ) ) {}

    struct peer {
        std::string name;
        peer_admission admission;
        player_credentials credentials;
        bool probed = false;
        bool protocol_v2 = false;
        clock::time_point created = clock::now();
        clock::time_point probe_deadline = clock::time_point::max();
        clock::time_point closing = clock::time_point::max();
        clock::time_point last_ping_sent = clock::now();
        uint64_t next_ping_seq = 1;
        double ping_ms_ema = -1.0;
    };
    std::map<uint64_t, peer> peers;
    std::map<uint64_t, int> peer_rtt_ms;
    std::atomic<bool> stopping{ false };
    mutable std::mutex mutex;
    struct delivery {
        std::vector<peer_admission> recipients;
        std::string message;
        bool close = false;
    };
    std::map<uint64_t, peer_admission> published;
    std::deque<delivery> outgoing;
    size_t outgoing_bytes = 0;

    // Caller holds mutex. Retire capabilities before discarding queued work.
    void end() {
        stopping = true;
        for( const auto &entry : published ) {
            entry.second.retire();
        }
        published.clear();
        outgoing.clear();
        outgoing_bytes = 0;
    }
};

// The simulation/application owner calls start/stop; only the owned worker
// calls server::run. Destruction joins before any world state is released.
// A stopped server lease may outlive this owner, but cannot enqueue new work.
class host_session
{
    public:
        host_session() = default;
        host_session( size_t event_limit, size_t byte_limit );
        ~host_session();
        host_session( const host_session & ) = delete;
        host_session &operator=( const host_session & ) = delete;

        bool start( uint16_t port, const std::string &password, const std::string &version,
                    server_welcome welcome = {}, int room_players = default_room_players,
                    const std::string &bind_ip = "0.0.0.0", bool host_has_avatar = true,
                    std::vector<std::string> mods = {}, std::string content_hash = {} );
        void stop();
        void shutdown_gracefully( const std::string &reason = "Server shutting down",
                                  int flush_ms = 150 );
        bool running() const;
        std::shared_ptr<server> active_server() const;
        event_queue &events();
        void update_welcome( server_welcome welcome );
        void set_wait_hooks( server_wait_hooks hooks );
        const server_wait_hooks &wait_hooks() const {
            return wait_hooks_;
        }
        const std::string &error() const {
            return error_;
        }

    private:
        std::shared_ptr<server> instance_;
        std::thread worker_;
        std::shared_ptr<event_queue> events_;
        server_wait_hooks wait_hooks_;
        std::string error_;
};

// Current-world owner-thread adapter. Workers keep their explicit session.
std::shared_ptr<server> get_active_server();
std::shared_ptr<server> get_active_server( const world_session &session );

} // namespace cata_mp

#endif // CATA_SRC_MP_SERVER_H
