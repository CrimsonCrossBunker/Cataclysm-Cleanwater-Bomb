#include "domains/multiplayer/mp_internal.h"
#include "mp_gamestate.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <exception>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "coordinates.h"
#include "json.h"
#include "json_loader.h"
#include "messages.h"
#include "mp_client_conn.h"
#include "mp_server.h"
#include "mp_world_session.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "string_formatter.h"
#include "translations.h"
#include "creature_tracker.h"
#include "dialogue_chatbin.h"
#include "effect.h"
#include "enums.h"
#include "line.h"
#include "map_scale_constants.h"
#include "mtype.h"
#include "monster.h"
#include "npc_opinion.h"
#include "overmapbuffer.h"
#include "vehicle.h"
#include "mp_player_view.h"
#include "mp_log.h"
#include "memory_fast.h"
#include "type_id.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/game/sim_world.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void client_teleport_avatar( const tripoint_abs_ms &abs_pos )
{
    avatar &u = get_avatar();
    map &terrain = get_map();
    if( !terrain.inbounds_z( abs_pos.z() ) ) {
        return;
    }
    const tripoint_abs_sm center = project_to<coords::sm>( abs_pos );
    const tripoint_abs_sm origin = center - point_rel_sm( HALF_MAPSIZE, HALF_MAPSIZE );
    if( !terrain.has_loaded_submap( center ) ) {
        mp_client_apply_host_seed();
        terrain.load( origin, true );
    }
    if( !terrain.has_loaded_submap( center ) ) {
        return;
    }
    if( terrain.get_abs_sub().z() != abs_pos.z() ) {
        ccb::domains::maps::vertical_shift( terrain,  abs_pos.z() );
    }
    const point_rel_sm displacement = origin.xy() - terrain.get_abs_sub().xy();
    for( point_rel_sm remaining = displacement; remaining != point_rel_sm::zero; ) {
        const point_rel_sm step( std::clamp( remaining.x(), -1, 1 ),
                                 std::clamp( remaining.y(), -1, 1 ) );
        terrain.shift( step );
        remaining -= step;
    }
    apply_pending_terrain();
    if( u.pos_abs() != abs_pos ) {
        u.setpos( terrain, terrain.get_bub( abs_pos ), false );
    }
    auto &pending = mp_session().replication.client.pending_terrain;
    for( auto it = pending.begin(); it != pending.end(); ) {
        const point_abs_sm p = it->first.xy();
        const bool nearby = square_dist( p, center.xy() ) <= MAPSIZE;
        it = nearby ? std::next( it ) : pending.erase( it );
    }
    mp_session().replication.client.position_received = true;
}

