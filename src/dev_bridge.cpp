#define ASIO_STANDALONE
#include "dev_bridge.h"

#include <asio.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <fstream>
#include <future>
#include <iomanip>
#include <limits>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#if defined(_WIN32)
    #include <process.h>
#else
    #include <sys/stat.h>
    #include <unistd.h>
#endif

#include "avatar.h"
#include "calendar.h"
#include "catacharset.h"
#include "character.h"
#include "character_id.h"
#include "coordinates.h"
#include "core/arch_layer.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "effect.h"
#include "flexbuffer_json.h"
#include "domains/game/sim_world.h"
#include "protocol/command.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "get_version.h"
#include "input_enums.h"
#include "item.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "lua_platform_loader.h"
#include "map.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "overmapbuffer.h"
#include "point.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "protocol/inspect_schema.h"
#include "protocol/play_commands.h"
#include "protocol/world_view.h"
#include "protocol/zeus_commands.h"
#include "session/live_sim_session.h"
#include "sim/prompts/prompt_types.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "type_id.h"
#include "units.h"
#include "worldfactory.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_pockets_ops.h"

namespace
{

constexpr std::size_t max_rpc_line_bytes = 262144;
constexpr std::size_t max_error_buffer = 512;

struct buffered_debugmsg {
    std::uint64_t seq = 0;
    std::string file;
    std::string line;
    std::string func;
    std::string text;
};

struct queued_command {
    std::string method;
    std::string params_json;
    std::string rpc_id_json;
    std::promise<std::string> response_promise;
};

struct key_settle_waiter {
    std::atomic<bool> resolved{ false };
    std::string rpc_id_json;
    int keys_sent = 0;
    std::chrono::steady_clock::time_point deadline;
    std::promise<std::string> response_promise;
};

struct bridge_state {
    std::atomic<bool> active{ false };
    std::atomic<bool> suppress_popups{ true };
    std::atomic<bool> in_world{ false };
    std::atomic<ccb::sim::WorldRuntime *> world_{ nullptr };
    std::atomic<bool> stop_requested{ false };

    std::string bind_host;
    std::uint16_t bound_port = 0;
    std::string info_path;
    std::string auth_token;

    std::unique_ptr<asio::io_context> io_ctx;
    std::unique_ptr<asio::ip::tcp::acceptor> acceptor;
    std::thread io_thread;

    std::mutex queue_mutex;
    std::condition_variable queue_cv;
    std::deque<std::shared_ptr<queued_command>> command_queue;
    std::deque<input_event> injected_keys;
    std::vector<std::shared_ptr<key_settle_waiter>> settle_waiters;

    std::mutex error_mutex;
    std::uint64_t next_error_seq = 1;
    std::deque<buffered_debugmsg> errors;

    std::atomic<bool> pumping_main_thread{ false };
};

bridge_state &state()
{
    static bridge_state s;
    return s;
}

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

long long current_pid()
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

bool is_world_ready( WORLD **world_out = nullptr, ccb::sim::WorldRuntime **rt_out = nullptr )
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
        const avatar &you = rt->u();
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

bool append_key_token( const std::string &token, std::deque<input_event> &out, std::string &error )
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
    constexpr int k_f_beg = 0;
    constexpr int k_f_end = 63;

    auto push_code = [&out]( const int code, std::string text = std::string() ) {
        input_event ev( code, input_event_t::keyboard_char );
        ev.text = std::move( text );
        out.push_back( std::move( ev ) );
    };

    if( token == "ENTER" || token == "RETURN" ) {
        push_code( '\n', "\n" );
        return true;
    }
    if( token == "KEYPAD_ENTER" ) {
        push_code( k_enter );
        return true;
    }
    if( token == "ESC" || token == "ESCAPE" ) {
        push_code( k_escape );
        return true;
    }
    if( token == "TAB" ) {
        push_code( '\t', "\t" );
        return true;
    }
    if( token == "BACKTAB" ) {
        push_code( k_btab );
        return true;
    }
    if( token == "SPACE" ) {
        push_code( ' ', " " );
        return true;
    }
    if( token == "BACKSPACE" ) {
        push_code( k_backspace );
        return true;
    }
    if( token == "DELETE" || token == "DEL" ) {
        push_code( k_dc );
        return true;
    }
    if( token == "UP" ) {
        push_code( k_up );
        return true;
    }
    if( token == "DOWN" ) {
        push_code( k_down );
        return true;
    }
    if( token == "LEFT" ) {
        push_code( k_left );
        return true;
    }
    if( token == "RIGHT" ) {
        push_code( k_right );
        return true;
    }
    if( token == "PAGEUP" || token == "PPAGE" ) {
        push_code( k_ppage );
        return true;
    }
    if( token == "PAGEDOWN" || token == "NPAGE" ) {
        push_code( k_npage );
        return true;
    }
    if( token == "HOME" ) {
        push_code( k_home );
        return true;
    }
    if( token == "END" ) {
        push_code( k_end );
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
                push_code( ccb::sim::session::key_f_code( fn ) );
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
            push_code( c - '@' );
            return true;
        }
    }
    auto push_utf8_text = [&out, &error]( const std::string & utf8 ) -> bool {
        const std::u32string cps = utf8_to_utf32( utf8 );
        if( cps.empty() )
        {
            error = "Empty key text";
            return false;
        }
        for( const char32_t cp : cps )
        {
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
    };
    if( token.rfind( "text:", 0 ) == 0 ) {
        return push_utf8_text( token.substr( 5 ) );
    }
    if( utf8_to_utf32( token ).size() == 1 ) {
        return push_utf8_text( token );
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

void write_snapshot_player( JsonOut &js, const avatar &you )
{
    js.member( "player" );
    js.start_object();
    js.member( "name", you.identity().name );
    write_point_obj( js, "pos_bub", you.pos_bub() );
    write_point_obj( js, "pos_abs", you.pos_abs() );
    js.member( "str", you.get_str() );
    js.member( "dex", you.get_dex() );
    js.member( "int", you.get_int() );
    js.member( "per", you.get_per() );
    js.member( "hp_percentage", you.hp_percentage() );
    js.member( "hp_cur", you.get_hp() );
    js.member( "hp_max", you.get_hp_max() );
    js.member( "stamina", you.get_stamina() );
    js.member( "stamina_max", you.get_stamina_max() );
    js.member( "focus", you.get_focus() );
    js.member( "moves", you.get_moves() );
    js.member( "pain", you.get_pain() );
    js.member( "hunger", you.get_hunger() );
    js.member( "thirst", you.get_thirst() );
    js.member( "sleepiness", you.get_sleepiness() );
    js.member( "in_vehicle", you.body_state().in_vehicle );
    js.member( "wielded", you.get_wielded_item() ? you.get_wielded_item()->typeId().str() : "" );

    js.member( "traits" );
    js.start_array();
    for( const trait_id &t : you.get_mutations() ) {
        js.write( t.str() );
    }
    js.end_array();

    js.member( "effects" );
    js.start_array();
    for( const effect &eff : you.get_effects() ) {
        js.start_object();
        js.member( "id", eff.get_id().str() );
        js.member( "name", eff.disp_name() );
        js.member( "intensity", eff.get_intensity() );
        js.member( "duration_turns", to_turns<int>( eff.get_duration() ) );
        js.end_object();
    }
    js.end_array();

    js.member( "inventory" );
    js.start_array();
    int inv_count = 0;
    for( const item_location &loc : const_cast<avatar &>( you ).all_items_loc() ) {
        if( !loc ) {
            continue;
        }
        if( inv_count++ >= 64 ) {
            break;
        }
        js.start_object();
        js.member( "id", loc->typeId().str() );
        js.member( "name", loc->tname() );
        js.member( "charges", loc->count_by_charges() ? loc->charges : 1 );
        js.end_object();
    }
    js.end_array();
    js.end_object();
}

void write_snapshot_creatures( JsonOut &js, const avatar &you, map &here, int radius,
                               bool want_monsters, bool want_npcs )
{
    if( want_monsters ) {
        js.member( "monsters" );
        js.start_array();
        int mon_count = 0;
        const tripoint_bub_ms center = you.pos_bub();
        if( you.world() != nullptr && you.world()->creatures() != nullptr ) {
            for( const shared_ptr_fast<monster> &mon : you.world()->creatures()->get_monsters_list() ) {
                if( !mon || mon->is_dead() ) {
                    continue;
                }
                const tripoint_bub_ms mp = mon->pos_bub( here );
                if( rl_dist( center, mp ) > radius ) {
                    continue;
                }
                if( mon_count++ >= 64 ) {
                    break;
                }
                js.start_object();
                js.member( "id", mon->type->id.str() );
                js.member( "name", mon->disp_name() );
                write_point_obj( js, "pos_bub", mp );
                js.member( "dist", rl_dist( center, mp ) );
                js.member( "hp", mon->get_hp() );
                js.member( "hp_max", mon->get_hp_max() );
                js.end_object();
            }
        }
        js.end_array();
    }

    if( want_npcs ) {
        js.member( "npcs" );
        js.start_array();
        int npc_count = 0;
        const tripoint_bub_ms center = you.pos_bub();
        if( you.world() != nullptr && you.world()->overmaps() != nullptr ) {
            overmapbuffer &omb = *you.world()->overmaps();
            for( const shared_ptr_fast<npc> &guy : omb.get_npcs_near_player( radius ) ) {
                if( !guy || guy->is_dead() ) {
                    continue;
                }
                if( npc_count++ >= 32 ) {
                    break;
                }
                const tripoint_bub_ms np = guy->pos_bub( here );
                js.start_object();
                js.member( "name", guy->identity().name );
                write_point_obj( js, "pos_bub", np );
                js.member( "dist", rl_dist( center, np ) );
                js.member( "hp_percentage", guy->hp_percentage() );
                js.end_object();
            }
        }
        js.end_array();
    }
}

std::string handle_snapshot( const JsonObject &params )
{
    WORLD *cur = nullptr;
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( &cur, &rt ) || rt->primary_avatar() == nullptr ||
        rt->active_map_context() == nullptr ) {
        throw std::runtime_error( "snapshot requires an active in-world game session" );
    }
    const int radius = std::clamp( params.get_int( "radius", 8 ), 1, 30 );
    const int msg_limit = std::clamp( params.get_int( "message_limit", 25 ), 0, 100 );

    bool want_player = true;
    bool want_monsters = true;
    bool want_npcs = true;
    bool want_messages = true;
    bool want_mods = true;
    if( params.has_array( "fields" ) ) {
        want_player = false;
        want_monsters = false;
        want_npcs = false;
        want_messages = false;
        want_mods = false;
        for( const std::string &f : params.get_string_array( "fields" ) ) {
            if( f == "player" ) {
                want_player = true;
            } else if( f == "monsters" ) {
                want_monsters = true;
            } else if( f == "npcs" ) {
                want_npcs = true;
            } else if( f == "messages" ) {
                want_messages = true;
            } else if( f == "mods" ) {
                want_mods = true;
            }
        }
    }

    const avatar &you = rt->u();
    map &here = rt->current_map();

    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "turn", to_turn<int>( calendar::now( you.world() ) ) );
    js.member( "world_name", cur != nullptr ? cur->world_name : "" );
    js.member( "ui_stack_depth", ccb::sim::prompts::gameplay_ui_stack_depth() );

    if( want_mods ) {
        js.member( "mods", cata::lua_platform::loaded_mod_ids() );
    }

    if( want_player ) {
        write_snapshot_player( js, you );
    }

    write_snapshot_creatures( js, you, here, radius, want_monsters, want_npcs );

    if( want_messages ) {
        js.member( "messages" );
        js.start_array();
        for( const std::pair<std::string, std::string> &m :
             ccb::sim::messages::recent( you.world(), static_cast<size_t>( msg_limit ) ) ) {
            js.start_object();
            js.member( "time", m.first );
            js.member( "text", m.second );
            js.end_object();
        }
        js.end_array();
    }

    js.end_object();
    return os.str();
}

