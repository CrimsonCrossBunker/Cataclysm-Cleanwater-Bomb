#pragma once
#ifndef CATA_SRC_MP_SESSION_STATE_API_H
#define CATA_SRC_MP_SESSION_STATE_API_H

#include <cstdint>
#include <string>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/map/point.h"

struct WORLD;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata_mp
{
struct server_wait_hooks;
struct world_session;

struct mp_roster_entry {
    uint64_t peer_id = 0;
    std::string player_id;
    int character_id = -1;
    std::string name;
    tripoint_abs_ms pos{ 0, 0, 0 };
    int hp_cur = 0;
    int hp_max = 0;
    int morale = 0;
    std::string move_mode;
    std::string activity;
    int activity_pct = 0;
    int ping_ms = -1;
    bool ready = false;
    bool waiting_choice = false;
    bool is_host = false;
    bool is_self = false;
};

// Cheap outer gate for the game loop.
bool is_session_active( const world_session &session );
bool is_session_active();

// Mode queries & setters.
bool is_server_mode( const world_session &session );
bool is_server_mode();
void set_server_mode( world_session &session, bool enabled );
void set_server_mode( bool enabled );

bool is_mp_mode( const world_session &session );

bool is_host_mode( const world_session &session );
bool is_host_mode();
void set_host_mode( world_session &session, bool enabled );
void set_host_mode( bool enabled );

bool is_hosting( const world_session &session );
bool is_hosting();

void refresh_resident_regions( ccb::sim::WorldRuntime &rt, bool before_primary_relocation = false );
void refresh_resident_regions( bool before_primary_relocation = false );

void mp_on_world_exit( ccb::sim::WorldRuntime &rt );
void mp_on_world_exit();

void mp_cleanup_stale_npcs_after_load( ccb::sim::WorldRuntime &rt );
void mp_cleanup_stale_npcs_after_load();

// Host / welcome metadata accessors.
unsigned int mp_host_world_seed();
void mp_set_host_world_name( world_session &session, const std::string &name );
void mp_set_host_world_name( const std::string &name );
std::string mp_get_host_world_name();
void mp_capture_host_omt( world_session &session, const tripoint_abs_omt &p );
void mp_capture_host_omt( const tripoint_abs_omt &p );
bool mp_host_omt_valid();
tripoint_abs_omt mp_host_omt();
tripoint_abs_omt mp_client_spawn_omt( const world_session &session );

void mp_store_pending_welcome( world_session &session, const std::string &msg );
void mp_store_pending_welcome( const std::string &msg );
void mp_client_prepare_spawn( ccb::sim::WorldRuntime &rt );

std::string mp_client_host_world_name();
void mp_set_client_host_world_name( world_session &session, const std::string &name );
void mp_set_client_host_world_name( const std::string &name );

void mp_set_host_player_name( world_session &session, const std::string &name );
void mp_set_host_player_name( const std::string &name );
std::string mp_get_host_player_name();
std::string mp_client_host_player_name();
void mp_set_client_host_player_name( world_session &session, const std::string &name );
void mp_set_client_host_player_name( const std::string &name );

// Session end & persistence hooks.
void mp_notify_session_ending( world_session &session );
void mp_notify_session_ending();
void mp_after_quicksave( ccb::sim::WorldRuntime &rt );
void mp_after_quicksave();
bool mp_save_remote_player( ccb::sim::WorldRuntime &rt );
bool mp_save_remote_player();

// Main-menu / CLI host & join flows.
bool mp_menu_start_host_session();
bool mp_request_host_session( uint16_t port, const std::string &password,
                              const std::string &version );
bool mp_request_host_session( uint16_t port, const std::string &password,
                              const std::string &version, int room_players );
bool mp_request_host_session( world_session &session, uint16_t port, const std::string &password,
                              const std::string &version, int room_players,
                              const std::string &bind_ip, bool host_has_avatar,
                              const std::vector<std::string> &mods = {},
                              const std::string &content_hash = {} );
bool mp_menu_join_session();
void mp_menu_cancel_host();
bool mp_close_host_session( ccb::sim::WorldRuntime &rt );
bool mp_close_host_session();

// Dedicated server control APIs (consumed by server runner & session menus).
void mp_set_host_wait_hooks( world_session &session, const server_wait_hooks &hooks );
bool mp_server_broadcast_chat( ccb::sim::WorldRuntime &rt, const std::string &from,
                               const std::string &text );
bool mp_server_kick_peer( ccb::sim::WorldRuntime &rt, uint64_t peer_id,
                          const std::string &reason = "Kicked by server" );
bool mp_server_save_connected_players( ccb::sim::WorldRuntime &rt );
std::vector<mp_roster_entry> mp_get_roster_snapshot( const world_session &session );
bool mp_shutdown_host_session( ccb::sim::WorldRuntime &rt,
                               const std::string &reason = "Server shutting down" );

// UI & presentation triggers.
void ensure_mp_hud();
void mp_open_session_menu();
void mp_open_chat();
void mp_log( const std::string &msg );
void mp_log_safemode_check( const ccb::sim::WorldRuntime &rt, int newseen, int mostseen,
                            int safe_mode );

std::string mp_game_report_section( const world_session &session );
::WORLD *mp_ensure_client_scratch_world();

// Per-world MP marker & compatibility checks.
struct mp_world_marker {
    std::string first_seen_iso;
    std::string last_seen_iso;
    std::string last_role;
};
bool mp_world_has_history( const std::string &worldname );
std::string mp_world_marker_badge( const std::string &worldname );
bool mp_world_coop_block( const std::string &worldname,
                          std::vector<std::string> &block_reasons,
                          std::vector<std::string> &warn_reasons );
bool mp_load_promote_prompt( const std::string &worldname );
void mp_world_marker_update( ccb::sim::WorldRuntime &rt );
void mp_world_marker_update();

// Recent-hosts history persisted under config/mp_recent_hosts.json.
struct mp_recent_host {
    std::string host;
    uint16_t port;
    std::string label;
};
std::vector<mp_recent_host> mp_recent_hosts_load();
void mp_recent_hosts_save( const std::vector<mp_recent_host> &hosts );
void mp_recent_hosts_remember( const std::string &host, uint16_t port,
                               const std::string &label );
std::string mp_menu_coop_status_text();

} // namespace cata_mp

#endif // CATA_SRC_MP_SESSION_STATE_API_H
