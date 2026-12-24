#include "domains/systems/lua_error_log.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <iomanip>
#include <optional>
#include <sstream>
#include <unordered_map>
#include <utility>

#include "domains/game/init.h"
#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/enums.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "sim/world/opaque_sync.h"

namespace debug_menu
{

namespace
{

std::atomic<bool> lua_error_log_initialized{ false };
std::atomic<bool> lua_error_log_destroyed{ false };

std::int64_t current_wall_ms() noexcept
{
    const std::chrono::system_clock::duration now = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>( now ).count();
}

std::string format_wall_time( const std::int64_t epoch_ms )
{
    const std::time_t secs = static_cast<std::time_t>( epoch_ms / 1000 );
    const int ms = static_cast<int>( std::abs( epoch_ms % 1000 ) );
    std::tm tm_buf{};
#if defined(_WIN32)
    localtime_s( &tm_buf, &secs );
#else
    localtime_r( &secs, &tm_buf );
#endif
    std::ostringstream os;
    os << std::setfill( '0' ) << std::setw( 2 ) << tm_buf.tm_hour << ':'
       << std::setw( 2 ) << tm_buf.tm_min << ':'
       << std::setw( 2 ) << tm_buf.tm_sec << '.'
       << std::setw( 3 ) << ms;
    return os.str();
}

std::string make_signature( const std::string_view mod_id, const std::string_view source,
                            const std::string_view handler, const std::string_view error )
{
    std::string sig;
    sig.reserve( mod_id.size() + source.size() + handler.size() + error.size() + 3 );
    sig.append( mod_id );
    sig.push_back( '\n' );
    sig.append( source );
    sig.push_back( '\n' );
    sig.append( handler );
    sig.push_back( '\n' );
    sig.append( error );
    return sig;
}

std::string build_short_notice( const std::string_view mod_id, const std::string_view source,
                                const std::string_view handler, const std::string_view error,
                                const std::uint64_t repeat_count )
{
    std::string label = "Lua error";
    if( !mod_id.empty() || !handler.empty() ) {
        label += " [";
        label.append( mod_id.empty() ? "?" : mod_id );
        if( !handler.empty() ) {
            label.push_back( ':' );
            label.append( handler );
        }
        label.push_back( ']' );
    }
    if( !source.empty() ) {
        label += " (";
        label.append( source );
        label.push_back( ')' );
    }
    label += ": ";
    label.append( error );
    if( repeat_count > 1 ) {
        label += " (x" + std::to_string( repeat_count ) + ")";
    }
    return label;
}

bool should_push_notice( const std::uint64_t repeat_count ) noexcept
{
    return repeat_count == 1 || repeat_count == 10 || repeat_count == 100 ||
           ( repeat_count > 100 && repeat_count % 500 == 0 );
}

std::string trim_right_newlines( std::string_view sv )
{
    while( !sv.empty() && ( sv.back() == '\n' || sv.back() == '\r' || sv.back() == ' ' ||
                            sv.back() == '\t' ) ) {
        sv.remove_suffix( 1 );
    }
    return std::string( sv );
}

std::string trim_left_newlines( std::string_view sv )
{
    while( !sv.empty() && ( sv.front() == '\n' || sv.front() == '\r' ) ) {
        sv.remove_prefix( 1 );
    }
    return std::string( sv );
}

} // namespace

struct lua_error_log::impl {
    mutable ccb::sim::OpaqueMutex mutex;
    std::deque<lua_error_entry> entries;
    std::unordered_map<std::string, std::size_t> index_by_sig;
    std::size_t max_entries = 256;
    std::uint64_t next_id = 1;
    std::atomic<std::uint64_t> entry_count{ 0 };
    std::atomic<std::uint64_t> total_occurrences{ 0 };
    std::atomic<std::uint64_t> unread_count{ 0 };
    std::atomic<std::uint64_t> generation{ 0 };
    std::optional<lua_error_notify_mode> notify_override;

    void rebuild_index() {
        index_by_sig.clear();
        for( std::size_t i = 0; i < entries.size(); ++i ) {
            index_by_sig.emplace( entries[i].signature, i );
        }
    }