std::string handle_eval_lua( const JsonObject &params )
{
    const std::string code = params.get_string( "code", "" );
    if( code.empty() ) {
        throw std::runtime_error( "eval_lua requires non-empty 'code'" );
    }
    const std::string mod_id = params.get_string( "mod_id", "ccb" );
    std::string output;
    std::string error;
    const bool ok = cata::lua_platform::execute_console( mod_id, code, output, error );
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", ok );
    js.member( "mod_id", mod_id );
    js.member( "output", output );
    js.member( "error", error );
    js.end_object();
    return os.str();
}

std::string handle_reload_lua()
{
    std::string error;
    const bool ok = cata::lua_platform::reload_active_mods( error );
    const bool requires_full_reload = !ok && error.rfind( "requires_full_data_reload:", 0 ) == 0;
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", ok );
    js.member( "reloaded_mods", cata::lua_platform::loaded_mod_ids() );
    js.member( "requires_full_data_reload", requires_full_reload );
    js.member( "error", error );
    js.end_object();
    return os.str();
}

void handle_debug_give_item( const JsonObject &params, avatar &you, map &here, JsonOut &js )
{
    const std::string item_id_str = params.get_string( "item_id", "" );
    const itype_id iid( item_id_str );
    if( item_id_str.empty() || !iid.is_valid() ) {
        throw std::runtime_error( "Invalid item_id: " + item_id_str );
    }
    const int count = std::clamp( params.get_int( "count", 1 ), 1, 100 );
    const int charges = params.get_int( "charges", -1 );
    const bool in_container = params.get_bool( "in_container", true );
    const bool wear = params.get_bool( "wear", false );
    for( int i = 0; i < count; ++i ) {
        item it( iid, calendar::now( you.world() ), -1, you.world() );
        if( charges >= 0 ) {
            it.charges = charges;
        }
        if( it.made_of( phase_id::LIQUID ) ) {
            if( in_container ) {
                it = ccb::domains::items::in_its_container( it, 0, you.world() );
            } else {
                here.add_item_or_charges( you.pos_bub(), std::move( it ) );
                continue;
            }
        }
        if( wear && it.is_armor() ) {
            if( !you.wear_item( it, false, true ).has_value() ) {
                throw std::runtime_error( "Failed to wear item: " + item_id_str );
            }
            continue;
        }
        you.i_add( std::move( it ), true, nullptr, nullptr, /*allow_drop=*/true,
                   /*allow_wield=*/false );
    }
    js.member( "item_id", item_id_str );
    js.member( "count", count );
}

void handle_debug_spawn_npc( const JsonObject &params, ccb::sim::WorldRuntime &rt,
                             avatar &you, map &here, JsonOut &js )
{
    const std::string npc_id_str = params.get_string( "npc_id", "bandit" );
    const npc_template_id tid( npc_id_str );
    if( npc_id_str.empty() || !tid.is_valid() ) {
        throw std::runtime_error( "Invalid npc_id: " + npc_id_str );
    }
    const int dx = params.get_int( "dx", 2 );
    const int dy = params.get_int( "dy", 0 );
    const int dz = params.get_int( "dz", 0 );
    const int radius = std::clamp( params.get_int( "radius", 4 ), 0, 10 );
    const tripoint_bub_ms target = you.pos_bub() + tripoint( dx, dy, dz );
    tripoint_bub_ms spawn_point;
    bool found = ccb::domains::game::find_nearby_spawn_point( rt, target, 0, radius, spawn_point,
        false, false, false );
    if( !found ) {
        found = ccb::domains::game::find_nearby_spawn_point( rt, you.pos_bub(), 1, std::max( radius, 6 ),
            spawn_point, false, false, false );
    }
    if( !found ) {
        throw std::runtime_error( "Failed to find valid NPC spawn position" );
    }
    std::unordered_set<int> existing_ids;
    for( const npc &existing : rt.creatures()->all_npcs() ) {
        if( existing.getID().is_valid() ) {
            existing_ids.insert( existing.getID().get_value() );
        }
    }
    overmapbuffer &omb = *rt.overmaps();
    for( const shared_ptr_fast<npc> &existing : omb.get_npcs_near_player( 6 ) ) {
        if( existing && existing->getID().is_valid() ) {
            existing_ids.insert( existing->getID().get_value() );
        }
    }
    std::string unique_id;
    std::vector<trait_id> traits;
    if( !ccb::domains::game::spawn_npc( rt, spawn_point, tid, unique_id, traits, std::nullopt ) ) {
        throw std::runtime_error( "Failed to spawn NPC: " + npc_id_str );
    }
    npc *placed = rt.creatures()->creature_at<npc>( spawn_point, true );
    if( placed == nullptr ) {
        for( npc &cand : rt.creatures()->all_npcs() ) {
            if( cand.getID().is_valid() && !cand.is_dead() &&
                existing_ids.count( cand.getID().get_value() ) == 0 ) {
                placed = &cand;
                break;
            }
        }
    }
    if( placed == nullptr ) {
        for( const shared_ptr_fast<npc> &cand : omb.get_npcs_near_player( 6 ) ) {
            if( cand && cand->getID().is_valid() && !cand->is_dead() &&
                existing_ids.count( cand->getID().get_value() ) == 0 ) {
                placed = cand.get();
                break;
            }
        }
    }
    if( placed == nullptr || !placed->getID().is_valid() ) {
        throw std::runtime_error( "Spawned NPC unavailable in creature tracker" );
    }
    js.member( "npc_id", npc_id_str );
    js.member( "actor_id", static_cast<std::int64_t>( placed->getID().get_value() ) );
    js.member( "name", placed->identity().name );
    write_point_obj( js, "pos_bub", placed->pos_bub( here ) );
    write_point_obj( js, "pos_abs", placed->pos_abs() );
}

