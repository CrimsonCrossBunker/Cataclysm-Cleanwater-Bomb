#include "domains/systems/debug.h"

// IWYU pragma: no_include <sys/errno.h>
#include <sys/stat.h>
// IWYU pragma: no_include <sys/unistd.h>
#include <atomic>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <memory>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_map>

#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/get_version.h"
#include "domains/systems/options.h"
#include "domains/systems/path_info.h"
#include "domains/systems/translations.h"
#include "sim/world/opaque_sync.h"

#if !defined(_MSC_VER)
    #include <sys/time.h>
#endif

#if defined(_WIN32)
    #if 1 // HACK: Hack to prevent reordering of #include "platform_win.h" by IWYU
        #include "domains/systems/platform_win.h"
    #endif
#endif
#include "domains/systems/debug_internal.h"

// saved in game::serialize
bool debug_mode = false;

namespace debugmode
{
std::unordered_set<debug_filter> enabled_filters;
std::string filter_name( debug_filter value )
{
    // see debug.h for commentary
    switch( value ) {
        // *INDENT-OFF*
        case DF_ACT_BUTCHER: return "DF_ACT_BUTCHER";
        case DF_ACT_EBOOK: return "DF_ACT_EBOOK";
        case DF_ACT_HARVEST: return "DF_ACT_HARVEST";
        case DF_ACT_LOCKPICK: return "DF_ACT_LOCKPICK";
        case DF_ACT_READ: return "DF_ACT_READ";
        case DF_ACT_SAFECRACKING: return "DF_ACT_SAFECRACKING";
        case DF_ACT_SHEARING: return "DF_ACT_SHEARING";
        case DF_ACT_WORKOUT: return "DF_ACT_WORKOUT";
        case DF_ACTIVITY: return "DF_ACTIVITY";
        case DF_ANATOMY_BP: return "DF_ANATOMY_BP";
        case DF_AVATAR: return "DF_AVATAR";
        case DF_CAMPS: return "DF_CAMPS";
        case DF_CHARACTER: return "DF_CHARACTER";
        case DF_CHAR_CALORIES: return "DF_CHAR_CALORIES";
        case DF_CHAR_HEALTH: return "DF_CHAR_HEALTH";
        case DF_CRAFTING: return "DF_CRAFTING";
        case DF_CREATURE: return "DF_CREATURE";
        case DF_EFFECT: return "DF_EFFECT";
        case DF_EXPLOSION: return "DF_EXPLOSION";
        case DF_FOOD: return "DF_FOOD";
        case DF_GAME: return "DF_GAME";
        case DF_HIGHWAY: return "DF_HIGHWAY";
        case DF_IEXAMINE: return "DF_IEXAMINE";
        case DF_IUSE: return "DF_IUSE";
        case DF_MAP: return "DF_MAP";
        case DF_MATTACK: return "DF_MATTACK";
        case DF_MELEE: return "DF_MELEE";
        case DF_MONMOVE: return "DF_MONMOVE";
        case DF_MONSTER: return "DF_MONSTER";
        case DF_MUTATION: return "DF_MUTATION";
        case DF_NPC: return "DF_NPC";
        case DF_NPC_COMBATAI: return "DF_NPC_COMBATAI";
        case DF_NPC_ITEMAI: return "DF_NPC_ITEMAI";
        case DF_NPC_MOVEAI: return "DF_NPC_MOVEAI";
        case DF_NPC_NEEDS: return "DF_NPC_NEEDS";
        case DF_OVERMAP: return "DF_OVERMAP";
        case DF_RADIO: return "DF_RADIO";
        case DF_RANGED: return "DF_RANGED";
        case DF_REQUIREMENTS_MAP: return "DF_REQUIREMENTS_MAP";
        case DF_SOUND: return "DF_SOUND";
        case DF_TALKER: return "DF_TALKER";
        case DF_VEHICLE: return "DF_VEHICLE";
        case DF_VEHICLE_DRAG: return "DF_VEHICLE_DRAG";
        case DF_VEHICLE_MOVE: return "DF_VEHICLE_MOVE";
        case DF_WEAKPOINTS: return "DF_WEAKPOINTS";
        case DF_WOUNDS: return "DF_WOUNDS";
        case DF_MONITOR: return "DF_MONITOR";
        // *INDENT-ON*
        case DF_LAST:
        default:
            debugmsg( "Invalid DF_FILTER : %d", value );
            return "DF_INVALID";
    }
}
} // namespace debugmode

