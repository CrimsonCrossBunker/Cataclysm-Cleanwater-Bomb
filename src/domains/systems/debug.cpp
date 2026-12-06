#include "domains/systems/debug.h"

#include <cctype>
// IWYU pragma: no_include <sys/errno.h>
#include <sys/stat.h>
// IWYU pragma: no_include <sys/unistd.h>
#include <clocale>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iomanip>
#include <iterator>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/get_version.h"
#include "domains/game/init.h"
#include "sim/prompts/gameplay_bridge_port.h"
#include "sim/session/frontend_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/path_info.h"
#include "domains/map/point.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/game/worldfactory.h"

#if !defined(_MSC_VER)
    #include <sys/time.h>
#endif

#if defined(_WIN32)
    #if 1 // HACK: Hack to prevent reordering of #include "platform_win.h" by IWYU
        #include "domains/systems/platform_win.h"
    #endif
#endif
#include "domains/systems/debug_split_internal.h"

#if (defined(DEBUG) || defined(_DEBUG)) && !defined(NDEBUG)
    static int debugLevel = DL_ALL;
    static int debugClass = DC_ALL;
#else
    static int debugLevel = D_ERROR;
    static int debugClass = D_MAIN;
#endif

/** Set to true when any error is logged. */
static bool error_observed = false;


bool debug_has_error_been_observed()
{
    return error_observed;
}

void debug_reset_error_observed()
{
    error_observed = false;
}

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

namespace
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
} // namespace

static time_info get_time() noexcept;

namespace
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
} // namespace

static repetition_folder rep_folder;
static void output_repetitions( std::ostream &out );


namespace ccb::internal::debug_split
{

bool record_or_fold_debugmsg( const char *filename, const char *line, const char *funcname,
                              const std::string &contextual_text )
{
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
    rep_folder.set_time();
}

} // namespace ccb::internal::debug_split

void limitDebugLevel( int level_bitmask )
{
    DebugLog( DL_ALL, DC_ALL ) << "Set debug level to: " << level_bitmask;
    debugLevel = level_bitmask;
}

void limitDebugClass( int class_bitmask )
{
    DebugLog( DL_ALL, DC_ALL ) << "Set debug class to: " << class_bitmask;
    debugClass = class_bitmask;
}

// Debug only                                                       {{{1
// ---------------------------------------------------------------------

// Debug Includes                                                   {{{2
// ---------------------------------------------------------------------

// Null OStream                                                     {{{2
// ---------------------------------------------------------------------

namespace
{
class NullStream : public std::ostream
{
    public:
        NullStream() : std::ostream( nullptr ) {}
        NullStream( const NullStream & ) = delete;
        NullStream( NullStream && ) = delete;
};
} // namespace

// DebugFile OStream Wrapper                                        {{{2
// ---------------------------------------------------------------------

#if defined(_WIN32)
static time_info get_time() noexcept
{
    SYSTEMTIME time {};

    GetLocalTime( &time );

    return time_info { static_cast<int>( time.wHour ), static_cast<int>( time.wMinute ),
                       static_cast<int>( time.wSecond ), static_cast<int>( time.wMilliseconds )
                     };
}
#else
static time_info get_time() noexcept
{
    timeval tv;
    gettimeofday( &tv, nullptr );

    const time_t tt      = time_t {tv.tv_sec};
    tm current;
    localtime_r( &tt, &current );

    return time_info { current.tm_hour, current.tm_min, current.tm_sec,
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

namespace
{
struct DebugFile {
    void init( DebugOutput, const cata_path &filename );
    void deinit();
    ~DebugFile() {
        deinit();
    }
    std::ostream &get_file();
    static DebugFile &instance() {
        static DebugFile instance;
        return instance;
    };
    // Using shared_ptr for the type-erased deleter support, not because
    // it needs to be shared.
    std::shared_ptr<std::ostream> file = std::make_shared<std::ostringstream>();
    cata_path filename;
};
} // namespace

// DebugFile OStream Wrapper                                        {{{2
// ---------------------------------------------------------------------

void DebugFile::deinit()
{
    if( file && file.get() != &std::cerr ) {
        output_repetitions( *file );
        *file << "\n";
        *file << get_time() << " : Log shutdown.\n";
        *file << "-----------------------------------------\n\n";
    }
    file.reset();
}

std::ostream &DebugFile::get_file()
{
    return *file;
}

void DebugFile::init( DebugOutput output_mode, const cata_path &filename )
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
    static auto keep_shared_ptr = file;
    file = std::make_shared<OutputDebugStreamA>( file );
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

    DebugFile::instance().init( output_mode, PATH_INFO::debug() );
}

void deinitDebug()
{
    DebugFile::instance().deinit();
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

void output_repetitions( std::ostream &out )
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
    if( lev & D_ERROR ) {
        error_observed = true;
    }

    // Error are always logged, they are important,
    // Messages from D_MAIN come from debugmsg and are equally important.
    if( ( lev & debugLevel && cl & debugClass ) || lev & D_ERROR || cl & D_MAIN ) {
        std::ostream &out = DebugFile::instance().get_file();

        output_repetitions( out );

        out << std::endl;
        out << get_time() << " ";
        out << lev;
        if( cl != debugClass ) {
            out << cl;
        }
        out << ": ";

        // Backtrace on error.
#if defined(BACKTRACE)
        // Push the first retrieved value back by a second so it won't match.
        static time_t next_backtrace = time( nullptr ) - 1;
        time_t now = time( nullptr );
        if( lev == D_ERROR && now >= next_backtrace ) {
            out << "(error message will follow backtrace)";
            debug_write_backtrace( out );
            time_t after = time( nullptr );
            // Cool down for 60s between backtrace emissions.
            next_backtrace = after + 60;
            out << "Backtrace emission took " << after - now << " seconds." << std::endl;
            out << "(continued from above) " << lev << ": ";
        }
#endif

        out << std::unitbuf; // flush writes immediately
        return out;
    }

    static NullStream null_stream;
    return null_stream;
}
