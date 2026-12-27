#include "session/multiplayer/mp_internal.h"
#include "sim/session/viewport_presentation_port.h"
#include "session/multiplayer/mp_gamestate.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iterator>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/city.h"
#include "domains/worldgen/overmap.h"
#include "session/multiplayer/mp_log.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/world/world_runtime.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
constexpr int g_map_sync_cap = 64;

int palette_index_of( std::vector<std::string> &palette,
                      std::unordered_map<std::string, int> &pal_idx, const std::string &s )
{
    auto it = pal_idx.find( s );
    if( it != pal_idx.end() ) {
        return it->second;
    }
    const int i = static_cast<int>( palette.size() );
    palette.push_back( s );
    pal_idx.emplace( s, i );
    return i;
}

std::string encode_om_rle( overmapbuffer &omb, const point &o, int w, int h, int z,
                           std::vector<std::string> &palette, int &real_omts )
{
    std::unordered_map<std::string, int> pal_idx;
    std::string runs;
    runs.reserve( 8192 );
    int run_count = 0;
    int run_idx = -1;
    auto flush_run = [&]() {
        if( run_count > 0 ) {
            if( !runs.empty() ) {
                runs += ',';
            }
            runs += '[' + std::to_string( run_count ) + ',' + std::to_string( run_idx ) + ']';
        }
    };
    for( int yy = 0; yy < h; ++yy ) {
        for( int xx = 0; xx < w; ++xx ) {
            const tripoint_abs_omt p( o.x + xx, o.y + yy, z );
            const overmap_with_local_coords omc = omb.get_existing_om_global( p );
            const int i = omc.om
                          ? ( ++real_omts, palette_index_of( palette, pal_idx, omc.om->ter( omc.local ).id().str() ) )
                          : palette_index_of( palette, pal_idx, std::string() );
            if( i == run_idx ) {
                ++run_count;
            } else {
                flush_run();
                run_idx = i;
                run_count = 1;
            }
        }
    }
    flush_run();
    return runs;
}

std::string encode_om_cities_json( overmapbuffer &omb, const tripoint_abs_omt &center,
                                   const point &o, int w, int h, int z )
{
    if( z != 0 ) {
        return "[]";
    }
    std::string cities_json = "[";
    bool cfirst = true;
    const tripoint_abs_sm center_sm = project_to<coords::sm>( center );
    const int radius_sm = ( std::max( w, h ) / 2 + 1 ) * 2;
    for( const city_reference &cr : omb.get_cities_near( center_sm, radius_sm ) ) {
        if( !cr.city || cr.city->name.empty() ) {
            continue;
        }
        const tripoint_abs_omt cp = project_to<coords::omt>( cr.abs_sm_pos );
        if( cp.x() < o.x || cp.x() >= o.x + w || cp.y() < o.y || cp.y() >= o.y + h ) {
            continue;
        }
        if( !cfirst ) {
            cities_json += ',';
        }
        cfirst = false;
        cities_json += "{\"x\":" + std::to_string( cp.x() ) + ",\"y\":" +
                       std::to_string( cp.y() ) + R"(,"n":")" +
                       json_escape_str( cr.city->name ) + "\"}";
    }
    cities_json += "]";
    return cities_json;
}

