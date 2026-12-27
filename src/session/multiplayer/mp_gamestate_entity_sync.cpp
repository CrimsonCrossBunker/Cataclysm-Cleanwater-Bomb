#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_gamestate.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/npc/npc.h"
#include "activities/player_activity.h"
#include "sim/world/component_codec.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/crafting/construction.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/effect.h"
#include "domains/map/field.h"
#include "domains/systems/json.h"
#include "domains/map/map_scale_constants.h"
#include "domains/creatures/monster.h"
#include "domains/map/trap.h"
#include "session/multiplayer/mp_actor_binding.h"
#include "session/multiplayer/mp_player_view.h"
#include "domains/systems/type_id.h"

#include "domains/creatures/mtype.h"
#include "protocol/handles.h"
#include "sim/session/session_domain_ops.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace ccb::internal::mp_split
{
using namespace cata_mp;

std::string build_tile_changes( const ccb::sim::WorldRuntime &rt,
                                remote_player_session &recipient,
                                const tripoint_abs_ms &center, int radius )
{
    std::string out = "[";
    bool first = true;
    map &m = rt.current_map();
    const auto *ops = rt.session_domain_ops();

    for( int dy = -radius; dy <= radius; ++dy ) {
        for( int dx = -radius; dx <= radius; ++dx ) {
            const tripoint_abs_ms abs{ center.x() + dx, center.y() + dy, center.z() };
            if( !m.inbounds( abs ) ) {
                continue;
            }
            const tripoint_bub_ms bub = m.get_bub( abs );
            const std::string ter_str  = m.ter( bub ).id().str();
            const std::string furn_str = m.furn( bub ).id().str();

            // Build item fingerprint and JSON simultaneously.
            // Full item serialize() is used so nested pocket contents are included.
            std::string items_sig;
            std::string items_json = "[]";
            map_stack items = m.i_at( bub );
            if( !items.empty() ) {
                items_json = "[";
                bool ifirst = true;
                for( const item &it : items ) {
                    const std::string item_json = serialize( it );
                    items_sig += item_json + ',';
                    if( !ifirst ) {
                        items_json += ',';
                    }
                    ifirst = false;
                    items_json += item_json;
                }
                items_json += "]";
            }

            // Build field fingerprint and JSON.
            std::string fields_sig;
            std::string fields_json = "[]";
            const field &fld = m.field_at( bub );
            if( fld.field_count() > 0 ) {
                fields_json = "[";
                bool ffield = true;
                for( const auto &[ftype, fentry] : fld ) {
                    if( !fentry.is_field_alive() ) {
                        continue;
                    }
                    const int fi = fentry.get_field_intensity();
                    fields_sig += ftype.id().str() + ':' + std::to_string( fi ) + ',';
                    if( !ffield ) {
                        fields_json += ',';
                    }
                    ffield = false;
                    fields_json += R"({"t":")" + ftype.id().str()
                                   + R"(","i":)" + std::to_string( fi ) + "}";
                }
                fields_json += "]";
            }

            // Trap — id string, empty when no placed trap (tr_null) or when the
            // trap is just the terrain's built-in (peer derives those from the
            // terrain itself; re-applying via trap_set triggers a debugmsg).
            const trap &tr      = m.tr_at( bub );
            const trap_id &builtin = m.ter( bub )->trap;
            const bool is_builtin = !tr.is_null() && tr.loadid == builtin;
            const std::string trap_sig = ( tr.is_null() || is_builtin ) ? "" : tr.id.str();

            const ccb::protocol::world_coord wc{ bub.x(), bub.y(), bub.z() };

            // Graffiti.
            const std::string graffiti_sig = ops != nullptr ? ops->map_graffiti_at( m, wc ) : "";

            // Partial construction (in-progress build site).  Its counter changes
            // every turn during a build, so it must enter the diff or the build
            // tile would be skipped once ter/furn/items settle.
            const std::string partial_con_sig = ops != nullptr ? ops->partial_con_sig( m, wc ) : "";
            const bool has_pc = ops != nullptr && ops->has_partial_con( m, wc );

            auto &baseline = recipient.replication.tile_baseline[abs];
            if( baseline.ter == ter_str && baseline.furn == furn_str &&
                baseline.items_sig == items_sig && baseline.fields_sig == fields_sig &&
                baseline.trap_sig == trap_sig && baseline.graffiti_sig == graffiti_sig &&
                baseline.partial_con_sig == partial_con_sig ) {
                continue; // Nothing changed — skip this tile.
            }
            const bool had_pc = !baseline.partial_con_sig.empty();
            baseline.ter          = ter_str;
            baseline.furn         = furn_str;
            baseline.items_sig    = items_sig;
            baseline.fields_sig   = fields_sig;
            baseline.trap_sig     = trap_sig;
            baseline.graffiti_sig = graffiti_sig;
            baseline.partial_con_sig = partial_con_sig;

            if( !items_sig.empty() ) {
                mp_log( "tile_delta items @ " +
                        std::to_string( abs.x() ) + "," +
                        std::to_string( abs.y() ) + "," +
                        std::to_string( abs.z() ) );
            }
            if( !fields_sig.empty() ) {
                mp_log( "tile_delta fields @ " +
                        std::to_string( abs.x() ) + "," +
                        std::to_string( abs.y() ) + "," +
                        std::to_string( abs.z() ) + " : " + fields_sig );
            }

            if( !first ) {
                out += ',';
            }
            first = false;
            out += "{\"x\":" + std::to_string( abs.x() )
                   + ",\"y\":" + std::to_string( abs.y() )
                   + ",\"z\":" + std::to_string( abs.z() );
            out += R"(,"ter":")";
            out += ter_str;
            out += R"(","furn":")";
            out += furn_str;
            out += R"(","items":)";
            out += items_json;
            out += ",\"fields\":";
            out += fields_json;
            out += R"(,"trap":")";
            out += trap_sig.empty() ? "tr_null" : trap_sig;
            out += R"(","graffiti":")";
            out += json_escape_str( graffiti_sig );
            out += '"';
            if( has_pc ) {
                out += ",\"partial_con\":" + ops->partial_con_json( m, wc );
            } else if( had_pc ) {
                out += ",\"partial_con_remove\":true";
            }
            out += "}";
        }
    }
    out += ']';
    return out;
}