std::string handle_debug_action( const JsonObject &params )
{
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( nullptr, &rt ) || rt->primary_avatar() == nullptr ||
        rt->active_map_context() == nullptr ) {
        throw std::runtime_error( "debug_action requires an active in-world game session" );
    }
    const std::string action = params.get_string( "action", "" );
    if( action.empty() ) {
        throw std::runtime_error( "debug_action requires non-empty 'action'" );
    }
    avatar &you = rt->u();
    map &here = rt->current_map();

    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "action", action );

    if( action == "give_item" ) {
        handle_debug_give_item( params, you, here, js );
    } else if( action == "spawn_monster" ) {
        const std::string mon_id_str = params.get_string( "monster_id", "" );
        const mtype_id mid( mon_id_str );
        if( mon_id_str.empty() || !mid.is_valid() ) {
            throw std::runtime_error( "Invalid monster_id: " + mon_id_str );
        }
        const int dx = params.get_int( "dx", 2 );
        const int dy = params.get_int( "dy", 0 );
        const int dz = params.get_int( "dz", 0 );
        const int radius = std::clamp( params.get_int( "radius", 3 ), 0, 10 );
        const tripoint_bub_ms target = you.pos_bub() + tripoint( dx, dy, dz );
        monster *placed = ccb::domains::game::place_critter_at( *rt, mid, target );
        if( placed == nullptr && radius > 0 ) {
            placed = ccb::domains::game::place_critter_around( *rt, mid, target, radius );
        }
        if( placed == nullptr ) {
            throw std::runtime_error( "Failed to place monster at target coordinates" );
        }
        js.member( "monster_id", mon_id_str );
        write_point_obj( js, "pos_bub", placed->pos_bub( here ) );
    } else if( action == "spawn_npc" ) {
        handle_debug_spawn_npc( params, *rt, you, here, js );
    } else if( action == "clear_monsters" ) {
        const int radius = std::clamp( params.get_int( "radius", 20 ), 1, 120 );
        const tripoint_bub_ms center = you.pos_bub();
        std::vector<shared_ptr_fast<monster>> to_remove;
        for( const shared_ptr_fast<monster> &mon : rt->creatures()->get_monsters_list() ) {
            if( mon && !mon->is_dead() && rl_dist( center, mon->pos_bub( here ) ) <= radius ) {
                to_remove.push_back( mon );
            }
        }
        for( const shared_ptr_fast<monster> &mon : to_remove ) {
            rt->creatures()->remove( *mon );
        }
        js.member( "removed", static_cast<int>( to_remove.size() ) );
    } else if( action == "teleport_rel" ) {
        const int dx = params.get_int( "dx", 0 );
        const int dy = params.get_int( "dy", 0 );
        const int dz = params.get_int( "dz", 0 );
        const tripoint_bub_ms dest = you.pos_bub() + tripoint( dx, dy, dz );
        you.setpos( here, dest );
        write_point_obj( js, "pos_bub", you.pos_bub() );
    } else if( action == "set_trait" ) {
        const std::string trait_str = params.get_string( "trait_id", "" );
        const trait_id tid( trait_str );
        if( trait_str.empty() || !tid.is_valid() ) {
            throw std::runtime_error( "Invalid trait_id: " + trait_str );
        }
        const bool enabled = params.get_bool( "enabled", true );
        if( enabled ) {
            you.set_mutation( tid );
        } else {
            you.unset_mutation( tid );
        }
        js.member( "trait_id", trait_str );
        js.member( "enabled", enabled );
    } else if( action == "heal_all" ) {
        you.healall( 1000 );
        you.set_stamina( you.get_stamina_max() );
        you.set_pain( 0 );
    } else if( action == "quicksave" ) {
        ccb::domains::game::quicksave( *rt );
    } else if( action == "quit_game" ) {
        rt->sim_world()->uquit = QUIT_NOSAVED;
    } else {
        throw std::runtime_error( "Unknown debug_action: " + action );
    }

    js.end_object();
    return os.str();
}

void write_world_coord( JsonOut &js, const std::string &name,
                        const ccb::protocol::world_coord &p )
{
    js.member( name );
    js.start_object();
    js.member( "x", p.x );
    js.member( "y", p.y );
    js.member( "z", p.z );
    js.end_object();
}

void write_control_modes( JsonOut &js,
                          const ccb::sim::player_control_modes &ctrl,
                          const ccb::session::live_world_adapter &world )
{
    js.member( "ok", true );
    js.member( "mode",
               ctrl.mode() == ccb::protocol::controller_mode::zeus_observer
               ? "zeus_observer"
               : "attached_actor" );
    js.member( "attached_actor", ctrl.attached_actor().value );
    js.member( "primary_actor", ctrl.primary_actor().value );
    write_world_coord( js, "observer_pos", ctrl.observer_position() );
    write_world_coord( js, "view_center", ctrl.effective_view_center( world ) );
    js.member( "view_radius", ctrl.effective_view_radius() );
    js.member( "pending_prompts" );
    js.start_array();
    for( const ccb::protocol::prompt_request &pr : ctrl.prompts().pending() ) {
        js.start_object();
        js.member( "prompt_id", pr.prompt_id );
        js.member( "title", pr.title );
        js.member( "message", pr.message );
        js.end_object();
    }
    js.end_array();
}

ccb::protocol::world_coord resolve_target_coord( const JsonObject &params,
        const ccb::protocol::world_coord &base )
{
    if( params.has_member( "x" ) || params.has_member( "y" ) || params.has_member( "z" ) ) {
        return ccb::protocol::world_coord{
            params.get_int( "x", base.x ),
            params.get_int( "y", base.y ),
            params.get_int( "z", base.z )
        };
    }
    return ccb::protocol::world_coord{
        base.x + params.get_int( "dx", 0 ),
        base.y + params.get_int( "dy", 0 ),
        base.z + params.get_int( "dz", 0 )
    };
}

std::string handle_controller( const JsonObject &params )
{
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( nullptr, &rt ) ) {
        throw std::runtime_error( "controller requires an active in-world game session" );
    }
    const std::string action = params.get_string( "action", "status" );
    if( action.empty() ) {
        throw std::runtime_error( "controller requires non-empty 'action'" );
    }

    ccb::session::live_sim_session &session = ccb::session::shared_live_sim_session();
    session.sync( rt );
    const ccb::session::live_world_adapter &world = session.world();
    const ccb::sim::player_control_modes &ctrl = session.controller();

    std::ostringstream os;
    JsonOut js( os );
    js.start_object();

    if( action == "status" ) {
        js.member( "action", action );
        write_control_modes( js, ctrl, world );
    } else if( action == "list_actors" ) {
        const int radius = std::clamp( params.get_int( "radius", 24 ), 1, 120 );
        const ccb::protocol::world_coord origin = ctrl.effective_view_center( world );
        const std::vector<ccb::sim::actor_summary> actors = world.list_actors_near( origin, radius );
        js.member( "ok", true );
        js.member( "action", action );
        write_world_coord( js, "origin", origin );
        js.member( "radius", radius );
        js.member( "actors" );
        js.start_array();
        for( const ccb::sim::actor_summary &actor : actors ) {
            js.start_object();
            js.member( "handle", actor.handle.value );
            js.member( "name", actor.name );
            write_world_coord( js, "pos", actor.pos );
            js.member( "is_player_avatar", actor.is_player_avatar );
            js.member( "alive", actor.alive );
            js.end_object();
        }
        js.end_array();
    } else if( action == "release_zeus" ) {
        const ccb::protocol::world_coord origin =
            resolve_target_coord( params, ctrl.effective_view_center( world ) );
        const int view_radius = params.get_int( "view_radius", ctrl.effective_view_radius() );
        ccb::protocol::control_command_envelope env;
        env.sequence = ctrl.last_sequence() + 1;
        env.authority = ccb::protocol::command_authority::dev_mcp;
        env.payload = ccb::protocol::release_actor_cmd{ origin, view_radius };
        const ccb::core::status res = session.submit_control( rt, env );
        if( !res.ok() ) {
            throw std::runtime_error( res.message );
        }
        js.member( "action", action );
        write_control_modes( js, ctrl, world );
    } else if( action == "move_observer" ) {
        const ccb::protocol::world_coord dest =
            resolve_target_coord( params, ctrl.observer_position() );
        const int view_radius = params.get_int( "view_radius", ctrl.effective_view_radius() );
        ccb::protocol::control_command_envelope env;
        env.sequence = ctrl.last_sequence() + 1;
        env.authority = ccb::protocol::command_authority::dev_mcp;
        env.payload = ccb::protocol::move_observer_cmd{ dest, view_radius };
        const ccb::core::status res = session.submit_control( rt, env );
        if( !res.ok() ) {
            throw std::runtime_error( res.message );
        }
        js.member( "action", action );
        write_control_modes( js, ctrl, world );
    } else if( action == "possess_actor" ) {
        if( !params.has_member( "actor_id" ) || !params.has_int( "actor_id" ) ) {
            throw std::runtime_error( "possess_actor requires integer 'actor_id'" );
        }
        const std::int64_t actor_id = params.get_int64( "actor_id" );
        ccb::protocol::control_command_envelope env;
        env.sequence = ctrl.last_sequence() + 1;
        env.authority = ccb::protocol::command_authority::dev_mcp;
        env.payload = ccb::protocol::possess_actor_cmd{ ccb::protocol::actor_handle{ actor_id } };
        const ccb::core::status res = session.submit_control( rt, env );
        if( !res.ok() ) {
            throw std::runtime_error( res.message );
        }
        js.member( "action", action );
        write_control_modes( js, ctrl, world );
    } else if( action == "restore_primary" ) {
        const ccb::core::status res = session.restore_primary(
                                          rt,
                                          ctrl.last_sequence() + 1,
                                          ccb::protocol::command_authority::dev_mcp );
        if( !res.ok() ) {
            throw std::runtime_error( res.message );
        }
        js.member( "action", action );
        write_control_modes( js, ctrl, world );
    } else {
        throw std::runtime_error( "Unknown controller action: " + action );
    }

    js.end_object();
    return os.str();
}