std::string build_overmap_sync_z( const ccb::sim::WorldRuntime &rt,
                                  remote_player_session &recipient, int z,
                                  const tripoint_abs_omt &center )
{
    const int R = recipient.replication.om_sync_radius;
    const point o( center.x() - R, center.y() - R );
    const int w = 2 * R + 1;
    const int h = 2 * R + 1;

    std::vector<std::string> palette;
    int real_omts = 0;
    overmapbuffer &omb = *rt.overmaps();
    const std::string runs = encode_om_rle( omb, o, w, h, z, palette, real_omts );
    if( real_omts == 0 ) {
        return std::string();
    }
    std::string pal_json = "[";
    for( size_t i = 0; i < palette.size(); ++i ) {
        if( i ) {
            pal_json += ',';
        }
        pal_json += '"' + json_escape_str( palette[i] ) + '"';
    }
    pal_json += ']';
    const std::string cities_json = encode_om_cities_json( omb, center, o, w, h, z );
    std::string msg = R"({"type":"overmap_sync","z":)" + std::to_string( z ) +
                      ",\"ox\":" + std::to_string( o.x ) + ",\"oy\":" + std::to_string( o.y ) +
                      ",\"w\":" + std::to_string( w ) + ",\"h\":" + std::to_string( h ) +
                      ",\"pal\":" + pal_json + ",\"cities\":" + cities_json +
                      ",\"rle\":[" + runs + "]}";
    mp_log( "[cdda-mp] OMSYNC send: center=" + std::to_string( center.x() ) + "," +
            std::to_string( center.y() ) + " z=" + std::to_string( z ) +
            " w=" + std::to_string( w ) +
            " real=" + std::to_string( real_omts ) + "/" + std::to_string( w * h ) +
            " pal=" + std::to_string( palette.size() ) + " bytes=" + std::to_string( msg.size() ) );
    return msg;
}

std::string rle_encode_indices( const std::vector<int> &cells )
{
    std::string out = "[";
    bool first = true;
    const int n = static_cast<int>( cells.size() );
    int i = 0;
    while( i < n ) {
        int j = i + 1;
        while( j < n && cells[j] == cells[i] ) {
            ++j;
        }
        if( !first ) {
            out += ',';
        }
        first = false;
        out += "[" + std::to_string( j - i ) + "," + std::to_string( cells[i] ) + "]";
        i = j;
    }
    out += "]";
    return out;
}

std::string encode_submap_entry( map &m, const tripoint_abs_sm &sm_abs, const tripoint_bub_ms &bub0,
                                 std::vector<std::string> &palette,
                                 std::unordered_map<std::string, int> &pal_idx )
{
    std::vector<int> ter_cells;
    std::vector<int> furn_cells;
    ter_cells.reserve( SEEX * SEEY );
    furn_cells.reserve( SEEX * SEEY );
    for( int ly = 0; ly < SEEY; ++ly ) {
        for( int lx = 0; lx < SEEX; ++lx ) {
            const tripoint_bub_ms bub{ bub0.x() + lx, bub0.y() + ly, bub0.z() };
            ter_cells.push_back( palette_index_of( palette, pal_idx, m.ter( bub ).id().str() ) );
            furn_cells.push_back( palette_index_of( palette, pal_idx, m.furn( bub ).id().str() ) );
        }
    }
    return "{\"sx\":" + std::to_string( sm_abs.x() ) +
           ",\"sy\":" + std::to_string( sm_abs.y() ) +
           ",\"t\":" + rle_encode_indices( ter_cells ) +
           ",\"f\":" + rle_encode_indices( furn_cells ) + "}";
}

void apply_om_city_renames( ccb::sim::WorldRuntime &rt, const JsonObject &jo, int z )
{
    if( !jo.has_array( "cities" ) ) {
        return;
    }
    int renamed = 0;
    overmapbuffer &omb = *rt.overmaps();
    for( const JsonValue &cv : jo.get_array( "cities" ) ) {
        JsonObject co = cv.get_object();
        co.allow_omitted_members();
        const tripoint_abs_omt cp( co.get_int( "x" ), co.get_int( "y" ), z );
        const std::string nm = co.get_string( "n", "" );
        if( nm.empty() ) {
            continue;
        }
        overmap_with_local_coords omc = omb.get_existing_om_global( cp );
        if( !omc.om ) {
            continue;
        }
        for( city &c : omc.om->cities ) {
            if( project_combine( c.pos_om, c.pos ) == cp.xy() && c.name != nm ) {
                c.name = nm;
                ++renamed;
                break;
            }
        }
    }
    if( renamed > 0 ) {
        mp_log( "[cdda-mp] OMSYNC: renamed " + std::to_string( renamed ) +
                " cities to match host" );
    }
}

