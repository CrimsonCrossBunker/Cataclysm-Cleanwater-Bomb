/* Main Loop for cataclysm
 * Linux only I guess
 * But maybe not
 * Who knows
 */

// KG: Yes, the above is inaccurate now. It's also a poem, it stays.

// IWYU pragma: no_include <sys/signal.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>
#include <thread>
#if defined(_WIN32)
    #include "core/cata_allocator.h"
    #include "domains/systems/platform_win.h"
#else
    #include <csignal>
#endif

#include <flatbuffers/util.h>

#include "domains/systems/cached_options.h"
#include "avatar.h"
#include "domains/systems/calendar.h"
#include "core/cata_allocator.h"
#if defined(TILES) || defined(SDL_SOUND)
    #include "sdl/sdl_allocator.h"
#endif
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/android_hud.h"
    #include "legacy_frontends/menus/android_storage.h"
    #include "core/android_ui_mode.h"
#endif
#include "domains/systems/color.h"
#include "domains/systems/compatibility.h"
#include "domains/systems/coordinates.h"
#include "domains/savegame/async_save_writer.h"
#include "legacy_frontends/input/pending_teleport.h"
#include "session/async_save_writer_backend.h"
#include "domains/systems/crash.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "session/dev_bridge.h"
#include "domains/game/do_turn.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/filesystem.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/systems/game_constants.h"
#include "legacy_frontends/menus/game_ui.h"
#include "domains/systems/get_version.h"
#include "domains/systems/help.h"
#include "domains/game/init.h"
#include "legacy_frontends/input/input.h"
#include "session/input_replay.h"
#include "session/multiplayer/mp_world_session.h"
#include "session/sim_thread_runner.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/session/viewport_presentation_port.h"
#if defined(TILES)
    #include "legacy_frontends/menus/ui_manager.h"
    #include "legacy_frontends/sdl/frame_clock.h"
    #include "legacy_frontends/sdl/frame_profiler.h"
#endif
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/legacy_prompt_ports.h"
#include "legacy_frontends/menus/main_menu.h"
#include "legacy_frontends/tileset_bridge.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapsharing.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/options.h"
#include "domains/systems/ordered_static_globals.h"
#include "legacy_frontends/output.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "domains/systems/system_locale.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/game/worldfactory.h"
#define MP_ENABLED
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_client_conn.h"
#if defined(MACOSX) || defined(__CYGWIN__)
    #include <unistd.h> // getpid()
#endif

#if defined(EMSCRIPTEN)
    #include <emscripten.h>
#endif

#if defined(PREFIX)
    #undef PREFIX
    #include "prefix.h"
#endif

#if defined(TILES) || defined(SDL_SOUND)
    #include "legacy_frontends/sdl/sdl_version_wrappers.h"
#endif
#if defined(TILES)
    #include "legacy_frontends/sdl/sdltiles.h"
#endif

#if defined(__ANDROID__)
#include <android/log.h>
#include <unistd.h>
#include "legacy_frontends/sdl/sdl_wrappers.h" // for GetAndroidExternalStoragePath(), SDL_main

// Taken from: https://codelab.wordpress.com/2014/11/03/how-to-use-standard-output-streams-for-logging-in-android-apps/
// Force Android standard output to adb logcat output

static int pfd[2];
static pthread_t thr;
static const char *tag = "cdda";

static void *thread_func( void * )
{
    ssize_t rdsz;
    char buf[128];
    for( ;; ) {
        if( ( ( rdsz = read( pfd[0], buf, sizeof buf - 1 ) ) > 0 ) ) {
            if( buf[rdsz - 1] == '\n' ) {
                --rdsz;
            }
            buf[rdsz] = 0;  /* add null-terminator */
            __android_log_write( ANDROID_LOG_DEBUG, tag, buf );
        }
    }
    return 0;
}

int start_logger( const char *app_name )
{
    tag = app_name;

    /* make stdout line-buffered and stderr unbuffered */
    setvbuf( stdout, 0, _IOLBF, 0 );
    setvbuf( stderr, 0, _IONBF, 0 );

    /* create the pipe and redirect stdout and stderr */
    pipe( pfd );
    dup2( pfd[1], 1 );
    dup2( pfd[1], 2 );

    /* spawn the logging thread */
    if( pthread_create( &thr, 0, thread_func, 0 ) == -1 ) {
        return -1;
    }
    pthread_detach( thr );
    return 0;
}

#endif //__ANDROID__

namespace
{

#if defined(_WIN32) and defined(TILES)
    // Used only if AttachConsole() works
    FILE *CONOUT;
#endif
[[noreturn]] void close_game( int exit_status )
{
#if !defined(_WIN32)
    ( void )std::signal( SIGINT, SIG_DFL );
#endif
    if( g ) {
        cata_mp::mp_on_world_exit();
        if( !ccb::domains::savegame::flush_async_saves( &g->runtime() ) ) {
            DebugLog( D_ERROR, D_MAIN ) << "Failed to flush pending async saves during shutdown.";
        }
    }
    // exit() below runs static destructors without unwinding main()'s stack,
    // so the json_member_reporting_guard RAII object never fires. Disable the
    // report here so leftover deferred JsonObjects don't crash in DebugLog
    // during static destruction.
    dev_bridge::stop();
    Json::globally_report_unvisited_members( false );
    if( g ) {
        overmap_buffer.clear();
        MAPBUFFER.clear();
    }
    deinitDebug();

    // Flush & close any open input replay log before the process tears down.
    input_replay::finish();

    g.reset();
    json_loader::clear_caches();

    ccb::legacy_frontends::menus::shutdown_curses_interface_bridge();

#if defined(__ANDROID__)
    // Avoid capturing SIGABRT on exit on Android in crash report
    // Can be removed once the SIGABRT on exit problem is fixed
    signal( SIGABRT, SIG_DFL );
#endif

    ccb::legacy_frontends::menus::reset_imgui_client_bridge();
    exit( exit_status );
}

void exit_handler( int s )
{
    // A signal or an early exit is not successful replay completion. In
    // particular, do not consume recorded inputs in an interruption dialog.
    if( input_replay::is_replaying() ) {
        close_game( EXIT_FAILURE );
    }
    const int old_timeout = inp_mngr.get_timeout();
    inp_mngr.reset_timeout();
    if( s != 2 || ccb::legacy_frontends::menus::confirm_yn(
            "main::exit_handler", _( "Really Quit?  All unsaved changes will be lost." ) ) ) {
        close_game( EXIT_SUCCESS );
    }
    inp_mngr.set_timeout( old_timeout );
    ccb::legacy_frontends::menus::refresh_frontend_invalidated_bridge();
}

struct arg_handler {
    //! Handler function to be invoked when this argument is encountered. The handler will be
    //! called with the number of parameters after the flag was encountered, along with the array
    //! of following parameters. It must return an integer indicating how many parameters were
    //! consumed by the call or -1 to indicate that a required argument was missing.
    using handler_method = std::function<int ( int, const char ** )>;