namespace
{
// A mount marker is not a transferable mount relationship.
const efftype_id effect_ridden( "ridden" );

std::string monster_effects_json( const monster &subject )
{
    const std::vector<std::reference_wrapper<const effect>> effects = subject.get_effects();
    if( effects.empty() ) {
        return "[]";
    }
    std::ostringstream stream;
    JsonOut out( stream );
    out.start_array();
    for( const effect &entry : effects ) {
        if( entry.get_id() != effect_ridden ) {
            out.write( entry );
        }
    }
    out.end_array();
    return stream.str();
}
} // namespace

std::string build_monster_list( const ccb::sim::WorldRuntime &rt,
                                remote_player_session &recipient,
                                const tripoint_abs_ms &center, int radius )
{
    // Periodic keyframe: every KEYFRAME_INTERVAL broadcasts, drop the delta cache
    // so the full snapshot goes out. Self-heals any drift (a fresh joiner that
    // missed the on-connect clear, a dropped packet) without per-turn cost the
    // rest of the time. Cheap: monsters that haven't changed simply re-serialize.
    constexpr int KEYFRAME_INTERVAL = 120;
    // MP diagnostic toggle: CDDA_MP_NO_DELTA=1 forces a full monster snapshot
    // every broadcast (disables delta-encoding). Lets us isolate the client
    // load-in hard-hang (2026-06-26) to the delta path without rebuilding
    // between test runs — set the env on the host and restart.
    static const bool s_force_keyframe = [] {
        const char *e = std::getenv( "CDDA_MP_NO_DELTA" );
        return e && *e && *e != '0';
    }();
    const bool keyframe = s_force_keyframe ||
                          ( recipient.replication.keyframe_ctr++ % KEYFRAME_INTERVAL ) == 0;
    if( keyframe ) {
        recipient.replication.server_mon_last_sent.clear();
    }

    const auto *peek = active_peek( rt, recipient );
    std::string out = "[";
    bool first = true;
    int n_sent = 0;        // monsters actually written to the wire this call
    int n_skipped = 0;     // in-radius but unchanged → omitted (the delta win)
    std::unordered_set<uint32_t> seen_nids;  // in-radius nids this call (for pruning)
    std::string excluded_near;  // in reality bubble but outside broadcast radius
    for( const auto &mon_ptr : rt.creatures()->get_monsters_list() ) {
        if( !mon_ptr ) {
            continue;
        }
        const tripoint_abs_ms mp = mon_ptr->pos_abs();
        const point delta{ std::abs( mp.x() - center.x() ), std::abs( mp.y() - center.y() ) };
        if( ( delta.x > radius || delta.y > radius || mp.z() != center.z() ) &&
            ( !peek || !peek->contains( mp, radius ) ) ) {
            // Diagnostic: a monster inside the reality bubble (≤84) but outside
            // this broadcast radius is NOT sent, so the client culls it
            // (MON-SYNC cull) even though it's alive on the host — the "monster
            // died for no reason near the players" bug. The broadcast is centered
            // on the client PROXY, which lags the real client, so the window can
            // sit off the monsters the client sees.
            if( mp.z() == center.z() && delta.x <= 84 && delta.y <= 84 ) {
                excluded_near += mon_ptr->type->id.str() + "@d" +
                                 std::to_string( std::max( delta.x, delta.y ) ) + " ";
            }
            continue;
        }
        // Assign a stable network ID the first time this monster enters sync range.
        // Done for EVERY in-radius monster (even ones we delta-omit below) so the
        // removed_monsters diff (g_server_mon_known_nids) stays accurate.
        const uint32_t nid = rt.multiplayer_session()->replication.entity_ids.assign( *mon_ptr );
        seen_nids.insert( nid );
        const int mon_facing = ( mon_ptr->facing == FacingDirection::LEFT ) ? 0 : 1;
        const ccb::sim::mp_monster_snapshot_record snap{
            nid,
            mon_ptr->type->id.str(),
            mp.x(),
            mp.y(),
            mp.z(),
            mon_ptr->get_hp(),
            mon_facing,
            mon_ptr->nickname
        };
        std::string rec = ccb::sim::encode_mp_monster_snapshot_json( snap );
        if( !rec.empty() && rec.back() == '}' ) {
            rec.pop_back();
            rec += ",\"friendly\":" + std::to_string( mon_ptr->friendly )
                   + ",\"effects\":" + monster_effects_json( *mon_ptr ) + "}";
        }
        // Delta gate: emit only if new or changed since last broadcast. nid + id
        // are sent with the full observed state. An identical record can be omitted.
        auto cached = recipient.replication.server_mon_last_sent.find( nid );
        if( cached != recipient.replication.server_mon_last_sent.end() && cached->second == rec ) {
            ++n_skipped;
            continue;
        }
        recipient.replication.server_mon_last_sent[nid] = rec;
        if( !first ) {
            out += ',';
        }
        first = false;
        out += rec;
        ++n_sent;
    }
    out += ']';
    // Prune cache entries for nids no longer in radius so a monster that leaves
    // and later re-enters is re-sent in full (its state may have changed while
    // out of range, and the client removed it via removed_monsters on exit).
    if( recipient.replication.server_mon_last_sent.size() > seen_nids.size() ) {
        for( auto it = recipient.replication.server_mon_last_sent.begin();
             it != recipient.replication.server_mon_last_sent.end(); ) {
            it = seen_nids.count( it->first ) ? std::next( it )
                 : recipient.replication.server_mon_last_sent.erase( it );
        }
    }
    // Log only when the excluded-near set changes — this fires every broadcast
    // while a distant monster lingers in the 40–84 band and would otherwise spam.
    if( excluded_near != rt.multiplayer_session()->presentation.last_excluded_near ) {
        rt.multiplayer_session()->presentation.last_excluded_near = excluded_near;
        if( !excluded_near.empty() ) {
            mp_log( "[cdda-mp] MON-BROADCAST: sent=" + std::to_string( n_sent ) +
                    " radius=" + std::to_string( radius ) +
                    " EXCLUDED-NEAR (in bubble, not synced to client): " + excluded_near );
        }
    }
    // Diagnostic: monsters actually broadcast this tick vs the host's full live
    // tracker count. A persistent gap (host holds many, sends few) means monsters
    // sit outside the 84-radius window centered on the client proxy — the band the
    // client can fill with its own divergent local-mapgen monsters that the host
    // has no copy of ("client sees enemies the host can't kill" report). Pair this
    // with the client's MON-PHANTOM line. Logged on change to avoid per-tick spam.
    if( n_sent != rt.multiplayer_session()->presentation.last_n_sent ) {
        rt.multiplayer_session()->presentation.last_n_sent = n_sent;
        int n_tracker = 0;
        for( const auto &t_ptr : rt.creatures()->get_monsters_list() ) {
            if( t_ptr && !t_ptr->is_dead() ) {
                ++n_tracker;
            }
        }
        mp_log( "[cdda-mp] MON-BROADCAST-COUNT: sent=" + std::to_string( n_sent ) +
                " skipped(delta)=" + std::to_string( n_skipped ) +
                " radius=" + std::to_string( radius ) +
                " host_tracker_alive=" + std::to_string( n_tracker ) );
    }
    return out;
}