namespace ccb::internal::debug_split
{
struct time_info {
    int hours;
    int minutes;
    int seconds;
    int mseconds;

    template <typename Stream>
    friend Stream &operator<<( Stream &out, const time_info &t ) {
        using char_t = typename Stream::char_type;
        using base   = std::basic_ostream<char_t>;

        static_assert( std::is_base_of_v<base, Stream> );

        out << std::setfill( '0' );
        out << std::setw( 2 ) << t.hours << ':' << std::setw( 2 ) << t.minutes << ':' <<
            std::setw( 2 ) << t.seconds << '.' << std::setw( 3 ) << t.mseconds;

        return out;
    }
};
} // namespace ccb::internal::debug_split

static ccb::internal::debug_split::time_info get_time() noexcept;

namespace ccb::internal::debug_split
{
struct repetition_folder {
    const char *m_filename = nullptr;
    const char *m_line = nullptr;
    const char *m_funcname = nullptr;
    std::string m_text;
    time_info m_time;

    static constexpr time_info timeout = { 0, 0, 0, 100 }; // 100ms timeout
    static constexpr int repetition_threshold = 10000;

    int repeat_count = 0;

    bool test( const char *filename, const char *line, const char *funcname,
               const std::string &text ) const {
        return m_filename == filename &&
               m_line == line &&
               m_funcname == funcname &&
               m_text == text &&
               !timed_out();
    }
    void set_time() {
        m_time = get_time();
    }
    void set( const char *filename, const char *line, const char *funcname, const std::string &text ) {
        m_filename = filename;
        m_line = line;
        m_funcname = funcname;
        m_text = text;

        set_time();

        repeat_count = 0;
    }
    void increment_count() {
        ++repeat_count;
        set_time();
    }
    void reset() {
        m_filename = nullptr;
        m_line = nullptr;
        m_funcname = nullptr;

        m_time = time_info{0, 0, 0, 0};

        repeat_count = 0;
    }

    bool timed_out() const {
        const time_info now = get_time();

        const int now_raw = now.mseconds + 1000 * now.seconds + 60000 * now.minutes + 3600000 * now.hours;
        const int old_raw = m_time.mseconds + 1000 * m_time.seconds + 60000 * m_time.minutes + 3600000 *
                            m_time.hours;

        const int timeout_raw = timeout.mseconds + 1000 * timeout.seconds + 60000 * timeout.minutes +
                                3600000 * timeout.hours;

        return ( now_raw - old_raw ) > timeout_raw;
    }
};

class NullStream : public std::ostream
{
    public:
        NullStream() : std::ostream( nullptr ) {}
        NullStream( const NullStream & ) = delete;
        NullStream( NullStream && ) = delete;
};

struct DebugFile {
    void init( DebugOutput, const cata_path &filename );
    void deinit( repetition_folder &rep_folder );
    std::ostream &get_file();
    // Using shared_ptr for the type-erased deleter support, not because
    // it needs to be shared.
    std::shared_ptr<std::ostream> file = std::make_shared<std::ostringstream>();
#ifdef _WIN32
    std::shared_ptr<std::ostream> underlying_file;
#endif
    cata_path filename;
};

class SynchronizedDebugStream;

struct DebugLoggerState {
    ccb::sim::OpaqueRecursiveMutex log_mutex;
#if (defined(DEBUG) || defined(_DEBUG)) && !defined(NDEBUG)
    int debugLevel = DL_ALL;
    int debugClass = DC_ALL;
#else
    int debugLevel = D_ERROR;
    int debugClass = D_MAIN;
#endif
    /** Set to true when any error is logged. */
    std::atomic<bool> error_observed{ false };
    repetition_folder rep_folder;
    DebugFile debug_file;
#if defined(BACKTRACE)
    // Push the first retrieved value back by a second so it won't match.
    time_t next_backtrace = time( nullptr ) - 1;
#endif
    std::unordered_map<std::uint64_t, std::unique_ptr<SynchronizedDebugStream>> thread_streams;
    std::unordered_map<std::uint64_t, std::unique_ptr<NullStream>> thread_null_streams;