int decode_om_rle( const JsonObject &jo, const std::vector<oter_id> &palette,
                   const std::vector<bool> &pal_ok, int total, pending_omsync_t &p )
{
    p.cells.assign( total, oter_id() );
    p.ok.assign( total, 0 );
    p.cursor = 0;
    int cursor = 0;
    int queued = 0;
    for( JsonValue rv : jo.get_array( "rle" ) ) {
        JsonArray run = rv.get_array();
        const int count = run.get_int( 0 );
        const int pidx = run.get_int( 1 );
        const bool valid = pidx >= 0 && pidx < static_cast<int>( palette.size() ) && pal_ok[pidx];
        for( int k = 0; k < count && cursor < total; ++k, ++cursor ) {
            if( valid ) {
                p.cells[cursor] = palette[pidx];
                p.ok[cursor] = 1;
                ++queued;
            }
        }
    }
    p.active = queued > 0;
    return queued;
}

int apply_om_priority_window( ccb::sim::WorldRuntime &rt, const point &o, int w, int h, int z,
                              int total, pending_omsync_t &p )
{
    int prio_applied = 0;
    overmapbuffer &omb = *rt.overmaps();
    constexpr int PRIO_R = 16;
    const tripoint_abs_omt ao = rt.u().pos_abs_omt();
    const int x0 = std::max( o.x, ao.x() - PRIO_R );
    const int x1 = std::min( o.x + w - 1, ao.x() + PRIO_R );
    const int y0 = std::max( o.y, ao.y() - PRIO_R );
    const int y1 = std::min( o.y + h - 1, ao.y() + PRIO_R );
    for( int yy = y0; yy <= y1; ++yy ) {
        for( int xx = x0; xx <= x1; ++xx ) {
            const int cur = ( yy - o.y ) * w + ( xx - o.x );
            if( cur >= 0 && cur < total && p.ok[cur] ) {
                omb.ter_set( tripoint_abs_omt( xx, yy, z ), p.cells[cur] );
                p.ok[cur] = 0;
                ++prio_applied;
            }
        }
    }
    if( prio_applied > 0 ) {
        ccb::sim::session::invalidate_main_ui();
    }
    return prio_applied;
}

} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void mp_drain_pending_omsync( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    if( session.replication.client.pending_omsync.empty() ) {
        return;
    }
    if( !is_client_mode( session ) ) {
        session.replication.client.pending_omsync.clear();
        return;
    }
    const std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    constexpr size_t BUDGET = 1200;
    pending_omsync_t &p = session.replication.client.pending_omsync.front();
    const size_t end = std::min( p.cursor + BUDGET, p.cells.size() );
    int applied = 0;
    overmapbuffer &omb = *rt.overmaps();
    for( ; p.cursor < end; ++p.cursor ) {
        if( p.ok[p.cursor] ) {
            omb.ter_set(
                tripoint_abs_omt( p.ox + static_cast<int>( p.cursor % p.w ),
                                  p.oy + static_cast<int>( p.cursor / p.w ), p.z ),
                p.cells[p.cursor] );
            ++applied;
        }
    }
    const bool done = p.cursor >= p.cells.size();
    const size_t remaining = p.cells.size() - p.cursor;
    const int done_z = p.z;
    const long dur = static_cast<long>(
                         std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - t0 ).count() );
    if( dur > 25 ) {
        mp_log( "[cdda-mp] OMSYNC chunk: applied=" + std::to_string( applied ) +
                " dur=" + std::to_string( dur ) + "ms remaining=" +
                std::to_string( remaining ) );
    }
    if( done ) {
        session.replication.client.pending_omsync.erase(
            session.replication.client.pending_omsync.begin() );
        ccb::sim::session::invalidate_main_ui();
        mp_log( "[cdda-mp] OMSYNC apply DONE (chunked) z=" + std::to_string( done_z ) );
    }
}

