#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_gamestate.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "activities/player_activity.h"
#include "protocol/component_schema.h"
#include "domains/systems/rng.h"
#include "sim/world/component_codec.h"
#include "domains/systems/translations.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/character/effect.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/creatures/mtype.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc_opinion.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vehicle.h"
#include "session/multiplayer/mp_player_view.h"
#include "session/multiplayer/mp_log.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/type_id.h"
#include "protocol/handles.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_sim_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void client_teleport_avatar( ccb::sim::WorldRuntime &rt, const tripoint_abs_ms &abs_pos )
{
    Character &u = rt.u();
    map &terrain = rt.current_map();
    if( !terrain.inbounds_z( abs_pos.z() ) ) {
        return;
    }
    const tripoint_abs_sm center = project_to<coords::sm>( abs_pos );
    const tripoint_abs_sm origin = center - point_rel_sm( HALF_MAPSIZE, HALF_MAPSIZE );
    if( !terrain.has_loaded_submap( center ) ) {
        mp_client_apply_host_seed( rt );
        terrain.load( origin, true );
    }
    if( !terrain.has_loaded_submap( center ) ) {
        return;
    }
    if( terrain.get_abs_sub().z() != abs_pos.z() ) {
        if( const auto *ops = rt.session_domain_ops() ) {
            ops->map_vertical_shift( terrain, abs_pos.z() );
        }
    }
    const point_rel_sm displacement = origin.xy() - terrain.get_abs_sub().xy();
    for( point_rel_sm remaining = displacement; remaining != point_rel_sm::zero; ) {
        const point_rel_sm step( std::clamp( remaining.x(), -1, 1 ),
                                 std::clamp( remaining.y(), -1, 1 ) );
        terrain.shift( step );
        remaining -= step;
    }
    apply_pending_terrain( rt );
    if( u.pos_abs() != abs_pos ) {
        u.setpos( terrain, terrain.get_bub( abs_pos ), false );
    }
    world_session &session = *rt.multiplayer_session();
    auto &pending = session.replication.client.pending_terrain;
    for( auto it = pending.begin(); it != pending.end(); ) {
        const point_abs_sm p = it->first.xy();
        const bool nearby = square_dist( p, center.xy() ) <= MAPSIZE;
        it = nearby ? std::next( it ) : pending.erase( it );
    }
    session.replication.client.position_received = true;
}

