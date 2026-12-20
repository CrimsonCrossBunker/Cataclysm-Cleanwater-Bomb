#define ASIO_STANDALONE
#include "session/dev_bridge.h"

#include <asio.hpp> // IWYU pragma: keep


#include <algorithm>
#include <atomic>
#include <cstdint>
#include <deque>
#include <fstream>
#include <future>
#include <iomanip>
#include <memory>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#if defined(_WIN32)
    #include <process.h>
#else
    #include <sys/stat.h>
    #include <unistd.h>
#endif

#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "core/arch_layer.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/sim_world.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/get_version.h"
#include "domains/systems/input_enums.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "session/live_sim_session.h"
#include "sim/prompts/prompt_types.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/game/worldfactory.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_pockets_ops.h"

#include "session/dev_bridge_internal.h"

namespace ccb::internal::dev_bridge_split
{

bool is_loopback_host( const std::string &host )
{
    return host == "127.0.0.1" || host == "localhost" || host == "::1";
}

std::string generate_random_token()
{
    std::random_device rd;
    std::ostringstream oss;
    oss << std::hex << std::setfill( '0' );
    for( int i = 0; i < 4; ++i ) {
        oss << std::setw( 8 ) << rd();
    }
    return oss.str();
}

static long long current_pid()
{
#if defined(_WIN32)
    return static_cast<long long>( ::_getpid() );
#else
    return static_cast<long long>( ::getpid() );
#endif
}

std::string json_rpc_result( const std::string &id_json, const std::string &result_json )
{
    return "{\"jsonrpc\":\"2.0\",\"id\":" + id_json + ",\"result\":" + result_json + "}\n";
}

std::string json_rpc_error( const std::string &id_json, const int code, const std::string &message )
{
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "code", code );
    js.member( "message", message );
    js.end_object();
    return "{\"jsonrpc\":\"2.0\",\"id\":" + id_json + ",\"error\":" + os.str() + "}\n";
}

bool is_world_ready( WORLD **world_out, ccb::sim::WorldRuntime **rt_out )
{
    ccb::sim::WorldRuntime *const rt = state().world_.load( std::memory_order_acquire );
    WORLD *cur = rt != nullptr ? rt->current_world() : nullptr;
    if( world_out != nullptr ) {
        *world_out = cur;
    }
    if( rt_out != nullptr ) {
        *rt_out = rt;
    }
    return state().in_world.load( std::memory_order_acquire ) &&
           rt != nullptr &&
           rt->sim_world()->uquit == QUIT_NO &&
           rt->worlds() != nullptr &&
           cur != nullptr;
}

void write_point_obj( JsonOut &js, const std::string &name, const tripoint_bub_ms &p )
{
    js.member( name );
    js.start_object();
    js.member( "x", p.x() );
    js.member( "y", p.y() );
    js.member( "z", p.z() );
    js.end_object();
}

void write_point_obj( JsonOut &js, const std::string &name, const tripoint_abs_ms &p )
{
    js.member( name );
    js.start_object();
    js.member( "x", p.x() );
    js.member( "y", p.y() );
    js.member( "z", p.z() );
    js.end_object();
}