const char *status_code_name( const ccb::core::status_code code )
{
    switch( code ) {
        case ccb::core::status_code::ok:
            return "ok";
        case ccb::core::status_code::invalid_argument:
            return "invalid_argument";
        case ccb::core::status_code::precondition_failed:
            return "precondition_failed";
        case ccb::core::status_code::unauthorized:
            return "unauthorized";
        case ccb::core::status_code::not_found:
            return "not_found";
        case ccb::core::status_code::unsupported:
            return "unsupported";
    }
    return "unknown";
}

const char *world_event_kind_name( const ccb::protocol::world_event_kind kind )
{
    switch( kind ) {
        case ccb::protocol::world_event_kind::entity_moved:
            return "entity_moved";
        case ccb::protocol::world_event_kind::melee_strike:
            return "melee_strike";
        case ccb::protocol::world_event_kind::projectile_fired:
            return "projectile_fired";
        case ccb::protocol::world_event_kind::entity_damaged:
            return "entity_damaged";
        case ccb::protocol::world_event_kind::entity_died:
            return "entity_died";
        case ccb::protocol::world_event_kind::tile_changed:
            return "tile_changed";
        case ccb::protocol::world_event_kind::sound_emitted:
            return "sound_emitted";
        case ccb::protocol::world_event_kind::vfx_triggered:
            return "vfx_triggered";
        case ccb::protocol::world_event_kind::prompt_opened:
            return "prompt_opened";
        case ccb::protocol::world_event_kind::controller_changed:
            return "controller_changed";
    }
    return "unknown";
}

ccb::protocol::world_coord resolve_play_coord( const JsonObject &params, const char *sub_key,
        const ccb::protocol::world_coord &base )
{
    if( params.has_object( sub_key ) ) {
        const JsonObject sub = params.get_object( sub_key );
        sub.allow_omitted_members();
        return resolve_target_coord( sub, base );
    }
    return resolve_target_coord( params, base );
}

void write_world_event( JsonOut &js, const ccb::protocol::world_event &ev )
{
    js.start_object();
    js.member( "seq", ev.seq );
    js.member( "kind", world_event_kind_name( ev.kind ) );
    write_world_coord( js, "from_pos", ev.from_pos );
    write_world_coord( js, "to_pos", ev.to_pos );
    js.member( "magnitude", ev.magnitude );
    js.member( "tag", ev.tag );
    js.member( "text", ev.text );
    js.end_object();
}

ccb::sim::prompts::ScriptedPromptQueueDriver &dev_bridge_prompt_handler();

std::optional<ccb::protocol::ChoiceAnswer> resolve_dev_bridge_choice(
    const ccb::protocol::ChoiceSpec &spec )
{
    ccb::sim::prompts::ScriptedPromptCall call;
    call.source = spec.choice_id;
    call.title = spec.choice_id;
    call.message = spec.prompt_fallback;
    call.allow_cancel = spec.allow_cancel;
    switch( spec.kind ) {
        case ccb::protocol::ChoiceKind::confirm:
            call.kind = ccb::sim::prompts::ScriptedPromptKind::confirm_yn;
            break;
        case ccb::protocol::ChoiceKind::select_one:
        case ccb::protocol::ChoiceKind::select_many:
        case ccb::protocol::ChoiceKind::target_coord:
            call.kind = ccb::sim::prompts::ScriptedPromptKind::choose_option;
            for( std::size_t i = 0; i < spec.options.size(); ++i ) {
                call.options.push_back( {
                    static_cast<int>( i ),
                    spec.options[i].id,
                    spec.options[i].label,
                    spec.options[i].enabled
                } );
            }
            break;
        case ccb::protocol::ChoiceKind::integer_input:
            call.kind = ccb::sim::prompts::ScriptedPromptKind::number_input;
            break;
        case ccb::protocol::ChoiceKind::text_input:
            call.kind = ccb::sim::prompts::ScriptedPromptKind::text_input;
            break;
    }
    const ccb::sim::prompts::ScriptedPromptDecision dec =
        dev_bridge_prompt_handler().handle_prompt( call );
    ccb::protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    ans.cancelled = dec.cancelled;
    ans.confirmed = dec.accepted && !dec.cancelled;
    if( !dec.cancelled ) {
        if( dec.selected_retval >= 0 &&
            static_cast<std::size_t>( dec.selected_retval ) < spec.options.size() ) {
            ans.selected_index = dec.selected_retval;
            ans.selected_id = !dec.selected_id.empty()
                              ? dec.selected_id
                              : spec.options[dec.selected_retval].id;
            ans.selected_indices.push_back( dec.selected_retval );
        } else if( !dec.selected_id.empty() ) {
            ans.selected_id = dec.selected_id;
            for( std::size_t i = 0; i < spec.options.size(); ++i ) {
                if( spec.options[i].id == dec.selected_id ) {
                    ans.selected_index = static_cast<int>( i );
                    ans.selected_indices.push_back( static_cast<int>( i ) );
                    break;
                }
            }
        }
        if( spec.kind == ccb::protocol::ChoiceKind::integer_input ) {
            ans.int_value = static_cast<int>( dec.number_value );
        } else if( spec.kind == ccb::protocol::ChoiceKind::text_input ) {
            ans.text_value = dec.text_value;
        } else if( spec.kind == ccb::protocol::ChoiceKind::target_coord &&
                   spec.suggested_target ) {
            ans.target_coord = *spec.suggested_target;
        }
    }
    return ans;
}

void populate_play_command_payload( const std::string &action, const JsonObject &params,
                                    const ccb::protocol::world_coord &base_pos,
                                    ccb::sim::WorldRuntime *const rt,
                                    ccb::session::live_sim_session &session,
                                    ccb::protocol::play_command_envelope &env,
                                    ccb::session::dispatch_result &res,
                                    bool &handled_directly )
{
    if( action == "move_rel" ) {
        env.payload = ccb::protocol::move_rel_cmd{
            params.get_int( "dx", 0 ),
            params.get_int( "dy", 0 ),
            params.get_int( "dz", 0 )
        };
    } else if( action == "interact_tile" ) {
        env.payload = ccb::protocol::interact_tile_cmd{
            resolve_play_coord( params, "target", base_pos )
        };
    } else if( action == "pickup_items" ) {
        env.payload = ccb::protocol::pickup_items_cmd{
            resolve_play_coord( params, "source", base_pos ),
            params.get_string( "item_id", "" ),
            params.get_int( "count", 1 )
        };
    } else if( action == "drop_item" ) {
        env.payload = ccb::protocol::drop_item_cmd{
            params.get_string( "item_id", "" ),
            params.get_int( "count", 1 )
        };
    } else if( action == "wear_item" ) {
        env.payload = ccb::protocol::wear_item_cmd{
            params.get_string( "item_id", "" ),
            params.get_bool( "wear", true )
        };
    } else if( action == "wield_item" ) {
        env.payload = ccb::protocol::wield_item_cmd{
            params.get_string( "item_id", "" )
        };
    } else if( action == "use_item" ) {
        ccb::protocol::world_target target = std::monostate{};
        if( params.has_object( "target" ) || params.has_member( "x" ) || params.has_member( "y" ) ||
            params.has_member( "z" ) || params.has_member( "dx" ) || params.has_member( "dy" ) ||
            params.has_member( "dz" ) ) {
            target = resolve_play_coord( params, "target", base_pos );
        }
        env.payload = ccb::protocol::use_item_cmd{
            params.get_string( "item_id", "" ),
            target
        };
    } else if( action == "melee_attack" ) {
        env.payload = ccb::protocol::melee_attack_cmd{
            resolve_play_coord( params, "target", base_pos ),
            params.get_string( "technique_id", "" )
        };
    } else if( action == "fire_weapon" ) {
        env.payload = ccb::protocol::fire_weapon_cmd{
            resolve_play_coord( params, "target", base_pos ),
            params.get_int( "burst", 1 )
        };
    } else if( action == "throw_item" ) {
        env.payload = ccb::protocol::throw_item_cmd{
            params.get_string( "item_id", "" ),
            resolve_play_coord( params, "target", base_pos )
        };
    } else if( action == "craft_recipe" ) {
        env.payload = ccb::protocol::craft_recipe_cmd{
            params.get_string( "recipe_id", "" ),
            params.get_int( "batch", 1 )
        };
    } else if( action == "dialogue_reply" ) {
        std::uint64_t session_id = 0;
        if( params.has_member( "session_id" ) ) {
            if( !params.has_int( "session_id" ) ) {
                throw std::runtime_error( "play_command 'session_id' must be an integer" );
            }
            const std::int64_t raw_sid = params.get_int64( "session_id" );
            if( raw_sid < 0 ) {
                throw std::runtime_error( "play_command 'session_id' must be non-negative" );
            }
            session_id = static_cast<std::uint64_t>( raw_sid );
        }
        const int response_index = params.get_int( "response_index", 0 );
        std::int64_t npc_id = 0;
        if( params.has_member( "npc_id" ) ) {
            if( !params.has_int( "npc_id" ) ) {
                throw std::runtime_error( "play_command 'npc_id' must be an integer" );
            }
            npc_id = params.get_int64( "npc_id" );
        }
        if( session_id == 0 ) {
            res = session.start_dialogue( rt, env.actor, npc_id );
            if( !res.status.ok() ) {
                throw std::runtime_error( res.status.message.empty()
                                          ? "Failed to start dialogue"
                                          : res.status.message );
            }
            handled_directly = true;
        } else {
            env.payload = ccb::protocol::dialogue_select_cmd{ session_id, response_index };
        }
    } else {
        throw std::runtime_error( "Unknown play_command action: " + action );
    }
}