std::string build_viewport( const ccb::sim::WorldRuntime &rt,
                            remote_player_session &recipient, const tripoint_bub_ms &center )
{
    constexpr int W = 41;
    constexpr int H = 21;

    const world_session &session = *rt.multiplayer_session();
    const auto srv = get_active_server( session );
    const bool host_has_avatar = !is_server_mode( session ) && ( !srv || srv->host_has_avatar() );
    Character &u = rt.u();
    npc *remote = mp_remote_actor( rt, recipient );
    map &m = remote ? remote_actor_map( rt, recipient, *remote )
             : ( ( u.world() != nullptr && u.world()->active_map_context() != nullptr )
                 ? u.world()->current_map() : rt.current_map() );

    tripoint_bub_ms avatar_pos = u.pos_bub();

    // Map bounds in bubble coords
    const point_bub_ms map_min{ 0, 0 };
    const point_bub_ms map_max{ MAPSIZE_X - 1, MAPSIZE_Y - 1 };

    const point origin{ center.x() - W / 2, center.y() - H / 2 };

    std::string tiles;
    tiles.reserve( W * H );

    const time_point now = calendar::now( m.world() );
    for( int row = 0; row < H; ++row ) {
        for( int col = 0; col < W; ++col ) {
            const point b = origin + point( col, row );
            tripoint_bub_ms p{ b.x, b.y, center.z() };

            if( b.x < map_min.x() || b.x > map_max.x() || b.y < map_min.y() || b.y > map_max.y() ) {
                tiles += ' ';
                continue;
            }

            // Player markers take priority
            if( remote && p == remote->pos_bub() ) {
                tiles += '2';
            } else if( host_has_avatar && p == avatar_pos ) {
                tiles += '@';
            } else {
                int sym = m.ter( p ).obj().symbol( now, m.world() );
                char ch = ( sym >= 32 && sym < 127 ) ? static_cast<char>( sym ) : '?';
                if( ch == '\\' || ch == '"' ) {
                    tiles += '\\';
                }
                tiles += ch;
            }
        }
    }

    return "{\"w\":" + std::to_string( W ) +
           ",\"h\":" + std::to_string( H ) +
           ",\"ox\":" + std::to_string( origin.x ) +
           ",\"oy\":" + std::to_string( origin.y ) +
           R"(,"tiles":")" + tiles + "\"}";
}