    std::string_view flag;  //!< The commandline parameter to handle (e.g., "--seed").
    std::string_view param_documentation;  //!< Human readable description of this arguments parameter.
    std::string_view documentation;  //!< Human readable documentation for this argument.
    std::string_view help_group; //!< Section of the help message in which to include this argument.
    int num_args; //!< How many further arguments are expected for this parameter (usually 0 or 1).
    handler_method handler;  //!< The callback to be invoked when this argument is encountered.
};

template<typename FirstPassArgs, typename SecondPassArgs>
void printHelpMessage( const FirstPassArgs &first_pass_arguments,
                       const SecondPassArgs &second_pass_arguments )
{
    // Group all arguments by help_group.
    std::multimap<std::string, const arg_handler *> help_map;
    for( const arg_handler &handler : first_pass_arguments ) {
        help_map.emplace( handler.help_group, &handler );
    }
    for( const arg_handler &handler : second_pass_arguments ) {
        help_map.emplace( handler.help_group, &handler );
    }

    std::cout << "Command line parameters:\n";
    std::string current_help_group;
    for( std::pair<const std::string, const arg_handler *> &help_entry : help_map ) {
        if( help_entry.first != current_help_group ) {
            current_help_group = help_entry.first;
            std::cout << "\n" << current_help_group << "\n";
        }

        const arg_handler *handler = help_entry.second;
        std::cout << handler->flag << " " << handler->param_documentation;
        if( !handler->documentation.empty() ) {
            std::cout << "\n    " << handler->documentation << "\n";
        }
    }
    std::cout << std::endl;
}

/**
 * Displays current application version and compile options values
 */
void printVersionMessage()
{
#if defined(TILES)
    const bool hasTiles = true;
#else
    const bool hasTiles = false;
#endif

#if defined(SDL_SOUND)
    const bool hasSound = true;
#else
    const bool hasSound = false;
#endif

    printf( "Cataclysm: Cleanwater Bomb %s\n\n"
            "%ctiles, %csound\n\n"
            "data dir: %s\nuser dir: %s\n",
            getVersionString(),
            hasTiles ? '+' : '-',
            hasSound ? '+' : '-',
            PATH_INFO::datadir().c_str(),
            PATH_INFO::user_dir().c_str() );
}

void process_args( const char **argv, int argc, const std::vector<arg_handler> &arg_handlers )
{
    while( argc ) {
        bool arg_handled = false;
        for( const arg_handler &handler : arg_handlers ) {
            if( handler.flag == argv[0] ) {
                argc--;
                argv++;
                if( argc < handler.num_args ) {
                    std::cout << "Missing expected argument to command line parameter " << handler.flag << std::endl;
                    std::exit( 1 );
                }
                int args_consumed = handler.handler( argc, argv );
                if( args_consumed < 0 ) {
                    printf( "Failed parsing parameter '%s'\n", *( argv - 1 ) );
                    std::exit( 1 );
                }
                argc -= args_consumed;
                argv += args_consumed;
                arg_handled = true;
                break;
            }
        }
        // Skip other options.
        if( !arg_handled ) {
            --argc;
            ++argv;
        }
    }
}

struct cli_opts {
    int seed = time( nullptr );
    bool verifyexit = false;
    bool noverify = false;
    bool check_mods = false;
    std::string mod_catalog;
    std::vector<std::string> opts;
    std::string world;
    bool disable_ascii_art = false;
    std::string replay_record;
    std::string replay_play;
    std::string replay_report;
    bool server_mode = false;
    bool host_mode = false;
    bool client_mode = false;
    std::optional<int> host_players;
    std::string client_host;
    std::uint16_t client_port = 8080;
    std::string client_name;
    std::string server_password;
    std::string dev_bridge_bind;
    std::string dev_bridge_info;
    std::string dev_bridge_token;
};

void append_first_pass_core_arguments( cli_opts &result, std::vector<arg_handler> &out )
{
    constexpr std::string_view section_default;
    const std::vector<arg_handler> core_args = {{
            {
                "--seed", "<string of letters and or numbers>",
                "Sets the random number generator's seed value",
                section_default, 1,
                [&result]( int, const char **params ) -> int {
                    const unsigned char *hash_input = reinterpret_cast<const unsigned char *>( params[0] );
                    result.seed = djb2_hash( hash_input );
                    return 1;
                }
            },
            {
                "--jsonverify", {}, "Checks the CDDA json files and exits",
                section_default, 0,
                [&result]( int, const char ** ) -> int {
                    result.verifyexit = true;
                    test_mode = true;
                    return 0;
                }
            },
            {
                "--check-mods", "[mod…]",
                "Checks Mod data and, in Lua-enabled builds, top-level Lua scripts, then exits",
                section_default, 1,
                [&result]( int n, const char **params ) -> int {
                    result.check_mods = true;
                    test_mode = true;
                    for( int i = 0; i < n; ++i )
                    {
                        result.opts.emplace_back( params[ i ] );
                    }
                    return 0;
                }
            },
            {
                "--mod-catalog", "<path>",
                "Writes discovered JSON and Lua Mod metadata to a file and exits",
                section_default, 1,
                [&result]( int, const char **params ) -> int {
                    result.mod_catalog = params[0];
                    test_mode = true;
                    return 1;
                }
            },
            {
                "--noverify", {}, "Skips JSON verification",
                section_default, 0,
                [&result]( int, const char ** ) -> int {
                    result.noverify = true;
                    return 0;
                }
            },
            {
                "--replay-record", "<path>",
                "Record the input event stream to <path> for deterministic replay",
                section_default, 1,
                [&result]( int, const char **params ) -> int {
                    result.replay_record = params[0];
                    return 1;
                }
            },
            {
                "--replay-play", "<path>",
                "Replay a previously recorded input event stream from <path>",
                section_default, 1,
                [&result]( int, const char **params ) -> int {
                    result.replay_play = params[0];
                    return 1;
                }
            },
            {
                "--replay-report", "<path>",
                "Write replay completion and per-turn timings to a JSON file",
                section_default, 1,
                [&result]( int, const char **params ) -> int {
                    result.replay_report = params[0];
                    return 1;
                }
            },
            {
                "--world", "<name>", "Load world",
                section_default, 1,
                [&result]( int, const char **params ) -> int {
                    result.world = params[0];
                    return 1;
                }
            }
        }
    };
    out.insert( out.end(), core_args.begin(), core_args.end() );
}

void append_first_pass_sharing_and_paths( cli_opts &result, std::vector<arg_handler> &out )
{
    constexpr std::string_view section_default;
    constexpr std::string_view section_map_sharing = "Map sharing";
    constexpr std::string_view section_user_directory = "User directories";
    constexpr std::string_view section_accessibility = "Accessibility";
    const std::vector<arg_handler> extra_args = {{
            {
                "--dev-bridge", "<host:port>",
                "Start the loopback-only AI dev bridge RPC server on <host:port>",
                section_default, 1,
                [&result]( int, const char **params ) -> int {
                    result.dev_bridge_bind = params[0];
                    return 1;
                }
            },
            {
                "--dev-bridge-info", "<path>",
                "Write the active dev bridge host, port, token, and PID as JSON to <path>",
                section_default, 1,
                [&result]( int, const char **params ) -> int {
                    result.dev_bridge_info = params[0];
                    return 1;
                }
            },
            {
                "--dev-bridge-token", "<token>",
                "Use an explicit auth token for --dev-bridge instead of generating one",
                section_default, 1,
                [&result]( int, const char **params ) -> int {
                    result.dev_bridge_token = params[0];
                    return 1;
                }
            },
            {
                "--basepath", "<path>", "Base path for all game data subdirectories",
                section_default, 1,
                []( int, const char **params )
                {
                    PATH_INFO::init_base_path( params[0] );
                    PATH_INFO::set_standard_filenames();
                    return 1;
                }
            },
            {
                "--shared", {}, "Activates the map-sharing mode",
                section_map_sharing, 0,
                []( int, const char ** ) -> int {
                    MAP_SHARING::setSharing( true );
                    MAP_SHARING::setCompetitive( true );
                    MAP_SHARING::setWorldmenu( false );
                    return 0;
                }
            },
            {
                "--username", "<name>",
                "Instructs map-sharing code to use this name for your character.",
                section_map_sharing, 1,
                []( int, const char **params ) -> int {
                    MAP_SHARING::setUsername( params[0] );
                    return 1;
                }
            },
            {
                "--addadmin", "<username>",
                "Instructs map-sharing code to use this name for your character and give you "
                "access to the cheat functions.",
                section_map_sharing, 1,
                []( int, const char **params ) -> int {
                    MAP_SHARING::addAdmin( params[0] );
                    return 1;
                }
            },
            {
                "--adddebugger", "<username>",
                "Informs map-sharing code that you're running inside a debugger",
                section_map_sharing, 1,
                []( int, const char **params ) -> int {
                    MAP_SHARING::addDebugger( params[0] );
                    return 1;
                }
            },
            {
                "--competitive", {},
                "Instructs map-sharing code to disable access to the in-game cheat functions",
                section_map_sharing, 0,
                []( int, const char ** ) -> int {
                    MAP_SHARING::setCompetitive( true );
                    return 0;
                }
            },
            {
                "--userdir", "<path>",
                // NOLINTNEXTLINE(cata-text-style): the dot is not a period
                "Base path for user-overrides to files from the ./data directory and named below",
                section_user_directory, 1,
                []( int, const char **params ) -> int {
                    PATH_INFO::init_user_dir( params[0] );
                    PATH_INFO::set_standard_filenames();
                    return 1;
                }
            },
            {
                "--disable-ascii-art", {},
                "Disable aesthetic ascii art in menus and descriptions.",
                section_accessibility, 0,
                [&result]( int, const char ** ) -> int {
                    result.disable_ascii_art = true;
                    return 0;
                }
            }
        }
    };
    out.insert( out.end(), extra_args.begin(), extra_args.end() );
}

std::vector<arg_handler> build_second_pass_dir_arguments()
{
    constexpr std::string_view section_map_sharing = "Map sharing";
    constexpr std::string_view section_user_directory = "User directories";
    return {{
            {
                "--worldmenu", {}, "Enables the world menu in the map-sharing code",
                section_map_sharing, 0,
                []( int, const char ** ) -> int {
                    MAP_SHARING::setWorldmenu( true );
                    return true;
                }
            },
            {
                "--datadir", "<directory name>",
                "Sub directory from which game data is loaded",
                {}, 1,
                []( int, const char **params ) -> int {
                    PATH_INFO::set_datadir( params[0] );
                    return 1;
                }
            },
            {
                "--savedir", "<directory name>", "Subdirectory for game saves",
                section_user_directory, 1,
                []( int, const char **params ) -> int {
                    PATH_INFO::set_savedir( params[0] );
                    return 1;
                }
            },
            {
                "--configdir", "<directory name>", "Subdirectory for game configuration",
                section_user_directory, 1,
                []( int, const char **params ) -> int {
                    PATH_INFO::set_config_dir( params[0] );
                    return 1;
                }
            },
            {
                "--memorialdir", "<directory name>", "Subdirectory for memorials",
                section_user_directory, 1,
                []( int, const char **params ) -> int {
                    PATH_INFO::set_memorialdir( params[0] );
                    return 1;
                }
            },
            {
                "--optionfile", "<filename>",
                "Name of the options file within the configdir",
                section_user_directory, 1,
                []( int, const char **params ) -> int {
                    PATH_INFO::set_options( params[0] );
                    return 1;
                }
            },
            {
                "--keymapfile", "<filename>",
                "Name of the keymap file within the configdir",
                section_user_directory, 1,
                []( int, const char **params ) -> int {
                    PATH_INFO::set_keymap( params[0] );
                    return 1;
                }
            },
            {
                "--autopickupfile", "<filename>",
                "Name of the autopickup options file within the configdir",
                {}, 1,
                []( int, const char **params ) -> int {
                    PATH_INFO::set_autopickup( params[0] );
                    return 1;
                }
            },
            {
                "--motdfile", "<filename>",
                "Name of the message of the day file within the motd directory",
                {}, 1,
                []( int, const char **params ) -> int {
                    PATH_INFO::set_motd( params[0] );
                    return 1;
                }
            }
        }
    };
}

void append_second_pass_mp_arguments( cli_opts &result, std::vector<arg_handler> &out )
{
    constexpr std::string_view section_default;
    const std::vector<arg_handler> mp_args = {{
            {
                "--server", {}, "Run as dedicated headless multiplayer server",
                section_default, 0,
                [&result]( int, const char ** ) -> int {
                    result.server_mode = true;
                    return 0;
                }
            },
            {
                "--host", {}, "Host a multiplayer session (listen server)",
                section_default, 0,
                [&result]( int, const char ** ) -> int {
                    result.host_mode = true;
                    return 0;
                }
            },
            {
                "--host-players", "<count>",
                "Listen-server capacity including the host (2–32, default 4)",
                section_default, 1,
                [&result]( int, const char **params ) -> int {
                    const char *const end = params[0] + std::strlen( params[0] );
                    int players = 0;
                    const std::from_chars_result parsed = std::from_chars( params[0], end, players );
                    if( parsed.ec != std::errc() || parsed.ptr != end ||
                        !cata_mp::valid_room_size( players ) )
                    {
                        return -1;
                    }
                    result.host_players = players;
                    return 1;
                }
            },
            {
                "--port", "<port>",
                "UDP port for multiplayer server (default 8080)",
                section_default, 1,
                [&result]( int, const char **params ) -> int {
                    result.client_port = static_cast<uint16_t>( std::stoi( params[0] ) );
                    return 1;
                }
            },
            {
                "--password", "<string>", "Password for multiplayer server",
                section_default, 1,
                [&result]( int, const char **params ) -> int {
                    result.server_password = params[0];
                    return 1;
                }
            },
            {
                "--client", "<host:port>", "Connect to multiplayer server as client",
                section_default, 1,
                [&result]( int, const char **params ) -> int {
                    result.client_mode = true;
                    const std::string arg = params[0];
                    const std::string::size_type colon = arg.rfind( ':' );
                    if( colon != std::string::npos )
                    {
                        result.client_host = arg.substr( 0, colon );
                        result.client_port = static_cast<uint16_t>( std::stoi( arg.substr( colon + 1 ) ) );
                    } else
                    {
                        result.client_host = arg;
                    }
                    return 1;
                }
            }
        }
    };
    out.insert( out.end(), mp_args.begin(), mp_args.end() );
}

cli_opts parse_commandline( int argc, const char **argv )
{
    cli_opts result;

    std::vector<arg_handler> first_pass_arguments;
    append_first_pass_core_arguments( result, first_pass_arguments );
    append_first_pass_sharing_and_paths( result, first_pass_arguments );

    // The following arguments are dependent on one or more of the previous flags and are run
    // in a second pass.
    std::vector<arg_handler> second_pass_arguments = build_second_pass_dir_arguments();
    append_second_pass_mp_arguments( result, second_pass_arguments );

    if( std::count( argv, argv + argc, std::string( "--help" ) ) ) {
        printHelpMessage( first_pass_arguments, second_pass_arguments );
        std::exit( 0 );
    }

    if( std::count( argv, argv + argc, std::string( "--version" ) ) ) {
        printVersionMessage();
        std::exit( 0 );
    }

    // skip program name
    --argc;
    ++argv;

    process_args( argv, argc, first_pass_arguments );
    process_args( argv, argc, second_pass_arguments );
    if( result.host_players && ( !result.host_mode || result.client_mode || result.server_mode ) ) {
        std::cerr << "--host-players requires --host.\n";
        std::exit( EXIT_FAILURE );
    }

    return result;
}

bool assure_essential_dirs_exist()
{
    using namespace PATH_INFO;
    std::vector<std::string> essential_paths{
        config_dir(),
        savedir(),
        templatedir(),
        user_font(),
        user_sound().get_unrelative_path().u8string(),
        user_gfx().get_unrelative_path().u8string()
    };
    for( const std::string &path : essential_paths ) {
        if( !assure_dir_exist( path ) ) {
            ccb::legacy_frontends::menus::notify_popup(
                "main::make_dir_failed",
                string_format( _( "Unable to make directory \"%s\".  Check permissions." ), path ) );
            return false;
        }
    }
    return true;
}


}  // namespace

