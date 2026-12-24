#include "domains/systems/debug.h"

// IWYU pragma: no_include <sys/errno.h>
#include <sys/stat.h>
// IWYU pragma: no_include <sys/unistd.h>
#include <atomic>
#include <cstdint>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/get_version.h"
#include "domains/game/init.h"
#include "sim/prompts/gameplay_bridge_port.h"
#include "sim/world/opaque_sync.h"
#include "domains/systems/options.h"
#include "domains/systems/path_info.h"
#include "domains/systems/translations.h"

#if !defined(_MSC_VER)
    #include <sys/time.h>
#endif

#if defined(_WIN32)
    #if 1 // HACK: Hack to prevent reordering of #include "platform_win.h" by IWYU
        #include "domains/systems/platform_win.h"
    #endif
#endif
#include "domains/systems/debug_internal.h"

namespace ccb::internal::debug_split
{

struct buffered_prompt_info {
    std::string filename;
    std::string line;
    std::string funcname;
    std::string text;
    bool forced;
};

struct worker_debugmsg_entry {
    const char *filename;
    const char *line;
    const char *funcname;
    std::string text;
};

struct DebugMessagesState {
    /** If true, debug messages will be captured,
     * used to test debugmsg calls in the unit tests
     */
    bool capturing = false;
    /** captured debug messages */
    std::string captured;
    std::set<std::string> ignored_messages;
    // debugmsg prompts that could not be shown immediately are buffered and replayed when stdscr is available
    std::vector<buffered_prompt_info> buffered_prompts;
    std::atomic<bool> debug_ui_screen_ready{ false };
    ccb::domains::systems::DevRecordDebugmsgFn dev_record_debugmsg_fn = nullptr;
    ccb::domains::systems::DevSuppressErrorPopupsFn dev_suppress_error_popups_fn = nullptr;
    std::atomic<std::uint64_t> total_debugmsg_count{ 0 };
    ccb::sim::OpaqueMutex worker_debugmsg_mutex;
    std::vector<worker_debugmsg_entry> worker_debugmsg_queue;
};

DebugProcessState::DebugProcessState()
    : messages( std::make_shared<DebugMessagesState>() ) {}

DebugProcessState::~DebugProcessState() = default;

DebugProcessState &process_state()
{
    static DebugProcessState state;
    return state;
}

static DebugMessagesState &messages_state()
{
    return *process_state().messages;
}

} // namespace ccb::internal::debug_split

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
    auto &ms = ccb::internal::debug_split::messages_state();
    ms.capturing = true;
    ms.captured.clear();
}

std::string capture_debugmsg::dmsg()
{
    auto &ms = ccb::internal::debug_split::messages_state();
    ms.capturing = false;
    return ms.captured;
}

capture_debugmsg::~capture_debugmsg()
{
    ccb::internal::debug_split::messages_state().capturing = false;
}

void ccb::domains::systems::set_debug_ui_screen_ready( const bool ready ) noexcept
{
    ccb::internal::debug_split::messages_state().debug_ui_screen_ready.store(
        ready, std::memory_order_relaxed );
}

bool ccb::domains::systems::is_debug_ui_screen_ready() noexcept
{
    return ccb::internal::debug_split::messages_state().debug_ui_screen_ready.load(
               std::memory_order_relaxed );
}

void ccb::domains::systems::show_lua_error_popup_if_interactive(
    const std::string &ignore_key, const std::string &source_label,
    const std::string &text )
{
    auto &ms = ccb::internal::debug_split::messages_state();
    if( ccb::sim::is_worker_thread() || test_mode || ms.capturing ) {
        return;
    }
    if( options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                           "NO_ERROR_POPUP" ) ) {
        return;
    }
    if( suppress_dev_error_popups() ) {
        return;
    }
    if( !ms.debug_ui_screen_ready.load( std::memory_order_relaxed ) ) {
        return;
    }
    if( ms.ignored_messages.count( ignore_key ) > 0 ) {
        return;
    }
    const std::string formatted_report =
        string_format(
            " LUA ERROR : %s\n\n"
            " SOURCE    : %s\n"
            " VERSION   : %s\n",
            text, source_label, getVersionString() );
    const std::string error_message =
        string_format(
            "\n\n %s\n"
            " -----------------------------------------------------------\n"
            "%s"
            " -----------------------------------------------------------\n"
            " %s\n",
            _( "A Lua mod error has occurred!  Written below is the error report:" ),
            formatted_report,
            _( "Open the debug console's Lua Errors tab for full history and filtering." ) );
    const std::string instructions =
        string_format(
            " %s\n %s\n"
#if defined(TILES)
            " %s\n"
#endif
            , _( "Press <color_white>space bar</color> to continue the game." )
            , _( "Press <color_white>I</color> (or <color_white>i</color>) to also ignore this particular message in the future." )
#if defined(TILES)
            , _( "Press <color_white>C</color> (or <color_white>c</color>) to copy this message to the clipboard." )
#endif
        );
    if( ccb::sim::prompts::show_debug_error_prompt_ui(
            formatted_report, error_message, instructions ) ) {
        ms.ignored_messages.insert( ignore_key );
    }
}