std::string build_player_roster( const ccb::sim::WorldRuntime &rt,
                                 remote_player_session &recipient )
{
    std::ostringstream encoded;
    JsonOut out( encoded );
    out.start_array();
    std::set<std::string> present;
    const world_session &session = *rt.multiplayer_session();
    const auto srv = get_active_server( session );
    for( const auto &entry : session.remote_players ) {
        remote_player_session &other = *entry.second;
        if( &other == &recipient || !other.connected ) {
            continue;
        }
        if( const npc *actor = mp_remote_actor( rt, other ) ) {
            const std::string &id = other.credentials.id.str();
            present.insert( id );
            const auto hp = mp_worst_limb_hp( *actor );
            mp_roster_entry meta;
            meta.peer_id = other.admission.peer_id();
            meta.player_id = id;
            meta.character_id = actor->getID().get_value();
            meta.hp_cur = hp.first;
            meta.hp_max = hp.second;
            meta.morale = actor->get_morale_level();
            meta.ping_ms = srv ? srv->peer_ping_ms( meta.peer_id ) : -1;
            meta.ready = other.turn.client_acted_this_turn;
            meta.waiting_choice = other.pending_choice.has_value();
            write_player_view( out, other.credentials.id, *actor, other.observation,
                               recipient.replication.player_appearance[id], &meta );
        }
    }
    out.end_array();
    for( auto it = recipient.replication.player_appearance.begin();
         it != recipient.replication.player_appearance.end(); ) {
        it = present.count( it->first ) == 0 ? recipient.replication.player_appearance.erase(
                 it ) : std::next( it );
    }
    return encoded.str();
}

std::string build_npc_roster( const ccb::sim::WorldRuntime &rt,
                              remote_player_session &recipient, const Character &viewer )
{
    std::ostringstream encoded;
    JsonOut out( encoded );
    out.start_array();
    std::set<int> present;
    const bool has_regions = rt.multiplayer_session()->has_regions();
    const map *here = has_regions ? &( ( viewer.world() != nullptr &&
                                         viewer.world()->active_map_context() != nullptr ) ?
                                       viewer.world()->current_map() : rt.current_map() ) : nullptr;
    for( const npc &actor : rt.creatures()->all_npcs() ) {
        if( actor.is_dead() || actor.is_hallucination() || is_player_proxy( actor ) ||
            ( here != nullptr && !here->has_loaded_submap( actor.pos_abs_sm() ) ) ||
            !actor.getID().is_valid() ) {
            continue;
        }
        const int id = actor.getID().get_value();
        present.insert( id );
        write_npc_view( out, actor, viewer, recipient.replication.npc_appearance[id] );
    }
    out.end_array();
    for( auto it = recipient.replication.npc_appearance.begin();
         it != recipient.replication.npc_appearance.end(); ) {
        it = present.count( it->first ) == 0 ? recipient.replication.npc_appearance.erase(
                 it ) : std::next( it );
    }
    return encoded.str();
}
} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