#if defined(EMSCRIPTEN)
EM_ASYNC_JS( void, mount_idbfs, (), {
    console.log( "Mounting IDBFS for persistence..." );
    FS.mkdir( '/home/web_user/.cataclysm-dda' );
    FS.mount( IDBFS, {}, '/home/web_user/.cataclysm-dda' );
    await new Promise( function( resolve, reject )
    {
        FS.syncfs( true, function( err ) {
            if( err ) {
                reject( err );
            } else {
                console.log( "Successfully mounted IDBFS." );
                resolve();
            }
        } );
    } );

    let fsNeedsSync = false;
    window.setFsNeedsSync = function setFsNeedsSync()
    {
        if( !fsNeedsSync ) {
            requestAnimationFrame( syncFs );
        }
        fsNeedsSync = true;
    };

    function syncFs()
    {
        console.log( "Persisting to IDBFS..." );
        FS.syncfs( false, function( err ) {
            fsNeedsSync = false;
            if( err ) {
                console.error( err );
            } else {
                console.log( "Successfully persisted to IDBFS..." );
            }
        } );
    }
} );
#endif

namespace
{
void initialize_runtime()
{
    cata::init_allocator();
#if defined(TILES) || defined(SDL_SOUND)
    cata::init_sdl_allocator();
#endif

    ordered_static_globals();
    init_crash_handlers();
    reset_floating_point_mode();
#if defined(FLATBUFFERS_LOCALE_INDEPENDENT) && (FLATBUFFERS_LOCALE_INDEPENDENT > 0)
    flatbuffers::ClassicLocale::Get();
#endif
}

void initialize_platform_output()
{
#if defined(_WIN32) and defined(TILES)
    const HANDLE std_output { GetStdHandle( STD_OUTPUT_HANDLE ) }, std_error { GetStdHandle( STD_ERROR_HANDLE ) };
    if( std_output != INVALID_HANDLE_VALUE and std_error != INVALID_HANDLE_VALUE ) {
        if( AttachConsole( ATTACH_PARENT_PROCESS ) ) {
            if( std_output == nullptr ) {
                freopen_s( &CONOUT, "CONOUT$", "w", stdout );
            }
            if( std_error == nullptr ) {
                freopen_s( &CONOUT, "CONOUT$", "w", stderr );
            }
        }
    }
#endif
#if defined(__ANDROID__)
    // Start the standard output logging redirector
    start_logger( "cdda" );
#endif
}

void initialize_default_paths()
{
#if defined(__ANDROID__)
    // On Android first launch, we copy all data files from the APK into the app's writeable folder so std::io stuff works.
    // Use the external storage so it's publicly modifiable data (so users can mess with installed data, save games etc.)
    std::string external_storage_path( GetAndroidExternalStoragePath() );

    PATH_INFO::init_base_path( external_storage_path );
#else
    // Set default file paths
#if defined(PREFIX)
    PATH_INFO::init_base_path( std::string( PREFIX ) );
#else
    PATH_INFO::init_base_path( "" );
#endif
#endif

#if defined(__ANDROID__)
    PATH_INFO::init_user_dir( external_storage_path );
#else
#   if defined(USE_HOME_DIR) || defined(USE_XDG_DIR) || defined(EMSCRIPTEN)
    PATH_INFO::init_user_dir( "" );
#   else
    PATH_INFO::init_user_dir( "." );
#   endif
#endif
    PATH_INFO::set_standard_filenames();
}

void validate_directories()
{
    if( !dir_exist( PATH_INFO::datadir() ) ) {
        printf( "Fatal: Can't find data directory \"%s\"\nPlease ensure the current working directory is correct or specify data directory with --datadir.  Perhaps you meant to start \"cataclysm-launcher\"?\n",
                PATH_INFO::datadir().c_str() );
        exit( 1 );
    }

    if( !assure_dir_exist( PATH_INFO::user_dir() ) ) {
        printf( "Can't open or create %s. Check permissions.\n",
                PATH_INFO::user_dir().c_str() );
        exit( 1 );
    }
}

void initialize_debugging()
{
#if defined(EMSCRIPTEN)
    setupDebug( DebugOutput::std_err );
#else
    setupDebug( DebugOutput::file );
#endif
#if defined(__ANDROID__)
    migrate_legacy_android_user_data( GetAndroidExternalStoragePath(), PATH_INFO::user_dir() );
#endif
    // NOLINTNEXTLINE(cata-tests-must-restore-global-state)
    json_error_output_colors = json_error_output_colors_t::color_tags;
}

void initialize_locale()
{
    /**
     * OS X does not populate locale env vars correctly (they usually default to
     * "C") so don't bother trying to set the locale based on them.
     */
#if !defined(MACOSX)
    if( setlocale( LC_ALL, "" ) == nullptr ) {
        DebugLog( D_WARNING, D_MAIN ) << "Error while setlocale(LC_ALL, '').";
    } else {
#endif
        try {
            std::locale::global( std::locale( "" ) );
        } catch( const std::exception & ) {
            // if user default locale retrieval isn't implemented by system
            try {
                // default to basic C locale
                std::locale::global( std::locale::classic() );
            } catch( const std::exception &err ) {
                debugmsg( "%s", err.what() );
                exit_handler( -999 );
            }
        }
#if !defined(MACOSX)
    }
#endif

    DebugLog( D_INFO, DC_ALL ) << "[main] C locale set to " << setlocale( LC_ALL, nullptr );
    DebugLog( D_INFO, DC_ALL ) << "[main] C++ locale set to " << std::locale().name();
}

void log_sdl_versions()
{
#if defined(TILES) || defined(SDL_SOUND)
    const SDLVersionInfo compiled = GetCompiledSDLVersion();
    DebugLog( D_INFO, DC_ALL ) << "SDL version used during compile is "
                               << compiled.major << "."
                               << compiled.minor << "."
                               << compiled.patch;

    const SDLVersionInfo linked = GetLinkedSDLVersion();
    DebugLog( D_INFO, DC_ALL ) << "SDL version used during linking and in runtime is "
                               << linked.major << "."
                               << linked.minor << "."
                               << linked.patch;
#endif
}

bool initialize_interface( const cli_opts &cli )
{
#if !defined(TILES)
    if( !cli.check_mods ) {
        get_options().init();
        get_options().load();
    }
#endif

    // in test mode don't initialize curses to avoid escape sequences being inserted into output stream
    if( !test_mode ) {
        try {
            // set minimum FULL_SCREEN sizes
            FULL_SCREEN_WIDTH = EVEN_MINIMUM_TERM_WIDTH;
            FULL_SCREEN_HEIGHT = EVEN_MINIMUM_TERM_HEIGHT;
            ccb::legacy_frontends::menus::init_curses_interface_bridge();
        } catch( const std::exception &err ) {
            // can't use any curses function as it has not been initialized
            std::cerr << "Error while initializing the interface: " << err.what() << std::endl;
            DebugLog( D_ERROR, DC_ALL ) << "Error while initializing the interface: " << err.what() << "\n";
            return false;
        }
    } else if( cli.check_mods ) {
        get_options().init();
        get_options().load();
    }

    return true;
}

void load_static_game_data( const cli_opts &cli )
{
    // First load and initialize everything that will not depend on any mods.
    try {
#if defined(TILES)
        if( cli.verifyexit ) {
            get_options().init();
            get_options().load();
        }
#endif
        g->load_static_data();
        if( cli.verifyexit ) {
            exit_handler( 0 );
        }
        if( cli.check_mods ) {
            init_colors();
            const std::vector<mod_id> mods( cli.opts.begin(), cli.opts.end() );
            const bool valid = g->check_mod_data( mods ) && !debug_has_error_been_observed();
            // Destroy live game objects before the static data registries.
            g.reset();
            json_loader::clear_caches();
            exit( valid ? 0 : 1 );
        }
    } catch( const std::exception &err ) {
        debugmsg( "%s", err.what() );
        exit_handler( -999 );
    }
}

void initialize_imgui()
{
    ccb::legacy_frontends::menus::initialize_imgui_frontend_bridge();
}

void apply_runtime_cli_overrides( const cli_opts &cli )
{
    // Override existing settings from cli options
    if( cli.disable_ascii_art ) {
        get_options().get_option( "ENABLE_ASCII_ART" ).setValue( "false" );
        get_options().get_option( "ENABLE_ASCII_TITLE" ).setValue( "false" );
    }

    if( cli.noverify ) {
        get_options().get_option( "SKIP_VERIFICATION" ).setValue( "true" );
    }
}

void configure_curses_cursor()
{
#if defined(DEBUG_CURSES_CURSOR)
    ccb::legacy_frontends::menus::set_curses_cursor_visibility_bridge( 2 );
#else
    // I have no clue what this comment is on about
    // Any value works well enough for debugging at least
    // Invisible cursor here, because MAPBUFFER.load() is crash-prone
    ccb::legacy_frontends::menus::set_curses_cursor_visibility_bridge( 0 );
#endif
}

void install_signal_handlers()
{
#if !defined(_WIN32)
    struct sigaction sigIntHandler;
    sigIntHandler.sa_handler = exit_handler;
    sigemptyset( &sigIntHandler.sa_mask );
    sigIntHandler.sa_flags = 0;
    ( void )sigaction( SIGINT, &sigIntHandler, nullptr );
    ( void )std::atexit( []() {
        ( void )std::signal( SIGINT, SIG_DFL );
    } );
#endif
}

void select_initial_language()
{
#if defined(LOCALIZE)
    if( get_option<std::string>( "USE_LANG" ).empty() &&
        !SystemLocale::Language( &get_options() ).has_value() ) {
#if defined(TILES)
        display_buffer_draw_scope draw_scope;
        if( !display_buffer_scope_is_invalid() ) {
#endif
            ccb::legacy_frontends::menus::prime_imgui_frame_bridge();
            const std::string lang = select_language( get_options() );
            get_options().get_option( "USE_LANG" ).setValue( lang );
            set_language_from_options();
#if defined(TILES)
        }
#endif
    }
#endif
}

struct replay_run_result {
    bool started = false;
    bool quit_saved = false;
    int start_turn = 0;
    int end_turn = 0;
    std::array<int, 3> initial_position{};
    std::array<int, 3> final_position{};
    std::size_t initial_monsters = 0;
    std::size_t final_monsters = 0;
    std::vector<long long> turn_wall_ns;
    std::vector<std::array<int, 3>> turn_positions;
    long long completion_wall_ns = 0;
};

void run_replay_turns( replay_run_result &result )
{
    ccb::sim::WorldRuntime &rt = g->runtime();
    result.started = true;
    result.start_turn = to_turn<int>( calendar::now( rt ) );
    const tripoint_abs_ms initial = get_avatar().pos_abs();
    result.initial_position = {{ initial.x(), initial.y(), initial.z() }};
    result.initial_monsters = get_creature_tracker().size();
    result.final_monsters = result.initial_monsters;
    result.turn_wall_ns.reserve( std::min<std::size_t>( input_replay::total_events(), 4096 ) );
    result.turn_positions.reserve( result.turn_wall_ns.capacity() );
    while( true ) {
        const std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
        const bool ended = g->do_turn();
        const long long elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                      std::chrono::steady_clock::now() - started ).count();
        result.end_turn = to_turn<int>( calendar::now( rt ) );
        const tripoint_abs_ms position = get_avatar().pos_abs();
        result.final_position = {{ position.x(), position.y(), position.z() }};
        if( ended ) {
            result.completion_wall_ns = elapsed;
            result.quit_saved = rt.sim_world()->uquit == QUIT_SAVED;
            return;
        }
        result.final_monsters = get_creature_tracker().size();
        result.turn_wall_ns.push_back( elapsed );
        result.turn_positions.push_back( result.final_position );
    }
}

