#include "session/dedicated_server_admin.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <functional>
#include <iostream>
#include <vector>

#if defined(_WIN32)
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <windows.h>
#else
    #include <poll.h>
    #include <unistd.h>
#endif

#include "domains/game/world_ops.h"
#include "domains/systems/calendar.h"
#include "session/dedicated_server_config.h"
#include "session/multiplayer/mp_session_state_api.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/world/world_runtime.h"

namespace ccb::session
{
namespace
{

std::string_view trim_ascii( std::string_view sv ) noexcept
{
    while( !sv.empty() && ( sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' ) ) {
        sv.remove_prefix( 1 );
    }
    while( !sv.empty() && ( sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' ) ) {
        sv.remove_suffix( 1 );
    }
    return sv;
}

#if defined(_WIN32)
void poll_win32_pipe(
    HANDLE h, bool &stdin_eof, const std::function<void( std::string_view )> &on_chunk )
{
    char buf[512];
    for( ;; ) {
        DWORD avail = 0;
        if( !PeekNamedPipe( h, nullptr, 0, nullptr, &avail, nullptr ) ) {
            stdin_eof = true;
            return;
        }
        if( avail == 0 ) {
            return;
        }
        DWORD got = 0;
        const DWORD want = avail < sizeof( buf ) ? avail : static_cast<DWORD>( sizeof( buf ) );
        if( !ReadFile( h, buf, want, &got, nullptr ) || got == 0 ) {
            stdin_eof = true;
            return;
        }
        on_chunk( std::string_view( buf, got ) );
    }
}

void poll_win32_console(
    HANDLE h, std::string &stdin_buffer,
    const std::function<void( std::string_view )> &on_chunk )
{
    INPUT_RECORD rec;
    DWORD count = 0;
    while( GetNumberOfConsoleInputEvents( h, &count ) && count > 0 ) {
        DWORD read_events = 0;
        if( !ReadConsoleInputA( h, &rec, 1, &read_events ) || read_events == 0 ) {
            return;
        }
        if( rec.EventType != KEY_EVENT || !rec.Event.KeyEvent.bKeyDown ) {
            continue;
        }
        const char ch = rec.Event.KeyEvent.uChar.AsciiChar;
        if( ch == '\r' || ch == '\n' ) {
            on_chunk( "\n" );
        } else if( ch == '\b' && !stdin_buffer.empty() ) {
            stdin_buffer.pop_back();
        } else if( static_cast<unsigned char>( ch ) >= 32 ) {
            stdin_buffer.push_back( ch );
        }
    }
}
#endif

} // namespace

ServerMaintenanceController::ServerMaintenanceController(
    sim::WorldRuntime &rt_in,
    const DedicatedServerOptions &opts_in,
    volatile std::sig_atomic_t &shutdown_flag ) noexcept
    : rt_( rt_in ),
      opts_( opts_in ),
      shutdown_flag_( shutdown_flag ),
      last_autosave_( std::chrono::steady_clock::now() ),
      last_tick_at_( std::chrono::steady_clock::now() ) {}

bool ServerMaintenanceController::should_exit() const noexcept
{
    return exit_requested_ || shutdown_flag_ != 0;
}

void ServerMaintenanceController::request_shutdown() noexcept
{
    exit_requested_ = true;
    shutdown_flag_ = 1;
}

void ServerMaintenanceController::on_wait_tick()
{
    poll_stdin();
    run_maintenance( true );
}

void ServerMaintenanceController::on_main_loop_turn()
{
    poll_stdin();
    run_maintenance( false );
}

void ServerMaintenanceController::run_maintenance( const bool from_wait_loop )
{
    const auto now = std::chrono::steady_clock::now();
    if( opts_.autosave_minutes > 0 &&
        now - last_autosave_ >= std::chrono::minutes( opts_.autosave_minutes ) ) {
        last_autosave_ = now;
        if( !( cata_mp::mp_server_save_connected_players( rt_ ) && domains::game::save( rt_ ) ) ) {
            std::cerr << "Autosave failed for world '" << opts_.world << "'\n";
        }
    }
    const cata_mp::world_session &session = *rt_.multiplayer_session();
    const bool has_connected = std::any_of(
                                   session.remote_players.begin(), session.remote_players.end(),
    []( const auto & entry ) {
        return entry.second && entry.second->connected && !entry.second->detach_pending;
    } );
    if( has_connected ) {
        empty_since_.reset();
    } else if( !should_exit() && opts_.exit_when_empty_after_sec.has_value() ) {
        if( !empty_since_.has_value() ) {
            empty_since_ = now;
        }
        if( now - *empty_since_ >= std::chrono::seconds( *opts_.exit_when_empty_after_sec ) ) {
            std::cout << "Server empty for " << *opts_.exit_when_empty_after_sec
                      << "s; shutting down.\n";
            request_shutdown();
        }
    }
    if( !from_wait_loop ||
        now - last_tick_at_ >= std::chrono::milliseconds( opts_.tick_ms ) ) {
        ++uptime_ticks_;
        last_tick_at_ = now;
    }
    if( !should_exit() && opts_.max_uptime_ticks.has_value() &&
        uptime_ticks_ >= *opts_.max_uptime_ticks ) {
        request_shutdown();
    }
}

void ServerMaintenanceController::consume_stdin_chunk( std::string_view chunk )
{
    stdin_buffer_.append( chunk );
    for( ;; ) {
        const std::size_t nl = stdin_buffer_.find( '\n' );
        if( nl == std::string::npos ) {
            break;
        }
        std::string line = stdin_buffer_.substr( 0, nl );
        stdin_buffer_.erase( 0, nl + 1 );
        handle_admin_line( line );
    }
}

void ServerMaintenanceController::poll_stdin()
{
    if( stdin_eof_ ) {
        return;
    }
#if defined(_WIN32)
    HANDLE h = GetStdHandle( STD_INPUT_HANDLE );
    if( h == nullptr || h == INVALID_HANDLE_VALUE ) {
        stdin_eof_ = true;
        return;
    }
    const DWORD ftype = GetFileType( h );
    auto on_chunk = [this]( std::string_view chunk ) {
        consume_stdin_chunk( chunk );
    };
    if( ftype == FILE_TYPE_PIPE ) {
        poll_win32_pipe( h, stdin_eof_, on_chunk );
    } else if( ftype == FILE_TYPE_CHAR ) {
        poll_win32_console( h, stdin_buffer_, on_chunk );
    } else {
        stdin_eof_ = true;
    }
#else
    struct pollfd pfd {};
    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;
    char buf[512];
    for( ;; ) {
        if( ::poll( &pfd, 1, 0 ) <= 0 ) {
            return;
        }
        if( ( pfd.revents & ( POLLIN | POLLHUP ) ) == 0 ) {
            stdin_eof_ = true;
            return;
        }
        const ssize_t n = ::read( STDIN_FILENO, buf, sizeof( buf ) );
        if( n > 0 ) {
            consume_stdin_chunk( std::string_view( buf, static_cast<std::size_t>( n ) ) );
            continue;
        }
        if( n == 0 ) {
            stdin_eof_ = true;
            if( !stdin_buffer_.empty() ) {
                handle_admin_line( stdin_buffer_ );
                stdin_buffer_.clear();
            }
            return;
        }
        if( errno == EINTR ) {
            continue;
        }
#if defined(EWOULDBLOCK) && EWOULDBLOCK != EAGAIN
        if( errno != EAGAIN && errno != EWOULDBLOCK ) {
            stdin_eof_ = true;
        }
#else
        if( errno != EAGAIN ) {
            stdin_eof_ = true;
        }
#endif
        return;
    }
#endif
}

void ServerMaintenanceController::print_status() const
{
    const auto roster = cata_mp::mp_get_roster_snapshot( *rt_.multiplayer_session() );
    std::cout << "status world=" << opts_.world << " bind=" << opts_.bind_ip << ":" << opts_.port
              << " turn=" << to_turn<int>( calendar::now( rt_ ) )
              << " uptime_ticks=" << uptime_ticks_
              << " players=" << roster.size() << "/" << opts_.max_players << '\n' << std::flush;
}

void ServerMaintenanceController::print_players() const
{
    const auto roster = cata_mp::mp_get_roster_snapshot( *rt_.multiplayer_session() );
    if( roster.empty() ) {
        std::cout << "(no players connected)\n" << std::flush;
        return;
    }
    for( const cata_mp::mp_roster_entry &entry : roster ) {
        std::cout << "peer=" << entry.peer_id << " name=\"" << entry.name << "\""
                  << " player_id=" << entry.player_id << " pos=" << entry.pos.x() << ","
                  << entry.pos.y() << "," << entry.pos.z() << " hp=" << entry.hp_cur << "/"
                  << entry.hp_max << " ping_ms=" << entry.ping_ms
                  << " ready=" << ( entry.ready ? "true" : "false" ) << '\n';
    }
    std::cout << std::flush;
}

void ServerMaintenanceController::handle_kick_command( std::string_view target )
{
    if( target.empty() ) {
        std::cout << "Usage: kick <peer_id|name>\n" << std::flush;
        return;
    }
    std::uint64_t parsed_id = 0;
    const auto [ptr, ec] = std::from_chars( target.data(), target.data() + target.size(), parsed_id );
    const bool is_numeric = ( ec == std::errc{} && ptr == target.data() + target.size() );
    for( const cata_mp::mp_roster_entry &entry :
         cata_mp::mp_get_roster_snapshot( *rt_.multiplayer_session() ) ) {
        const bool match = ( is_numeric && entry.peer_id == parsed_id ) ||
                           entry.name == target || entry.player_id == target;
        if( match && cata_mp::mp_server_kick_peer( rt_, entry.peer_id, "Kicked by server admin" ) ) {
            std::cout << "Kicked peer " << entry.peer_id << " (" << entry.name << ")\n"
                      << std::flush;
            return;
        }
    }
    std::cout << "Player not found: " << target << '\n' << std::flush;
}

void ServerMaintenanceController::handle_admin_line( std::string_view raw_line )
{
    const std::string_view line = trim_ascii( raw_line );
    if( line.empty() ) {
        return;
    }
    const std::size_t sp = line.find_first_of( " \t" );
    const std::string_view cmd = ( sp == std::string_view::npos ) ? line : line.substr( 0, sp );
    const std::string_view arg = ( sp == std::string_view::npos )
                                 ? std::string_view{} :
                                 trim_ascii( line.substr( sp + 1 ) );
    if( cmd == "help" ) {
        std::cout << "Commands: help, status, players, say <text>, kick <peer_id|name>, save, quit, stop\n"
                  << std::flush;
    } else if( cmd == "status" ) {
        print_status();
    } else if( cmd == "players" ) {
        print_players();
    } else if( cmd == "say" ) {
        if( arg.empty() ) {
            std::cout << "Usage: say <text>\n" << std::flush;
        } else {
            cata_mp::mp_server_broadcast_chat( rt_, "Server", std::string( arg ) );
        }
    } else if( cmd == "kick" ) {
        handle_kick_command( arg );
    } else if( cmd == "save" ) {
        const bool ok = cata_mp::mp_server_save_connected_players( rt_ ) &&
                        domains::game::save( rt_ );
        std::cout << ( ok ? "Saved world and connected players.\n" : "Save failed.\n" )
                  << std::flush;
    } else if( cmd == "quit" || cmd == "stop" ) {
        std::cout << "Server stop requested by admin.\n" << std::flush;
        request_shutdown();
    } else {
        std::cout << "Unknown server command '" << cmd << "'. Type 'help' for commands.\n"
                  << std::flush;
    }
}

} // namespace ccb::session
