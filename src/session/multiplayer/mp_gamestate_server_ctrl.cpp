#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_gamestate.h"

#include <cstdint>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "activities/player_activity.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/type_id.h"
#include "session/multiplayer/mp_protocol.h"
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

mp_roster_entry build_host_roster_entry( const ccb::sim::WorldRuntime &rt )
{
    const Character &u = rt.u();
    const auto hp = mp_worst_limb_hp( u );
    const auto *ops = rt.session_domain_ops();
    mp_roster_entry host_entry;
    host_entry.player_id = ops != nullptr ? ops->get_player_id_str( u ) : std::string();
    host_entry.character_id = u.getID().get_value();
    host_entry.name = u.identity().name;
    host_entry.pos = u.pos_abs();
    host_entry.hp_cur = hp.first;
    host_entry.hp_max = hp.second;
    host_entry.morale = u.get_morale_level();
    host_entry.move_mode = u.body_state().move_mode.str();
    host_entry.activity = u.mind().activity ? u.mind().activity.id().str() : "";
    host_entry.activity_pct = mp_compute_activity_pct( rt, u.mind().activity );
    host_entry.ready = true;
    host_entry.is_host = true;
    return host_entry;
}

mp_roster_entry build_peer_roster_entry( const ccb::sim::WorldRuntime *rt,
        const std::shared_ptr<server> &srv, uint64_t peer_id, remote_player_session &peer )
{
    mp_roster_entry re;
    re.peer_id = peer_id;
    re.player_id = peer.credentials.id.str();
    re.character_id = peer.actor.id().get_value();
    re.name = peer.observation.partner_name_cached;
    if( rt != nullptr ) {
        if( const npc *actor = mp_remote_actor( *rt, peer ) ) {
            const auto hp = mp_worst_limb_hp( *actor );
            re.name = actor->identity().name;
            re.pos = actor->pos_abs();
            re.hp_cur = hp.first;
            re.hp_max = hp.second;
            re.morale = actor->get_morale_level();
            re.move_mode = actor->current_movement_mode().str();
        }
    }
    re.activity = peer.observation.partner_activity;
    re.activity_pct = peer.observation.partner_activity_pct;
    re.ping_ms = srv ? srv->peer_ping_ms( peer_id ) : -1;
    re.ready = peer.turn.client_acted_this_turn;
    re.waiting_choice = peer.pending_choice.has_value();
    return re;
}
} // namespace

namespace cata_mp
{
using namespace ccb::internal::mp_split;

bool mp_request_host_session( world_session &session, uint16_t port,
                              const std::string &password, const std::string &version,
                              int room_players, const std::string &bind_ip,
                              bool host_has_avatar, const std::vector<std::string> &mods,
                              const std::string &content_hash )
{
    if( is_client_mode( session ) || !valid_room_size( room_players ) ) {
        return false;
    }
    if( session.hosting.running() ) {
        return true;
    }
    set_host_mode( session, true );
    if( !host_has_avatar ) {
        set_server_mode( session, true );
    }
    session.pending_host_start = world_session::host_start_request{
        port,
        password,
        version,
        room_players,
        bind_ip.empty() ? std::string( "0.0.0.0" ) : bind_ip,
        host_has_avatar,
        mods,
        content_hash
    };
    return true;
}

void mp_set_host_wait_hooks( world_session &session, const server_wait_hooks &hooks )
{
    session.pending_wait_hooks = hooks;
    session.hosting.set_wait_hooks( hooks );
}

bool mp_server_broadcast_chat( ccb::sim::WorldRuntime &rt, const std::string &from,
                               const std::string &text )
{
    world_session &session = *rt.multiplayer_session();
    const auto srv = get_active_server( session );
    if( !srv || text.empty() ) {
        return false;
    }
    std::ostringstream oss;
    {
        JsonOut jo( oss );
        jo.start_object();
        jo.member( "type", "chat" );
        jo.member( "from", from.empty() ? std::string( "Server" ) : from );
        jo.member( "text", text );
        jo.member( "host", true );
        jo.end_object();
    }
    srv->post_broadcast( oss.str() + "\n" );
    if( !is_server_mode( session ) ) {
        mp_chat_display( rt, from, text, true );
    }
    return true;
}

bool mp_server_kick_peer( ccb::sim::WorldRuntime &rt, uint64_t peer_id,
                          const std::string &reason )
{
    world_session &session = *rt.multiplayer_session();
    auto it = session.remote_players.find( peer_id );
    if( it == session.remote_players.end() || !it->second ) {
        return false;
    }
    remote_player_session &peer = *it->second;
    if( const auto srv = get_active_server( session ) ) {
        srv->post_reject_code( peer.admission, reject_code::invalid_credentials, reason );
    }
    remove_remote_player( rt, peer );
    return true;
}

bool mp_server_save_connected_players( ccb::sim::WorldRuntime &rt )
{
    return mp_save_remote_player( rt );
}

std::vector<mp_roster_entry> mp_get_roster_snapshot( const world_session &session )
{
    std::vector<mp_roster_entry> roster;
    const auto srv = get_active_server( session );
    const bool host_has_avatar = !is_server_mode( session ) && ( !srv || srv->host_has_avatar() );
    const ccb::sim::WorldRuntime *rt = session.world();
    if( host_has_avatar && rt != nullptr && rt->primary_avatar() != nullptr ) {
        roster.push_back( build_host_roster_entry( *rt ) );
    }
    for( const auto &entry : session.remote_players ) {
        if( !entry.second || !entry.second->connected ) {
            continue;
        }
        roster.push_back( build_peer_roster_entry( rt, srv, entry.first, *entry.second ) );
    }
    return roster;
}

bool mp_shutdown_host_session( ccb::sim::WorldRuntime &rt, const std::string &reason )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_mp_mode( session ) && !is_hosting( session ) ) {
        return false;
    }
    const auto *ops = rt.session_domain_ops();
    bool saved = mp_save_remote_player( rt );
    if( ops != nullptr && rt.current_world() != nullptr ) {
        saved = ops->save_world( rt ) && saved;
    }
    session.hosting.shutdown_gracefully( reason );
    for( auto it = session.remote_players.begin(); it != session.remote_players.end(); ) {
        remote_player_session &guest = *it++->second;
        release_remote_player( rt, guest );
    }
    mp_on_world_exit( rt );
    if( ops != nullptr ) {
        ops->unload_creatures_outside_resident_maps( rt );
    }
    if( !is_server_mode( session ) ) {
        ccb::sim::session::invalidate_main_ui();
    }
    return saved;
}

bool mp_close_host_session( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    WORLD *cur = rt.current_world();
    const auto *ops = rt.session_domain_ops();
    if( ( !is_host_mode( session ) && !is_server_mode( session ) ) ||
        is_client_mode( session ) || ops == nullptr || ops->is_quitting( rt ) ||
        cur == nullptr || !ops->save_world( rt ) ) {
        return false;
    }

    if( is_server_mode( session ) ) {
        return mp_shutdown_host_session( rt );
    }
    mp_notify_session_ending( session );
    for( auto it = session.remote_players.begin(); it != session.remote_players.end(); ) {
        remote_player_session &guest = *it++->second;
        release_remote_player( rt, guest );
    }
    mp_on_world_exit( rt );
    ops->unload_creatures_outside_resident_maps( rt );
    ccb::sim::session::invalidate_main_ui();
    return true;
}

} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