bool write_replay_report( const std::string &path, const replay_run_result &result,
                          bool complete )
{
    if( path.empty() ) {
        return true;
    }
    try {
        std::ofstream output( path, std::ios::binary | std::ios::trunc );
        if( !output ) {
            return false;
        }
        JsonOut report( output, true );
        report.start_object();
        report.member( "schema_version", 2 );
        report.member( "status", complete ? "complete" : "incomplete" );
        report.member( "seed", input_replay::recorded_seed() );
        report.member( "events_total", input_replay::total_events() );
        report.member( "events_remaining", input_replay::replay_remaining() );
        report.member( "input_failed", input_replay::had_input_failure() );
        report.member( "game_started", result.started );
        report.member( "quit_saved", result.quit_saved );
        report.member( "completed_turn_calls", result.turn_wall_ns.size() );
        report.member( "turn_start", result.start_turn );
        report.member( "turn_end", result.end_turn );
        report.member( "initial_position", result.initial_position );
        report.member( "final_position", result.final_position );
        report.member( "initial_monsters", result.initial_monsters );
        report.member( "final_monsters", result.final_monsters );
        report.member( "turn_wall_ns", result.turn_wall_ns );
        report.member( "turn_positions", result.turn_positions );
        report.member( "completion_wall_ns", result.completion_wall_ns );
        report.end_object();
        output.flush();
        return output.good();
    } catch( const std::exception &error ) {
        std::cerr << "Unable to write replay report: " << error.what() << '\n';
        return false;
    }
}

