#include "domains/multiplayer/mp_internal.h"
#include "sim/session/viewport_presentation_port.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "activity_type.h"
#include "avatar.h"
#include "bodypart.h"
#include "character.h"
#include "color.h"
#include "creature_tracker.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "json.h"
#include "json_loader.h"
#include "map.h"
#include "messages.h"
#include "mp_log.h"
#include "mp_queue.h"
#include "npc.h"
#include "player_activity.h"
#include "sim/world/world_runtime.h"
#include "translations.h"
#include "type_id.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;

enum class log_role { none, host, client };

void mp_log_impl( const std::string &msg, log_role role )
{
    // Both the transport worker and simulation thread write this stream.
    static std::mutex log_mutex;
    const std::scoped_lock lock( log_mutex );
    // Wall-clock ms since the previous mp_log line — lets us read the log as a
    // timeline ("this step took 47ms") without having to add timing helpers
    // around every call site.  Reset each line: prefix shows the gap since the
    // last log call, so a long gap = something blocked the main thread.
    static std::chrono::steady_clock::time_point last =
        std::chrono::steady_clock::now();
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    const long long delta_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>( now - last ).count();
    last = now;
    // Absolute wall-clock stamp [HH:MM:SS.mmm] in front of the per-log [+Nms]
    // delta.  The delta is each log's private clock; the wall-clock lets the host
    // and client logs be aligned against each other (assuming the two machines'
    // clocks are roughly NTP-synced, which LAN/Tailscale gives).  Thread-safe:
    // system_clock::now and localtime_r/_s into a local tm, no shared buffer.
    const std::chrono::system_clock::time_point wall = std::chrono::system_clock::now();
    const std::time_t wt = std::chrono::system_clock::to_time_t( wall );
    const int wms = static_cast<int>( std::chrono::duration_cast<std::chrono::milliseconds>(
                                          wall.time_since_epoch() ).count() % 1000 );
    std::tm tmv{};
#if defined(_WIN32)
    localtime_s( &tmv, &wt );
#else
    localtime_r( &wt, &tmv );
#endif
    char tbuf[20];
    // NOLINTNEXTLINE(cata-use-point-apis)
    ( void )std::snprintf( tbuf, sizeof( tbuf ), "[%02d:%02d:%02d.%03d]",
                           tmv.tm_hour, tmv.tm_min, tmv.tm_sec, wms );
    const std::string line = std::string( tbuf ) + "[+" +
                             std::to_string( delta_ms ) + "ms] " + msg;

    // Also append to /tmp/cdda-mp-{server,client}.log so log capture doesn't
    // require launching via start-mp.sh's stdout-tee.
    static std::ofstream log_file;
    static std::string current_path;
    // Log directory: /tmp on unix (the stable path our tooling reads). Windows
    // has no /tmp — an ofstream open on a nonexistent C:\tmp\ silently fails, so
    // the client never wrote a log there. Use %USERPROFILE% (always present and
    // writable): C:\Users\<name>\cdda-mp-client.log.
    std::string log_dir = "/tmp/";
#if defined(_WIN32)
    if( const char *home = std::getenv( "USERPROFILE" ) ) {
        log_dir = std::string( home ) + "\\";
    } else if( const char *tmp = std::getenv( "TEMP" ) ) {
        log_dir = std::string( tmp ) + "\\";
    } else {
        log_dir.clear();
    }
#endif
    std::string desired_path;
    if( role == log_role::client ) {
        desired_path = log_dir + "cdda-mp-client.log";
    } else if( role == log_role::host ) {
        desired_path = log_dir + "cdda-mp-server.log";
    }
    if( !desired_path.empty() && desired_path != current_path ) {
        if( log_file.is_open() ) {
            log_file.close();
        }
        // Append across sessions. If the log exceeds the size cap, truncate it when
        // opening the file.
        constexpr std::uintmax_t LOG_CAP_BYTES = 10ULL * 1024 *
            1024;  // 10 MB — keeps logs attachable to Discord (10MB free) / GitHub (25MB)
        std::error_code ec;
        const std::filesystem::path desired_fs_path = std::filesystem::u8path( desired_path );
        const std::uintmax_t sz =
            std::filesystem::exists( desired_fs_path, ec )
            ? std::filesystem::file_size( desired_fs_path, ec ) : 0;
        const std::ios::openmode mode = ( !ec && sz > LOG_CAP_BYTES )
                                        ? ( std::ios::out | std::ios::trunc )
                                        : ( std::ios::out | std::ios::app );
        log_file.open( desired_path, mode );
        current_path = desired_path;
        log_file << "\n[cdda-mp] ===================== LOG OPENED ====================="
                 << std::endl;
    }
    if( log_file.is_open() ) {
        log_file << line << '\n';
        log_file.flush();
    }
}