void update_client_host_npc( const tripoint_abs_ms &abs_pos, const std::string &name,
                             bool host_in_vehicle, bool host_ctrl_veh )
{
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    map &m = get_map();

    if( !mp_session().client_host_spawned ) {
        shared_ptr_fast<npc> host_npc = make_shared_fast<npc>();
        host_npc->normalize();
        ccb::domains::character::setID( *(host_npc),  g->assign_npc_id() );
        host_npc->set_value( "mp_proxy", std::string( "1" ) );
        host_npc->identity().name = name.empty() ? "host" : name;
        host_npc->spawn_at_precise( abs_pos );
        overmap_buffer.insert_npc( host_npc );
        g->load_npcs();
        mp_session().client_host_actor.bind_view( *host_npc, g->npc_lifetimes() );
        mp_session().client_host_spawned = true;

        // Apply ally status AFTER load_npcs so the NPC is fully wired into the
        // game state (faction manager, critter tracker, etc.).
        npc *hn = mp_host_view_actor();
        if( hn ) {
            hn->set_attitude( NPCATT_FOLLOW );
            hn->set_fac( faction_id( "your_followers" ) );
            hn->chatbin.first_topic = "TALK_FRIEND";
            hn->op_of_u.trust = 10;
            hn->op_of_u.value = 10;
            g->add_npc_follower( hn->getID() );
        }
        mp_log( "[cdda-mp] HOST-OVERLAY: spawned host NPC '" + host_npc->identity().name +
                "' at abs " + abs_pos.to_string() );
        return;
    }

    npc *host_npc = mp_host_view_actor();
    if( !host_npc ) {
        // NPC left the reality bubble — still in overmap buffer, just not loaded.
        // Don't reset spawned state or we'll create a duplicate on the next tick.
        // If they're far enough to load, request a map reload in their direction.
        if( m.inbounds( abs_pos ) ) {
            if( npc *retained = mp_session().client_host_actor.retained( g->npc_lifetimes() ) ) {
                retained->spawn_at_precise( abs_pos );
                g->load_npcs();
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
        g->add_npc_follower( host_npc->getID() );
    }
    const bool host_inb = m.inbounds( abs_pos );
    {
        // Diagnose "host overlay stuck on client": logs whenever the received host
        // abs position, its in-bounds status, or the overlay's current bubble tile
        // changes.  If recv_abs keeps changing but cur_bub doesn't, the apply is
        // broken; if recv_abs stops changing, the host isn't broadcasting movement;
        // if inbounds=0, the host left the client's bubble and the overlay freezes.
        const std::string s = "recv_abs=" + abs_pos.to_string() +
                              " inbounds=" + std::to_string( host_inb ) +
                              " cur_bub=" + host_npc->pos_bub().to_string();
        if( s != mp_session().presentation.last_overlay ) {
            mp_session().presentation.last_overlay = s;
            mp_log( "[cdda-mp] HOST-OVERLAY: " + s );
        }
    }
    if( host_inb ) {
        const tripoint_bub_ms bub = m.get_bub( abs_pos );
        if( bub != host_npc->pos_bub() ) {
            // Mirror SP avatar_action::move boarding semantics for the host proxy:
            // unboard from current tile before setpos, board at the new tile if
            // boardable AND the host says they're in a vehicle.  Without this the
            // proxy renders walking next to the car while the host is driving.
            // Guard against stale in_vehicle (set by previous broadcast where the
            // host was in a vehicle that has since moved or unloaded).
            if( host_npc->body_state().in_vehicle ) {
                if( m.veh_at( host_npc->pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
                    ccb::domains::maps::unboard_vehicle( m,  host_npc->pos_bub() );
                } else {
                    host_npc->body_state().in_vehicle = false;
                    host_npc->body_state().controlling_vehicle = false;
                }
            }
            host_npc->setpos( m, bub );
            if( host_in_vehicle &&
                m.veh_at( host_npc->pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
                ccb::domains::maps::board_vehicle( m,  host_npc->pos_bub(), host_npc );
            }
        }
    }
    // Apply driving state every tick so the proxy's flags track the host even when
    // position didn't change (idling at the wheel, cruise mode).
    host_npc->body_state().in_vehicle = host_in_vehicle;
    host_npc->body_state().controlling_vehicle = host_ctrl_veh;
}

void apply_player_roster( const JsonObject &message )
{
    const player_id host( message.get_string( "host_player" ) );
    const player_id self( message.get_string( "self_player" ) );
    std::map<player_id, JsonObject> roster;
    for( const JsonObject member : message.get_array( "players" ) ) {
        member.allow_omitted_members();
        const player_id id( member.get_string( "player" ) );
        if( !id.valid() || id == host || id == self || !roster.emplace( id, member ).second ) {
            throw std::runtime_error( "Invalid multiplayer roster identity" );
        }
        if( mp_session().client_player_views.count( id ) == 0 && !member.has_object( "appearance" ) ) {
            throw std::runtime_error( "New player view requires a complete appearance" );
        }
    }
    mp_session().client_host_player_id = host;
    for( const auto &entry : roster ) {
        auto &view = mp_session().client_player_views[entry.first];
        if( !view ) {
            view = std::make_unique<player_view>();
        }
        apply_player_view( entry.second, *view );
    }
    for( auto it = mp_session().client_player_views.begin();
         it != mp_session().client_player_views.end(); ) {
        if( roster.count( it->first ) == 0 ) {
            remove_player_view( *it->second );
            it = mp_session().client_player_views.erase( it );
        } else {
            ++it;
        }
    }
}

void apply_npc_roster( const JsonObject &message )
{
    std::map<character_id, JsonObject> roster;
    for( const JsonObject member : message.get_array( "npcs" ) ) {
        member.allow_omitted_members();
        const int raw_id = member.get_int( "npc_id", -1 );
        const character_id id( raw_id );
        if( raw_id <= 0 || !id.is_valid() || !roster.emplace( id, member ).second ) {
            throw std::runtime_error( "Invalid multiplayer NPC roster identity" );
        }
        if( mp_session().client_npc_views.count( id ) == 0 && !member.has_object( "appearance" ) ) {
            throw std::runtime_error( "New NPC view requires a complete appearance" );
        }
    }
    for( const auto &entry : roster ) {
        auto &view = mp_session().client_npc_views[entry.first];
        if( !view ) {
            view = std::make_unique<npc_view>();
        }
        apply_npc_view( entry.second, *view );
    }
    for( auto it = mp_session().client_npc_views.begin();
         it != mp_session().client_npc_views.end(); ) {
        if( roster.count( it->first ) == 0 ) {
            remove_npc_view( *it->second );
            it = mp_session().client_npc_views.erase( it );
        } else {
            ++it;
        }
    }
}

void leave_client_replica( const std::string &reason )
{
    // Retain the client role until world cleanup. The loaded world contains
    // replica state and must never fall through to the solo simulation.
    get_avatar().set_moves( 0 );
    g->sim_world().uquit = QUIT_NOSAVED;
    mp_log_client( reason );
    mp_session().client_turn.exit_reason = reason;
}

void apply_monster_sync( JsonObject &jo )
{
    if( !jo.has_array( "monsters" ) ) {
        return;
    }

    creature_tracker &ct = get_creature_tracker();
    const std::vector<shared_ptr_fast<monster>> &mons = ct.get_monsters_list();
    map &m = get_map();

    // DIAGNOSTIC (resurrection #2): track every net_id we've ever held a live copy
    // of, erased only when the host EXPLICITLY removes it (removed_monsters below).
    // If we then spawn an nid still in this set, the client lost it WITHOUT a host
    // removal — a silent drop (suspected client update_map/teleport unload), the
    // resurrection flicker. Distinct from legit re-entry (host removed it first, so
    // the nid was erased and a re-spawn is expected, not flagged).

    monster_mirrors &mirrors = mp_session().replication.client.monsters;
    mirrors.begin_sync( ct );

    std::optional<peek_authorization> peek;
    if( jo.has_object( "peek" ) ) {
        peek.emplace();
        jo.read( "peek", *peek, true );
    }
    constexpr int SYNC_RADIUS = 84;   // match build_monster_list's broadcast radius
    const tripoint_abs_ms region_center = mp_session().host_observation.mp_remote_pos;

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
    std::unordered_set<uint32_t> received_ids;
    int n_recv = 0;
    int n_spawned = 0;
    int n_culled = 0;
    std::string culled_log;
    const auto remove_mirror = [&]( uint32_t id ) {
        mp_session().replication.client.ever_seen_nids.erase( id );
        if( monster *removed = mirrors.unbind( id ) ) {
            culled_log += removed->type->id.str() + "(nid=" + std::to_string( id ) + ") ";
            ++n_culled;
            in_region.erase( removed );
            g->remove_zombie( *removed );
        }
    };

    for( const JsonValue &entry : jo.get_array( "monsters" ) ) {
        JsonObject mo = entry.get_object();
        mo.allow_omitted_members();
        ++n_recv;

        const int wire_id = mo.get_int( "nid", 0 );
        if( wire_id <= 0 || !received_ids.insert( static_cast<uint32_t>( wire_id ) ).second ) {
            continue;
        }
        const uint32_t nid = static_cast<uint32_t>( wire_id );
        const int server_hp = mo.get_int( "hp", -1 );
        if( server_hp == 0 ) {
            remove_mirror( nid );
            continue;
        }
        const tripoint_abs_ms target{
            mo.get_int( "x" ), mo.get_int( "y" ), mo.get_int( "z" )
        };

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
                        continue;  // Already tracked under a different server ID
                    }
                    const tripoint_abs_ms mp = mon->pos_abs();
                    const int dist = std::abs( mp.x() - target.x() ) +
                                     std::abs( mp.y() - target.y() );
                    if( dist < best_dist ) {
                        best_dist = dist;
                        best = mon;
                    }
                }
                // Assign the server's ID so future lookups are O(1).
                if( best != nullptr && !mirrors.bind( nid, *best ) ) {
                    continue;
                }
            }
        }

        // --- Spawn: server has a monster the client doesn't know about ---
        if( best == nullptr && m.inbounds( target ) && server_hp > 0 ) {
            std::string id_str;
            mo.read( "id", id_str );
            if( !id_str.empty() ) {
                const mtype_id mid( id_str );
                const tripoint_bub_ms bub = m.get_bub( target );
                auto new_mon = make_shared_fast<monster>( mid, bub );
                new_mon->set_hp( server_hp );
                best = g->place_critter_at( new_mon, bub );
                if( best != nullptr && !mirrors.bind( nid, *best ) ) {
                    g->remove_zombie( *best );
                    best = nullptr;
                }
                if( best != nullptr ) {
                    ++n_spawned;
                    const bool silently_dropped = nid != 0 &&
                                                  mp_session().replication.client.ever_seen_nids.count( nid );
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

        if( best == nullptr ) {
            continue;
        }

        matched.insert( best );
        mp_session().replication.client.ever_seen_nids.insert( nid );

        // Correct position if the server disagrees.
        if( best->pos_abs() != target && m.inbounds( target ) ) {
            const shared_ptr_fast<monster> occupant = ct.find( target );
            if( !occupant || occupant.get() == best ) {
                best->setpos( target, false );
            }
        }

        if( server_hp > 0 ) {
            best->set_hp( server_hp );
        }

        // Sync facing direction for correct sprite flip.
        mo.read( "nickname", best->nickname );
        if( mo.has_int( "facing" ) ) {
            best->facing = mo.get_int( "facing" ) == 0
                           ? FacingDirection::LEFT : FacingDirection::RIGHT;
        }
    }

    // Cull purely client-local monsters: any monster inside the host's broadcast
    // region with NO network id that the host didn't report this turn comes from
    // the client's own divergent local mapgen (a client-local map feature the
    // host's world doesn't have — e.g. a refugee center with turkeys/NPCs).  Host
    // monsters always receive a net id on match/spawn, so no current binding reliably
    // means "never corresponded to a host monster," and the host's authoritative
    // list covers this whole region — so the absence is real.  This is NOT the
    // old cull-by-absence (which killed *synced* monsters, net_id!=0, on a missed
    // broadcast — the woodpecker bug); those are untouched here.  remove_zombie
    // despawns cleanly (no corpse, which would itself be a desync).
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
            culled_log += mon->type->id.str() + "(local) ";
            ++n_culled;
            g->remove_zombie( *mon );
        }
    }

    // Client-local monsters (unbound, unmatched, alive) OUTSIDE the host's
    // broadcast/cull region (>84 of region_center). These were never broadcast by
    // the host — a host monster gets a net_id the first time it enters sync range
    // (build_monster_list), so net_id==0 here means the host has NO synced copy.
    // They're local-mapgen phantoms: the "killed a zed, it rose again" report is
    // the host-synced twin dying authoritatively while this local copy lingers,
    // since the in-region cull above can't reach them (region_center = the lagging
    // proxy g_mp_remote_pos, which drifts off this client's avatar).
    // CULL them — but only after they persist unclaimed for PHANTOM_CULL_SYNCS
    // consecutive syncs. A *real* host monster at the leading edge of client
    // movement is briefly net_id==0 (client mapgen spawned it before the host's
    // broadcast reached it), but the proximity-adoption pass assigns it a net_id
    // within a sync or two — which removes it from this set and resets its strike
    // count. A phantom is never adopted, so only phantoms reach the threshold.
    // Phantoms are inert on the client (no local monmove) → stable position key.
    {
        constexpr int PHANTOM_CULL_SYNCS = 3;
        std::unordered_map<std::string, int> seen_now;
        std::vector<monster *> phantom_cull;
        int n_phantom = 0;
        std::string phantom_log;
        const tripoint_abs_ms av = get_avatar().pos_abs();
        for( const auto &ptr : mons ) {
            monster *mon = ptr.get();
            if( !mon || mirrors.known_id( *mon ) != 0 || matched.count( mon ) || mon->is_dead() ) {
                continue;
            }
            if( in_region.count( mon ) ) {
                continue;  // inside cull region — already handled above
            }
            ++n_phantom;
            const tripoint_abs_ms mp = mon->pos_abs();
            const std::string key = mon->type->id.str() + "@" +
                                    std::to_string( mp.x() ) + "," +
                                    std::to_string( mp.y() ) + "," +
                                    std::to_string( mp.z() );
            const auto prev = mp_session().replication.client.phantom_strikes.find( key );
            const int strikes = ( prev != mp_session().replication.client.phantom_strikes.end() ? prev->second :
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
        mp_session().replication.client.phantom_strikes.swap( seen_now );   // drop keys not seen this sync
        for( monster *mon : phantom_cull ) {
            culled_log += mon->type->id.str() + "(phantom) ";
            ++n_culled;
            g->remove_zombie( *mon );          // clean despawn, no corpse
        }
        if( n_phantom != mp_session().presentation.last_phantom || !phantom_cull.empty() ) {
            mp_session().presentation.last_phantom = n_phantom;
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

    // A monster omitted from a delta keeps its existing mirror.
    if( jo.has_array( "removed_monsters" ) ) {
        for( const JsonValue &rv : jo.get_array( "removed_monsters" ) ) {
            const int id = rv.get_int();
            if( id > 0 ) {
                remove_mirror( static_cast<uint32_t>( id ) );
            }
        }
    }

    // Summary only when something changed (spawn/remove) — avoids per-turn spam.
    if( n_spawned > 0 || n_culled > 0 ) {
        mp_log( "[cdda-mp] MON-SYNC: host_sent=" + std::to_string( n_recv ) +
                " in_region=" + std::to_string( in_region.size() ) +
                " matched=" + std::to_string( matched.size() ) +
                " spawned=" + std::to_string( n_spawned ) +
                " removed=" + std::to_string( n_culled ) +
                ( culled_log.empty() ? "" : " [removed: " + culled_log + "]" ) );
    }

    // Corpses and death effects are simulated by the host.
    ct.remove_dead();
}
} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