std::string serialize_play_command_result( const std::string &action,
        const ccb::protocol::play_command_envelope &env,
        const ccb::session::dispatch_result &res )
{
    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", res.status.ok() );
    js.member( "action", action );
    js.member( "actor_id", env.actor.value );
    js.member( "status_code", status_code_name( res.status.code ) );
    js.member( "message", res.status.message );
    js.member( "prompt_id", res.prompt_id );
    js.member( "events" );
    js.start_array();
    for( const ccb::protocol::world_event &ev : res.events ) {
        write_world_event( js, ev );
    }
    js.end_array();
    if( res.dialogue_view ) {
        js.member( "dialogue" );
        js.start_object();
        js.member( "session_id", res.dialogue_view->session_id );
        js.member( "speaker_name", res.dialogue_view->speaker_name );
        js.member( "body_text", res.dialogue_view->body_text );
        js.member( "responses" );
        js.start_array();
        for( const ccb::protocol::dialogue_response_view &rv : res.dialogue_view->responses ) {
            js.start_object();
            js.member( "index", rv.index );
            js.member( "text", rv.text );
            js.member( "enabled", rv.enabled );
            js.end_object();
        }
        js.end_array();
        js.end_object();
    }
    if( res.crafting_view ) {
        js.member( "crafting" );
        js.start_object();
        js.member( "owner", res.crafting_view->owner.value );
        js.member( "recipe_count", static_cast<int>( res.crafting_view->recipes.size() ) );
        js.end_object();
    }
    js.end_object();
    return os.str();
}

std::string handle_play_command( const JsonObject &params )
{
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( nullptr, &rt ) ) {
        throw std::runtime_error( "play_command requires an active in-world game session" );
    }
    const std::string action = params.get_string( "action", "" );
    if( action.empty() ) {
        throw std::runtime_error( "play_command requires non-empty 'action'" );
    }

    ccb::session::live_sim_session &session = ccb::session::shared_live_sim_session();
    session.sync( rt );
    const ccb::session::live_world_adapter &world = session.world();
    const ccb::sim::player_control_modes &ctrl = session.controller();

    ccb::protocol::play_command_envelope env;
    env.sequence = ctrl.last_sequence() + 1;
    env.authority = ccb::protocol::command_authority::dev_mcp;
    if( params.has_member( "actor_id" ) ) {
        if( !params.has_int( "actor_id" ) ) {
            throw std::runtime_error( "play_command 'actor_id' must be an integer" );
        }
        env.actor = ccb::protocol::actor_handle{ params.get_int64( "actor_id" ) };
    } else if( ctrl.attached_actor().is_valid() ) {
        env.actor = ctrl.attached_actor();
    } else {
        env.actor = ctrl.primary_actor();
    }

    const ccb::protocol::world_coord base_pos =
        world.actor_position( env.actor ).value_or( ctrl.effective_view_center( world ) );

    ccb::session::dispatch_result res;
    bool handled_directly = false;
    populate_play_command_payload( action, params, base_pos, rt, session, env, res,
                                     handled_directly );

    if( !handled_directly ) {
        ccb::sim::WorldRuntime &runtime = *rt;
        ccb::sim::CommandDispatcher &dispatcher = runtime.commands();
        res = session.submit_play( env, runtime, dispatcher, resolve_dev_bridge_choice );
    }
    if( !res.status.ok() && res.prompt_id == 0 ) {
        throw std::runtime_error( res.status.message.empty()
                                  ? "play_command failed"
                                  : res.status.message );
    }

    return serialize_play_command_result( action, env, res );
}

const char *prompt_kind_name( const ccb::sim::prompts::ScriptedPromptKind kind )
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

const char *prompt_policy_name( const ccb::sim::prompts::ScriptedFallbackPolicy policy )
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

class ScopedDevBridgePromptHooks
{
    public:
        ScopedDevBridgePromptHooks() noexcept :
            sim_guard_( &dev_bridge_prompt_handler() ) {}

    private:
        ccb::sim::prompts::ScopedScriptedPromptDriver sim_guard_;
};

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

ccb::protocol::entity_kind parse_entity_kind( const std::string &kind_str )
{
    if( kind_str == "monster" ) {
        return ccb::protocol::entity_kind::monster;
    }
    if( kind_str == "character" || kind_str == "npc" ) {
        return ccb::protocol::entity_kind::character;
    }
    if( kind_str == "item" || kind_str == "item_stack" ) {
        return ccb::protocol::entity_kind::item_stack;
    }
    if( kind_str == "vehicle" ) {
        return ccb::protocol::entity_kind::vehicle;
    }
    if( kind_str == "terrain" ) {
        return ccb::protocol::entity_kind::terrain;
    }
    if( kind_str == "furniture" ) {
        return ccb::protocol::entity_kind::furniture;
    }
    if( kind_str == "field" ) {
        return ccb::protocol::entity_kind::field;
    }
    if( kind_str == "trap" ) {
        return ccb::protocol::entity_kind::trap;
    }
    return ccb::protocol::entity_kind::none;
}

const char *entity_kind_name( const ccb::protocol::entity_kind kind )
{
    switch( kind ) {
        case ccb::protocol::entity_kind::character:
            return "character";
        case ccb::protocol::entity_kind::monster:
            return "monster";
        case ccb::protocol::entity_kind::vehicle:
            return "vehicle";
        case ccb::protocol::entity_kind::item_stack:
            return "item_stack";
        case ccb::protocol::entity_kind::terrain:
            return "terrain";
        case ccb::protocol::entity_kind::furniture:
            return "furniture";
        case ccb::protocol::entity_kind::field:
            return "field";
        case ccb::protocol::entity_kind::trap:
            return "trap";
        case ccb::protocol::entity_kind::none:
            return "none";
    }
    return "none";
}

ccb::protocol::command_authority parse_zeus_authority( const std::string &auth )
{
    if( auth.empty() || auth == "zeus_gm" ) {
        return ccb::protocol::command_authority::zeus_gm;
    }
    if( auth == "dev_mcp" ) {
        return ccb::protocol::command_authority::dev_mcp;
    }
    if( auth == "player" ) {
        return ccb::protocol::command_authority::player;
    }
    if( auth == "script_director" ) {
        return ccb::protocol::command_authority::script_director;
    }
    throw std::runtime_error( "Unknown Zeus authority: " + auth );
}

ccb::protocol::ai_order_kind parse_ai_order_kind( const std::string &order )
{
    if( order.empty() || order == "idle" ) {
        return ccb::protocol::ai_order_kind::idle;
    }
    if( order == "move_to" ) {
        return ccb::protocol::ai_order_kind::move_to;
    }
    if( order == "patrol" ) {
        return ccb::protocol::ai_order_kind::patrol;
    }
    if( order == "guard_area" ) {
        return ccb::protocol::ai_order_kind::guard_area;
    }
    if( order == "attack_target" ) {
        return ccb::protocol::ai_order_kind::attack_target;
    }
    throw std::runtime_error( "Unknown AI order: " + order );
}

std::uint64_t read_uint64_member( const JsonObject &obj, const char *key )
{
    if( !obj.has_int( key ) ) {
        throw std::runtime_error( std::string( "Expected non-negative integer for '" ) + key + "'" );
    }
    return obj.get_member( key ).get_uint64();
}

ccb::protocol::world_target parse_target_from_obj( const JsonObject &obj,
        const ccb::protocol::world_coord &base )
{
    std::string tkind = obj.get_string( "target_kind", "" );
    if( tkind.empty() ) {
        tkind = obj.get_string( "kind", "" );
    }
    if( tkind == "tile" || tkind == "coord" || tkind == "world_coord" ) {
        return resolve_target_coord( obj, base );
    }
    if( tkind == "actor" ) {
        const char *id_key = obj.has_member( "id" ) ? "id" : "actor_id";
        if( !obj.has_int( id_key ) ) {
            throw std::runtime_error( "Actor target requires integer 'id'" );
        }
        return ccb::protocol::actor_handle{ obj.get_int64( id_key ) };
    }
    if( tkind == "entity" ) {
        const ccb::protocol::entity_kind ek = parse_entity_kind( obj.get_string( "entity_kind", "" ) );
        if( ek == ccb::protocol::entity_kind::none ) {
            throw std::runtime_error( "Entity target requires valid 'entity_kind'" );
        }
        return ccb::protocol::entity_ref::from_raw( ek, read_uint64_member( obj, "id" ) );
    }
    if( !tkind.empty() ) {
        const ccb::protocol::entity_kind direct_ek = parse_entity_kind( tkind );
        if( direct_ek != ccb::protocol::entity_kind::none && obj.has_int( "id" ) ) {
            return ccb::protocol::entity_ref::from_raw( direct_ek, read_uint64_member( obj, "id" ) );
        }
        throw std::runtime_error( "Unknown target kind: " + tkind );
    }
    if( obj.has_string( "entity_kind" ) && obj.has_int( "id" ) ) {
        const ccb::protocol::entity_kind ek = parse_entity_kind( obj.get_string( "entity_kind", "" ) );
        if( ek == ccb::protocol::entity_kind::none ) {
            throw std::runtime_error( "Entity target requires valid 'entity_kind'" );
        }
        return ccb::protocol::entity_ref::from_raw( ek, read_uint64_member( obj, "id" ) );
    }
    if( obj.has_int( "actor_id" ) ) {
        return ccb::protocol::actor_handle{ obj.get_int64( "actor_id" ) };
    }
    if( obj.has_member( "x" ) || obj.has_member( "y" ) || obj.has_member( "z" ) ||
        obj.has_member( "dx" ) || obj.has_member( "dy" ) || obj.has_member( "dz" ) ) {
        return resolve_target_coord( obj, base );
    }
    return std::monostate{};
}