    ~DebugLoggerState() {
        ccb::sim::OpaqueLock lock( log_mutex );
        debug_file.deinit( rep_folder );
    }
};

class SynchronizedDebugStreambuf final : public std::streambuf
{
    public:
        explicit SynchronizedDebugStreambuf( DebugLoggerState &st ) noexcept : state_( st ) {}

    protected:
        int_type overflow( int_type ch ) override {
            if( traits_type::eq_int_type( ch, traits_type::eof() ) ) {
                return traits_type::not_eof( ch );
            }
            ccb::sim::OpaqueLock lock( state_.log_mutex );
            if( !state_.debug_file.file ) {
                return traits_type::eof();
            }
            return state_.debug_file.file->rdbuf()->sputc( traits_type::to_char_type( ch ) );
        }

        std::streamsize xsputn( const char *s, std::streamsize n ) override {
            ccb::sim::OpaqueLock lock( state_.log_mutex );
            if( !state_.debug_file.file ) {
                return 0;
            }
            return state_.debug_file.file->rdbuf()->sputn( s, n );
        }

        int sync() override {
            ccb::sim::OpaqueLock lock( state_.log_mutex );
            if( !state_.debug_file.file ) {
                return 0;
            }
            return state_.debug_file.file->rdbuf()->pubsync();
        }

    private:
        DebugLoggerState &state_;
};

class SynchronizedDebugStream final : public std::ostream
{
    public:
        explicit SynchronizedDebugStream( DebugLoggerState &st )
            : std::ostream( &buf_ ), buf_( st ) {}

    private:
        SynchronizedDebugStreambuf buf_;
};

static DebugLoggerState &logger_state()
{
    DebugProcessState &ps = process_state();
    if( !ps.logger ) {
        ps.logger = std::make_shared<DebugLoggerState>();
    }
    return *ps.logger;
}

static SynchronizedDebugStream &thread_debug_stream_locked( DebugLoggerState &ls )
{
    const std::uint64_t tid = ccb::sim::current_thread_token();
    std::unique_ptr<SynchronizedDebugStream> &slot = ls.thread_streams[tid];
    if( !slot ) {
        slot = std::make_unique<SynchronizedDebugStream>( ls );
    }
    return *slot;
}

static NullStream &thread_null_stream_locked( DebugLoggerState &ls )
{
    const std::uint64_t tid = ccb::sim::current_thread_token();
    std::unique_ptr<NullStream> &slot = ls.thread_null_streams[tid];
    if( !slot ) {
        slot = std::make_unique<NullStream>();
    }
    return *slot;
}

bool record_or_fold_debugmsg( const char *filename, const char *line, const char *funcname,
                              const std::string &contextual_text )
{
    DebugLoggerState &ls = logger_state();
    ccb::sim::OpaqueLock lock( ls.log_mutex );
    repetition_folder &rep_folder = ls.rep_folder;
    if( !rep_folder.test( filename, line, funcname, contextual_text ) ) {
        DebugLog( D_ERROR, D_MAIN ) << filename << ":" << line << " [" << funcname << "] " <<
                                    contextual_text << std::flush;
        rep_folder.set( filename, line, funcname, contextual_text );
    } else {
        rep_folder.increment_count();
    }
    return rep_folder.repeat_count == repetition_folder::repetition_threshold;
}

void refresh_repetition_timer()
{
    DebugLoggerState &ls = logger_state();
    ccb::sim::OpaqueLock lock( ls.log_mutex );
    ls.rep_folder.set_time();
}

} // namespace ccb::internal::debug_split