void write_status_fields( JsonOut &js )
{
    WORLD *cur = nullptr;
    ccb::sim::WorldRuntime *rt = nullptr;
    const bool ready = is_world_ready( &cur, &rt );
    js.member( "ok", true );
    js.member( "pid", current_pid() );
    js.member( "version", getVersionString() );
    js.member( "in_world", ready );
    js.member( "world_name", cur != nullptr ? cur->world_name : "" );
    js.member( "ui_stack_depth", ccb::sim::prompts::gameplay_ui_stack_depth() );
    js.member( "turn", ready ? to_turn<int>( calendar::now( rt ) ) : 0 );
    js.member( "mods", cata::lua_platform::loaded_mod_ids() );
    js.member( "debug_error_count", static_cast<std::uint64_t>( debugmsg_count() ) );
    {
        std::scoped_lock<std::mutex> lock( state().error_mutex );
        js.member( "unread_errors", static_cast<int>( state().errors.size() ) );
    }
    if( ready ) {
        const Character &you = rt->u();
        js.member( "player" );
        js.start_object();
        js.member( "name", you.identity().name );
        write_point_obj( js, "pos_bub", you.pos_bub() );
        write_point_obj( js, "pos_abs", you.pos_abs() );
        js.member( "hp_percentage", you.hp_percentage() );
        js.member( "hp_cur", you.get_hp() );
        js.member( "hp_max", you.get_hp_max() );
        js.member( "stamina", you.get_stamina() );
        js.member( "stamina_max", you.get_stamina_max() );
        js.member( "focus", you.get_focus() );
        js.member( "moves", you.get_moves() );
        js.member( "in_vehicle", you.body_state().in_vehicle );
        js.end_object();
    }
}

void resolve_waiter( const std::shared_ptr<key_settle_waiter> &waiter,
                     const bool settled,
                     const bool timed_out )
{
    if( waiter->resolved.exchange( true, std::memory_order_acq_rel ) ) {
        return;
    }
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    write_status_fields( js );
    js.member( "settled", settled );
    js.member( "timed_out", timed_out );
    js.member( "keys_sent", waiter->keys_sent );
    js.end_object();
    try {
        waiter->response_promise.set_value( json_rpc_result( waiter->rpc_id_json, os.str() ) );
    } catch( const std::future_error & ) {
    }
}

static void push_key_code( std::deque<input_event> &out, const int code,
                           std::string text = std::string() )
{
    input_event ev( code, input_event_t::keyboard_char );
    ev.text = std::move( text );
    out.push_back( std::move( ev ) );
}

static bool try_append_named_key_token( const std::string &token, std::deque<input_event> &out )
{
    constexpr int k_escape = 27;
    constexpr int k_down = 0x102;
    constexpr int k_up = 0x103;
    constexpr int k_left = 0x104;
    constexpr int k_right = 0x105;
    constexpr int k_home = 0x106;
    constexpr int k_backspace = 0x107;
    constexpr int k_dc = 0x14A;
    constexpr int k_npage = 0x152;
    constexpr int k_ppage = 0x153;
    constexpr int k_enter = 0x157;
    constexpr int k_btab = 0x161;
    constexpr int k_end = 0x168;

    if( token == "ENTER" || token == "RETURN" ) {
        push_key_code( out, '\n', "\n" );
        return true;
    }
    if( token == "KEYPAD_ENTER" ) {
        push_key_code( out, k_enter );
        return true;
    }
    if( token == "ESC" || token == "ESCAPE" ) {
        push_key_code( out, k_escape );
        return true;
    }
    if( token == "TAB" ) {
        push_key_code( out, '\t', "\t" );
        return true;
    }
    if( token == "BACKTAB" ) {
        push_key_code( out, k_btab );
        return true;
    }
    if( token == "SPACE" ) {
        push_key_code( out, ' ', " " );
        return true;
    }
    if( token == "BACKSPACE" ) {
        push_key_code( out, k_backspace );
        return true;
    }
    if( token == "DELETE" || token == "DEL" ) {
        push_key_code( out, k_dc );
        return true;
    }
    if( token == "UP" ) {
        push_key_code( out, k_up );
        return true;
    }
    if( token == "DOWN" ) {
        push_key_code( out, k_down );
        return true;
    }
    if( token == "LEFT" ) {
        push_key_code( out, k_left );
        return true;
    }
    if( token == "RIGHT" ) {
        push_key_code( out, k_right );
        return true;
    }
    if( token == "PAGEUP" || token == "PPAGE" ) {
        push_key_code( out, k_ppage );
        return true;
    }
    if( token == "PAGEDOWN" || token == "NPAGE" ) {
        push_key_code( out, k_npage );
        return true;
    }
    if( token == "HOME" ) {
        push_key_code( out, k_home );
        return true;
    }
    if( token == "END" ) {
        push_key_code( out, k_end );
        return true;
    }
    return false;
}

