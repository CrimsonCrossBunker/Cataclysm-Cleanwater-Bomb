#include "domains/multiplayer/mp_internal.h"
#include "sim/session/viewport_presentation_port.h"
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
#include "character.h"
#include "coordinates.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "json.h"
#include "json_loader.h"
#include "map.h"
#include "messages.h"
#include "mp_client_conn.h"
#include "mp_protocol.h"
#include "mp_server.h"
#include "mp_world_session.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "string_formatter.h"
#include "translations.h"
#include "cata_path.h"
#include "field.h"
#include "filesystem.h"
#include "get_version.h"
#include "domains/game/world_ops.h"
#include "path_info.h"
#include "sim/world/world_runtime.h"
#include "worldfactory.h"
#include "mp_mod_compat.h"
#include "mp_log.h"
#include "type_id.h"
#include "world_identity.h"

#include "mod_manager.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;

static cata_path mp_world_marker_path( const worldfactory *wf, const std::string &worldname )
{
    WORLD *w = wf != nullptr ? const_cast<worldfactory *>( wf )->get_world( worldname ) : nullptr;
    if( !w ) {
        return cata_path();
    }
    return w->folder_path() / "mp_world.json";
}

static void mp_world_marker_save( const worldfactory *wf, const std::string &worldname,
                                  const mp_world_marker &m )
{
    const cata_path path = mp_world_marker_path( wf, worldname );
    if( path.get_unrelative_path().empty() ) {
        return;
    }
    write_to_file( path, [&]( std::ostream & fout ) {
        JsonOut jo( fout );
        jo.start_object();
        jo.member( "first_seen_iso", m.first_seen_iso );
        jo.member( "last_seen_iso",  m.last_seen_iso );
        jo.member( "last_role",      m.last_role );
        jo.end_object();
    }, "mp world marker" );
}

static cata_path mp_recent_hosts_path()
{
    return PATH_INFO::config_dir_path() / "mp_recent_hosts.json";
}
} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void mp_client_apply_host_seed( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    if( session.admission.client_host_seed_applied ||
        session.admission.client_host_seed == 0 ) {
        return;
    }
    const unsigned int before = ccb::domains::game::get_seed( rt );
    ccb::domains::game::set_seed( rt, session.admission.client_host_seed );
    session.admission.client_host_seed_applied = true;
    mp_log( "[cdda-mp] SEED: client adopted host seed " +
            std::to_string( session.admission.client_host_seed ) + " (was " + std::to_string(
                before ) + ")" );
}

void parse_welcome_fields( world_session &session, ccb::sim::WorldRuntime *rt,
                           const std::string &msg, bool apply_seed_now )
{
    try {
        JsonValue jv = json_loader::from_string( msg );
        if( rt != nullptr ) {
            jv.bind_world( rt );
        }
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        session.admission.client_host_north_america_world = jo.get_bool( "north_america_world",
            false );
        const std::string wn = jo.get_string( "world", "" );
        if( !wn.empty() && wn != "default" ) {
            session.admission.client_host_world_name = wn;
            mp_log( "[cdda-mp] welcome: host world='" + wn + "'" );
        }
        const std::string hn = jo.get_string( "host_name", "" );
        if( !hn.empty() ) {
            session.admission.client_host_player_name = hn;
            mp_log( "[cdda-mp] welcome: host player='" + hn + "'" );
        }
        // The host's OMT — start_game spawns the client here (host's area)
        // instead of its character's scenario start_location.
        if( jo.has_array( "host_omt" ) ) {
            JsonArray ho = jo.get_array( "host_omt" );
            if( ho.size() >= 3 ) {
                session.admission.client_host_spawn_omt = tripoint_abs_omt(
                        ho.get_int( 0 ), ho.get_int( 1 ), ho.get_int( 2 ) );
                mp_log( "[cdda-mp] welcome: host_omt=" + session.admission.client_host_spawn_omt.to_string() );
            }
        }
    } catch( const JsonError & ) {}
    const std::string::size_type spos = msg.find( "\"seed\":" );
    if( spos != std::string::npos ) {
        // Seed is an unsigned int serialized as a bare JSON number.
        const unsigned long parsed = std::strtoul( msg.c_str() + spos + 7, nullptr, 10 );
        session.admission.client_host_seed = static_cast<unsigned int>( parsed );
        const unsigned int local_seed = rt != nullptr ? ccb::domains::game::get_seed( *rt ) : 0;
        mp_log( "[cdda-mp] SEED: welcome " + std::string( apply_seed_now ? "received" : "stored" ) +
                " host seed " + std::to_string( session.admission.client_host_seed ) + " (local was " +
                std::to_string( local_seed ) + ")" );
        if( apply_seed_now && rt != nullptr ) {
            mp_client_apply_host_seed( *rt );
        }
    } else {
        mp_log( "[cdda-mp] SEED: welcome had no seed field" );
    }
}