static void spawn_client_host_npc( ccb::sim::WorldRuntime &rt, world_session &session,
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

    // Apply ally status AFTER load_npcs so the NPC is fully wired into the
    // game state (faction manager, critter tracker, etc.).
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

static void move_client_host_npc_to_bubble( ccb::sim::WorldRuntime &rt, map &m, npc &host_npc,
        const tripoint_bub_ms &bub, bool host_in_vehicle )
{
    // Mirror SP avatar_action::move boarding semantics for the host proxy:
    // unboard from current tile before setpos, board at the new tile if
    // boardable AND the host says they're in a vehicle.  Without this the
    // proxy renders walking next to the car while the host is driving.
    // Guard against stale in_vehicle (set by previous broadcast where the
    // host was in a vehicle that has since moved or unloaded).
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
        // NPC left the reality bubble — still in overmap buffer, just not loaded.
        // Don't reset spawned state or we'll create a duplicate on the next tick.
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
    // Re-apply ally status every position update — cheap and idempotent, ensures
    // settings survive save/load cycles where the NPC may reload with neutral defaults.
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
    // Diagnose "host overlay stuck on client" when position/inbounds/bubble tile changes.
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
    // Apply driving state every tick so the proxy's flags track the host even when
    // position didn't change (idling at the wheel, cruise mode).
    host_npc->body_state().in_vehicle = host_in_vehicle;
    host_npc->body_state().controlling_vehicle = host_ctrl_veh;
}

void apply_player_roster( ccb::sim::WorldRuntime &rt, const JsonObject &message )
{
    message.bind_world( &rt );
    world_session &session = *rt.multiplayer_session();
    const player_id host( message.get_string( "host_player" ) );
    const player_id self( message.get_string( "self_player" ) );
    std::map<player_id, JsonObject> roster;
    for( const JsonObject member : message.get_array( "players" ) ) {
        member.allow_omitted_members();
        const player_id id( member.get_string( "player" ) );
        if( !id.valid() || id == host || id == self || !roster.emplace( id, member ).second ) {
            throw std::runtime_error( "Invalid multiplayer roster identity" );
        }
        if( session.client_player_views.count( id ) == 0 && !member.has_object( "appearance" ) ) {
            throw std::runtime_error( "New player view requires a complete appearance" );
        }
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
    // Retain the client role until world cleanup. The loaded world contains
    // replica state and must never fall through to the solo simulation.
    rt.u().set_moves( 0 );
    if( const auto *ops = rt.session_domain_ops() ) {
        ops->set_quit_nosaved( rt );
    }
    mp_log_client( reason );
    rt.multiplayer_session()->client_turn.exit_reason = reason;
}

namespace
{

struct monster_sync_stats {
    int n_recv = 0;
    int n_spawned = 0;
    int n_culled = 0;
    std::string culled_log;
};

void remove_monster_mirror( ccb::sim::WorldRuntime &rt, monster_mirrors &mirrors,
                            std::unordered_set<monster *> &in_region,
                            monster_sync_stats &stats, uint32_t id )
{
    rt.multiplayer_session()->replication.client.ever_seen_nids.erase( id );
    if( monster *removed = mirrors.unbind( id ) ) {
        stats.culled_log += removed->type->id.str() + "(nid=" + std::to_string( id ) + ") ";
        ++stats.n_culled;
        in_region.erase( removed );
        rt.creatures()->remove( *removed );
    }
}

monster *adopt_or_spawn_monster_mirror( ccb::sim::WorldRuntime &rt, JsonObject &mo,
                                        uint32_t nid, int server_hp,
                                        const tripoint_abs_ms &target,
                                        const std::vector<shared_ptr_fast<monster>> &mons,
                                        map &m, monster_mirrors &mirrors,
                                        const std::unordered_set<monster *> &matched,
                                        monster_sync_stats &stats )
{
    // --- Primary lookup: stable network ID ---
    monster *best = mirrors.find( nid );

    // --- Fallback: proximity + type for monsters not yet assigned an ID ---
    // Covers a new admission: native monsters do not carry another host's IDs.
    if( best == nullptr ) {
        std::string id_str;
        mo.read( "id", id_str );
        if( !id_str.empty() ) {
            const mtype_id mid( id_str );
            int best_dist = 15;
            for( const auto &ptr : mons ) {
                monster *mon = ptr.get();
                if( !mon || mon->type->id != mid || matched.count( mon ) ) {
                    continue;
                }
                const uint32_t existing = mirrors.known_id( *mon );
                if( existing != 0 && existing != nid ) {
                    continue; // Already tracked under a different server ID
                }
                const tripoint_abs_ms mp = mon->pos_abs();
                const int dist = std::abs( mp.x() - target.x() ) + std::abs( mp.y() - target.y() );
                if( dist < best_dist ) {
                    best_dist = dist;
                    best = mon;
                }
            }
            // Assign the server's ID so future lookups are O(1).
            if( best != nullptr && !mirrors.bind( nid, *best ) ) {
                return nullptr;
            }
        }
    }

    // --- Spawn: server has a monster the client doesn't know about ---
    if( best == nullptr && m.inbounds( target ) && server_hp > 0 ) {
        std::string id_str;
        mo.read( "id", id_str );
        if( !id_str.empty() ) {
            const tripoint_bub_ms bub = m.get_bub( target );
            if( auto *sim = rt.sim_ops() ) {
                best = sim->place_critter_at(
                           id_str, ccb::protocol::world_coord{ bub.x(), bub.y(), bub.z() } );
            }
            if( best != nullptr ) {
                best->set_hp( server_hp );
                if( !mirrors.bind( nid, *best ) ) {
                    rt.creatures()->remove( *best );
                    best = nullptr;
                }
            }
            if( best != nullptr ) {
                ++stats.n_spawned;
                const bool silently_dropped = nid != 0 &&
                                              rt.multiplayer_session()->replication.client.ever_seen_nids.count( nid );
                mp_log( "[cdda-mp] MON-SPAWN: " + id_str + " nid=" +
                        std::to_string( nid ) + " @ " + std::to_string( target.x() ) +
                        "," + std::to_string( target.y() ) + " hp=" +
                        std::to_string( server_hp ) );
                if( silently_dropped ) {
                    mp_log( "[cdda-mp] MON-RESPAWN-DROPPED: nid=" + std::to_string( nid ) +
                            " (" + id_str + ") re-spawned but host never removed it — "
                            "client silently lost & re-added it (resurrection flicker)" );
                }
            }
        }
    }
    return best;
}

ccb::sim::mp_monster_snapshot_record decode_mp_monster_snapshot( const JsonObject &mo )
{
    ccb::sim::mp_monster_snapshot_record rec;
    const auto &schema = ccb::sim::mp_monster_snapshot_schema();
    schema.apply_defaults( rec );
    for( const ccb::protocol::field_descriptor<ccb::sim::mp_monster_snapshot_record> &f :
         schema.fields ) {
        const std::string key( f.name );
        if( !mo.has_member( key ) || !f.setter ) {
            continue;
        }
        if( std::holds_alternative<std::uint64_t>( f.default_value ) ) {
            std::int64_t iv = 0;
            if( mo.read( key, iv ) && iv >= 0 ) {
                f.setter( rec, ccb::protocol::field_value{ static_cast<std::uint64_t>( iv ) } );
            }
        } else if( std::holds_alternative<std::int64_t>( f.default_value ) ) {
            std::int64_t iv = 0;
            if( mo.read( key, iv ) ) {
                f.setter( rec, ccb::protocol::field_value{ iv } );
            }
        } else if( std::holds_alternative<std::string>( f.default_value ) ) {
            std::string sv;
            if( mo.read( key, sv ) ) {
                f.setter( rec, ccb::protocol::field_value{ std::move( sv ) } );
            }
        }
    }
    return rec;
}

// A mount marker is not a transferable mount relationship.
const efftype_id effect_ridden( "ridden" );

void restore_monster_effects( monster &subject, const JsonObject &record )
{
    if( !record.has_array( "effects" ) ) {
        return;
    }
    std::vector<effect> snapshot;
    for( JsonObject data : record.get_array( "effects" ) ) {
        const efftype_id id( data.get_string( "eff_type" ) );
        const bodypart_str_id body_part( data.get_string( "bp" ) );
        if( !id.is_valid() || id == effect_ridden ||
            ( !body_part.is_null() && !body_part.is_valid() ) ) {
            return;
        }
        effect entry;
        entry.deserialize( data );
        snapshot.push_back( entry );
    }
    if( subject.has_effect( effect_ridden ) ) {
        snapshot.push_back( subject.get_effect( effect_ridden ) );
    }
    subject.restore_effects_snapshot( snapshot );
}

void sync_host_monster_entries( ccb::sim::WorldRuntime &rt, JsonObject &jo, creature_tracker &ct,
                                const std::vector<shared_ptr_fast<monster>> &mons,
                                map &m, monster_mirrors &mirrors,
                                std::unordered_set<monster *> &in_region,
                                std::unordered_set<monster *> &matched,
                                monster_sync_stats &stats )
{
    world_session &session = *rt.multiplayer_session();
    std::unordered_set<uint32_t> received_ids;
    for( const JsonValue &entry : jo.get_array( "monsters" ) ) {
        JsonObject mo = entry.get_object();
        mo.allow_omitted_members();
        ++stats.n_recv;

        const ccb::sim::mp_monster_snapshot_record snap = decode_mp_monster_snapshot( mo );
        if( snap.nid == 0 || !received_ids.insert( snap.nid ).second ) {
            continue;
        }
        const uint32_t nid = snap.nid;
        const int server_hp = snap.hp;
        if( server_hp == 0 ) {
            remove_monster_mirror( rt, mirrors, in_region, stats, nid );
            continue;
        }
        const tripoint_abs_ms target{ snap.x, snap.y, snap.z };

        monster *best = adopt_or_spawn_monster_mirror(
                            rt, mo, nid, server_hp, target, mons, m, mirrors, matched, stats );
        if( best == nullptr ) {
            continue;
        }

        matched.insert( best );
        session.replication.client.ever_seen_nids.insert( nid );

        if( best->pos_abs() != target && m.inbounds( target ) ) {
            const shared_ptr_fast<monster> occupant = ct.find( target );
            if( !occupant || occupant.get() == best ) {
                best->setpos( target, false );
            }
        }
        const mtype_id mtype( snap.id );
        if( mtype.is_valid() && best->type->id != mtype ) {
            best->restore_replica_type( mtype );
        }
        if( server_hp > 0 ) {
            best->set_hp( server_hp );
        }
        best->friendly = mo.get_int( "friendly", best->friendly );
        restore_monster_effects( *best, mo );
        if( mo.has_member( "nickname" ) ) {
            best->nickname = snap.nickname;
        }
        if( snap.facing >= 0 ) {
            best->facing = snap.facing == 0 ? FacingDirection::LEFT : FacingDirection::RIGHT;
        }
    }
}

void cull_local_in_region_monsters( ccb::sim::WorldRuntime &rt,
                                    const std::unordered_set<monster *> &in_region,
                                    monster_mirrors &mirrors,
                                    const std::unordered_set<monster *> &matched,
                                    monster_sync_stats &stats )
{
    std::vector<monster *> local_cull;
    std::vector<monster *> ordered_in_region( in_region.begin(), in_region.end() );
    std::sort( ordered_in_region.begin(), ordered_in_region.end(),
    []( const monster * lhs, const monster * rhs ) {
        return lhs->pos_abs() < rhs->pos_abs();
    } );
    for( monster *mon : ordered_in_region ) {
        if( mon && mirrors.known_id( *mon ) == 0 && !matched.count( mon ) && !mon->is_dead() ) {
            local_cull.push_back( mon );
        }
    }
    for( monster *mon : local_cull ) {
        stats.culled_log += mon->type->id.str() + "(local) ";
        ++stats.n_culled;
        rt.creatures()->remove( *mon );
    }
}

void cull_out_of_region_phantom_monsters( ccb::sim::WorldRuntime &rt,
        const std::vector<shared_ptr_fast<monster>> &mons,
        monster_mirrors &mirrors,
        const std::unordered_set<monster *> &matched,
        const std::unordered_set<monster *> &in_region,
        const tripoint_abs_ms &region_center,
        monster_sync_stats &stats )
{
    constexpr int PHANTOM_CULL_SYNCS = 3;
    std::unordered_map<std::string, int> seen_now;
    std::vector<monster *> phantom_cull;
    int n_phantom = 0;
    std::string phantom_log;
    const tripoint_abs_ms av = rt.u().pos_abs();
    world_session &session = *rt.multiplayer_session();
    for( const auto &ptr : mons ) {
        monster *mon = ptr.get();
        if( !mon || mirrors.known_id( *mon ) != 0 || matched.count( mon ) || mon->is_dead() ) {
            continue;
        }
        if( in_region.count( mon ) ) {
            continue; // inside cull region — already handled above
        }
        ++n_phantom;
        const tripoint_abs_ms mp = mon->pos_abs();
        const std::string key = mon->type->id.str() + "@" +
                                std::to_string( mp.x() ) + "," +
                                std::to_string( mp.y() ) + "," +
                                std::to_string( mp.z() );
        const auto prev = session.replication.client.phantom_strikes.find( key );
        const int strikes = ( prev != session.replication.client.phantom_strikes.end() ? prev->second :
                              0 ) + 1;
        seen_now[key] = strikes;
        phantom_log += mon->type->id.str() + "@dAvatar" +
                       std::to_string( std::max( std::abs( mp.x() - av.x() ),
                                       std::abs( mp.y() - av.y() ) ) ) +
                       "(s" + std::to_string( strikes ) + ") ";
        if( strikes >= PHANTOM_CULL_SYNCS ) {
            phantom_cull.push_back( mon );
        }
    }
    session.replication.client.phantom_strikes.swap( seen_now ); // drop keys not seen this sync
    for( monster *mon : phantom_cull ) {
        stats.culled_log += mon->type->id.str() + "(phantom) ";
        ++stats.n_culled;
        rt.creatures()->remove( *mon ); // clean despawn, no corpse
    }
    if( n_phantom != session.presentation.last_phantom || !phantom_cull.empty() ) {
        session.presentation.last_phantom = n_phantom;
        if( n_phantom > 0 ) {
            mp_log( "[cdda-mp] MON-PHANTOM: " + std::to_string( n_phantom ) +
                    " client-local monster(s) outside cull region (host has no copy)"
                    " culled=" + std::to_string( phantom_cull.size() ) +
                    " region_center=" + std::to_string( region_center.x() ) + "," +
                    std::to_string( region_center.y() ) +
                    " avatar=" + std::to_string( av.x() ) + "," +
                    std::to_string( av.y() ) + " [" + phantom_log + "]" );
        }
    }
}

} // namespace

void apply_monster_sync( ccb::sim::WorldRuntime &rt, JsonObject &jo )
{
    if( !jo.has_array( "monsters" ) ) {
        return;
    }
    jo.bind_world( &rt );

    creature_tracker &ct = *rt.creatures();
    const std::vector<shared_ptr_fast<monster>> &mons = ct.get_monsters_list();
    map &m = rt.current_map();

    world_session &session = *rt.multiplayer_session();
    monster_mirrors &mirrors = session.replication.client.monsters;
    mirrors.begin_sync( ct );

    std::optional<peek_authorization> peek;
    if( jo.has_object( "peek" ) ) {
        peek.emplace();
        jo.read( "peek", *peek, true );
    }
    constexpr int SYNC_RADIUS = 84; // match build_monster_list's broadcast radius
    const tripoint_abs_ms region_center = session.host_observation.mp_remote_pos;

    // Collect all client monsters inside the sync region for cleanup pass.
    std::unordered_set<monster *> in_region;
    for( const auto &ptr : mons ) {
        monster *mon = ptr.get();
        if( !mon ) {
            continue;
        }
        const tripoint_abs_ms mp = mon->pos_abs();
        if( ( std::abs( mp.x() - region_center.x() ) <= SYNC_RADIUS &&
              std::abs( mp.y() - region_center.y() ) <= SYNC_RADIUS &&
              mp.z() == region_center.z() ) || ( peek && peek->contains( mp, SYNC_RADIUS ) ) ) {
            in_region.insert( mon );
        }
    }

    std::unordered_set<monster *> matched;
    monster_sync_stats stats;
    sync_host_monster_entries( rt, jo, ct, mons, m, mirrors, in_region, matched, stats );
    cull_local_in_region_monsters( rt, in_region, mirrors, matched, stats );
    cull_out_of_region_phantom_monsters( rt, mons, mirrors, matched, in_region, region_center, stats );

    // A monster omitted from a delta keeps its existing mirror.
    if( jo.has_array( "removed_monsters" ) ) {
        for( const JsonValue &rv : jo.get_array( "removed_monsters" ) ) {
            const int id = rv.get_int();
            if( id > 0 ) {
                remove_monster_mirror( rt, mirrors, in_region, stats, static_cast<uint32_t>( id ) );
            }
        }
    }

    // Summary only when something changed (spawn/remove) — avoids per-turn spam.
    if( stats.n_spawned > 0 || stats.n_culled > 0 ) {
        mp_log( "[cdda-mp] MON-SYNC: host_sent=" + std::to_string( stats.n_recv ) +
                " in_region=" + std::to_string( in_region.size() ) +
                " matched=" + std::to_string( matched.size() ) +
                " spawned=" + std::to_string( stats.n_spawned ) +
                " removed=" + std::to_string( stats.n_culled ) +
                ( stats.culled_log.empty() ? "" : " [removed: " + stats.culled_log + "]" ) );
    }

    // Corpses and death effects are simulated by the host.
    ct.remove_dead();
}
} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