static bool append_utf8_key_text( const std::string &utf8, std::deque<input_event> &out,
                                  std::string &error )
{
    const std::u32string cps = utf8_to_utf32( utf8 );
    if( cps.empty() ) {
        error = "Empty key text";
        return false;
    }
    for( const char32_t cp : cps ) {
        if( cp == UNKNOWN_UNICODE ) {
            error = "Invalid UTF-8 key sequence";
            return false;
        }
        const std::string ch = utf32_to_utf8( static_cast<uint32_t>( cp ) );
        if( ch.empty() ) {
            continue;
        }
        const int first_byte = static_cast<unsigned char>( ch[0] );
        input_event ev( first_byte, input_event_t::keyboard_char );
        ev.text = ch;
        out.push_back( std::move( ev ) );
    }
    return true;
}

bool append_key_token( const std::string &token, std::deque<input_event> &out, std::string &error )
{
    constexpr int k_f_beg = 0;
    constexpr int k_f_end = 63;

    if( try_append_named_key_token( token, out ) ) {
        return true;
    }
    if( token.size() >= 2 && token[0] == 'F' ) {
        bool all_digits = true;
        for( size_t i = 1; i < token.size(); ++i ) {
            if( token[i] < '0' || token[i] > '9' ) {
                all_digits = false;
                break;
            }
        }
        if( all_digits ) {
            const int fn = std::stoi( token.substr( 1 ) );
            if( fn >= k_f_beg && fn <= k_f_end ) {
                push_key_code( out, ccb::sim::session::key_f_code( fn ) );
                return true;
            }
        }
    }
    if( token.rfind( "CTRL+", 0 ) == 0 && token.size() == 6 ) {
        char c = token[5];
        if( c >= 'a' && c <= 'z' ) {
            c = static_cast<char>( c - 'a' + 'A' );
        }
        if( c >= '@' && c <= '_' ) {
            push_key_code( out, c - '@' );
            return true;
        }
    }
    if( token.rfind( "text:", 0 ) == 0 ) {
        return append_utf8_key_text( token.substr( 5 ), out, error );
    }
    if( utf8_to_utf32( token ).size() == 1 ) {
        return append_utf8_key_text( token, out, error );
    }
    error = "Unsupported key token: " + token;
    return false;
}

std::string handle_ping()
{
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "pid", current_pid() );
    js.member( "version", getVersionString() );
    js.end_object();
    return os.str();
}

std::string handle_status()
{
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    write_status_fields( js );
    js.end_object();
    return os.str();
}

std::string handle_drain_errors()
{
    std::deque<buffered_debugmsg> drained;
    {
        std::scoped_lock<std::mutex> lock( state().error_mutex );
        drained.swap( state().errors );
    }
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "total_debugmsg_count", static_cast<std::uint64_t>( debugmsg_count() ) );
    js.member( "count", static_cast<int>( drained.size() ) );
    js.member( "errors" );
    js.start_array();
    for( const buffered_debugmsg &e : drained ) {
        js.start_object();
        js.member( "seq", e.seq );
        js.member( "file", e.file );
        js.member( "line", e.line );
        js.member( "func", e.func );
        js.member( "text", e.text );
        js.end_object();
    }
    js.end_array();
    js.end_object();
    return os.str();
}

std::string handle_screen_text()
{
    const std::vector<std::string> lines = ccb::sim::session::capture_curses_screen_text();
    int max_cols = 0;
    for( const std::string &l : lines ) {
        max_cols = std::max( max_cols, static_cast<int>( utf8_width( l ) ) );
    }
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "rows", static_cast<int>( lines.size() ) );
    js.member( "cols", max_cols );
    js.member( "lines", lines );
    js.end_object();
    return os.str();
}