ccb::protocol::world_target parse_zeus_target( const JsonObject &params,
        const ccb::protocol::world_coord &base )
{
    if( params.has_object( "target" ) ) {
        const JsonObject sub = params.get_object( "target" );
        sub.allow_omitted_members();
        return parse_target_from_obj( sub, base );
    }
    return parse_target_from_obj( params, base );
}

ccb::protocol::world_coord parse_corner_coord( const JsonObject &params, const char *obj_key,
        const char *x_key, const char *y_key, const char *z_key,
        const ccb::protocol::world_coord &fallback )
{
    if( params.has_object( obj_key ) ) {
        const JsonObject sub = params.get_object( obj_key );
        sub.allow_omitted_members();
        return resolve_target_coord( sub, fallback );
    }
    if( params.has_member( x_key ) || params.has_member( y_key ) || params.has_member( z_key ) ) {
        return ccb::protocol::world_coord{
            params.get_int( x_key, fallback.x ),
            params.get_int( y_key, fallback.y ),
            params.get_int( z_key, fallback.z )
        };
    }
    return fallback;
}

void write_property_field( JsonOut &js, const ccb::protocol::property_field &f )
{
    js.start_object();
    js.member( "key", f.key );
    js.member( "label", f.label );
    js.member( "category", f.category );
    std::visit( [&js]( const auto & val ) {
        using T = std::decay_t<decltype( val )>;
        if constexpr( std::is_same_v<T, bool> ) {
            js.member( "type", "bool" );
            js.member( "value", val );
        } else if constexpr( std::is_same_v<T, std::int64_t> ) {
            js.member( "type", "int" );
            js.member( "value", val );
        } else if constexpr( std::is_same_v<T, double> ) {
            js.member( "type", "double" );
            js.member( "value", std::isfinite( val ) ? val : 0.0 );
        } else if constexpr( std::is_same_v<T, std::string> ) {
            js.member( "type", "string" );
            js.member( "value", val );
        } else if constexpr( std::is_same_v<T, ccb::protocol::world_coord> ) {
            js.member( "type", "world_coord" );
            write_world_coord( js, "value", val );
        }
    }, f.value );
    js.member( "read_only", f.read_only );
    js.end_object();
}

std::string handle_zeus_inspect( const JsonObject &params )
{
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( nullptr, &rt ) ) {
        throw std::runtime_error( "zeus_inspect requires an active in-world game session" );
    }
    const std::string kind = params.get_string( "kind", "" );
    if( kind != "tile" && kind != "entity" && kind != "actor" ) {
        throw std::runtime_error( "zeus_inspect requires 'kind' to be 'tile', 'entity', or 'actor'" );
    }

    ccb::session::live_sim_session &session = ccb::session::shared_live_sim_session();
    session.sync( rt );
    const ccb::protocol::world_coord base_pos =
        session.controller().effective_view_center( session.world() );

    const ccb::protocol::world_target target = parse_target_from_obj( params, base_pos );
    ccb::protocol::inspect_snapshot snap;
    const ccb::core::status st = session.inspect_target( rt, target, snap );
    if( !st.ok() ) {
        throw std::runtime_error( st.message.empty() ? "zeus_inspect failed" : st.message );
    }

    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "type_id", snap.type_id );
    js.member( "display_name", snap.display_name );
    js.member( "fields" );
    js.start_array();
    for( const ccb::protocol::property_field &f : snap.fields ) {
        write_property_field( js, f );
    }
    js.end_array();
    js.end_object();
    return os.str();
}

std::string handle_zeus_command( const JsonObject &params )
{
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( nullptr, &rt ) ) {
        throw std::runtime_error( "zeus_command requires an active in-world game session" );
    }
    const std::string action = params.get_string( "action", "" );
    if( action.empty() ) {
        throw std::runtime_error( "zeus_command requires non-empty 'action'" );
    }

    ccb::session::live_sim_session &session = ccb::session::shared_live_sim_session();
    session.sync( rt );
    const ccb::protocol::world_coord base_pos =
        session.controller().effective_view_center( session.world() );

    static std::uint64_t next_zeus_sequence = 0;
    ccb::protocol::zeus_command_envelope env;
    env.sequence = ++next_zeus_sequence;
    env.authority = parse_zeus_authority( params.get_string( "authority", "zeus_gm" ) );

    if( action == "spawn_entity" ) {
        std::string kind_str = params.get_string( "kind", "" );
        if( kind_str.empty() ) {
            kind_str = params.get_string( "entity_kind", "monster" );
        }
        const ccb::protocol::entity_kind ek = parse_entity_kind( kind_str );
        if( ek == ccb::protocol::entity_kind::none ) {
            throw std::runtime_error( "spawn_entity requires valid 'kind'" );
        }
        ccb::protocol::spawn_entity_cmd cmd;
        cmd.kind = ek;
        cmd.type_id = params.get_string( "type_id", "" );
        cmd.position = resolve_play_coord( params, "position", base_pos );
        cmd.count = params.get_int( "count", 1 );
        cmd.radius = params.get_int( "radius", 3 );
        cmd.faction_id = params.get_string( "faction_id", "" );
        env.payload = std::move( cmd );
    } else if( action == "delete_entity" ) {
        ccb::protocol::delete_entity_cmd cmd;
        cmd.target = parse_zeus_target( params, base_pos );
        cmd.radius = params.get_int( "radius", 0 );
        env.payload = std::move( cmd );
    } else if( action == "teleport_entity" ) {
        ccb::protocol::teleport_entity_cmd cmd;
        cmd.target = parse_zeus_target( params, base_pos );
        cmd.destination = parse_corner_coord( params, "destination", "dest_x", "dest_y", "dest_z",
                                              resolve_target_coord( params, base_pos ) );
        env.payload = std::move( cmd );
    } else if( action == "set_terrain_brush" ) {
        ccb::protocol::set_terrain_brush_cmd cmd;
        const ccb::protocol::world_coord default_coord = resolve_target_coord( params, base_pos );
        cmd.min_corner = parse_corner_coord( params, "min_corner", "min_x", "min_y", "min_z",
                                             default_coord );
        cmd.max_corner = parse_corner_coord( params, "max_corner", "max_x", "max_y", "max_z",
                                             cmd.min_corner );
        cmd.terrain_id = params.get_string( "terrain_id", "" );
        cmd.furniture_id = params.get_string( "furniture_id", "" );
        env.payload = std::move( cmd );
    } else if( action == "stamp_blueprint" ) {
        ccb::protocol::stamp_blueprint_cmd cmd;
        cmd.origin = resolve_play_coord( params, "origin", base_pos );
        cmd.rotation_steps = params.get_int( "rotation_steps", 0 );
        cmd.lua_source = params.get_string( "lua_source", "" );
        env.payload = std::move( cmd );
    } else if( action == "export_blueprint" ) {
        ccb::protocol::export_blueprint_cmd cmd;
        const ccb::protocol::world_coord default_coord = resolve_target_coord( params, base_pos );
        cmd.min_corner = parse_corner_coord( params, "min_corner", "min_x", "min_y", "min_z",
                                             default_coord );
        cmd.max_corner = parse_corner_coord( params, "max_corner", "max_x", "max_y", "max_z",
                                             cmd.min_corner );
        cmd.blueprint_id = params.get_string( "blueprint_id", "zeus_blueprint" );
        env.payload = std::move( cmd );
    } else if( action == "set_ai_order" ) {
        ccb::protocol::set_ai_order_cmd cmd;
        cmd.target = parse_zeus_target( params, base_pos );
        cmd.order = parse_ai_order_kind( params.get_string( "order", "idle" ) );
        cmd.destination = parse_corner_coord( params, "destination", "dest_x", "dest_y", "dest_z",
                                              resolve_target_coord( params, base_pos ) );
        cmd.radius = params.get_int( "radius", 6 );
        cmd.faction_id = params.get_string( "faction_id", "" );
        env.payload = std::move( cmd );
    } else if( action == "edit_property" ) {
        ccb::protocol::edit_property_cmd cmd;
        cmd.target = parse_zeus_target( params, base_pos );
        cmd.key = params.get_string( "key", "" );
        cmd.value_repr = params.get_string( "value_repr", "" );
        env.payload = std::move( cmd );
    } else if( action == "set_environment" ) {
        ccb::protocol::set_environment_cmd cmd;
        if( params.has_member( "turn_delta" ) && !params.has_null( "turn_delta" ) ) {
            if( !params.has_int( "turn_delta" ) ) {
                throw std::runtime_error( "set_environment 'turn_delta' must be an integer" );
            }
            cmd.turn_delta = params.get_int( "turn_delta" );
        }
        cmd.weather_id = params.get_string( "weather_id", "" );
        env.payload = std::move( cmd );
    } else if( action == "undo_edit" ) {
        ccb::protocol::undo_edit_cmd cmd;
        cmd.steps = params.get_int( "steps", 1 );
        env.payload = std::move( cmd );
    } else if( action == "redo_edit" ) {
        ccb::protocol::redo_edit_cmd cmd;
        cmd.steps = params.get_int( "steps", 1 );
        env.payload = std::move( cmd );
    } else {
        throw std::runtime_error( "Unknown zeus_command action: " + action );
    }

    const ccb::sim::zeus_exec_result res = session.submit_zeus( rt, env );

    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", res.status.ok() );
    js.member( "error", res.status.message );
    js.member( "affected", static_cast<std::uint64_t>( res.affected ) );
    js.member( "lua_source", res.exported_lua );
    js.member( "spawned" );
    js.start_array();
    for( const ccb::protocol::entity_ref &eh : res.spawned ) {
        js.start_object();
        js.member( "kind", entity_kind_name( eh.kind() ) );
        js.member( "id", eh.raw_id() );
        js.end_object();
    }
    js.end_array();
    js.member( "undo_depth", static_cast<std::uint64_t>( session.executor().undo_depth() ) );
    js.member( "redo_depth", static_cast<std::uint64_t>( session.executor().redo_depth() ) );
    js.end_object();
    return os.str();
}

