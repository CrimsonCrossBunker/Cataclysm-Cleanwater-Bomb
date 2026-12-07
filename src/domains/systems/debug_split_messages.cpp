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
#include "sim/world/opaque_sync.h"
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

/** If true, debug messages will be captured,
 * used to test debugmsg calls in the unit tests
 */
static bool capturing = false;
/** сaptured debug messages */
static std::string captured;

/**
 * Class for capturing debugmsg,
 * used by capture_debugmsg_during.
 */
namespace
{
class capture_debugmsg
{
    public:
        capture_debugmsg();
        std::string dmsg();
        ~capture_debugmsg();
};
} // namespace

std::string capture_debugmsg_during( const std::function<void()> &func )
{
    capture_debugmsg capture;
    func();
    return capture.dmsg();
}

capture_debugmsg::capture_debugmsg()
{
    capturing = true;
    captured.clear();
}

std::string capture_debugmsg::dmsg()
{
    capturing = false;
    return captured;
}

capture_debugmsg::~capture_debugmsg()
{
    capturing = false;
}

namespace
{
struct buffered_prompt_info {
    std::string filename;
    std::string line;
    std::string funcname;
    std::string text;
    bool forced;
};
} // namespace

namespace
{

std::set<std::string> ignored_messages;

} // namespace

// debugmsg prompts that could not be shown immediately are buffered and replayed when stdscr is available
// need to use method here to ensure `buffered_prompts` vector is initialized single time
static std::vector<buffered_prompt_info> &buffered_prompts()
{
    static std::vector<buffered_prompt_info> buffered_prompts;
    return buffered_prompts;
}

namespace
{
std::atomic<bool> g_debug_ui_screen_ready{ false };
ccb::domains::systems::DevRecordDebugmsgFn &dev_record_debugmsg_fn_slot() noexcept
{
    static ccb::domains::systems::DevRecordDebugmsgFn fn = nullptr;
    return fn;
}
ccb::domains::systems::DevSuppressErrorPopupsFn &dev_suppress_error_popups_fn_slot() noexcept
{
    static ccb::domains::systems::DevSuppressErrorPopupsFn fn = nullptr;
    return fn;
}
} // namespace

void ccb::domains::systems::set_debug_ui_screen_ready( const bool ready ) noexcept
{
    g_debug_ui_screen_ready.store( ready, std::memory_order_relaxed );
}

void ccb::domains::systems::register_dev_debug_hooks(
    const DevRecordDebugmsgFn record_fn, const DevSuppressErrorPopupsFn suppress_fn ) noexcept
{
    dev_record_debugmsg_fn_slot() = record_fn;
    dev_suppress_error_popups_fn_slot() = suppress_fn;
}

void ccb::domains::systems::record_dev_debugmsg(
    const char *const filename, const char *const line, const char *const funcname,
    const std::string &text )
{
    if( const DevRecordDebugmsgFn fn = dev_record_debugmsg_fn_slot() ) {
        fn( filename, line, funcname, text );
    }
}

bool ccb::domains::systems::suppress_dev_error_popups()
{
    if( const DevSuppressErrorPopupsFn fn = dev_suppress_error_popups_fn_slot() ) {
        return fn();
    }
    return false;
}

static void debug_error_prompt(
    const char *filename,
    const char *line,
    const char *funcname,
    const char *text,
    bool force )
{
    cata_assert( g_debug_ui_screen_ready.load( std::memory_order_relaxed ) );
    cata_assert( filename != nullptr );
    cata_assert( line != nullptr );
    cata_assert( funcname != nullptr );
    cata_assert( text != nullptr );

    std::string msg_key( filename );
    msg_key += line;

    if( !force && ignored_messages.count( msg_key ) > 0 ) {
        return;
    }

    std::string formatted_report =
        string_format( // developer-facing error report. INTENTIONALLY UNTRANSLATED!
            " DEBUG : %s\n\n"
            " REPORTING FUNCTION : %s\n"
            " C++ SOURCE FILE    : %s\n"
            " LINE               : %s\n"
            " VERSION            : %s\n",
            text, funcname, filename, line, getVersionString()
        );

#if defined(BACKTRACE)
    std::string backtrace_instructions =
        string_format(
            _( "See %s for a full stack backtrace" ),
            PATH_INFO::debug()
        );
#endif

    const std::string error_message = string_format(
                                          "\n\n" // Looks nicer with some space
                                          " %s\n" // translated user string: error notification
                                          " -----------------------------------------------------------\n"
                                          "%s"
                                          " -----------------------------------------------------------\n"
#if defined(BACKTRACE)
                                          " %s\n" // translated user string: where to find backtrace
#endif
                                          , _( "An error has occurred!  Written below is the error report:" ),
                                          formatted_report
#if defined(BACKTRACE)
                                          , backtrace_instructions
#endif
                                      );
    const std::string instructions = string_format(
                                         " %s\n" // translated user string: space to continue
                                         " %s\n" // translated user string: ignore key
#if defined(TILES)
                                         " %s\n" // translated user string: copy
#endif // TILES
                                         , _( "Press <color_white>space bar</color> to continue the game." )
                                         , _( "Press <color_white>I</color> (or <color_white>i</color>) to also ignore this particular message in the future." )
#if defined(TILES)
                                         , _( "Press <color_white>C</color> (or <color_white>c</color>) to copy this message to the clipboard." )
#endif // TILES
                                     );
    if( ccb::sim::prompts::show_debug_error_prompt_ui(
            formatted_report, error_message, instructions ) ) {
        ignored_messages.insert( msg_key );
    }
}