#if defined(TILES)
ccb::session::SimThreadStats run_sim_thread_session(
    replay_run_result &replay_result,
    const std::chrono::microseconds frame_period,
    const cata_default_random_engine &fallback_rng_snapshot )
{
    try {
        return ccb::session::run_with_sim_thread(
        [ &, fallback_rng_snapshot]() {
            ccb::sim::random::engine( nullptr ) = fallback_rng_snapshot;
            if( input_replay::is_replaying() ) {
                run_replay_turns( replay_result );
            } else {
                while( !g->do_turn() ) {}
            }
        },
        []( bool & rendered ) {
            rendered = present_published_gameplay_frame_from_ui_loop();
        },
        frame_period,
        []() {
            pump_top_level_gameplay_input_from_ui_loop();
        } );
    } catch( const ccb::sim::session::ProcessQuitRequested & ) {
        ccb::sim::session::request_process_quit();
        return ccb::session::SimThreadStats{};
    }
}
#endif

void run_game_loop( cli_opts &cli, replay_run_result &replay_result )
{
    ccb::sim::session::clear_process_quit_requested();
    main_menu::queued_world_to_load = std::move( cli.world );

    while( true ) {
        {
            main_menu menu;
            if( !menu.opening_screen() ) {
                break;
            }
        }
        ccb::legacy_frontends::clear_pending_overmap_teleport();

        ccb::legacy_frontends::menus::scoped_main_ui_bridge ui;
        dev_bridge::scoped_in_world bridge_world_guard( g != nullptr ? &g->runtime() : nullptr );
        get_event_bus().send<event_type::game_begin>( getVersionString() );
        const bool use_sim_thread =
            ccb::session::sim_thread_enabled_from_env() && !test_mode && g != nullptr &&
            ccb::legacy_frontends::is_tileset_render_active() &&
            !cata_mp::is_session_active( g->multiplayer_session() );
        if( use_sim_thread ) {
#if defined(TILES)
            {
                restore_on_out_of_scope restore_should_draw( g->should_draw );
                g->should_draw = false;
                ui_manager::redraw();
            }
            init_gameplay_viewport_geometry_for_sim_thread();
            ccb::frame_profiler::profiler().pin_owner_thread_current();
            on_out_of_scope unpin_profiler( []() {
                ccb::sim::session::set_time_slowed_hint( false );
                ccb::frame_profiler::profiler().unpin_owner_thread();
            } );
            const int64_t period_us = ccb::frame_clock::instance().atomic_frame_period_us();
            const std::chrono::microseconds frame_period(
                period_us > 0 ? period_us : 16667 );
            const cata_default_random_engine fallback_rng_snapshot =
                ccb::sim::random::engine( nullptr );
            const ccb::session::SimThreadStats stats =
                run_sim_thread_session( replay_result, frame_period, fallback_rng_snapshot );
            DebugLog( D_INFO, D_MAIN )
                    << "sim_thread_summary: ui_frames_total=" << stats.ui_frames_total
                    << " ui_frames_while_sim_busy=" << stats.ui_frames_while_sim_busy
                    << " sync_ui_calls=" << stats.sync_ui_calls
                    << " ui_sync_blocked_ms=" << ( static_cast<double>( stats.ui_sync_call_total_us ) / 1000.0 )
                    << " ui_sync_max_ms=" << ( static_cast<double>( stats.ui_sync_call_max_us ) / 1000.0 )
                    << " top_level_inputs_queued=" << stats.top_level_inputs_queued
                    << " walk_frames_jitter_ms=" << stats.ui_frame_jitter_ms
                    << " async_ui_tasks=" << stats.async_ui_tasks;
#else
            if( input_replay::is_replaying() ) {
                run_replay_turns( replay_result );
            } else {
                while( !g->do_turn() ) {}
            }
#endif
        } else if( input_replay::is_replaying() ) {
            run_replay_turns( replay_result );
        } else {
            while( !g->do_turn() ) {}
        }
#if defined(__ANDROID__)
        if( android_ui_mode::is_new_ui_build() ) {
            android_hud::clear_snapshot();
        }
#endif
        cata::lua_platform::shutdown();
        ccb::legacy_frontends::flush_deferred_options_save( true );
        ccb::legacy_frontends::clear_pending_overmap_teleport();
        if( ccb::sim::session::is_process_quit_requested() ) {
            if( g ) {
                ( void )ccb::domains::savegame::flush_async_saves( &g->runtime() );
            }
            dev_bridge::stop();
            return;
        }
        // do_turn returned true: the game ended (e.g. the recording's own
        // save/quit ran). Under replay there is no interactive user to drive the
        // main menu, so exit instead of looping back into opening_screen() and
        // hanging on input.
        if( input_replay::is_replaying() ) {
            return;
        }
    }
}

}  // namespace