std::string handle_screenshot( const JsonObject &params )
{
    const std::string path = params.get_string( "path", "" );
    if( path.empty() ) {
        throw std::runtime_error( "screenshot requires non-empty 'path'" );
    }
    const bool ok = ccb::sim::session::take_screenshot_to_path( path );
    if( !ok ) {
        throw std::runtime_error( "take_screenshot_to_path failed for: " + path );
    }
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "path", path );
    js.end_object();
    return os.str();
}

static const char *prompt_kind_name( const ccb::sim::prompts::ScriptedPromptKind kind )
{
    switch( kind ) {
        case ccb::sim::prompts::ScriptedPromptKind::confirm_yn:
            return "confirm_yn";
        case ccb::sim::prompts::ScriptedPromptKind::confirm_ynq:
            return "confirm_ynq";
        case ccb::sim::prompts::ScriptedPromptKind::choose_option:
            return "choose_option";
        case ccb::sim::prompts::ScriptedPromptKind::popup_info:
            return "popup_info";
        case ccb::sim::prompts::ScriptedPromptKind::text_input:
            return "text_input";
        case ccb::sim::prompts::ScriptedPromptKind::number_input:
            return "number_input";
    }
    return "unknown";
}

static const char *prompt_policy_name( const ccb::sim::prompts::ScriptedFallbackPolicy policy )
{
    switch( policy ) {
        case ccb::sim::prompts::ScriptedFallbackPolicy::cancel:
            return "cancel";
        case ccb::sim::prompts::ScriptedFallbackPolicy::accept_default:
            return "accept_default";
        case ccb::sim::prompts::ScriptedFallbackPolicy::first_enabled:
            return "first_enabled";
    }
    return "unknown";
}

std::string handle_step_turn( const JsonObject &params )
{
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( nullptr, &rt ) ) {
        throw std::runtime_error( "step_turn requires an active in-world game session" );
    }
    const int turns = std::clamp( params.get_int( "turns", 1 ), 1, 100 );
    const bool process_activities = params.get_bool( "process_activities", true );
    const ccb::session::step_turns_result res =
        ccb::session::shared_live_sim_session().step_turns( rt, turns, process_activities );
    if( !res.status.ok() && res.turns_stepped == 0 ) {
        throw std::runtime_error( res.status.message );
    }

    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "turns_stepped", res.turns_stepped );
    js.member( "turn_before", res.turn_before );
    js.member( "turn_after", res.turn_after );
    js.member( "game_over", res.game_over );
    js.end_object();
    return os.str();
}

ccb::sim::prompts::ScriptedPromptQueueDriver &dev_bridge_prompt_handler()
{
    static ccb::sim::prompts::ScriptedPromptQueueDriver driver(
        ccb::sim::prompts::ScriptedFallbackPolicy::first_enabled );
    return driver;
}