    void trim_unlocked() {
        bool trimmed = false;
        while( entries.size() > max_entries ) {
            entries.pop_front();
            trimmed = true;
        }
        if( trimmed ) {
            rebuild_index();
        }
        entry_count.store( entries.size(), std::memory_order_release );
    }
};

lua_error_log &lua_error_log::instance()
{
    return debug_capture::instance().error_log();
}

std::unique_ptr<lua_error_log> lua_error_log::create_for_owner()
{
    return std::unique_ptr<lua_error_log>( new lua_error_log() );
}

bool lua_error_log::is_initialized() noexcept
{
    return lua_error_log_initialized.load( std::memory_order_acquire ) &&
           !lua_error_log_destroyed.load( std::memory_order_acquire );
}

lua_error_log::lua_error_log() : p( std::make_unique<impl>() )
{
    lua_error_log_initialized.store( true, std::memory_order_release );
}

lua_error_log::~lua_error_log()
{
    lua_error_log_destroyed.store( true, std::memory_order_release );
}

void lua_error_log::split_error_and_traceback( const std::string_view raw,
        std::string &error_out, std::string &traceback_out )
{
    const std::string_view marker = "\nstack traceback:";
    const std::size_t pos = raw.find( marker );
    if( pos == std::string_view::npos ) {
        error_out = trim_right_newlines( raw );
        traceback_out.clear();
        return;
    }
    error_out = trim_right_newlines( raw.substr( 0, pos ) );
    traceback_out = trim_left_newlines( raw.substr( pos + 1 ) );
}

bool lua_error_log::record( const lua_error_record_request &req )
{
    std::string error_line;
    std::string traceback;
    if( req.traceback.empty() ) {
        split_error_and_traceback( req.error, error_line, traceback );
    } else {
        error_line = trim_right_newlines( req.error );
        traceback = trim_left_newlines( req.traceback );
    }
    if( error_line.empty() ) {
        error_line = "Unknown Lua error";
    }
    const std::string sig = make_signature( req.mod_id, req.source, req.handler, error_line );
    const std::int64_t now_ms = current_wall_ms();
    const std::int64_t turn = req.world != nullptr
                              ? to_turns<std::int64_t>( calendar::now( req.world ) - calendar::turn_zero )
                              : 0;

    bool is_new = false;
    std::uint64_t repeat_count = 1;
    lua_error_entry snapshot;
    {
        ccb::sim::OpaqueLock lock( p->mutex );
        const auto found = p->index_by_sig.find( sig );
        if( found != p->index_by_sig.end() && found->second < p->entries.size() ) {
            lua_error_entry &existing = p->entries[found->second];
            existing.repeat_count += 1;
            existing.last_turn = turn;
            existing.last_seen_ms = now_ms;
            if( existing.traceback.empty() && !traceback.empty() ) {
                existing.traceback = traceback;
            }
            repeat_count = existing.repeat_count;
            snapshot = existing;
        } else {
            is_new = true;
            lua_error_entry entry;
            entry.id = p->next_id++;
            entry.mod_id = std::string( req.mod_id );
            entry.handler = std::string( req.handler );
            entry.source = std::string( req.source );
            entry.error = error_line;
            entry.traceback = traceback;
            entry.signature = sig;
            entry.repeat_count = 1;
            entry.first_turn = turn;
            entry.last_turn = turn;
            entry.first_seen_ms = now_ms;
            entry.last_seen_ms = now_ms;
            snapshot = entry;
            p->entries.push_back( std::move( entry ) );
            p->index_by_sig.emplace( sig, p->entries.size() - 1 );
            p->trim_unlocked();
        }
        p->total_occurrences.fetch_add( 1, std::memory_order_relaxed );
        p->unread_count.fetch_add( 1, std::memory_order_relaxed );
        p->generation.fetch_add( 1, std::memory_order_release );
    }

    const bool on_worker = ccb::sim::is_worker_thread();
    if( !on_worker ) {
        std::ostream &log = DebugLog( req.notify_user ? D_ERROR : D_WARNING, D_MAIN );
        log << build_short_notice( req.mod_id, req.source, req.handler, error_line, repeat_count );
        if( is_new && !traceback.empty() ) {
            log << '\n' << traceback;
        }
    }

    if( !req.notify_user || on_worker ) {
        return is_new;
    }

    const lua_error_notify_mode mode = notify_mode();
    if( mode == lua_error_notify_mode::silent ) {
        return is_new;
    }
    if( should_push_notice( repeat_count ) ) {
        const std::string notice = build_short_notice(
                                       req.mod_id, req.source, req.handler, error_line, repeat_count );
        ccb::sim::messages::push( req.world, m_bad, notice );
    }
    if( is_new && mode == lua_error_notify_mode::popup ) {
        const std::string source_label =
            ( !req.mod_id.empty() ? std::string( req.mod_id ) : std::string( "lua" ) ) +
            ( !req.handler.empty() ? ":" + std::string( req.handler ) : std::string() );
        ccb::domains::systems::show_lua_error_popup_if_interactive(
            sig, source_label, format_entry_text( snapshot ) );
    }
    return is_new;
}

std::vector<lua_error_entry> lua_error_log::entries_snapshot() const
{
    ccb::sim::OpaqueLock lock( p->mutex );
    return std::vector<lua_error_entry>( p->entries.begin(), p->entries.end() );
}

std::size_t lua_error_log::entry_count() const noexcept
{
    return static_cast<std::size_t>( p->entry_count.load( std::memory_order_acquire ) );
}

std::uint64_t lua_error_log::total_occurrences() const noexcept
{
    return p->total_occurrences.load( std::memory_order_acquire );
}

std::uint64_t lua_error_log::unread_count() const noexcept
{
    return p->unread_count.load( std::memory_order_acquire );
}

std::uint64_t lua_error_log::generation() const noexcept
{
    return p->generation.load( std::memory_order_acquire );
}

void lua_error_log::mark_all_read()
{
    p->unread_count.store( 0, std::memory_order_release );
}

void lua_error_log::clear()
{
    ccb::sim::OpaqueLock lock( p->mutex );
    p->entries.clear();
    p->index_by_sig.clear();
    p->entry_count.store( 0, std::memory_order_release );
    p->total_occurrences.store( 0, std::memory_order_release );
    p->unread_count.store( 0, std::memory_order_release );
    p->generation.fetch_add( 1, std::memory_order_release );
}

void lua_error_log::set_max_entries( const std::size_t max_entries )
{
    ccb::sim::OpaqueLock lock( p->mutex );
    p->max_entries = std::max<std::size_t>( 1, max_entries );
    p->trim_unlocked();
    p->generation.fetch_add( 1, std::memory_order_release );
}

std::size_t lua_error_log::max_entries() const noexcept
{
    ccb::sim::OpaqueLock lock( p->mutex );
    return p->max_entries;
}

lua_error_notify_mode lua_error_log::notify_mode() const
{
    {
        ccb::sim::OpaqueLock lock( p->mutex );
        if( p->notify_override.has_value() ) {
            return *p->notify_override;
        }
    }
    const std::string raw = options_manager::get_option<std::string>(
                                DynamicDataLoader::get_instance().options(),
                                "LUA_ERROR_NOTIFY", false, "popup" );
    return parse_notify_mode( raw );
}

void lua_error_log::set_notify_mode( const lua_error_notify_mode mode )
{
    ccb::sim::OpaqueLock lock( p->mutex );
    p->notify_override = mode;
}

void lua_error_log::clear_notify_mode_override()
{
    ccb::sim::OpaqueLock lock( p->mutex );
    p->notify_override.reset();
}

std::string lua_error_log::format_entry_text( const lua_error_entry &entry )
{
    std::ostringstream os;
    os << "Mod: " << ( entry.mod_id.empty() ? "?" : entry.mod_id );
    if( !entry.source.empty() ) {
        os << " | Stage: " << entry.source;
    }
    if( !entry.handler.empty() ) {
        os << " | Handler: " << entry.handler;
    }
    os << "\nTurn: " << entry.first_turn;
    if( entry.last_turn != entry.first_turn ) {
        os << " -> " << entry.last_turn;
    }
    os << " | Count: " << entry.repeat_count;
    os << " | First: " << format_wall_time( entry.first_seen_ms );
    os << " | Last: " << format_wall_time( entry.last_seen_ms );
    os << "\nError: " << entry.error;
    if( !entry.traceback.empty() ) {
        os << '\n' << entry.traceback;
    }
    return os.str();
}

std::string lua_error_log::format_markdown_report( const std::vector<lua_error_entry> &entries )
{
    std::ostringstream os;
    os << "## Lua Errors (" << entries.size() << ")\n\n";
    for( const lua_error_entry &e : entries ) {
        os << "### #" << e.id << ' '
           << ( e.mod_id.empty() ? "?" : e.mod_id )
           << ( e.handler.empty() ? "" : ":" + e.handler )
           << " (x" << e.repeat_count << ")\n\n"
           << "```text\n" << format_entry_text( e ) << "\n```\n\n";
    }
    return os.str();
}

std::string lua_error_log::format_json_report( const std::vector<lua_error_entry> &entries )
{
    std::ostringstream os;
    os << '[';
    for( std::size_t i = 0; i < entries.size(); ++i ) {
        if( i != 0 ) {
            os << ',';
        }
        const lua_error_entry &e = entries[i];
        os << R"({"id":)" << e.id
           << R"(,"mod_id":")" << capture_json_escape( e.mod_id ) << '"'
           << R"(,"handler":")" << capture_json_escape( e.handler ) << '"'
           << R"(,"source":")" << capture_json_escape( e.source ) << '"'
           << R"(,"error":")" << capture_json_escape( e.error ) << '"'
           << R"(,"traceback":")" << capture_json_escape( e.traceback ) << '"'
           << R"(,"repeat_count":)" << e.repeat_count
           << R"(,"first_turn":)" << e.first_turn
           << R"(,"last_turn":)" << e.last_turn
           << R"(,"first_seen_ms":)" << e.first_seen_ms
           << R"(,"last_seen_ms":)" << e.last_seen_ms
           << '}';
    }
    os << ']';
    return os.str();
}

std::string lua_error_log::notify_mode_id( const lua_error_notify_mode mode ) noexcept
{
    switch( mode ) {
        case lua_error_notify_mode::popup:
            return "popup";
        case lua_error_notify_mode::notice:
            return "notice";
        case lua_error_notify_mode::silent:
            return "silent";
    }
    return "popup";
}

lua_error_notify_mode lua_error_log::parse_notify_mode( const std::string_view value ) noexcept
{
    if( value == "notice" ) {
        return lua_error_notify_mode::notice;
    }
    if( value == "silent" || value == "record_only" ) {
        return lua_error_notify_mode::silent;
    }
    return lua_error_notify_mode::popup;
}

} // namespace debug_menu