#if defined(USE_WINMAIN)
int APIENTRY WinMain( _In_ HINSTANCE /* hInstance */, _In_opt_ HINSTANCE /* hPrevInstance */,
                      _In_ LPSTR /* lpCmdLine */, _In_ int /* nCmdShow */ )
{
    int argc = __argc;
    char **argv = __argv;
#elif defined(__ANDROID__)
extern "C" SDL_DECLSPEC int SDL_main( int argc, char **argv ) {
#else
int main( int argc, const char *argv[] )
{
#endif

    initialize_runtime();
    ccb::legacy_frontends::menus::register_legacy_runtime_bridge();

#if defined(EMSCRIPTEN)
    mount_idbfs();
#endif

    on_out_of_scope json_member_reporting_guard{ [] {
            // Disable reporting unvisited members if stack unwinding leaves main early.
            Json::globally_report_unvisited_members( false );
        } };

    initialize_platform_output();
    initialize_default_paths();

    MAP_SHARING::setDefaults();

    cli_opts cli = parse_commandline( argc, const_cast<const char **>( argv ) );

#if defined(HEADLESS)
    // This backend has no interactive input device. Reject unsupported launches
    // before opening a menu or creating an empty recording that cannot finish.
    if( cli.replay_play.empty() && !cli.verifyexit && !cli.check_mods && cli.mod_catalog.empty() &&
        cli.dev_bridge_bind.empty() ) {
        std::cerr <<
                  "HEADLESS requires --replay-play, --jsonverify, --check-mods, --mod-catalog or --dev-bridge\n";
        return EXIT_FAILURE;
    }
#endif

    if( !cli.server_mode ) {
        ccb::legacy_frontends::menus::register_legacy_prompt_ports();
    }

    validate_directories();
    initialize_debugging();
    initialize_locale();
    if( !cli.mod_catalog.empty() ) {
        try {
            const mod_manager catalog;
            write_to_file( cli.mod_catalog, [&catalog]( std::ostream & output ) {
                JsonOut json( output );
                catalog.write_catalog( json );
                output << '\n';
            } );
        } catch( const std::exception &err ) {
            std::cerr << err.what() << '\n';
            return EXIT_FAILURE;
        }
        return debug_has_error_been_observed() ? EXIT_FAILURE : EXIT_SUCCESS;
    }
    log_sdl_versions();

    DynamicDataLoader::get_instance().bind_options( &get_options() );

    if( !initialize_interface( cli ) ) {
        return 1;
    }

    set_language_from_options();
    rng_set_engine_seed( cli.seed );
    if( !cli.replay_record.empty() && cli.seed == 0 ) {
        // Recording must pin zero too; normal gameplay keeps its no-op convention.
        // NOLINTNEXTLINE(cata-determinism)
        rng_get_engine().seed( 0 );
    }

    // Deterministic input replay harness (phase 0.5). Record captures the active
    // seed into the log; replay re-applies the recorded seed so the run is
    // byte-for-byte reproducible regardless of --seed on the replay invocation.
    if( !cli.replay_record.empty() && !cli.replay_play.empty() ) {
        std::cerr << "--replay-record and --replay-play are mutually exclusive\n";
        close_game( EXIT_FAILURE );
    }
    if( !cli.replay_report.empty() && cli.replay_play.empty() ) {
        std::cerr << "--replay-report requires --replay-play\n";
        close_game( EXIT_FAILURE );
    }
    if( !cli.replay_report.empty() ) {
        std::error_code report_error;
        std::error_code input_error;
        const std::filesystem::path report_path = std::filesystem::weakly_canonical(
                    std::filesystem::u8path( cli.replay_report ), report_error );
        const std::filesystem::path input_path = std::filesystem::weakly_canonical(
                    std::filesystem::u8path( cli.replay_play ), input_error );
        if( report_error || input_error || report_path == input_path ) {
            std::cerr << "Replay report must not overwrite the recording\n";
            close_game( EXIT_FAILURE );
        }
    }
    std::string replay_error;
    if( !cli.replay_record.empty() ) {
        input_replay::set_record_seed( static_cast<unsigned int>( cli.seed ) );
        if( !input_replay::begin_record( cli.replay_record, &replay_error ) ) {
            std::cerr << replay_error << '\n';
            close_game( EXIT_FAILURE );
        }
    } else if( !cli.replay_play.empty() ) {
        if( !input_replay::begin_replay( cli.replay_play, &replay_error ) ) {
            std::cerr << replay_error << '\n';
            close_game( EXIT_FAILURE );
        }
        // A recorded zero is a seed, not a request to keep the invocation's RNG.
        // NOLINTNEXTLINE(cata-determinism)
        rng_get_engine().seed( input_replay::recorded_seed() );
    }

    game_ui::init_ui();

    if( !cli.dev_bridge_bind.empty() ) {
        dev_bridge::config cfg;
        const size_t colon = cli.dev_bridge_bind.rfind( ':' );
        if( colon != std::string::npos ) {
            cfg.bind_host = cli.dev_bridge_bind.substr( 0, colon );
            const std::string port_str = cli.dev_bridge_bind.substr( colon + 1 );
            try {
                const int parsed_port = std::stoi( port_str );
                if( parsed_port < 0 || parsed_port > 65535 ) {
                    std::cerr << "Invalid --dev-bridge port: " << port_str << '\n';
                    close_game( EXIT_FAILURE );
                }
                cfg.bind_port = static_cast<std::uint16_t>( parsed_port );
            } catch( const std::exception & ) {
                std::cerr << "Invalid --dev-bridge port: " << port_str << '\n';
                close_game( EXIT_FAILURE );
            }
        } else {
            cfg.bind_host = cli.dev_bridge_bind;
        }
        cfg.info_path = cli.dev_bridge_info;
        cfg.token = cli.dev_bridge_token;
        std::string bridge_err;
        if( !dev_bridge::start( cfg, bridge_err ) ) {
            std::cerr << bridge_err << '\n';
            close_game( EXIT_FAILURE );
        }
    }

    DynamicDataLoader::get_instance().bind_options( &get_options() );
    ccb::session::ensure_async_save_writer_backend_registered();
    world_generator = std::make_unique<worldfactory>();
    world_generator->bind_options( &get_options() );
    std::unique_ptr<game> initial_game = std::make_unique<game>( &MAPBUFFER, &overmap_buffer,
                                         world_generator.get(), &get_zone_manager(), &get_options() );
    bind_legacy_world_clock( initial_game->runtime() );
    g = std::move( initial_game );

    // Multiplayer mode setup
#ifdef MP_ENABLED
    if( cli.server_mode ) {
        cata_mp::set_server_mode( true );
    } else if( cli.client_mode ) {
        cata_mp::set_client_mode( true );
        cata_mp::client_connect( cli.client_host, cli.client_port,
                                 cli.client_name, cli.server_password,
                                 getVersionString() );
    } else if( cli.host_mode ) {
        if( !cata_mp::mp_request_host_session( cli.client_port, cli.server_password,
                                               getVersionString(),
                                               cli.host_players.value_or( cata_mp::default_room_players ) ) ) {
            close_game( EXIT_FAILURE );
        }
        printf( "[ccb-mp] Host armed on port %d; starts after world load\n", cli.client_port );
    }
#endif

    load_static_game_data( cli );

    initialize_imgui();
    apply_runtime_cli_overrides( cli );

    // Now we do the actual game.
    configure_curses_cursor();
    install_signal_handlers();

    if( !assure_essential_dirs_exist() ) {
        exit_handler( -999 );
        return 0;
    }

    replay_run_result replay_result;
    try {
        select_initial_language();
        replay_buffered_debugmsg_prompts();
        run_game_loop( cli, replay_result );
    } catch( const input_replay::replay_error &error ) {
        std::cerr << error.what() << '\n';
        write_replay_report( cli.replay_report, replay_result, false );
        close_game( EXIT_FAILURE );
    }
    if( input_replay::is_replaying() ) {
        const bool complete = replay_result.started && replay_result.quit_saved &&
                              input_replay::replay_remaining() == 0 && !input_replay::had_input_failure();
        const bool report_written = write_replay_report( cli.replay_report, replay_result, complete );
        close_game( complete && report_written ? EXIT_SUCCESS : EXIT_FAILURE );
    }

    exit_handler( -999 );
    return 0;
}
