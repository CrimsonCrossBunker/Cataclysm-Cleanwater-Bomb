#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>

#include "core/cata_allocator.h"
#include "domains/savegame/async_save_writer.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_script_hook_adapter.h"
#include "session/async_save_writer_backend.h"
#include "session/dedicated_server_runner.h"
#include "session/live_sim_session.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/world/headless_verify_ops.h"
#include "sim/world/world_sim_ops.h"

namespace
{

struct ParsedHeadlessArgs {
    ccb::sim::HeadlessRunOptions run;
    ccb::sim::HeadlessCliVerifyOptions verify;
    bool use_cli_verify = false;
    bool show_help = false;
};

void print_usage()
{
    std::cout << "Usage: ccb_headless [--server ...] [--seed <u64>] [--turns <n>] [--datadir <dir>] "
              << "[--user-dir|--userdir <dir>] [--verify-only] [--jsonverify] "
              << "[--check-mods [mod...]] [--list-hooks [--json] [mod...]] [--help]\n";
}

bool parse_u64( const std::string &arg, std::uint64_t &out )
{
    if( arg.empty() ) {
        return false;
    }
    char *end = nullptr;
    const unsigned long long val = std::strtoull( arg.c_str(), &end, 10 );
    if( end == arg.c_str() || *end != '\0' ) {
        return false;
    }
    out = static_cast<std::uint64_t>( val );
    return true;
}

bool parse_int( const std::string &arg, int &out )
{
    if( arg.empty() ) {
        return false;
    }
    char *end = nullptr;
    const long val = std::strtol( arg.c_str(), &end, 10 );
    if( end == arg.c_str() || *end != '\0' || val < 0 ) {
        return false;
    }
    out = static_cast<int>( val );
    return true;
}

bool parse_args( int argc, char **argv, ParsedHeadlessArgs &parsed )
{
    for( int i = 1; i < argc; ++i ) {
        const std::string_view arg( argv[i] );
        if( arg == "--help" || arg == "-h" ) {
            parsed.show_help = true;
            return true;
        }
        if( arg == "--verify-only" ) {
            parsed.run.verify_only = true;
            continue;
        }
        if( arg == "--jsonverify" ) {
            parsed.use_cli_verify = true;
            parsed.verify.json_verify = true;
            continue;
        }
        if( arg == "--check-mods" ) {
            parsed.use_cli_verify = true;
            parsed.verify.check_mods = true;
            while( i + 1 < argc && std::string_view( argv[i + 1] ).rfind( "--", 0 ) != 0 ) {
                parsed.verify.mods.emplace_back( argv[++i] );
            }
            continue;
        }
        if( arg == "--list-hooks" ) {
            parsed.use_cli_verify = true;
            parsed.verify.list_hooks = true;
            while( i + 1 < argc ) {
                const std::string_view next( argv[i + 1] );
                if( next == "--json" ) {
                    parsed.verify.list_hooks_json = true;
                    ++i;
                    continue;
                }
                if( next.rfind( "--", 0 ) == 0 ) {
                    break;
                }
                parsed.verify.mods.emplace_back( argv[++i] );
            }
            continue;
        }
        if( arg == "--json" ) {
            parsed.verify.list_hooks_json = true;
            continue;
        }
        if( i + 1 >= argc ) {
            std::cerr << "Missing value for option: " << arg << '\n';
            return false;
        }
        const std::string val( argv[++i] );
        if( arg == "--seed" ) {
            if( !parse_u64( val, parsed.run.seed ) ) {
                std::cerr << "Invalid --seed: " << val << '\n';
                return false;
            }
            parsed.verify.seed = parsed.run.seed;
        } else if( arg == "--turns" ) {
            if( !parse_int( val, parsed.run.turns ) ) {
                std::cerr << "Invalid --turns: " << val << '\n';
                return false;
            }
        } else if( arg == "--datadir" ) {
            parsed.run.datadir = val;
            parsed.verify.datadir = val;
        } else if( arg == "--user-dir" || arg == "--userdir" ) {
            parsed.run.user_dir = val;
            parsed.verify.user_dir = val;
        } else {
            std::cerr << "Unknown option: " << arg << '\n';
            return false;
        }
    }
    return true;
}

} // namespace

int main( int argc, char **argv )
{
    cata::init_allocator();
    for( int i = 1; i < argc; ++i ) {
        if( std::string_view( argv[i] ) == "--server" ) {
            return ccb::session::run_dedicated_server_cli( argc, argv );
        }
    }
    ParsedHeadlessArgs parsed;
    if( !parse_args( argc, argv, parsed ) ) {
        print_usage();
        return 2;
    }
    if( parsed.show_help ) {
        print_usage();
        return 0;
    }

    ccb::session::ensure_async_save_writer_backend_registered();
    auto mp_session = std::make_shared<cata_mp::world_session>();
    auto on_ready = []( ccb::sim::WorldRuntime & rt ) {
        cata::lua_platform::mount_lua_script_hook_registry( &rt );
        ccb::session::shared_live_sim_session().bind_runtime( &rt );
    };
    auto on_shutdown = []( ccb::sim::WorldRuntime & rt ) {
        ( void )ccb::domains::savegame::flush_async_saves( &rt );
        ccb::session::shared_live_sim_session().bind_runtime( nullptr );
        cata::lua_platform::unmount_lua_script_hook_registry( &rt );
        cata::lua_platform::shutdown();
    };

    if( parsed.use_cli_verify ) {
        parsed.verify.multiplayer_session = std::move( mp_session );
        return ccb::sim::execute_headless_cli_verify( parsed.verify, on_ready, on_shutdown );
    }

    parsed.run.multiplayer_session = std::move( mp_session );
    const ccb::sim::HeadlessRunResult res = ccb::sim::execute_headless_simulation(
            parsed.run, on_ready, on_shutdown );
    if( res.exit_code != 0 ) {
        std::cerr << "ccb_headless error: " << res.error << '\n';
        return res.exit_code;
    }
    std::cout << "ccb_headless seed=" << parsed.run.seed
              << " turns=" << res.turns_executed
              << " calendar_turn=" << res.calendar_turn
              << " pos=" << res.avatar_x << "," << res.avatar_y << "," << res.avatar_z << '\n';
    return 0;
}