std::string handle_world_view( const JsonObject &params )
{
    ccb::sim::WorldRuntime *rt = nullptr;
    if( !is_world_ready( nullptr, &rt ) ) {
        throw std::runtime_error( "world_view requires an active in-world game session" );
    }
    ccb::session::live_sim_session &session = ccb::session::shared_live_sim_session();
    session.sync( rt );

    const int radius = std::clamp( params.get_int( "radius", 6 ), 1, 20 );
    const ccb::protocol::world_view_snapshot snap = session.capture_world_view( rt, radius );

    std::ostringstream os;
    JsonOut js( os );
    js.start_object();
    js.member( "ok", true );
    js.member( "turn", snap.turn );
    write_world_coord( js, "origin", snap.origin );
    js.member( "radius", snap.radius );
    js.member( "mode",
               snap.mode == ccb::protocol::controller_mode::zeus_observer
               ? "zeus_observer"
               : "attached_actor" );
    js.member( "active_actor", snap.active_actor.value );
    js.member( "tiles" );
    js.start_array();
    for( const ccb::protocol::tile_cell_view &t : snap.tiles ) {
        js.start_object();
        write_world_coord( js, "pos", t.pos );
        js.member( "terrain_id", t.terrain_id );
        js.member( "furniture_id", t.furniture_id );
        js.member( "field_id", t.field_id );
        js.member( "field_intensity", t.field_intensity );
        js.member( "light_level", static_cast<int>( t.light_level ) );
        js.member( "seen", t.seen );
        js.end_object();
    }
    js.end_array();
    js.member( "entities" );
    js.start_array();
    for( const ccb::protocol::dynamic_entity_view &e : snap.entities ) {
        js.start_object();
        js.member( "kind", entity_kind_name( e.handle.kind() ) );
        js.member( "id", e.handle.raw_id() );
        js.member( "type_id", e.type_id );
        js.member( "display_name", e.display_name );
        write_world_coord( js, "pos", e.pos );
        js.member( "hp", e.hp );
        js.member( "hp_max", e.hp_max );
        js.member( "faction_id", e.faction_id );
        js.end_object();
    }
    js.end_array();
    js.end_object();
    return os.str();
}

void execute_queued_command( const std::shared_ptr<queued_command> &cmd )
{
    try {
        const JsonValue jv = json_loader::from_string( cmd->params_json );
        const JsonObject params = jv.get_object();
        params.allow_omitted_members();

        if( cmd->method == "send_keys" ) {
            if( !params.has_array( "keys" ) ) {
                throw std::runtime_error( "send_keys requires array 'keys'" );
            }
            const std::vector<std::string> tokens = params.get_string_array( "keys" );
            const int wait_ms = std::clamp( params.get_int( "wait_ms", 5000 ), 0, 180000 );
            std::deque<input_event> parsed;
            std::string parse_err;
            for( const std::string &tok : tokens ) {
                if( !append_key_token( tok, parsed, parse_err ) ) {
                    throw std::runtime_error( parse_err );
                }
            }
            if( parsed.empty() ) {
                std::ostringstream os;
                JsonOut js( os );
                js.start_object();
                write_status_fields( js );
                js.member( "settled", true );
                js.member( "timed_out", false );
                js.member( "keys_sent", 0 );
                js.end_object();
                cmd->response_promise.set_value( json_rpc_result( cmd->rpc_id_json, os.str() ) );
                return;
            }
            auto waiter = std::make_shared<key_settle_waiter>();
            waiter->rpc_id_json = cmd->rpc_id_json;
            waiter->keys_sent = static_cast<int>( parsed.size() );
            waiter->deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds( wait_ms );
            waiter->response_promise = std::move( cmd->response_promise );
            {
                std::scoped_lock<std::mutex> lock( state().queue_mutex );
                for( input_event &ev : parsed ) {
                    state().injected_keys.push_back( std::move( ev ) );
                }
                state().settle_waiters.push_back( waiter );
            }
            return;
        }

        std::string result_json;
        if( cmd->method == "ping" ) {
            result_json = handle_ping();
        } else if( cmd->method == "status" ) {
            result_json = handle_status();
        } else if( cmd->method == "snapshot" ) {
            result_json = handle_snapshot( params );
        } else if( cmd->method == "eval_lua" ) {
            result_json = handle_eval_lua( params );
        } else if( cmd->method == "reload_lua" ) {
            result_json = handle_reload_lua();
        } else if( cmd->method == "drain_errors" ) {
            result_json = handle_drain_errors();
        } else if( cmd->method == "screen_text" ) {
            result_json = handle_screen_text();
        } else if( cmd->method == "debug_action" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_debug_action( params );
        } else if( cmd->method == "controller" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_controller( params );
        } else if( cmd->method == "play_command" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_play_command( params );
        } else if( cmd->method == "step_turn" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_step_turn( params );
        } else if( cmd->method == "prompt_control" ) {
            result_json = handle_prompt_control( params );
        } else if( cmd->method == "zeus_inspect" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_zeus_inspect( params );
        } else if( cmd->method == "zeus_command" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_zeus_command( params );
        } else if( cmd->method == "world_view" ) {
            ScopedDevBridgePromptHooks prompt_guard;
            result_json = handle_world_view( params );
        } else {
            cmd->response_promise.set_value(
                json_rpc_error( cmd->rpc_id_json, -32601, "Unknown method: " + cmd->method ) );
            return;
        }
        cmd->response_promise.set_value( json_rpc_result( cmd->rpc_id_json, result_json ) );
    } catch( const std::exception &err ) {
        try {
            cmd->response_promise.set_value(
                json_rpc_error( cmd->rpc_id_json, -32000, err.what() ) );
        } catch( const std::future_error & ) {
        }
    }
}

std::string serialize_json_value_or_null( const JsonObject &jo, const std::string &member_name )
{
    if( !jo.has_member( member_name ) ) {
        return "null";
    }
    if( jo.has_int( member_name ) ) {
        return std::to_string( jo.get_int( member_name ) );
    }
    if( jo.has_string( member_name ) ) {
        std::ostringstream os;
        JsonOut js( os );
        js.write( jo.get_string( member_name ) );
        return os.str();
    }
    return "null";
}

std::string process_rpc_line( const std::string &line )
{
    std::string id_json = "null";
    try {
        const JsonValue jv = json_loader::from_string( line );
        const JsonObject req = jv.get_object();
        req.allow_omitted_members();
        id_json = serialize_json_value_or_null( req, "id" );

        const std::string token = req.get_string( "token", "" );
        if( token.empty() || token != state().auth_token ) {
            return json_rpc_error( id_json, -32001, "Unauthorized dev_bridge token" );
        }
        const std::string method = req.get_string( "method", "" );
        if( method.empty() ) {
            return json_rpc_error( id_json, -32600, "Missing RPC method" );
        }
        if( method == "ping" ) {
            return json_rpc_result( id_json, handle_ping() );
        }
        std::string params_json = "{}";
        if( req.has_object( "params" ) ) {
            const JsonObject params_obj = req.get_object( "params" );
            params_obj.allow_omitted_members();
            params_json = params_obj.str();
        }

        auto cmd = std::make_shared<queued_command>();
        cmd->method = method;
        cmd->params_json = std::move( params_json );
        cmd->rpc_id_json = id_json;
        std::future<std::string> fut = cmd->response_promise.get_future();

        {
            std::scoped_lock<std::mutex> lock( state().queue_mutex );
            if( state().stop_requested.load( std::memory_order_acquire ) ) {
                return json_rpc_error( id_json, -32002, "dev_bridge shutting down" );
            }
            state().command_queue.push_back( cmd );
            state().queue_cv.notify_all();
        }

        const auto max_wait = std::chrono::seconds( 195 );
        if( fut.wait_for( max_wait ) != std::future_status::ready ) {
            return json_rpc_error( id_json, -32003, "Timed out waiting for main thread safe point" );
        }
        return fut.get();
    } catch( const std::exception &err ) {
        return json_rpc_error( id_json, -32700, std::string( "Invalid request: " ) + err.what() );
    }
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

} // namespace

