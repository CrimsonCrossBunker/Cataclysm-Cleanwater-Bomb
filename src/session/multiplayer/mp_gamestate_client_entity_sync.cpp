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

monster *match_monster_by_proximity( JsonObject &mo, uint32_t nid,
                                     const tripoint_abs_ms &target,
                                     const std::vector<shared_ptr_fast<monster>> &mons,
                                     monster_mirrors &mirrors,
                                     const std::unordered_set<monster *> &matched )
{
    std::string id_str;
    mo.read( "id", id_str );
    if( id_str.empty() ) {
        return nullptr;
    }
    const mtype_id mid( id_str );
    monster *best = nullptr;
    int best_dist = 15;
    for( const auto &ptr : mons ) {
        monster *mon = ptr.get();
        if( !mon || mon->type->id != mid || matched.count( mon ) ) {
            continue;
        }
        const uint32_t existing = mirrors.known_id( *mon );
        if( existing != 0 && existing != nid ) {
            continue;
        }
        const tripoint_abs_ms mp = mon->pos_abs();
        const int dist = std::abs( mp.x() - target.x() ) + std::abs( mp.y() - target.y() );
        if( dist < best_dist ) {
            best_dist = dist;
            best = mon;
        }
    }
    if( best != nullptr && !mirrors.bind( nid, *best ) ) {
        return nullptr;
    }
    return best;
}

monster *spawn_monster_mirror( ccb::sim::WorldRuntime &rt, JsonObject &mo, uint32_t nid,
                               int server_hp, const tripoint_abs_ms &target, map &m,
                               monster_mirrors &mirrors, monster_sync_stats &stats )
{
    if( !m.inbounds( target ) || server_hp <= 0 ) {
        return nullptr;
    }
    std::string id_str;
    mo.read( "id", id_str );
    if( id_str.empty() ) {
        return nullptr;
    }
    monster *best = nullptr;
    const tripoint_bub_ms bub = m.get_bub( target );
    if( auto *sim = rt.sim_ops() ) {
        best = sim->place_critter_at(
                   id_str, ccb::protocol::world_coord{ bub.x(), bub.y(), bub.z() } );
    }
    if( best != nullptr ) {
        best->set_hp( server_hp );
        if( !mirrors.bind( nid, *best ) ) {
            rt.creatures()->remove( *best );
            return nullptr;
        }
        ++stats.n_spawned;
        const bool silently_dropped = nid != 0 &&
                                      rt.multiplayer_session()->replication.client.ever_seen_nids.count( nid );
        mp_log( "[cdda-mp] MON-SPAWN: " + id_str + " nid=" +
                std::to_string( nid ) + " @ " + std::to_string( target.x() ) +
                "," + std::to_string( target.y() ) + " hp=" +
                std::to_string( server_hp ) );
        if( silently_dropped ) {
            mp_log( "[cdda-mp] MON-RESPAWN-DROPPED: nid=" + std::to_string( nid ) +
                    " (" + id_str + ") re-spawned but host never removed it" );
        }
    }
    return best;
}

monster *adopt_or_spawn_monster_mirror( ccb::sim::WorldRuntime &rt, JsonObject &mo,
                                        uint32_t nid, int server_hp,
                                        const tripoint_abs_ms &target,
                                        const std::vector<shared_ptr_fast<monster>> &mons,
                                        map &m, monster_mirrors &mirrors,
                                        const std::unordered_set<monster *> &matched,
                                        monster_sync_stats &stats )
{
    if( monster *best = mirrors.find( nid ) ) {
        return best;
    }
    if( monster *matched_mon = match_monster_by_proximity(
                                   mo, nid, target, mons, mirrors, matched ) ) {
        return matched_mon;
    }
    return spawn_monster_mirror( rt, mo, nid, server_hp, target, m, mirrors, stats );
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