constexpr size_t MP_CHAT_OVERLAY_CAP = 3;

} // namespace

namespace ccb::internal::mp_split
{

mp_apply_step::mp_apply_step( ccb::sim::WorldRuntime &rt, std::string label )
    : label_( std::move( label ) ), t0_( std::chrono::steady_clock::now() ),
      watchdog_( rt.multiplayer_session()->client_apply_watchdog ),
      token_( watchdog_.begin( label_, t0_ ) )
{
    cata_mp::mp_log( "[cdda-mp] STATE-APPLY: " + label_ + " start" );
}

mp_apply_step::~mp_apply_step()
{
    const std::chrono::milliseconds::rep ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0_ ).count();
    watchdog_.end( token_ );
    cata_mp::mp_log( "[cdda-mp] STATE-APPLY: " + label_ + " done dur=" + std::to_string( ms ) + "ms" );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
cata_mp::world_session &mp_session()
{
    return g->multiplayer_session();
}

npc *mp_loaded_actor( const ccb::sim::WorldRuntime &rt, cata_mp::actor_binding &binding )
{
    npc *actor = binding.retained( *rt.npc_lifetimes() );
    // critter_by_id also finds unloaded overmap NPCs. Control and presentation
    // require the exact object to still be in this world's active tracker.
    return actor && rt.creatures() != nullptr && rt.creatures()->shared_from( *actor ) ?
           binding.resolve_loaded( actor, *rt.npc_lifetimes() ) : nullptr;
}

npc *mp_remote_actor( const ccb::sim::WorldRuntime &rt,
                      cata_mp::remote_player_session &recipient )
{
    return mp_loaded_actor( rt, recipient.actor );
}

map &remote_actor_map( const ccb::sim::WorldRuntime &rt,
                       const cata_mp::remote_player_session &recipient, const npc &actor )
{
    map &primary = actor.world() != nullptr ? actor.bubble_map() : *rt.primary_map();
    const cata_mp::world_session &session = *rt.multiplayer_session();
    if( const cata_mp::resident_region *region = session.find_region(
            recipient.credentials.id ) ) {
        if( region->terrain->has_loaded_submap( actor.pos_abs_sm() ) ) {
            return *region->terrain;
        }
    }
    return session.map_for( primary, actor.pos_abs_sm() );
}

map &recipient_map( ccb::sim::WorldRuntime &rt, cata_mp::remote_player_session &recipient )
{
    const npc *const actor = mp_remote_actor( rt, recipient );
    return actor ? remote_actor_map( rt, recipient, *actor ) : *rt.primary_map();
}

const cata_mp::peer_observation &mp_partner_observation( const ccb::sim::WorldRuntime &rt,
        character_id target )
{
    const cata_mp::world_session &session = *rt.multiplayer_session();
    if( !target.is_valid() ) {
        if( const npc *partner = cata_mp::get_partner_npc( rt ) ) {
            target = partner->getID();
        }
    }
    if( cata_mp::is_client_mode( session ) ) {
        for( const auto &entry : session.client_player_views ) {
            if( entry.second->actor.id() == target ) {
                return entry.second->observation;
            }
        }
        if( target == session.client_host_actor.id() ) {
            return session.host_observation;
        }
    }
    if( const auto *recipient = session.find_remote( target ) ) {
        return recipient->observation;
    }
    static const cata_mp::peer_observation empty;
    return empty;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
const cata_mp::peer_observation &mp_partner_observation( character_id target )
{
    if( g == nullptr ) {
        static const cata_mp::peer_observation empty;
        return empty;
    }
    return mp_partner_observation( g->runtime(), target );
}

npc *mp_host_view_actor( const ccb::sim::WorldRuntime &rt )
{
    return mp_loaded_actor( rt, rt.multiplayer_session()->client_host_actor );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
npc *mp_host_view_actor()
{
    return g != nullptr ? mp_host_view_actor( g->runtime() ) : nullptr;
}

int64_t mp_mono_ms()
{
    static const std::chrono::steady_clock::time_point start =
        std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - start ).count();
}

std::pair<int, int> mp_worst_limb_hp( const Character &c )
{
    int worst_cur = 0;
    int worst_max = 0;
    float worst = 2.0f;
    for( const bodypart_id &bp : c.get_all_body_parts() ) {
        const int hpm = c.get_hp_max( bp );
        if( hpm <= 0 ) {
            continue;
        }
        const int hp = c.get_hp( bp );
        const float f = static_cast<float>( hp ) / hpm;
        if( f < worst ) {
            worst = f;
            worst_cur = hp;
            worst_max = hpm;
        }
    }
    return { worst_cur, worst_max };
}

const cata_mp::peek_authorization *active_peek( const ccb::sim::WorldRuntime &rt,
        cata_mp::remote_player_session &recipient )
{
    auto &peek = recipient.inventory_activity.peek;
    npc *who = mp_remote_actor( rt, recipient );
    if( peek ) {
        if( !who || rt.active_map_context() == nullptr ||
            !peek->valid_for( *who, rt.current_map() ) ) {
            peek.reset();
        }
    }
    return peek ? &*peek : nullptr;
}

std::string json_escape_str( const std::string_view s )
{
    std::string out;
    out.reserve( s.size() );
    for( char c : s ) {
        if( c == '\\' ) {
            out += "\\\\";
        } else if( c == '"' ) {
            out += "\\\"";
        } else if( c == '\n' ) {
            out += "\\n";
        } else if( c == '\r' ) {
            out += "\\r";
        } else if( c == '\t' ) {
            out += "\\t";
        } else if( static_cast<unsigned char>( c ) >= 0x20 ) {
            out += c;
        }
    }
    return out;
}

std::string mp_format_activity( const std::string &act_id )
{
    if( act_id.empty() ) {
        return "\xe2\x80\x94";
    }
    std::string s = act_id;
    if( s.rfind( "ACT_", 0 ) == 0 ) {
        s = s.substr( 4 );
    }
    for( char &c : s ) {
        c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    }
    return s;
}

std::string mp_partner_display_name( const ccb::sim::WorldRuntime &rt )
{
    if( const npc *partner = cata_mp::is_hosting( *rt.multiplayer_session() ) ?
                             cata_mp::get_partner_npc( rt ) :
                             mp_host_view_actor( rt ) ) {
        if( !partner->identity().name.empty() ) {
            return partner->identity().name;
        }
    }
    return _( "Partner" );
}

std::string mp_activity_verb_phrase( const std::string &act_id )
{
    if( act_id.empty() ) {
        return std::string();
    }
    const activity_id aid( act_id );
    if( aid.is_valid() ) {
        const std::string v = aid->verb().translated();
        if( !v.empty() ) {
            return v;
        }
    }
    return mp_format_activity( act_id );
}

void mp_partner_activity_transition_check( ccb::sim::WorldRuntime &rt )
{
    mp_cancel_help_if_partner_done( rt );
    cata_mp::world_session &session = *rt.multiplayer_session();
    const cata_mp::peer_observation &obs = mp_partner_observation( rt );
    if( obs.partner_activity == session.presentation.partner_activity_prev ) {
        return;
    }
    const std::string partner_name = mp_partner_display_name( rt );
    if( session.presentation.partner_activity_prev.empty() && !obs.partner_activity.empty() ) {
        ccb::sim::messages::push( &rt, m_info, _( "%1$s begins %2$s." ),
                                  partner_name, mp_activity_verb_phrase( obs.partner_activity ) );
    } else if( !session.presentation.partner_activity_prev.empty() &&
               obs.partner_activity.empty() ) {
        // Use the just-ended activity's verb so the message reads "<name> has
        // finished reading." instead of the generic "<name> has finished."
        ccb::sim::messages::push( &rt, m_info, _( "%1$s has finished %2$s." ),
                                  partner_name,
                                  mp_activity_verb_phrase( session.presentation.partner_activity_prev ) );
    }
    session.presentation.partner_activity_prev = obs.partner_activity;
    // Partner's activity changed — if we were helping with the OLD one and
    // they've moved on (or stopped entirely), drop our local commitment so
    // the SP helper bonus stops being applied.
    mp_cancel_help_if_partner_done( rt );
}

void mp_chat_display( ccb::sim::WorldRuntime &rt, const std::string &from, const std::string &text,
                      bool from_host )
{
    // Host messages = light cyan, client messages = light blue, on both ends.
    const nc_color col = from_host ? c_light_cyan : c_light_blue;
    const char *tag = from_host ? "light_cyan" : "light_blue";
    // First name only (matches the status-row name).  "You" has no space so
    // it's left as-is.
    std::string name = from;
    const size_t sp = name.find( ' ' );
    if( sp != std::string::npos ) {
        name = name.substr( 0, sp );
    }
    const std::string formatted = name + ": " + text;
    cata_mp::world_session &session = *rt.multiplayer_session();
    session.presentation.mp_chat_overlay.push_back( { formatted, col } );
    if( session.presentation.mp_chat_overlay.size() > MP_CHAT_OVERLAY_CAP ) {
        session.presentation.mp_chat_overlay.erase(
            session.presentation.mp_chat_overlay.begin(),
            session.presentation.mp_chat_overlay.end() - MP_CHAT_OVERLAY_CAP );
    }
    // Resize and refresh the co-op HUD if it is currently active.
    ccb::sim::session::mark_mp_hud_resize();
    // Wrap the colored tag around the body so the main message log shows the
    // exact same host/client distinction as the overlay.
    ccb::sim::messages::push( &rt, "<color_%s>%s</color>", tag, formatted );
    cata_mp::mp_log( "[cdda-mp] chat: " + formatted );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void mp_chat_display( const std::string &from, const std::string &text, bool from_host )
{
    if( g != nullptr ) {
        mp_chat_display( g->runtime(), from, text, from_host );
    }
}

void mp_handle_chat_msg( ccb::sim::WorldRuntime &rt, const std::string &msg )
{
    try {
        JsonValue jv = json_loader::from_string( msg );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        const std::string from = jo.get_string( "from", "Partner" );
        const std::string text = jo.get_string( "text", "" );
        // Default from_host to !is_hosting() for older senders that omit the flag.
        const cata_mp::world_session &session = *rt.multiplayer_session();
        const bool from_host = jo.has_bool( "host" ) ? jo.get_bool( "host" ) :
                               !cata_mp::is_hosting( session );
        if( text.empty() ) {
            return;
        }
        mp_chat_display( rt, from, text, from_host );
        if( cata_mp::is_hosting( session ) ) {
            if( const auto srv = cata_mp::get_active_server( session ) ) {
                srv->post_broadcast( msg + "\n" );
            }
        }
    } catch( const JsonError &e ) {
        cata_mp::mp_log( "[cdda-mp] chat parse error: " + std::string( e.what() ) );
    }
}

} // namespace ccb::internal::mp_split

namespace cata_mp
{

void mp_log_host( const std::string &msg )
{
    mp_log_impl( msg, log_role::host );
}

void mp_log_client( const std::string &msg )
{
    mp_log_impl( msg, log_role::client );
}

client_connection *current_client_connection( world_session &session )
{
    return &session.client;
}

const client_connection *current_client_connection( const world_session &session )
{
    return &session.client;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
client_connection *current_client_connection()
{
    return g ? &ccb::internal::mp_split::mp_session().client : nullptr;
}

bool is_client_mode( const world_session &session )
{
    return session.client.enabled();
}

void set_client_mode( world_session &session, bool enabled )
{
    session.client.set_enabled( enabled );
}

std::string client_identity_scope( const world_session &session )
{
    return session.client.identity_scope();
}

void client_send_join( world_session &session, const player_credentials &player )
{
    session.client.send_join( player );
}

bool client_join_is_sent( const world_session &session )
{
    return session.client.join_is_sent();
}

void client_send( world_session &session, const std::string &json )
{
    session.client.send( json );
}

bool client_recv_pop( world_session &session, std::string &out )
{
    return session.client.recv_pop( out );
}

std::shared_ptr<server> get_active_server( const world_session &session )
{
    return session.hosting.active_server();
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::shared_ptr<server> get_active_server()
{
    return g ? ccb::internal::mp_split::mp_session().hosting.active_server() : nullptr;
}

event_queue &get_mp_queue( world_session &session )
{
    return session.hosting.events();
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
event_queue &get_mp_queue()
{
    return ccb::internal::mp_split::mp_session().hosting.events();
}

void mp_log( const std::string &msg )
{
    mp_log_impl( msg, is_client_mode() ? log_role::client :
                 ( is_host_mode() || is_server_mode() ? log_role::host : log_role::none ) );
}

bool is_server_mode( const world_session &session )
{
    return session.server_mode;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool is_server_mode()
{
    return g && ccb::internal::mp_split::mp_session().server_mode;
}

void set_server_mode( world_session &session, bool enabled )
{
    session.server_mode = enabled;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void set_server_mode( bool enabled )
{
    ccb::internal::mp_split::mp_session().server_mode = enabled;
}

bool is_host_mode( const world_session &session )
{
    return session.host_mode;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool is_host_mode()
{
    return g && ccb::internal::mp_split::mp_session().host_mode;
}

void set_host_mode( world_session &session, bool enabled )
{
    session.host_mode = enabled;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void set_host_mode( bool enabled )
{
    ccb::internal::mp_split::mp_session().host_mode = enabled;
}

bool is_mp_mode( const world_session &session )
{
    return is_server_mode( session ) || is_host_mode( session );
}

// WAVE2-CROSS-SHARD
bool is_mp_mode()
{
    return g != nullptr && is_mp_mode( ccb::internal::mp_split::mp_session() );
}

bool is_session_active( const world_session &session )
{
    return is_client_mode( session ) || is_mp_mode( session );
}

// WAVE2-CROSS-SHARD
bool is_session_active()
{
    return g != nullptr && is_session_active( ccb::internal::mp_split::mp_session() );
}

bool is_hosting( const world_session &session )
{
    return cata_mp::get_active_server( session ) != nullptr;
}

// WAVE2-CROSS-SHARD
bool is_hosting()
{
    return g != nullptr && is_hosting( ccb::internal::mp_split::mp_session() );
}

void host_queue_sfx( ccb::sim::WorldRuntime &rt, const std::string &id,
                     const std::string &variant, int vol )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_hosting( session ) || vol < 5 ) {
        return;
    }
    for( const auto &entry : session.remote_players ) {
        remote_player_session &recipient = *entry.second;
        if( recipient.connected && !recipient.detach_pending &&
            recipient.turn.host_sfx_queue.size() < 32 ) {
            recipient.turn.host_sfx_queue.push_back( { id, variant, vol } );
        }
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void host_queue_sfx( const std::string &id, const std::string &variant, int vol )
{
    if( g != nullptr ) {
        host_queue_sfx( g->runtime(), id, variant, vol );
    }
}

} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