void mp_start_pending_host( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    auto &pending = session.pending_host_start;
    if( !pending ) {
        return;
    }
    const cata_mp::world_session::host_start_request request = std::move( *pending );
    pending.reset();
    try {
        WORLD *cur = rt.current_world();
        if( cur == nullptr ) {
            throw std::runtime_error( "No active world" );
        }
        WORLD &world = *cur;
        const avatar &u = rt.u();
        const tripoint_abs_omt location = u.pos_abs_omt();
        session.host_info = {
            world.world_name, u.identity().name, ccb::domains::game::get_seed( rt ),
            std::array<int, 3>{ location.x(), location.y(), location.z() }, world.identity(),
                    rt.sim_world()->north_america_world
        };
    } catch( const std::exception &error ) {
        ccb::sim::messages::push( &rt, m_bad, _( "Unable to start multiplayer host: %s" ),
                                  error.what() );
        set_host_mode( session, false );
        return;
    }
    if( !session.hosting.start( request.port, request.password, request.version,
                                session.host_info, request.room_players ) ) {
        mp_log( "[ccb-mp] HOST-START failed: " + session.hosting.error() );
        ccb::sim::messages::push( &rt, m_bad, _( "Unable to start multiplayer host: %s" ),
                                  session.hosting.error() );
        set_host_mode( session, false );
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void mp_start_pending_host()
{
    if( g != nullptr ) {
        mp_start_pending_host( g->runtime() );
    }
}

void mp_clear_pending_host_start( world_session &session )
{
    session.pending_host_start.reset();
}
} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void mp_capture_host_omt( world_session &session, const tripoint_abs_omt &p )
{
    session.host_info.host_omt = std::array<int, 3> { p.x(), p.y(), p.z() };
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void mp_capture_host_omt( const tripoint_abs_omt &p )
{
    mp_capture_host_omt( mp_session(), p );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool mp_host_omt_valid()
{
    return mp_session().host_info.host_omt.has_value();
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
tripoint_abs_omt mp_host_omt()
{
    const auto position = mp_session().host_info.host_omt.value_or( std::array<int, 3> {} );
    return tripoint_abs_omt( position[0], position[1], position[2] );
}

tripoint_abs_omt mp_client_spawn_omt( const world_session &session )
{
    return session.admission.client_host_spawn_omt;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
unsigned int mp_host_world_seed()
{
    return mp_session().host_info.seed;
}

void mp_set_host_world_name( world_session &session, const std::string &name )
{
    session.host_info.world_name = name;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void mp_set_host_world_name( const std::string &name )
{
    mp_set_host_world_name( mp_session(), name );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string mp_get_host_world_name()
{
    return mp_session().host_info.world_name;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string mp_client_host_world_name()
{
    return mp_session().admission.client_host_world_name;
}

void mp_set_client_host_world_name( world_session &session, const std::string &name )
{
    session.admission.client_host_world_name = name;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void mp_set_client_host_world_name( const std::string &name )
{
    mp_set_client_host_world_name( mp_session(), name );
}

void mp_set_host_player_name( world_session &session, const std::string &name )
{
    session.host_info.player_name = name;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void mp_set_host_player_name( const std::string &name )
{
    mp_set_host_player_name( mp_session(), name );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string mp_get_host_player_name()
{
    return mp_session().host_info.player_name;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string mp_client_host_player_name()
{
    return mp_session().admission.client_host_player_name;
}

void mp_set_client_host_player_name( world_session &session, const std::string &name )
{
    session.admission.client_host_player_name = name;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void mp_set_client_host_player_name( const std::string &name )
{
    mp_set_client_host_player_name( mp_session(), name );
}

void mp_store_pending_welcome( world_session &session, const std::string &msg )
{
    // Validate before replacing a previous admission or replication state.
    JsonValue value = json_loader::from_string( msg );
    JsonObject welcome = value.get_object();
    welcome.allow_omitted_members();
    const world_id host_world( welcome.get_string( "world_id" ) );
    // Called once after a successful connection probe, not for each queued
    // welcome. Never import a previous host's wire IDs or delta baselines.
    session.replication.client = {};
    session.client_feedback_sequence = 0;
    session.admission = {};
    session.admission.host_world = host_world;
    session.admission.pending_welcome = msg;
    parse_welcome_fields( session, nullptr, msg, /*apply_seed_now=*/false );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void mp_store_pending_welcome( const std::string &msg )
{
    mp_store_pending_welcome( mp_session(), msg );
}

bool client_connect( world_session &session, const std::string &host, uint16_t port,
                     const std::string &name, const std::string &password,
                     const std::string &version )
{
    if( get_active_server( session ) || !session.client.connect( host, port, name, password, version ) ) {
        return false;
    }
    const std::string welcome = session.client.welcome();
    std::map<std::string, std::string> fields;
    read_handshake( welcome, fields );
    mp_set_client_host_world_name( session, fields["world"] );
    mp_set_client_host_player_name( session, fields["host_name"] );
    mp_store_pending_welcome( session, welcome );
    return true;
}

std::string client_connect_error( const world_session &session )
{
    if( get_active_server( session ) ) {
        return "Stop hosting before joining another world";
    }
    return session.client.error();
}

// Client: called from game::start_game() right after seed = rng_bits() and
// before the host-area overmap is generated. Adopts the host's stashed seed so
// the client's base terrain matches the host's. The spawn OMT was already set by
// mp_store_pending_welcome() (read via mp_client_spawn_omt()). No-op on the host
// or when no welcome has been stashed.
void mp_client_prepare_spawn( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_client_mode( session ) || session.admission.pending_welcome.empty() ) {
        return;
    }
    mp_client_apply_host_seed( rt );
    rt.sim_world()->north_america_world = session.admission.client_host_north_america_world;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool mp_request_host_session( uint16_t port, const std::string &password,
                              const std::string &version )
{
    return mp_request_host_session( port, password, version, default_room_players );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool mp_request_host_session( uint16_t port, const std::string &password,
                              const std::string &version, int room_players )
{
    world_session &session = mp_session();
    if( is_client_mode( session ) || !valid_room_size( room_players ) ) {
        return false;
    }
    if( session.hosting.running() ) {
        return true;
    }
    set_host_mode( session, true );
    session.pending_host_start = cata_mp::world_session::host_start_request{ port, password, version, room_players };
    return true;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool mp_menu_start_host_session()
{
    return mp_request_host_session( 8080, "", getVersionString() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void mp_menu_cancel_host()
{
    world_session &session = mp_session();
    session.pending_host_start.reset();
    session.hosting.stop();
    set_host_mode( session, false );
}

bool mp_close_host_session( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    WORLD *cur = rt.current_world();
    if( !is_host_mode( session ) || is_client_mode( session ) || is_server_mode( session ) ||
        rt.sim_world()->uquit != QUIT_NO || cur == nullptr || !ccb::domains::game::save( rt ) ) {
        return false;
    }

    // Save with the actors still bound. If any save step fails, they retain
    // control and the owner can retry without discarding unsaved progress.
    mp_notify_session_ending( session );
    for( auto it = session.remote_players.begin(); it != session.remote_players.end(); ) {
        remote_player_session &guest = *it++->second;
        release_remote_player( rt, guest );
    }
    mp_on_world_exit( rt );
    ccb::domains::game::unload_creatures_outside_resident_maps( rt );
    ccb::sim::session::invalidate_main_ui();
    return true;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool mp_close_host_session()
{
    return g != nullptr && mp_close_host_session( g->runtime() );
}

std::string mp_game_report_section( const world_session &session )
{
    std::string s;
    s += "- Co-op Fork: Cataclysm-DDA Multiplayer (busterbogheart/Cataclysm-DDA-multi)\n";
    const char *role = is_client_mode( session ) ? "Client (joined a host)"
                       : ( is_host_mode( session ) ? "Host (running a session)"
                           : "Single-player (not in a co-op session)" );
    s += std::string( "- Co-op Role: " ) + role + "\n";
    if( is_client_mode( session ) ) {
        const std::string hp = session.admission.client_host_player_name;
        const std::string hw = session.admission.client_host_world_name;
        s += "- Co-op Partner (host): " + ( hp.empty() ? std::string( "<unknown>" ) : hp )
             + ( hw.empty() ? std::string() : "  (world: " + hw + ")" ) + "\n";
    } else if( is_host_mode( session ) ) {
        std::string partner_name;
        for( const auto &entry : session.remote_players ) {
            if( entry.second && entry.second->connected &&
                !entry.second->observation.partner_name_cached.empty() ) {
                partner_name = entry.second->observation.partner_name_cached;
                break;
            }
        }
        s += "- Co-op Partner (client): "
             + ( partner_name.empty() ? std::string( "<none connected>" ) : partner_name ) + "\n";
    }
#if defined(_WIN32)
    s += "- Co-op Logs (attach to bug reports): %USERPROFILE%\\cdda-mp-server.log (host) / "
         "%USERPROFILE%\\cdda-mp-client.log (client)\n";
#else
    s += "- Co-op Logs (attach to bug reports): /tmp/cdda-mp-server.log (host) / "
         "/tmp/cdda-mp-client.log (client)\n";
#endif
    s += "- Co-op Note: both players must run the SAME Game Version listed above; "
         "mismatched builds are rejected at join.\n";
    return s;
}

// WAVE2-CROSS-SHARD
std::string mp_game_report_section()
{
    return mp_game_report_section( mp_session() );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
WORLD *mp_ensure_client_scratch_world()
{
    // Leading underscore is rejected by worldfactory's lexical validity
    // check, so use a friendly name we'd also be happy showing to the user.
    // Auto-created throwaway world the client spawns into before teleporting to
    // the host.  Named to make it obvious in the world menu that it's internal
    // and must not be hand-selected.  (ASCII only — this becomes a directory.)
    static const std::string SCRATCH_NAME = "Co-op (auto) - DO NOT SELECT";
    // STEP3-LEGACY-WRAPPER (LF-ONLY)
    worldfactory *wf = g != nullptr ? g->runtime().worlds() : nullptr;
    if( wf == nullptr ) {
        return nullptr;
    }
    if( wf->has_world( SCRATCH_NAME ) ) {
        return wf->get_world( SCRATCH_NAME );
    }
    const std::vector<mod_id> default_mods = { mod_id( "ccb" ) };
    WORLD *neww = wf->make_new_world( SCRATCH_NAME, default_mods );
    if( neww ) {
        mp_log( "[cdda-mp] MENU: created client scratch world '" + SCRATCH_NAME + "'" );
    } else {
        mp_log( "[cdda-mp] MENU: failed to create client scratch world" );
    }
    return neww;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool mp_world_coop_block( const std::string &worldname,
                          std::vector<std::string> &block_reasons,
                          std::vector<std::string> &warn_reasons )
{
    worldfactory *wf = g != nullptr ? g->runtime().worlds() : nullptr;
    WORLD *w = wf != nullptr ? wf->get_world( worldname ) : nullptr;
    if( !w ) {
        return false;
    }
    // Mods: incompatible -> block, warn -> warn.  Mirrors the create-screen mod
    // list (worldfactory.cpp), which colors/blocks the same set — this catches
    // worlds built outside that screen via World > Create World.
    const mod_manager *const mman = wf != nullptr ? &wf->get_mod_manager() : nullptr;
    for( const mod_id &m : w->active_mod_order ) {
        const MOD_INFORMATION *const info = mman != nullptr ? mman->find_mod( m ) : nullptr;
        const std::string disp = info != nullptr ? info->name() : m.str();
        switch( mod_coop_status( m.str(), mman ) ) {
            case mod_coop::incompatible:
                block_reasons.push_back(
                    string_format( _( "Mod \"%s\" is not co-op compatible." ), disp ) );
                break;
            case mod_coop::warn:
                warn_reasons.push_back(
                    string_format( _( "Mod \"%s\" may break in co-op." ), disp ) );
                break;
            default:
                break;
        }
    }
    // Random NPCs: the co-op create-screen locks the "Random NPCs" slider to its
    // lowest level, which sets NPC_SPAWNTIME = 10 ("Where is everyone?").  A
    // standalone world keeps the default (4) or a higher spawn rate.  Note the
    // sense of the value: LARGER NPC_SPAWNTIME = rarer NPCs, and 0 means random
    // NPCs are fully off (game::perhaps_add_random_npc early-returns).  So a
    // world spawns more random NPCs than co-op allows iff 0 < spawn_time < 10.
    // Random NPCs aren't synced to the other player yet, so warn (per design).
    const auto it = w->WORLD_OPTIONS.find( "NPC_SPAWNTIME" );
    if( it != w->WORLD_OPTIONS.end() ) {
        float spawn_time = 0.0f;
        try {
            spawn_time = std::stof( it->second.getValue() );
        } catch( ... ) {
            spawn_time = 0.0f;
        }
        if( spawn_time > 0.0f && spawn_time < 10.0f ) {
            warn_reasons.emplace_back(
                _( "Random NPCs are enabled — co-op can't sync them to the other player yet." ) );
        }
    }
    return !block_reasons.empty();
}

} // namespace cata_mp

static mp_world_marker mp_world_marker_load( const worldfactory *wf, const std::string &worldname )
{
    mp_world_marker m;
    const cata_path path = mp_world_marker_path( wf, worldname );
    if( path.get_unrelative_path().empty() ) {
        return m;
    }
    read_from_file_optional_json( path, [&]( const JsonValue & jv ) {
        JsonObject jo = jv.get_object();
        m.first_seen_iso = jo.get_string( "first_seen_iso", std::string() );
        m.last_seen_iso  = jo.get_string( "last_seen_iso",  std::string() );
        m.last_role      = jo.get_string( "last_role",      std::string() );
    } );
    return m;
}

namespace ccb::internal::mp_split
{
bool mp_world_has_history( const worldfactory *wf, const std::string &worldname )
{
    WORLD *w = wf != nullptr ? const_cast<worldfactory *>( wf )->get_world( worldname ) : nullptr;
    if( !w ) {
        return false;
    }
    const cata_path folder = w->folder_path();
    // Primary marker.
    if( file_exist( folder / "mp_world.json" ) ) {
        return true;
    }
    // Fallback for worlds that pre-date the marker: any mp_player_*.json
    // or mp_npc_cleanup.json sitting in the world folder is a tell.
    if( file_exist( folder / "mp_npc_cleanup.json" ) ) {
        return true;
    }
    const std::vector<cata_path> players = get_files_from_path(
            "mp_player_", folder, false, false );
    return !players.empty() || !get_files_from_path( "mp_actor_", folder, false, false ).empty();
}
} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool mp_world_has_history( const std::string &worldname )
{
    const worldfactory *wf = g != nullptr ? g->runtime().worlds() : nullptr;
    return ccb::internal::mp_split::mp_world_has_history( wf, worldname );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string mp_world_marker_badge( const std::string &worldname )
{
    const worldfactory *wf = g != nullptr ? g->runtime().worlds() : nullptr;
    if( !ccb::internal::mp_split::mp_world_has_history( wf, worldname ) ) {
        return std::string();
    }
    const mp_world_marker m = mp_world_marker_load( wf, worldname );
    std::string body = "co-op";
    if( !m.last_role.empty() ) {
        body += ", " + m.last_role;
    }
    return "  (" + body + ")";
}

void mp_world_marker_update( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_host_mode( session ) && !is_client_mode( session ) ) {
        return;
    }
    WORLD *cur = rt.current_world();
    if( cur == nullptr ) {
        return;
    }
    const std::string &worldname = cur->world_name;
    if( worldname.empty() ) {
        return;
    }
    // One write per loaded-world lifetime, including reloading the same world.
    if( session.last_marked_world == worldname ) {
        return;
    }
    session.last_marked_world = worldname;

    // Local-time string is fine; mp_world.json is human-readable, not parsed
    // for arithmetic.
    const std::time_t now = std::time( nullptr );
    char buf[32] = {0};
    ( void )std::strftime( buf, sizeof( buf ), "%Y-%m-%d %H:%M:%S",
                           std::localtime( &now ) );
    const std::string now_iso( buf );

    const worldfactory *wf = rt.worlds();
    mp_world_marker m = mp_world_marker_load( wf, worldname );
    if( m.first_seen_iso.empty() ) {
        m.first_seen_iso = now_iso;
    }
    m.last_seen_iso = now_iso;
    m.last_role = is_host_mode( session ) ? "host" : "client";
    mp_world_marker_save( wf, worldname, m );
    mp_log( "[cdda-mp] world-marker: wrote " + worldname + " as " + m.last_role );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void mp_world_marker_update()
{
    if( g != nullptr ) {
        mp_world_marker_update( g->runtime() );
    }
}

std::vector<mp_recent_host> mp_recent_hosts_load()
{
    std::vector<mp_recent_host> out;
    read_from_file_optional_json( mp_recent_hosts_path(), [&]( const JsonValue & jv ) {
        JsonObject jo = jv.get_object();
        if( !jo.has_array( "hosts" ) ) {
            return;
        }
        for( JsonObject e : jo.get_array( "hosts" ) ) {
            mp_recent_host rh;
            rh.host = e.get_string( "host", std::string() );
            rh.port = static_cast<uint16_t>( e.get_int( "port", 8080 ) );
            rh.label = e.get_string( "label", std::string() );
            if( !rh.host.empty() ) {
                out.push_back( std::move( rh ) );
            }
        }
    } );
    return out;
}

void mp_recent_hosts_save( const std::vector<mp_recent_host> &hosts )
{
    write_to_file( mp_recent_hosts_path(), [&]( std::ostream & fout ) {
        JsonOut jo( fout );
        jo.start_object();
        jo.member( "hosts" );
        jo.start_array();
        for( const mp_recent_host &h : hosts ) {
            jo.start_object();
            jo.member( "host", h.host );
            jo.member( "port", static_cast<int>( h.port ) );
            jo.member( "label", h.label );
            jo.end_object();
        }
        jo.end_array();
        jo.end_object();
    }, "mp recent hosts" );
}

void mp_recent_hosts_remember( const std::string &host, uint16_t port,
                               const std::string &label )
{
    constexpr size_t MP_RECENT_HOSTS_CAP = 8;
    std::vector<mp_recent_host> list = mp_recent_hosts_load();
    std::string preserved_label = label;
    auto same = [&]( const mp_recent_host & h ) {
        return h.host == host && h.port == port;
    };
    auto it = std::find_if( list.begin(), list.end(), same );
    if( it != list.end() ) {
        if( preserved_label.empty() ) {
            preserved_label = it->label;
        }
        list.erase( it );
    }
    list.insert( list.begin(), mp_recent_host{ host, port, preserved_label } );
    if( list.size() > MP_RECENT_HOSTS_CAP ) {
        list.resize( MP_RECENT_HOSTS_CAP );
    }
    mp_recent_hosts_save( list );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::string mp_menu_coop_status_text()
{
    const world_session &session = mp_session();
    if( is_host_mode( session ) ) {
        if( session.pending_host_start ) {
            return std::string( _( "Co-op: armed — re-enter Host to pick world / character" ) );
        }
        return std::string( _( "Co-op: hosting on port 8080 — waiting for partner" ) );
    }
    if( is_client_mode( session ) ) {
        return std::string( _( "Co-op: connected to host — re-enter Join to pick character" ) );
    }
    return std::string();
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