namespace dev_bridge
{

bool start( const config &cfg, std::string &error )
{
    error.clear();
    if( state().active.load( std::memory_order_acquire ) ) {
        error = "dev_bridge is already running";
        return false;
    }
    if( !is_loopback_host( cfg.bind_host ) ) {
        error = "dev_bridge only allows loopback bind hosts (127.0.0.1, localhost, ::1)";
        return false;
    }
    try {
        const asio::ip::address addr = cfg.bind_host == "::1"
                                       ? asio::ip::address( asio::ip::address_v6::loopback() )
                                       : asio::ip::address( asio::ip::address_v4::loopback() );
        const asio::ip::tcp::endpoint ep( addr, cfg.bind_port );

        state().io_ctx = std::make_unique<asio::io_context>();
        state().acceptor = std::make_unique<asio::ip::tcp::acceptor>( *state().io_ctx );
        state().acceptor->open( ep.protocol() );
        state().acceptor->set_option( asio::ip::tcp::acceptor::reuse_address( true ) );
        state().acceptor->bind( ep );
        state().acceptor->listen();

        state().bind_host = addr.to_string();
        state().bound_port = state().acceptor->local_endpoint().port();
        state().info_path = cfg.info_path;
        state().auth_token = cfg.token.empty() ? generate_random_token() : cfg.token;
        state().suppress_popups.store( cfg.suppress_error_popups, std::memory_order_release );
        state().stop_requested.store( false, std::memory_order_release );

        if( !write_info_file( state().info_path, state().bind_host, state().bound_port,
                              state().auth_token, error ) ) {
            state().acceptor.reset();
            state().io_ctx.reset();
            return false;
        }

        state().active.store( true, std::memory_order_release );
        state().io_thread = std::thread( []() {
            while( !state().stop_requested.load( std::memory_order_acquire ) ) {
                asio::error_code ec;
                asio::ip::tcp::socket sock( *state().io_ctx );
                state().acceptor->accept( sock, ec );
                if( ec ) {
                    if( state().stop_requested.load( std::memory_order_acquire ) ) {
                        break;
                    }
                    continue;
                }
                std::thread( [s = std::move( sock )]() mutable {
                    handle_client_socket( std::move( s ) );
                } ).detach();
            }
        } );
        return true;
    } catch( const std::exception &err ) {
        error = std::string( "Failed to start dev_bridge: " ) + err.what();
        stop();
        return false;
    }
}

void stop()
{
    const bool was_active = state().active.exchange( false, std::memory_order_acq_rel );
    state().stop_requested.store( true, std::memory_order_release );

    if( state().acceptor ) {
        asio::error_code ec;
        state().acceptor->close( ec );
    }
    if( state().io_ctx ) {
        state().io_ctx->stop();
    }
    if( state().io_thread.joinable() ) {
        state().io_thread.join();
    }
    state().acceptor.reset();
    state().io_ctx.reset();

    {
        std::scoped_lock<std::mutex> lock( state().queue_mutex );
        while( !state().command_queue.empty() ) {
            std::shared_ptr<queued_command> cmd = std::move( state().command_queue.front() );
            state().command_queue.pop_front();
            try {
                cmd->response_promise.set_value(
                    json_rpc_error( cmd->rpc_id_json, -32002, "dev_bridge stopped" ) );
            } catch( const std::future_error & ) {
            }
        }
        state().injected_keys.clear();
        for( const std::shared_ptr<key_settle_waiter> &waiter : state().settle_waiters ) {
            resolve_waiter( waiter, false, false );
        }
        state().settle_waiters.clear();
        state().queue_cv.notify_all();
    }
    if( was_active && !state().info_path.empty() ) {
        std::remove( state().info_path.c_str() );
        state().info_path.clear();
    }
}

bool is_active()
{
    return state().active.load( std::memory_order_acquire );
}

bool suppress_error_popups()
{
    return state().active.load( std::memory_order_acquire ) &&
           state().suppress_popups.load( std::memory_order_acquire );
}

void record_debugmsg( const char *filename, const char *line, const char *funcname,
                      const std::string &text )
{
    if( !is_active() ) {
        return;
    }
    std::scoped_lock<std::mutex> lock( state().error_mutex );
    if( state().errors.size() >= max_error_buffer ) {
        state().errors.pop_front();
    }
    state().errors.push_back( {
        state().next_error_seq++,
        filename != nullptr ? filename : "",
        line != nullptr ? line : "",
        funcname != nullptr ? funcname : "",
        text
    } );
}

void pump_main_thread()
{
    if( !is_active() ) {
        return;
    }
    if( state().pumping_main_thread.exchange( true, std::memory_order_acq_rel ) ) {
        return;
    }
    struct reset_guard {
        ~reset_guard() {
            state().pumping_main_thread.store( false, std::memory_order_release );
        }
    } guard;

    while( true ) {
        std::shared_ptr<queued_command> cmd;
        {
            std::scoped_lock<std::mutex> lock( state().queue_mutex );
            if( state().command_queue.empty() ) {
                break;
            }
            cmd = std::move( state().command_queue.front() );
            state().command_queue.pop_front();
        }
        execute_queued_command( cmd );
    }

    // Check any expired send_keys waiters while main thread is ticking.
    const auto now = std::chrono::steady_clock::now();
    std::vector<std::shared_ptr<key_settle_waiter>> expired;
    {
        std::scoped_lock<std::mutex> lock( state().queue_mutex );
        auto it = state().settle_waiters.begin();
        while( it != state().settle_waiters.end() ) {
            if( ( *it )->deadline <= now ) {
                expired.push_back( *it );
                it = state().settle_waiters.erase( it );
            } else {
                ++it;
            }
        }
    }
    for( const std::shared_ptr<key_settle_waiter> &w : expired ) {
        resolve_waiter( w, false, true );
    }
}

bool try_pop_injected_key( input_event &out )
{
    std::scoped_lock<std::mutex> lock( state().queue_mutex );
    if( state().injected_keys.empty() ) {
        return false;
    }
    out = std::move( state().injected_keys.front() );
    state().injected_keys.pop_front();
    return true;
}

void on_wait_poll_boundary()
{
    if( !is_active() ) {
        return;
    }
    std::vector<std::shared_ptr<key_settle_waiter>> ready;
    {
        std::scoped_lock<std::mutex> lock( state().queue_mutex );
        if( state().injected_keys.empty() && !state().settle_waiters.empty() ) {
            ready.swap( state().settle_waiters );
        }
    }
    for( const std::shared_ptr<key_settle_waiter> &w : ready ) {
        resolve_waiter( w, true, false );
    }
}

input_event wait_for_headless_input( const int timeout_ms )
{
    const bool infinite = timeout_ms < 0;
    const auto end_time = infinite
                          ? std::chrono::steady_clock::time_point::max()
                          : std::chrono::steady_clock::now() + std::chrono::milliseconds( timeout_ms );
    while( is_active() ) {
        on_wait_poll_boundary();
        pump_main_thread();
        input_event ev;
        if( try_pop_injected_key( ev ) ) {
            return ev;
        }
        std::unique_lock<std::mutex> lock( state().queue_mutex );
        if( !state().command_queue.empty() || !state().injected_keys.empty() || !is_active() ) {
            continue;
        }
        if( infinite ) {
            state().queue_cv.wait_for( lock, std::chrono::milliseconds( 50 ) );
        } else {
            const auto now = std::chrono::steady_clock::now();
            if( now >= end_time ) {
                input_event rval;
                rval.type = timeout_ms > 0 ? input_event_t::timeout : input_event_t::error;
                return rval;
            }
            const auto slice = std::min( end_time - now,
                                         std::chrono::steady_clock::duration( std::chrono::milliseconds( 25 ) ) );
            state().queue_cv.wait_for( lock, slice );
        }
    }
    input_event rval;
    rval.type = timeout_ms > 0 ? input_event_t::timeout : input_event_t::error;
    return rval;
}

void set_in_world( const bool active, ccb::sim::WorldRuntime *const world )
{
    const bool prev = state().in_world.exchange( active, std::memory_order_acq_rel );
    state().world_.store( active ? world : nullptr, std::memory_order_release );
    if( active && world != nullptr ) {
        ccb::session::shared_live_sim_session().bind_runtime( world );
    }
    if( !active || !prev ) {
        ccb::session::shared_live_sim_session().reset();
        if( !active ) {
            ccb::session::shared_live_sim_session().bind_runtime( nullptr );
        }
    }
}

} // namespace dev_bridge