void ccb::domains::systems::register_dev_debug_hooks(
    const DevRecordDebugmsgFn record_fn, const DevSuppressErrorPopupsFn suppress_fn ) noexcept
{
    auto &ms = ccb::internal::debug_split::messages_state();
    ms.dev_record_debugmsg_fn = record_fn;
    ms.dev_suppress_error_popups_fn = suppress_fn;
}

void ccb::domains::systems::record_dev_debugmsg(
    const char *const filename, const char *const line, const char *const funcname,
    const std::string &text )
{
    if( const DevRecordDebugmsgFn fn =
            ccb::internal::debug_split::messages_state().dev_record_debugmsg_fn ) {
        fn( filename, line, funcname, text );
    }
}

bool ccb::domains::systems::suppress_dev_error_popups()
{
    if( const DevSuppressErrorPopupsFn fn =
            ccb::internal::debug_split::messages_state().dev_suppress_error_popups_fn ) {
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
    auto &ms = ccb::internal::debug_split::messages_state();
    cata_assert( ms.debug_ui_screen_ready.load( std::memory_order_relaxed ) );
    cata_assert( filename != nullptr );
    cata_assert( line != nullptr );
    cata_assert( funcname != nullptr );
    cata_assert( text != nullptr );

    std::string msg_key( filename );
    msg_key += line;

    if( !force && ms.ignored_messages.count( msg_key ) > 0 ) {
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
        ms.ignored_messages.insert( msg_key );
    }
}

void replay_buffered_debugmsg_prompts()
{
    auto &ms = ccb::internal::debug_split::messages_state();
    if( ms.buffered_prompts.empty() || !ms.debug_ui_screen_ready.load( std::memory_order_relaxed ) ) {
        return;
    }
    for( const ccb::internal::debug_split::buffered_prompt_info &prompt : ms.buffered_prompts ) {
        debug_error_prompt(
            prompt.filename.c_str(),
            prompt.line.c_str(),
            prompt.funcname.c_str(),
            prompt.text.c_str(),
            prompt.forced
        );
    }
    ms.buffered_prompts.clear();
}

namespace
{
std::vector<std::string> &thread_debug_error_sources()
{
    // Audited thread_local stack for active scoped_debug_error_source frames.
    thread_local std::vector<std::string> sources;
    return sources;
}
} // namespace

scoped_debug_error_source::scoped_debug_error_source( std::string source )
{
    if( !source.empty() ) {
        thread_debug_error_sources().push_back( std::move( source ) );
        active_ = true;
    }
}

scoped_debug_error_source::~scoped_debug_error_source()
{
    if( active_ ) {
        std::vector<std::string> &sources = thread_debug_error_sources();
        if( !sources.empty() ) {
            sources.pop_back();
        }
    }
}

std::string add_debug_error_source( const std::string &text )
{
    const std::vector<std::string> &sources = thread_debug_error_sources();
    if( sources.empty() ) {
        return text;
    }
    return text + "\n\n" + sources.back();
}

std::uint64_t debugmsg_count()
{
    return ccb::internal::debug_split::messages_state().total_debugmsg_count.load(
               std::memory_order_acquire );
}

void flush_worker_debugmsgs()
{
    auto &ms = ccb::internal::debug_split::messages_state();
    std::vector<ccb::internal::debug_split::worker_debugmsg_entry> pending;
    {
        ccb::sim::OpaqueLock lock( ms.worker_debugmsg_mutex );
        pending.swap( ms.worker_debugmsg_queue );
    }
    for( const ccb::internal::debug_split::worker_debugmsg_entry &entry : pending ) {
        realDebugmsg( entry.filename, entry.line, entry.funcname, entry.text );
    }
}

void realDebugmsg( const char *filename, const char *line, const char *funcname,
                   const std::string &text )
{
    cata_assert( filename != nullptr );
    cata_assert( line != nullptr );
    cata_assert( funcname != nullptr );
    auto &ms = ccb::internal::debug_split::messages_state();
    ms.total_debugmsg_count.fetch_add( 1, std::memory_order_relaxed );
    const std::string contextual_text = add_debug_error_source( text );

    if( ccb::sim::is_worker_thread() ) {
        ccb::sim::OpaqueLock lock( ms.worker_debugmsg_mutex );
        ms.worker_debugmsg_queue.push_back( { filename, line, funcname, contextual_text } );
        return;
    }

    bool excess_repetition = false;
    if( ms.capturing ) {
        ms.captured += contextual_text;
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

    if( !ms.debug_ui_screen_ready.load( std::memory_order_relaxed ) ) {
        ms.buffered_prompts.push_back( {filename, line, funcname, contextual_text, false } );
        if( excess_repetition ) {
            // prepend excessive error repetition to original text then prompt
            std::string rep_err =
                "Excessive error repetition detected.  Please file a bug report at https://github.com/CleverRaven/Cataclysm-DDA/issues\n            "
                + contextual_text;
            ms.buffered_prompts.push_back( {filename, line, funcname, rep_err, true } );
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
