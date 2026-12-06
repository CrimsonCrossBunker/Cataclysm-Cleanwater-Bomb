#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>

#include "core/cata_allocator.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "session/multiplayer/mp_world_session.h"
#include "scripting/lua_platform/lua_script_hook_adapter.h"
#include "session/live_sim_session.h"
#include "sim/world/world_sim_ops.h"

namespace
{

void print_usage()
{
    std::cout << "Usage: ccb_headless [--seed <u64>] [--turns <n>] [--datadir <dir>] "
              << "[--user-dir <dir>] [--verify-only] [--help]\n";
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

bool parse_args( int argc, char **argv, ccb::sim::HeadlessRunOptions &opts, bool &show_help )
{
    for( int i = 1; i < argc; ++i ) {
        const std::string_view arg( argv[i] );
        if( arg == "--help" || arg == "-h" ) {
            show_help = true;
            return true;
        }
        if( arg == "--verify-only" ) {
            opts.verify_only = true;
            continue;
        }
        if( i + 1 >= argc ) {
            std::cerr << "Missing value for option: " << arg << '\n';
            return false;
        }
        const std::string val( argv[++i] );
        if( arg == "--seed" ) {
            if( !parse_u64( val, opts.seed ) ) {
                std::cerr << "Invalid --seed: " << val << '\n';
                return false;
            }
        } else if( arg == "--turns" ) {
            if( !parse_int( val, opts.turns ) ) {
                std::cerr << "Invalid --turns: " << val << '\n';
                return false;
            }
        } else if( arg == "--datadir" ) {
            opts.datadir = val;
        } else if( arg == "--user-dir" ) {
            opts.user_dir = val;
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
    ccb::sim::HeadlessRunOptions opts;
    bool show_help = false;
    if( !parse_args( argc, argv, opts, show_help ) ) {
        print_usage();
        return 2;
    }
    if( show_help ) {
        print_usage();
        return 0;
    }

    opts.multiplayer_session = std::make_shared<cata_mp::world_session>();
    const ccb::sim::HeadlessRunResult res = ccb::sim::execute_headless_simulation(
        opts,
        []( ccb::sim::WorldRuntime &rt ) {
            cata::lua_platform::mount_lua_script_hook_registry( &rt );
            ccb::session::shared_live_sim_session().bind_runtime( &rt );
        },
        []( ccb::sim::WorldRuntime &rt ) {
            ccb::session::shared_live_sim_session().bind_runtime( nullptr );
            cata::lua_platform::unmount_lua_script_hook_registry( &rt );
            cata::lua_platform::shutdown();
        } );

    if( res.exit_code != 0 ) {
        std::cerr << "ccb_headless error: " << res.error << '\n';
        return res.exit_code;
    }
    std::cout << "ccb_headless seed=" << opts.seed
              << " turns=" << res.turns_executed
              << " calendar_turn=" << res.calendar_turn
              << " pos=" << res.avatar_x << "," << res.avatar_y << "," << res.avatar_z << '\n';
    return 0;
}
