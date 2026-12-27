#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_gamestate.h"

#include <cstdint>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_opinion.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "protocol/handles.h"
#include "session/multiplayer/mp_actor_binding.h"
#include "session/multiplayer/mp_log.h"
#include "session/multiplayer/mp_player_view.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;

void spawn_client_host_npc( ccb::sim::WorldRuntime &rt, world_session &session,
                            const tripoint_abs_ms &abs_pos, const std::string &name )
{
    shared_ptr_fast<npc> host_npc = make_shared_fast<npc>();
    host_npc->bind_world( &rt );
    host_npc->normalize();
    if( const auto *ops = rt.session_domain_ops() ) {
        if( auto *sim = rt.sim_ops() ) {
            ops->set_npc_id( *host_npc, sim->assign_npc_id_raw() );
        }
    }
    host_npc->set_value( "mp_proxy", std::string( "1" ) );
    host_npc->identity().name = name.empty() ? "host" : name;
    host_npc->spawn_at_precise( abs_pos );
    overmapbuffer &omb = *rt.overmaps();
    omb.insert_npc( host_npc );
    if( const auto *ops = rt.session_domain_ops() ) {
        ops->load_npcs( rt );
    }
    session.client_host_actor.bind_view( *host_npc, *rt.npc_lifetimes() );
    session.client_host_spawned = true;
    session.replication.client.client_host_gender_initialized = false;

    npc *hn = mp_host_view_actor( rt );
    if( hn ) {
        hn->set_attitude( NPCATT_FOLLOW );
        hn->set_fac( faction_id( "your_followers" ) );
        hn->chatbin.first_topic = "TALK_FRIEND";
        hn->op_of_u.trust = 10;
        hn->op_of_u.value = 10;
        if( auto *sim = rt.sim_ops() ) {
            sim->add_npc_follower( hn->getID().get_value() );
        }
    }
    mp_log( "[cdda-mp] HOST-OVERLAY: spawned host NPC '" + host_npc->identity().name +
            "' at abs " + abs_pos.to_string() );
}