void replay_buffered_debugmsg_prompts()
{
    if( buffered_prompts().empty() || !g_debug_ui_screen_ready.load( std::memory_order_relaxed ) ) {
        return;
    }
    for( const buffered_prompt_info &prompt : buffered_prompts() ) {
        debug_error_prompt(
            prompt.filename.c_str(),
            prompt.line.c_str(),
            prompt.funcname.c_str(),
            prompt.text.c_str(),
            prompt.forced
        );
    }
    buffered_prompts().clear();
}

namespace
{
struct debug_error_source_registry {
    ccb::sim::OpaqueMutex mutex;
    std::unordered_map<std::uint64_t, std::vector<std::string>> by_thread;
};

debug_error_source_registry &error_source_registry()
{
    static debug_error_source_registry registry;
    return registry;
}
} // namespace

scoped_debug_error_source::scoped_debug_error_source( std::string source )
{
    if( !source.empty() ) {
        debug_error_source_registry &reg = error_source_registry();
        ccb::sim::OpaqueLock lock( reg.mutex );
        reg.by_thread[ccb::sim::current_thread_token()].push_back( std::move( source ) );
        active_ = true;
    }
}

scoped_debug_error_source::~scoped_debug_error_source()
{
    if( active_ ) {
        debug_error_source_registry &reg = error_source_registry();
        ccb::sim::OpaqueLock lock( reg.mutex );
        const auto it = reg.by_thread.find( ccb::sim::current_thread_token() );
        if( it != reg.by_thread.end() ) {
            if( !it->second.empty() ) {
                it->second.pop_back();
            }
            if( it->second.empty() ) {
                reg.by_thread.erase( it );
            }
        }
    }
}

std::string add_debug_error_source( const std::string &text )
{
    debug_error_source_registry &reg = error_source_registry();
    ccb::sim::OpaqueLock lock( reg.mutex );
    const auto it = reg.by_thread.find( ccb::sim::current_thread_token() );
    if( it == reg.by_thread.end() || it->second.empty() ) {
        return text;
    }
    return text + "\n\n" + it->second.back();
}

static std::atomic<std::uint64_t> total_debugmsg_count{ 0 };

namespace
{
struct worker_debugmsg_entry {
    const char *filename;
    const char *line;
    const char *funcname;
    std::string text;
};

ccb::sim::OpaqueMutex &worker_debugmsg_mutex()
{
    static ccb::sim::OpaqueMutex mutex;
    return mutex;
}

std::vector<worker_debugmsg_entry> &worker_debugmsg_queue()
{
    static std::vector<worker_debugmsg_entry> entries;
    return entries;
}
} // namespace

std::uint64_t debugmsg_count()
{
    return total_debugmsg_count.load( std::memory_order_acquire );
}

void flush_worker_debugmsgs()
{
    std::vector<worker_debugmsg_entry> pending;
    {
        ccb::sim::OpaqueLock lock( worker_debugmsg_mutex() );
        pending.swap( worker_debugmsg_queue() );
    }
    for( const worker_debugmsg_entry &entry : pending ) {
        realDebugmsg( entry.filename, entry.line, entry.funcname, entry.text );
    }
}

void realDebugmsg( const char *filename, const char *line, const char *funcname,
                   const std::string &text )
{
    cata_assert( filename != nullptr );
    cata_assert( line != nullptr );
    cata_assert( funcname != nullptr );
    total_debugmsg_count.fetch_add( 1, std::memory_order_relaxed );
    const std::string contextual_text = add_debug_error_source( text );

    if( ccb::sim::is_worker_thread() ) {
        ccb::sim::OpaqueLock lock( worker_debugmsg_mutex() );
        worker_debugmsg_queue().push_back( { filename, line, funcname, contextual_text } );
        return;
    }

    bool excess_repetition = false;
    if( capturing ) {
        captured += contextual_text;
    } else {

        excess_repetition = ccb::internal::debug_split::record_or_fold_debugmsg(
                                filename, line, funcname, contextual_text );
        ccb::domains::systems::record_dev_debugmsg( filename, line, funcname, contextual_text );
    }

    if( test_mode ) {
        return;
    }

    // Enable the following to step in debug messages with a debugger
#if 0
    if( isDebuggerActive() ) {
#if defined(_WIN32)
        DebugBreak();
        return;
#elif defined( __linux__ )
        raise( SIGTRAP );
        return;
#endif
    }
#endif //
    if( options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                           "NO_ERROR_POPUP" ) ) {
        return;
    }
    if( ccb::domains::systems::suppress_dev_error_popups() ) {
        return;
    }

    // Show excessive repetition prompt once per excessive set

    if( !g_debug_ui_screen_ready.load( std::memory_order_relaxed ) ) {
        buffered_prompts().push_back( {filename, line, funcname, contextual_text, false } );
        if( excess_repetition ) {
            // prepend excessive error repetition to original text then prompt
            std::string rep_err =
                "Excessive error repetition detected.  Please file a bug report at https://github.com/CleverRaven/Cataclysm-DDA/issues\n            "
                + contextual_text;
            buffered_prompts().push_back( {filename, line, funcname, rep_err, true } );
        }
        return;
    }

    debug_error_prompt( filename, line, funcname, contextual_text.c_str(), false );

    if( excess_repetition ) {
        // prepend excessive error repetition to original text then prompt
        std::string rep_err =
            "Excessive error repetition detected.  Please file a bug report at https://github.com/CleverRaven/Cataclysm-DDA/issues\n            "
            + contextual_text;
        debug_error_prompt( filename, line, funcname, rep_err.c_str(), true );
        // Do not count this prompt when considering repetition folding
        // Might look weird in the log if the repetitions end exactly after this prompt is displayed.
        ccb::internal::debug_split::refresh_repetition_timer();

    }
}