static void output_repetitions( std::ostream &out,
                                ccb::internal::debug_split::repetition_folder &rep_folder );

bool debug_has_error_been_observed()
{
    return ccb::internal::debug_split::logger_state().error_observed.load(
               std::memory_order_acquire );
}

void debug_reset_error_observed()
{
    ccb::internal::debug_split::logger_state().error_observed.store(
        false, std::memory_order_release );
}

void limitDebugLevel( int level_bitmask )
{
    auto &ls = ccb::internal::debug_split::logger_state();
    ccb::sim::OpaqueLock lock( ls.log_mutex );
    DebugLog( DL_ALL, DC_ALL ) << "Set debug level to: " << level_bitmask;
    ls.debugLevel = level_bitmask;
}

void limitDebugClass( int class_bitmask )
{
    auto &ls = ccb::internal::debug_split::logger_state();
    ccb::sim::OpaqueLock lock( ls.log_mutex );
    DebugLog( DL_ALL, DC_ALL ) << "Set debug class to: " << class_bitmask;
    ls.debugClass = class_bitmask;
}

// Debug only                                                       {{{1
// ---------------------------------------------------------------------

// Debug Includes                                                   {{{2
// ---------------------------------------------------------------------

// DebugFile OStream Wrapper                                        {{{2
// ---------------------------------------------------------------------

#if defined(_WIN32)
static ccb::internal::debug_split::time_info get_time() noexcept
{
    SYSTEMTIME time {};

    GetLocalTime( &time );

    return ccb::internal::debug_split::time_info { static_cast<int>( time.wHour ),
            static_cast<int>( time.wMinute ),
            static_cast<int>( time.wSecond ),
            static_cast<int>( time.wMilliseconds )
                                                 };
}
#else
static ccb::internal::debug_split::time_info get_time() noexcept
{
    timeval tv;
    gettimeofday( &tv, nullptr );

    const time_t tt      = time_t {tv.tv_sec};
    tm current;
    localtime_r( &tt, &current );

    return ccb::internal::debug_split::time_info { current.tm_hour, current.tm_min, current.tm_sec,
            static_cast<int>( std::lround( tv.tv_usec / 1000.0 ) )
                                                 };
}
#endif

#if defined(_WIN32)
// Send the DebugLog stream to Windows' debug facility
struct OutputDebugStreamA : public std::ostream {

        // Use the file buffer from DebugFile
        OutputDebugStreamA( const std::shared_ptr<std::ostream> &stream )
            : std::ostream( &buf ), buf( stream->rdbuf() ) {}

        // Intercept stream operations
        struct _Buf : public std::streambuf {
            _Buf( std::streambuf *buf ) : buf( buf ) {
                output_string.reserve( max );
            }
            virtual int overflow( int c ) override {
                if( EOF != c ) {
                    buf->sputc( c );
                    if( std::iscntrl( c ) ) {
                        send();
                    } else {
                        output_string.push_back( c );
                        if( output_string.size() >= max ) {
                            send();
                        }
                    }
                } else {
                    send();
                }
                return c;
            }
            virtual std::streamsize xsputn( const char *s, std::streamsize n ) override {
                std::streamsize rc = buf->sputn( s, n ), last = 0, i = 0;
                for( ; i < n; ++i ) {
                    if( std::iscntrl( static_cast<unsigned char>( s[i] ) ) ) {
                        if( i == last + 1 ) { // Skip multiple empty lines
                            last = i;
                            continue;
                        }
                        const std::string sv( s + last, i - last );
                        last = i;
                        send( sv.c_str() );
                    }
                }
                std::string append( s + last, n - last );
                // Skip if only made of multiple newlines
                if( none_of( append.begin(), append.end(), []( unsigned char c ) {
                return std::iscntrl( c );
                } ) ) {
                    output_string.append( s + last, n - last );
                }
                if( output_string.size() >= max ) {
                    send();
                }
                return rc;
            }
            void send( const char *s = nullptr ) {
                if( s == nullptr ) {
                    ::OutputDebugStringA( output_string.c_str() );
                    output_string.clear();
                } else {
                    ::OutputDebugStringA( s );
                }
                buf->pubsync();
            }
            static constexpr std::streamsize max = 4096;
            std::string output_string{};
            std::streambuf *buf = nullptr;
        } buf;
};
#endif