std::string build_overmap_sync( const ccb::sim::WorldRuntime &rt,
                                remote_player_session &recipient )
{
    const world_session &session = *rt.multiplayer_session();
    if( !is_hosting( session ) || !recipient.connected ) {
        return std::string();
    }
    const npc *const remote = mp_remote_actor( rt, recipient );
    const auto srv = get_active_server( session );
    const bool host_has_avatar = !is_server_mode( session ) && ( !srv || srv->host_has_avatar() );
    const bool regional = remote &&
                          !remote_actor_map( rt, recipient, *remote ).is_reality_bubble();
    const tripoint_abs_omt center = ( ( !host_has_avatar || regional ) && remote != nullptr )
                                    ? remote->pos_abs_omt() : rt.u().pos_abs_omt();
    const int host_z = center.z();
    const int client_z = remote ? remote->pos_abs_omt().z() : host_z;

    const int step = 20;
    const bool moved = std::abs( center.x() - recipient.replication.om_sync_last_center.x() ) >= step ||
                       std::abs( center.y() - recipient.replication.om_sync_last_center.y() ) >= step;
    const bool z_changed = host_z != recipient.replication.om_sync_last_center.z() ||
                           client_z != recipient.replication.om_sync_last_client_z;
    if( recipient.replication.om_sync_done && !moved && !z_changed ) {
        return std::string();
    }

    std::string host_msg = build_overmap_sync_z( rt, recipient, host_z, center );
    if( host_msg.empty() ) {
        recipient.replication.om_sync_done = false;
        return std::string();
    }
    recipient.replication.om_sync_last_center = center;
    recipient.replication.om_sync_last_client_z = client_z;
    recipient.replication.om_sync_done = true;

    std::string out = std::move( host_msg );
    if( client_z != host_z ) {
        const std::string cmsg = build_overmap_sync_z( rt, recipient, client_z, center );
        if( !cmsg.empty() ) {
            out += '\n';
            out += cmsg;
        }
    }
    return out;
}

std::string build_map_sync_z( const ccb::sim::WorldRuntime &rt,
                              remote_player_session &recipient, int az, bool complete )
{
    const std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    map &m = recipient_map( const_cast<ccb::sim::WorldRuntime &>( rt ), recipient );
    const tripoint_abs_sm origin = m.get_abs_sub();
    std::vector<std::string> palette;
    std::unordered_map<std::string, int> pal_idx;
    std::string subs = "[";
    bool first_sub = true;
    int sent = 0;
    const int cap = complete ? MAPSIZE * MAPSIZE : g_map_sync_cap;
    for( int gy = 0; gy < MAPSIZE && sent < cap; ++gy ) {
        for( int gx = 0; gx < MAPSIZE && sent < cap; ++gx ) {
            const tripoint_abs_sm sm_abs{ origin.x() + gx, origin.y() + gy, az };
            if( recipient.replication.map_sync_sent.count( sm_abs ) || !m.has_loaded_submap( sm_abs ) ) {
                continue;
            }
            const tripoint_bub_ms bub0 = m.get_bub( tripoint_abs_ms{ sm_abs.x() * SEEX, sm_abs.y() * SEEY, az } );
            if( !m.inbounds( bub0 ) ) {
                continue;
            }
            if( !first_sub ) {
                subs += ',';
            }
            first_sub = false;
            subs += encode_submap_entry( m, sm_abs, bub0, palette, pal_idx );
            recipient.replication.map_sync_sent.insert( sm_abs );
            ++sent;
        }
    }
    subs += "]";
    if( sent == 0 ) {
        return std::string();
    }
    std::string pal = "[";
    for( size_t i = 0; i < palette.size(); ++i ) {
        if( i ) {
            pal += ',';
        }
        pal += "\"" + palette[i] + "\"";
    }
    pal += "]";
    std::string msg = R"({"type":"map_sync","z":)" + std::to_string( az ) +
                      ",\"pal\":" + pal + ",\"subs\":" + subs + "}";
    const long build_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::steady_clock::now() - t0 ).count();
    mp_log( "[cdda-mp] MAPSYNC send: subs=" + std::to_string( sent ) +
            " pal=" + std::to_string( palette.size() ) +
            " bytes=" + std::to_string( msg.size() ) +
            " ms=" + std::to_string( build_ms ) +
            " z=" + std::to_string( az ) );
    return msg;
}