std::string handle_prompt_control( const JsonObject &params )
{
    const std::string action = params.get_string( "action", "" );
    if( action.empty() ) {
        throw std::runtime_error( "prompt_control requires non-empty 'action'" );
    }

    ccb::sim::prompts::ScriptedPromptQueueDriver &handler = dev_bridge_prompt_handler();
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "action", action );

    if( action == "get_audit" ) {
        const std::vector<ccb::sim::prompts::ScriptedPromptAuditEntry> &entries = handler.audit_log();
        js.member( "policy", prompt_policy_name( handler.fallback_policy() ) );
        js.member( "pending_queue_size", static_cast<int>( handler.pending_queue_size() ) );
        js.member( "count", static_cast<int>( entries.size() ) );
        js.member( "entries" );
        js.start_array();
        for( const ccb::sim::prompts::ScriptedPromptAuditEntry &entry : entries ) {
            js.start_object();
            js.member( "seq", entry.seq );
            js.member( "kind", prompt_kind_name( entry.kind ) );
            js.member( "source", entry.source );
            js.member( "title", entry.title );
            js.member( "message", entry.message );
            js.member( "option_count", static_cast<int>( entry.option_count ) );
            js.member( "cancelled", entry.cancelled );
            js.member( "accepted", entry.accepted );
            js.member( "selected_retval", entry.selected_retval );
            js.member( "selected_id", entry.selected_id );
            js.end_object();
        }
        js.end_array();
    } else if( action == "clear_audit" ) {
        handler.clear_audit();
        js.member( "count", 0 );
    } else if( action == "set_policy" ) {
        const std::string policy_str = params.get_string( "policy", "" );
        if( policy_str == "cancel" ) {
            handler.set_fallback_policy( ccb::sim::prompts::ScriptedFallbackPolicy::cancel );
        } else if( policy_str == "accept_default" ) {
            handler.set_fallback_policy( ccb::sim::prompts::ScriptedFallbackPolicy::accept_default );
        } else if( policy_str == "first_enabled" ) {
            handler.set_fallback_policy( ccb::sim::prompts::ScriptedFallbackPolicy::first_enabled );
        } else {
            throw std::runtime_error( "Unknown prompt_control policy: " + policy_str );
        }
        js.member( "policy", policy_str );
    } else if( action == "enqueue_response" ) {
        ccb::sim::prompts::ScriptedPromptDecision dec;
        dec.handled = true;
        dec.cancelled = params.get_bool( "cancelled", false );
        dec.accepted = params.get_bool( "accepted", !dec.cancelled );
        dec.selected_retval = params.get_int( "selected_retval", -1 );
        dec.selected_id = params.get_string( "selected_id", "" );
        dec.text_value = params.get_string( "text_value", "" );
        dec.number_value = params.get_float( "number_value", 0.0 );
        handler.enqueue_decision( std::move( dec ) );
        js.member( "pending_queue_size", static_cast<int>( handler.pending_queue_size() ) );
    } else {
        throw std::runtime_error( "Unknown prompt_control action: " + action );
    }

    js.end_object();
    return os.str();
}

void handle_client_socket( asio::ip::tcp::socket sock )
{
    try {
        asio::streambuf buf( max_rpc_line_bytes );
        while( !state().stop_requested.load( std::memory_order_acquire ) ) {
            asio::error_code ec;
            const std::size_t n = asio::read_until( sock, buf, '\n', ec );
            if( ec || n == 0 ) {
                break;
            }
            std::istream is( &buf );
            std::string line;
            std::getline( is, line );
            if( !line.empty() && line.back() == '\r' ) {
                line.pop_back();
            }
            if( line.empty() ) {
                continue;
            }
            const std::string reply = process_rpc_line( line );
            asio::write( sock, asio::buffer( reply ), ec );
            if( ec ) {
                break;
            }
        }
    } catch( const std::exception & ) {
    }
}

bool write_info_file( const std::string &path, const std::string &host, const std::uint16_t port,
                      const std::string &token, std::string &error )
{
    if( path.empty() ) {
        return true;
    }
    try {
        std::ofstream out( path, std::ios::binary | std::ios::trunc );
        if( !out ) {
            error = "Failed to open dev-bridge info file: " + path;
            return false;
        }
        JsonOut js( out );
        js.start_object();
        js.member( "host", host );
        js.member( "port", static_cast<int>( port ) );
        js.member( "token", token );
        js.member( "pid", current_pid() );
        js.end_object();
        out << '\n';
        out.flush();
        if( !out.good() ) {
            error = "Failed writing dev-bridge info file: " + path;
            return false;
        }
#if !defined(_WIN32)
        ::chmod( path.c_str(), S_IRUSR | S_IWUSR );
#endif
        return true;
    } catch( const std::exception &err ) {
        error = err.what();
        return false;
    }
}

} // namespace ccb::internal::dev_bridge_split