// DebugFile OStream Wrapper                                        {{{2
// ---------------------------------------------------------------------

void ccb::internal::debug_split::DebugFile::deinit( repetition_folder &rep_folder )
{
    if( file && file.get() != &std::cerr ) {
        ::output_repetitions( *file, rep_folder );
        *file << "\n";
        *file << get_time() << " : Log shutdown.\n";
        *file << "-----------------------------------------\n\n";
    }
    file.reset();
#ifdef _WIN32
    underlying_file.reset();
#endif
}

std::ostream &ccb::internal::debug_split::DebugFile::get_file()
{
    return *file;
}

void ccb::internal::debug_split::DebugFile::init( DebugOutput output_mode,
        const cata_path &filename )
{
    std::shared_ptr<std::ostringstream> str_buffer = std::dynamic_pointer_cast<std::ostringstream>
        ( file );

    bool rename_failed = false;
    const cata_path oldfile = filename + ".prev";
    switch( output_mode ) {
        case DebugOutput::std_err:
            file = std::shared_ptr<std::ostream>( &std::cerr, null_deleter() );
            break;
        case DebugOutput::file: {
            this->filename = filename;
            // Continue with the old log file if it's smaller than 1 MiB
            namespace fs = std::filesystem;
            if( fs::exists( fs::path( filename ) )
                && fs::file_size( fs::path( filename ) ) >= 1024 * 1024 ) {
                std::error_code ec;
                fs::rename( fs::path( filename ), fs::path( oldfile ), ec );
                rename_failed = bool( ec );
            }
            file = std::make_shared<std::ofstream>(
                       filename.generic_u8string(), std::ios::out | std::ios::app );
        }
        break;
        default:
            std::cerr << "Unexpected debug output mode " << static_cast<int>( output_mode )
                      << std::endl;
            return;
    }
#ifdef _WIN32
    underlying_file = file;
    file = std::make_shared<OutputDebugStreamA>( underlying_file );
#endif
    *file << "\n\n-----------------------------------------\n";
    *file << get_time() << " : Starting log.";
    DebugLog( D_INFO, D_MAIN ) << "Cataclysm DDA version " << getVersionString();
    if( rename_failed ) {
        DebugLog( D_ERROR, DC_ALL ) << "Moving the previous log file to "
                                    << oldfile << " failed.\n"
                                    << "Check the file permissions.  This "
                                       "program will continue to use the "
                                       "previous log file.";
    }
    if( str_buffer && file ) {
        *file << str_buffer->str();
    }
}

void setupDebug( DebugOutput output_mode )
{
    int level = 0;

#if defined(DEBUG_INFO)
    level |= D_INFO;
#endif

#if defined(DEBUG_WARNING)
    level |= D_WARNING;
#endif

#if defined(DEBUG_ERROR)
    level |= D_ERROR;
#endif

#if defined(DEBUG_PEDANTIC_INFO)
    level |= D_PEDANTIC_INFO;
#endif

    if( level != 0 ) {
        limitDebugLevel( level );
    }

    int cl = 0;

#if defined(DEBUG_ENABLE_MAIN)
    cl |= D_MAIN;
#endif

#if defined(DEBUG_ENABLE_MAP)
    cl |= D_MAP;
#endif

#if defined(DEBUG_ENABLE_MAP_GEN)
    cl |= D_MAP_GEN;
#endif

#if defined(DEBUG_ENABLE_GAME)
    cl |= D_GAME;
#endif

    if( cl != 0 ) {
        limitDebugClass( cl );
    }

    auto &ls = ccb::internal::debug_split::logger_state();
    ccb::sim::OpaqueLock lock( ls.log_mutex );
    ls.debug_file.init( output_mode, PATH_INFO::debug() );
}