std::string build_map_sync( const ccb::sim::WorldRuntime &rt,
                            remote_player_session &recipient, bool complete )
{
    const world_session &session = *rt.multiplayer_session();
    if( !is_hosting( session ) || !recipient.connected ) {
        return std::string();
    }
    map &terrain = recipient_map( const_cast<ccb::sim::WorldRuntime &>( rt ), recipient );
    const tripoint_abs_sm origin = terrain.get_abs_sub();
    const auto srv = get_active_server( session );
    const bool host_has_avatar = !is_server_mode( session ) && ( !srv || srv->host_has_avatar() );
    const npc *remote = mp_remote_actor( rt, recipient );
    int host_z = origin.z();
    if( terrain.is_reality_bubble() ) {
        host_z = ( !host_has_avatar && remote != nullptr )
                 ? remote->posz()
                 : ( terrain.world() != nullptr ? terrain.world()->u() : rt.u() ).posz();
    }
    const int client_z = remote ? remote->posz() : host_z;
    const bool two_floors = client_z != host_z;
    const auto *peek = active_peek( rt, recipient );

    for( auto it = recipient.replication.map_sync_sent.begin();
         it != recipient.replication.map_sync_sent.end(); ) {
        const bool z_synced = it->z() == host_z || ( two_floors && it->z() == client_z ) ||
                              ( peek && std::abs( it->z() - peek->viewpoint.z() ) <= peek->z_range );
        const bool in_bubble = z_synced &&
                               it->x() >= origin.x() && it->x() < origin.x() + MAPSIZE &&
                               it->y() >= origin.y() && it->y() < origin.y() + MAPSIZE;
        it = in_bubble ? std::next( it ) : recipient.replication.map_sync_sent.erase( it );
    }

    const bool regional = !terrain.is_reality_bubble();
    std::string out = build_map_sync_z( rt, recipient, host_z, complete || regional );
    if( two_floors ) {
        const std::string client_msg = build_map_sync_z( rt, recipient, client_z, complete || regional );
        if( !client_msg.empty() ) {
            if( !out.empty() ) {
                out += '\n';
            }
            out += client_msg;
        }
    }
    return out;
}

void apply_pending_terrain( ccb::sim::WorldRuntime &rt )
{
    map &terrain = rt.current_map();
    auto &pending = rt.multiplayer_session()->replication.client.pending_terrain;
    for( auto it = pending.begin(); it != pending.end(); ) {
        const tripoint_abs_sm &position = it->first;
        if( !terrain.has_loaded_submap( position ) ) {
            ++it;
            continue;
        }
        const auto &chunk = it->second;
        const tripoint_bub_ms origin = terrain.get_bub( project_to<coords::ms>( position ) );
        for( int y = 0; y < SEEY; ++y ) {
            for( int x = 0; x < SEEX; ++x ) {
                const tripoint_bub_ms local = origin + point( x, y );
                const int index = y * SEEX + x;
                terrain.ter_set( local, chunk.terrain[index] );
                terrain.furn_set( local, chunk.furniture[index], false, false, true );
            }
        }
        it = pending.erase( it );
        ccb::sim::session::invalidate_main_ui();
    }
}