void move_client_host_npc_to_bubble( ccb::sim::WorldRuntime &rt, map &m, npc &host_npc,
                                     const tripoint_bub_ms &bub, bool host_in_vehicle )
{
    if( host_npc.body_state().in_vehicle ) {
        if( m.veh_at( host_npc.pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
            if( const auto *ops = rt.session_domain_ops() ) {
                const tripoint_bub_ms cur_p = host_npc.pos_bub();
                ops->unboard_vehicle( m, ccb::protocol::world_coord{ cur_p.x(), cur_p.y(), cur_p.z() } );
            }
        } else {
            host_npc.body_state().in_vehicle = false;
            host_npc.body_state().controlling_vehicle = false;
        }
    }
    host_npc.setpos( m, bub );
    if( host_in_vehicle &&
        m.veh_at( host_npc.pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
        if( const auto *ops = rt.session_domain_ops() ) {
            const tripoint_bub_ms new_p = host_npc.pos_bub();
            ops->board_vehicle( m, ccb::protocol::world_coord{ new_p.x(), new_p.y(), new_p.z() },
                                &host_npc );
        }
    }
}

mp_roster_entry build_host_roster_entry( const JsonObject &message, const std::string &host_str )
{
    mp_roster_entry e;
    e.player_id = host_str;
    e.character_id = message.get_int( "host_actor_id", -1 );
    e.name = message.get_string( "host_name", "host" );
    if( message.has_object( "host_pos" ) ) {
        const JsonObject hp = message.get_object( "host_pos" );
        hp.allow_omitted_members();
        e.pos = tripoint_abs_ms( hp.get_int( "x", 0 ), hp.get_int( "y", 0 ), hp.get_int( "z", 0 ) );
    }
    e.hp_cur = message.get_int( "host_hp_cur", 0 );
    e.hp_max = message.get_int( "host_hp_max", 0 );
    e.morale = message.get_int( "host_morale", 0 );
    e.move_mode = message.get_string( "host_move_mode", "" );
    e.activity = message.get_string( "host_activity", "" );
    e.activity_pct = message.get_int( "host_activity_pct", 0 );
    e.ready = true;
    e.is_host = true;
    return e;
}

mp_roster_entry build_self_roster_entry( const ccb::sim::WorldRuntime &rt,
        const JsonObject &message,
        const std::string &self_str )
{
    const world_session &session = *rt.multiplayer_session();
    const Character &u = rt.u();
    const auto hp = mp_worst_limb_hp( u );
    mp_roster_entry e;
    e.player_id = self_str;
    e.character_id = message.get_int( "self_actor_id", u.getID().get_value() );
    e.name = u.identity().name;
    e.pos = u.pos_abs();
    e.hp_cur = hp.first;
    e.hp_max = hp.second;
    e.morale = u.get_morale_level();
    e.move_mode = u.body_state().move_mode.str();
    e.activity = u.mind().activity ? u.mind().activity.id().str() : "";
    e.activity_pct = mp_compute_activity_pct( rt, u.mind().activity );
    e.ping_ms = message.get_int( "self_ping_ms", -1 );
    e.ready = session.client_turn.client_waiting_for_ack || u.get_moves() <= 0;
    e.waiting_choice = message.get_bool( "waiting_choice", false );
    e.is_self = true;
    return e;
}

mp_roster_entry build_remote_roster_entry( const JsonObject &member )
{
    mp_roster_entry e;
    uint64_t peer_id = 0;
    member.read( "peer_id", peer_id );
    e.peer_id = peer_id;
    e.player_id = member.get_string( "player", "" );
    e.character_id = member.get_int( "character_id", -1 );
    e.name = member.get_string( "name", "" );
    member.read( "position", e.pos );
    e.hp_cur = member.get_int( "hp_cur", 0 );
    e.hp_max = member.get_int( "hp_max", 0 );
    e.morale = member.get_int( "morale", 0 );
    e.move_mode = member.get_string( "move_mode", "" );
    e.activity = member.get_string( "activity", "" );
    e.activity_pct = member.get_int( "activity_pct", 0 );
    e.ping_ms = member.get_int( "ping_ms", -1 );
    e.ready = member.get_bool( "ready", false );
    e.waiting_choice = member.get_bool( "waiting_choice", false );
    return e;
}

} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void update_client_host_npc( ccb::sim::WorldRuntime &rt, const tripoint_abs_ms &abs_pos,
                             const std::string &name,
                             bool host_in_vehicle, bool host_ctrl_veh )
{
    map &m = rt.current_map();
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
    world_session &session = *rt.multiplayer_session();

    if( !session.client_host_spawned ) {
        spawn_client_host_npc( rt, session, abs_pos, name );
        return;
    }

    npc *host_npc = mp_host_view_actor( rt );
    if( !host_npc ) {
        if( m.inbounds( abs_pos ) ) {
            if( npc *retained = session.client_host_actor.retained( *rt.npc_lifetimes() ) ) {
                retained->spawn_at_precise( abs_pos );
                if( const auto *ops = rt.session_domain_ops() ) {
                    ops->load_npcs( rt );
                }
            }
        }
        return;
    }
    if( !name.empty() && host_npc->identity().name != name ) {
        host_npc->identity().name = name;
    }
    if( !host_npc->is_player_ally() ) {
        host_npc->set_attitude( NPCATT_FOLLOW );
        host_npc->set_fac( faction_id( "your_followers" ) );
        host_npc->chatbin.first_topic = "TALK_FRIEND";
        host_npc->op_of_u.trust = 10;
        host_npc->op_of_u.value = 10;
        if( auto *sim = rt.sim_ops() ) {
            sim->add_npc_follower( host_npc->getID().get_value() );
        }
    }
    const bool host_inb = m.inbounds( abs_pos );
    const std::string s = "recv_abs=" + abs_pos.to_string() +
                          " inbounds=" + std::to_string( host_inb ) +
                          " cur_bub=" + host_npc->pos_bub().to_string();
    if( s != session.presentation.last_overlay ) {
        session.presentation.last_overlay = s;
        mp_log( "[cdda-mp] HOST-OVERLAY: " + s );
    }
    if( host_inb ) {
        const tripoint_bub_ms bub = m.get_bub( abs_pos );
        if( bub != host_npc->pos_bub() ) {
            move_client_host_npc_to_bubble( rt, m, *host_npc, bub, host_in_vehicle );
        }
    }
    host_npc->body_state().in_vehicle = host_in_vehicle;
    host_npc->body_state().controlling_vehicle = host_ctrl_veh;
}

void apply_player_roster( ccb::sim::WorldRuntime &rt, const JsonObject &message )
{
    message.bind_world( &rt );
    world_session &session = *rt.multiplayer_session();
    const std::string host_str = message.get_string( "host_player", "" );
    const bool has_host = !host_str.empty() && message.get_bool( "host_has_avatar", true );
    const player_id host = has_host ? player_id( host_str ) : player_id();
    const player_id self( message.get_string( "self_player" ) );
    std::map<player_id, JsonObject> roster;
    std::vector<mp_roster_entry> next_roster;
    if( has_host ) {
        next_roster.push_back( build_host_roster_entry( message, host_str ) );
    }
    next_roster.push_back( build_self_roster_entry( rt, message, self.str() ) );
    for( const JsonObject member : message.get_array( "players" ) ) {
        member.allow_omitted_members();
        const player_id id( member.get_string( "player" ) );
        if( !id.valid() || ( has_host && id == host ) || id == self ||
            !roster.emplace( id, member ).second ) {
            throw std::runtime_error( "Invalid multiplayer roster identity" );
        }
        if( session.client_player_views.count( id ) == 0 && !member.has_object( "appearance" ) ) {
            throw std::runtime_error( "New player view requires a complete appearance" );
        }
        next_roster.push_back( build_remote_roster_entry( member ) );
    }
    session.client_host_player_id = host;
    for( const auto &entry : roster ) {
        auto &view = session.client_player_views[entry.first];
        if( !view ) {
            view = std::make_unique<player_view>();
        }
        apply_player_view( rt, entry.second, *view );
    }
    for( auto it = session.client_player_views.begin();
         it != session.client_player_views.end(); ) {
        if( roster.count( it->first ) == 0 ) {
            remove_player_view( rt, *it->second );
            it = session.client_player_views.erase( it );
        } else {
            ++it;
        }
    }
    session.client_roster = std::move( next_roster );
}

void apply_npc_roster( ccb::sim::WorldRuntime &rt, const JsonObject &message )
{
    message.bind_world( &rt );
    world_session &session = *rt.multiplayer_session();
    std::map<character_id, JsonObject> roster;
    for( const JsonObject member : message.get_array( "npcs" ) ) {
        member.allow_omitted_members();
        const int raw_id = member.get_int( "npc_id", -1 );
        const character_id id( raw_id );
        if( raw_id <= 0 || !id.is_valid() || !roster.emplace( id, member ).second ) {
            throw std::runtime_error( "Invalid multiplayer NPC roster identity" );
        }
        if( session.client_npc_views.count( id ) == 0 && !member.has_object( "appearance" ) ) {
            throw std::runtime_error( "New NPC view requires a complete appearance" );
        }
    }
    for( const auto &entry : roster ) {
        auto &view = session.client_npc_views[entry.first];
        if( !view ) {
            view = std::make_unique<npc_view>();
        }
        apply_npc_view( rt, entry.second, *view );
    }
    for( auto it = session.client_npc_views.begin();
         it != session.client_npc_views.end(); ) {
        if( roster.count( it->first ) == 0 ) {
            remove_npc_view( rt, *it->second );
            it = session.client_npc_views.erase( it );
        } else {
            ++it;
        }
    }
}

void leave_client_replica( ccb::sim::WorldRuntime &rt, const std::string &reason )
{
    rt.u().set_moves( 0 );
    if( const auto *ops = rt.session_domain_ops() ) {
        ops->set_quit_nosaved( rt );
    }
    mp_log_client( reason );
    rt.multiplayer_session()->client_turn.exit_reason = reason;
}

} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