void deinitDebug()
{
    auto &ls = ccb::internal::debug_split::logger_state();
    ccb::sim::OpaqueLock lock( ls.log_mutex );
    ls.debug_file.deinit( ls.rep_folder );
}

// OStream Operators                                                {{{2
// ---------------------------------------------------------------------

static std::ostream &operator<<( std::ostream &out, DebugLevel lev )
{
    if( lev != DL_ALL ) {
        if( lev & D_INFO ) {
            out << "INFO ";
        }
        if( lev & D_WARNING ) {
            out << "WARNING ";
        }
        if( lev & D_ERROR ) {
            out << "ERROR ";
        }
        if( lev & D_PEDANTIC_INFO ) {
            out << "PEDANTIC ";
        }
    }
    return out;
}

static std::ostream &operator<<( std::ostream &out, DebugClass cl )
{
    if( cl != DC_ALL ) {
        if( cl & D_MAIN ) {
            out << "MAIN ";
        }
        if( cl & D_MAP ) {
            out << "MAP ";
        }
        if( cl & D_MAP_GEN ) {
            out << "MAP_GEN ";
        }
        if( cl & D_NPC ) {
            out << "NPC ";
        }
        if( cl & D_GAME ) {
            out << "GAME ";
        }
        if( cl & D_SDL ) {
            out << "SDL ";
        }
        if( cl & D_MMAP ) {
            out << "MMAP ";
        }
    }
    return out;
}

static void output_repetitions( std::ostream &out,
                                ccb::internal::debug_split::repetition_folder &rep_folder )
{
    // Need to complete the folding
    if( rep_folder.repeat_count > 0 ) {
        if( rep_folder.repeat_count > 1 ) {
            out << std::endl;
            out << "[ Previous repeated " << ( rep_folder.repeat_count - 1 ) << " times ]";
        }
        out << std::endl;
        out << rep_folder.m_time << " ";
        // repetition folding is only done through DebugLog( D_ERROR, D_MAIN )
        out << D_ERROR;
        out << ": ";
        out << rep_folder.m_filename << ":" << rep_folder.m_line << " [" << rep_folder.m_funcname << "] " <<
            rep_folder.m_text << std::flush;
        rep_folder.reset();
    }
}

std::ostream &DebugLog( DebugLevel lev, DebugClass cl )
{
    auto &ls = ccb::internal::debug_split::logger_state();
    if( lev & D_ERROR ) {
        ls.error_observed.store( true, std::memory_order_release );
    }

    ccb::sim::OpaqueLock lock( ls.log_mutex );
    // Error are always logged, they are important,
    // Messages from D_MAIN come from debugmsg and are equally important.
    if( ( ( lev & ls.debugLevel && cl & ls.debugClass ) || lev & D_ERROR || cl & D_MAIN ) &&
        ls.debug_file.file ) {
        std::ostream &out = ls.debug_file.get_file();

        output_repetitions( out, ls.rep_folder );

        out << std::endl;
        out << get_time() << " ";
        out << lev;
        if( cl != ls.debugClass ) {
            out << cl;
        }
        out << ": ";

        // Backtrace on error.
#if defined(BACKTRACE)
        time_t now = time( nullptr );
        if( lev == D_ERROR && now >= ls.next_backtrace ) {
            out << "(error message will follow backtrace)";
            debug_write_backtrace( out );
            time_t after = time( nullptr );
            // Cool down for 60s between backtrace emissions.
            ls.next_backtrace = after + 60;
            out << "Backtrace emission took " << after - now << " seconds." << std::endl;
            out << "(continued from above) " << lev << ": ";
        }
#endif

        out << std::flush;
        ccb::internal::debug_split::SynchronizedDebugStream &stream =
            ccb::internal::debug_split::thread_debug_stream_locked( ls );
        stream.clear();
        stream << std::unitbuf;
        return stream;
    }

    ccb::internal::debug_split::NullStream &null_stream =
        ccb::internal::debug_split::thread_null_stream_locked( ls );
    null_stream.clear();
    return null_stream;
}
