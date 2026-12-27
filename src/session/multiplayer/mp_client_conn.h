#pragma once
#ifndef CATA_SRC_MP_CLIENT_CONN_H
#define CATA_SRC_MP_CLIENT_CONN_H

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cata_mp
{
struct player_credentials;
struct world_session;

// Application/world owner only; workers never borrow this connection state.
// A successful menu probe is pending admission until send_join(). Initial world
// setup preserves that pending attempt; a reset/exit always closes it.
class client_connection
{
    public:
        client_connection();
        ~client_connection();
        client_connection( const client_connection & ) = delete;
        client_connection &operator=( const client_connection & ) = delete;

        bool enabled() const;
        void set_enabled( bool enabled );
        void reset();
        void prepare_for_world_load();
        bool pending_admission() const;
        bool transport_running() const;
        bool connected() const;
        bool connect( const std::string &host, uint16_t port, const std::string &name,
                      const std::string &password, const std::string &version,
                      const std::vector<std::string> &mods = {} );
        std::string error() const;
        std::string reject_code() const;
        std::string disconnect_reason() const;
        std::string identity_scope() const;
        std::string welcome() const;
        bool host_has_avatar() const;
        int max_players() const;
        bool resumed() const;
        void send_join( const player_credentials &player );
        bool join_is_sent() const;
        void send( const std::string &json );
        bool recv_pop( std::string &out );

    private:
        struct impl;
        std::unique_ptr<impl> impl_;
        std::atomic<bool> enabled_{ false };
        void close_transport();
};

// Owner-thread adapter for existing gameplay/menu callers. No fallback global
// connection is created when there is no game/application owner.
client_connection *current_client_connection();
client_connection *current_client_connection( world_session &session );
const client_connection *current_client_connection( const world_session &session );

bool is_client_mode();
bool is_client_mode( const world_session &session );
void set_client_mode( bool enabled );
void set_client_mode( world_session &session, bool enabled );

// Connect to server and validate version/password immediately.
// Returns true on success (welcome received).  On false, call
// client_connect_error() to get the human-readable rejection reason.
bool client_connect( world_session &session, const std::string &host, uint16_t port,
                     const std::string &name, const std::string &password = "",
                     const std::string &version = "" );
bool client_connect( const std::string &host, uint16_t port,
                     const std::string &name, const std::string &password = "",
                     const std::string &version = "" );
// Error text from the last failed client_connect() call.
std::string client_connect_error( const world_session &session );
std::string client_connect_error();
// Canonical endpoint derived from the local connection request, not host data.
std::string client_identity_scope();
std::string client_identity_scope( const world_session &session );

// Send the deferred join message. No-op if already sent or not connected.
// Called by client_process_incoming() on the first game tick.
void client_send_join( const player_credentials &player );
void client_send_join( world_session &session, const player_credentials &player );

// Returns true after client_send_join() has fired (i.e. the save is loaded and
// the join handshake has been queued for reliable delivery).
bool client_join_is_sent();
bool client_join_is_sent( const world_session &session );

// Queue an action JSON for transmission on the Rust transport worker.
void client_send( const std::string &json );
void client_send( world_session &session, const std::string &json );

// Pop one incoming message from the recv queue. Returns false when empty.
// Used by mp_gamestate::client_process_incoming() to apply server state.
bool client_recv_pop( std::string &out );
bool client_recv_pop( world_session &session, std::string &out );

} // namespace cata_mp

#endif // CATA_SRC_MP_CLIENT_CONN_H