void apply_overmap_sync_msg( ccb::sim::WorldRuntime &rt, const std::string &msg )
{
    try {
        JsonValue jv = json_loader::from_string( msg );
        jv.bind_world( &rt );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        const int z = jo.get_int( "z" );
        const point o( jo.get_int( "ox" ), jo.get_int( "oy" ) );
        const int w = jo.get_int( "w" );
        const int h = jo.get_int( "h" );
        std::vector<oter_id> palette;
        std::vector<bool> pal_ok;
        for( const JsonValue &pv : jo.get_array( "pal" ) ) {
            const oter_str_id sid( pv.get_string() );
            const bool ok = sid.is_valid();
            palette.push_back( ok ? sid.id() : oter_id() );
            pal_ok.push_back( ok );
        }
        apply_om_city_renames( rt, jo, z );
        pending_omsync_t p;
        p.z = z;
        p.ox = o.x;
        p.oy = o.y;
        p.w = w;
        const int total = w * h;
        const int queued = decode_om_rle( jo, palette, pal_ok, total, p );
        const int prio_applied = queued > 0
                                 ? apply_om_priority_window( rt, o, w, h, z, total, p ) : 0;
        if( queued > 0 ) {
            world_session &session = *rt.multiplayer_session();
            for( auto it = session.replication.client.pending_omsync.begin();
                 it != session.replication.client.pending_omsync.end(); ) {
                it = ( it->z == z ) ? session.replication.client.pending_omsync.erase( it ) : std::next( it );
            }
            session.replication.client.pending_omsync.push_back( std::move( p ) );
        }
        mp_log( "[cdda-mp] OMSYNC recv: queued=" + std::to_string( queued ) + "/" +
                std::to_string( total ) + " prio=" + std::to_string( prio_applied ) +
                " pal=" + std::to_string( palette.size() ) + " (chunked apply)" );
    } catch( const JsonError &e ) {
        mp_log( "[cdda-mp] OMSYNC parse error: " + std::string( e.what() ) );
    }
}

void apply_map_sync_msg( ccb::sim::WorldRuntime &rt, const std::string &msg )
{
    const std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    try {
        JsonValue jv = json_loader::from_string( msg );
        jv.bind_world( &rt );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        const int z = jo.get_int( "z" );
        if( !rt.current_map().inbounds_z( z ) ) {
            return;
        }
        std::vector<ter_str_id> terrain_palette;
        std::vector<furn_str_id> furniture_palette;
        for( const JsonValue &value : jo.get_array( "pal" ) ) {
            terrain_palette.emplace_back( value.get_string() );
            furniture_palette.emplace_back( value.get_string() );
        }
        const auto decode = []( const JsonArray & runs, const auto & palette, auto & out ) {
            size_t cursor = 0;
            for( JsonValue value : runs ) {
                const JsonArray run = value.get_array();
                const int count = run.get_int( 0 );
                const int id = run.get_int( 1 );
                if( count <= 0 || id < 0 || static_cast<size_t>( id ) >= palette.size() ||
                    static_cast<size_t>( count ) > out.size() - cursor || !palette[id].is_valid() ) {
                    return false;
                }
                std::fill_n( out.begin() + cursor, count, palette[id].id() );
                cursor += count;
            }
            return cursor == out.size();
        };
        auto &pending = rt.multiplayer_session()->replication.client.pending_terrain;
        constexpr size_t pending_limit = MAPSIZE * MAPSIZE * OVERMAP_LAYERS;
        for( JsonValue value : jo.get_array( "subs" ) ) {
            if( pending.size() >= pending_limit ) {
                break;
            }
            JsonObject cell = value.get_object();
            cell.allow_omitted_members();
            const tripoint_abs_sm position( cell.get_int( "sx" ), cell.get_int( "sy" ), z );
            client_replication_state::terrain_chunk chunk;
            if( decode( cell.get_array( "t" ), terrain_palette, chunk.terrain ) &&
                decode( cell.get_array( "f" ), furniture_palette, chunk.furniture ) ) {
                pending.insert_or_assign( position, std::move( chunk ) );
            }
        }
        apply_pending_terrain( rt );
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - t0 ).count();
        mp_log( "[ccb-mp] MAPSYNC recv: pending=" + std::to_string( pending.size() ) +
                " ms=" + std::to_string( elapsed ) );
    } catch( const JsonError &e ) {
        mp_log( "[cdda-mp] MAPSYNC parse error: " + std::string( e.what() ) );
    }
}

} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
