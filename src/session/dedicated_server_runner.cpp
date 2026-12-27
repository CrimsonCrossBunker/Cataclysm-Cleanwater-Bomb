#include "session/dedicated_server_runner.h"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <ctime>
#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if defined(_WIN32)
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <windows.h>
#endif

#include "core/cata_allocator.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_martial_arts.h"
#include "domains/character/martialarts.h"
#include "domains/game/game_internal.h"
#include "domains/game/init.h"
#include "domains/game/sim_world.h"
#include "domains/game/sim_world_bootstrap.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/map/map.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/dependency_tree.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/get_version.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/options.h"
#include "domains/systems/path_info.h"
#include "domains/systems/profession.h"
#include "domains/systems/rng.h"
#include "domains/systems/scenario.h"
#include "domains/systems/type_id.h"
#include "item.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_script_hook_adapter.h"
#include "session/async_save_writer_backend.h"
#include "session/dedicated_server_admin.h"
#include "session/dedicated_server_config.h"
#include "session/live_sim_session.h"
#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_mod_compat.h"
#include "session/multiplayer/mp_session_hooks_impl.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/world/world_runtime.h"

namespace ccb::session
{
namespace
{

constexpr int kExitOk = 0;
constexpr int kExitConfigError = 2;
constexpr int kExitNetworkError = 3;
constexpr int kExitWorldIoError = 4;

// Single process-wide async-signal-safe shutdown flag (allowlisted in check_arch_boundaries.py).
static volatile std::sig_atomic_t server_shutdown_requested = 0;

#if defined(_WIN32)
BOOL WINAPI handle_console_ctrl( const DWORD ctrl_type ) noexcept
{
    if( ctrl_type == CTRL_C_EVENT || ctrl_type == CTRL_BREAK_EVENT ||
        ctrl_type == CTRL_CLOSE_EVENT || ctrl_type == CTRL_SHUTDOWN_EVENT ) {
        server_shutdown_requested = 1;
        return TRUE;
    }
    return FALSE;
}

class ScopedSignalHandlers
{
    public:
        ScopedSignalHandlers() noexcept
            : installed_( SetConsoleCtrlHandler( handle_console_ctrl, TRUE ) != 0 ) {
            server_shutdown_requested = 0;
        }
        ~ScopedSignalHandlers() noexcept {
            if( installed_ ) {
                SetConsoleCtrlHandler( handle_console_ctrl, FALSE );
            }
            server_shutdown_requested = 0;
        }
        ScopedSignalHandlers( const ScopedSignalHandlers & ) = delete;
        ScopedSignalHandlers &operator=( const ScopedSignalHandlers & ) = delete;

    private:
        bool installed_ = false;
};
#else
extern "C" void handle_server_signal( int /*sig*/ ) noexcept
{
    server_shutdown_requested = 1;
}

class ScopedSignalHandlers
{
    public:
        ScopedSignalHandlers() noexcept {
            server_shutdown_requested = 0;
            struct sigaction sa {};
            sa.sa_handler = handle_server_signal;
            sigemptyset( &sa.sa_mask );
            has_int_ = ( sigaction( SIGINT, &sa, &prev_int_ ) == 0 );
            has_term_ = ( sigaction( SIGTERM, &sa, &prev_term_ ) == 0 );
            struct sigaction ign {};
            ign.sa_handler = SIG_IGN;
            sigemptyset( &ign.sa_mask );
            has_pipe_ = ( sigaction( SIGPIPE, &ign, &prev_pipe_ ) == 0 );
        }
        ~ScopedSignalHandlers() noexcept {
            if( has_int_ ) {
                sigaction( SIGINT, &prev_int_, nullptr );
            }
            if( has_term_ ) {
                sigaction( SIGTERM, &prev_term_, nullptr );
            }
            if( has_pipe_ ) {
                sigaction( SIGPIPE, &prev_pipe_, nullptr );
            }
            server_shutdown_requested = 0;
        }
        ScopedSignalHandlers( const ScopedSignalHandlers & ) = delete;
        ScopedSignalHandlers &operator=( const ScopedSignalHandlers & ) = delete;

    private:
        struct sigaction prev_int_ {};
        struct sigaction prev_term_ {};
        struct sigaction prev_pipe_ {};
        bool has_int_ = false, has_term_ = false, has_pipe_ = false;
};
#endif

bool init_server_paths( const DedicatedServerOptions &opts, std::string &err )
{
#if defined(PREFIX)
    PATH_INFO::init_base_path( std::string( PREFIX ) );
#else
    PATH_INFO::init_base_path( "" );
#endif
    if( !opts.userdir.empty() ) {
        PATH_INFO::init_user_dir( opts.userdir );
    } else {
#if defined(USE_HOME_DIR) || defined(USE_XDG_DIR)
        PATH_INFO::init_user_dir( "" );
#else
        PATH_INFO::init_user_dir( "." );
#endif
    }
    PATH_INFO::set_standard_filenames();
    if( !opts.datadir.empty() ) {
        PATH_INFO::set_datadir( opts.datadir );
    }
    if( !dir_exist( PATH_INFO::datadir() ) ) {
        err = "Data directory not found: '" + PATH_INFO::datadir() + "'";
        return false;
    }
    if( !assure_dir_exist( PATH_INFO::user_dir() ) ||
        !assure_dir_exist( PATH_INFO::config_dir() ) ||
        !assure_dir_exist( PATH_INFO::savedir() ) ||
        !assure_dir_exist( PATH_INFO::templatedir() ) ) {
        err = "Unable to initialize server user directories under '" + PATH_INFO::user_dir() + "'";
        return false;
    }
    return true;
}

void init_server_anchor_avatar( sim::WorldRuntime &rt, const std::uint64_t seed )
{
    sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( rt );
    Character &u = sw.u;
    const scenario *const generic_scen = scenario::generic();
    sw.scen = generic_scen;
    rt.assign_scenario( generic_scen );
    sim::random::seed( &rt, static_cast<unsigned int>( seed ) );
    u.set_wielded_item( item() );
    u.identity().prof = profession::generic();
    u.randomize( false, true );
    if( generic_scen != nullptr &&
        !generic_scen->has_flag( std::string( "SKIP_DEFAULT_BACKGROUND" ) ) ) {
        domains::character::add_default_background( u );
    }
    u.set_body();
    u.initialize();
    for( const matype_id &ma : u.identity().prof->ma_known() ) {
        if( !u.progression().martial_arts_data->has_martialart( ma ) ) {
            u.progression().martial_arts_data->add_martialart( ma );
        }
    }
    u.progression().martial_arts_data->set_style( matype_id( "style_none" ) );
    sim::random::seed( &rt, static_cast<unsigned int>( seed ) );
}

bool resolve_requested_mods(
    const mod_manager &mman, const std::vector<std::string> &mods,
    std::vector<mod_id> &out, std::string &err )
{
    if( mods.empty() ) {
        out = mman.get_default_mods();
        return true;
    }
    dependency_tree &tree = const_cast<mod_manager &>( mman ).get_tree();
    out.clear();
    auto append_unique = [&out]( const mod_id & id ) {
        if( std::find( out.begin(), out.end(), id ) == out.end() ) {
            out.push_back( id );
        }
    };
    for( const std::string &mod_name : mods ) {
        const mod_id requested( mod_name );
        if( mman.find_mod( requested ) == nullptr ) {
            err = "Unknown mod '" + mod_name + "'";
            return false;
        }
        if( !tree.is_available( requested ) ) {
            dependency_node *node = tree.get_node( requested );
            err = "Missing dependencies for mod '" + mod_name + "'" +
                  ( node != nullptr ? ( ": " + node->s_errors() ) : std::string() );
            return false;
        }
        for( const mod_id &dep : tree.get_dependencies_of_X_as_strings( requested ) ) {
            append_unique( dep );
        }
        append_unique( requested );
    }
    return true;
}

bool validate_coop_mods(
    const mod_manager &mman, const std::vector<mod_id> &mods, std::string &err )
{
    for( const mod_id &id : mods ) {
        if( mman.find_mod( id ) == nullptr ) {
            err = "World references missing mod '" + id.str() + "'";
            return false;
        }
        const cata_mp::mod_coop status = cata_mp::mod_coop_status( id.str(), &mman );
        if( status == cata_mp::mod_coop::incompatible ) {
            err = "Mod '" + id.str() + "' is incompatible with multiplayer: " +
                  cata_mp::mod_coop_note( id.str(), &mman );
            return false;
        }
        if( status == cata_mp::mod_coop::warn ) {
            std::cerr << "Warning: mod '" << id.str() << "': "
                      << cata_mp::mod_coop_note( id.str(), &mman ) << '\n';
        }
    }
    return true;
}

int setup_and_start_world(
    sim::WorldRuntime &rt, worldfactory &wf, WORLD *world, const std::string &world_name,
    const std::uint64_t seed, std::string &err )
{
    wf.set_active_world( world );
    if( !domains::game::setup( rt ) ) {
        err = "Failed to setup world '" + world_name + "'";
        return kExitWorldIoError;
    }
    ccb::internal::game_split::sim_world_ref( rt ).m.bind_world( &rt );
    init_server_anchor_avatar( rt, seed );
    if( !domains::game::start_game( rt ) || !domains::game::save( rt ) ) {
        err = "Failed to initialize or save world '" + world_name + "'";
        return kExitWorldIoError;
    }
    return kExitOk;
}

int create_fresh_server_world(
    sim::WorldRuntime &rt, worldfactory &wf, const DedicatedServerOptions &opts,
    const std::uint64_t seed, std::string &err )
{
    const mod_manager &mman = wf.get_mod_manager();
    std::vector<mod_id> mod_order;
    if( !resolve_requested_mods( mman, opts.mods, mod_order, err ) ||
        !validate_coop_mods( mman, mod_order, err ) ) {
        return kExitConfigError;
    }
    WORLD *const world = wf.make_new_world( opts.world, mod_order );
    if( world == nullptr ) {
        err = "Failed to create world '" + opts.world + "'";
        return kExitWorldIoError;
    }
    return setup_and_start_world( rt, wf, world, opts.world, seed, err );
}

int initialize_existing_or_new_world(
    sim::WorldRuntime &rt, worldfactory &wf, const DedicatedServerOptions &opts,
    const std::uint64_t seed, std::string &err )
{
    if( !wf.has_world( opts.world ) ) {
        if( !opts.create_world ) {
            err = "World '" + opts.world + "' does not exist (pass --create-world to create it)";
            return kExitWorldIoError;
        }
        return create_fresh_server_world( rt, wf, opts, seed, err );
    }
    WORLD *const existing = wf.get_world( opts.world );
    if( existing == nullptr ) {
        err = "Failed to locate world '" + opts.world + "'";
        return kExitWorldIoError;
    }
    if( !validate_coop_mods( wf.get_mod_manager(), existing->active_mod_order, err ) ) {
        return kExitConfigError;
    }
    if( !existing->world_saves.empty() ) {
        if( !domains::game::load( rt, opts.world ) ) {
            err = "Failed to load existing world '" + opts.world + "'";
            return kExitWorldIoError;
        }
        return kExitOk;
    }
    return setup_and_start_world( rt, wf, existing, opts.world, seed, err );
}

int load_or_create_server_world(
    sim::WorldRuntime &rt, const DedicatedServerOptions &opts,
    const std::uint64_t seed, std::string &err )
{
    options_manager *const opt_mgr = rt.options();
    worldfactory *const wf = rt.worlds();
    if( opt_mgr == nullptr || wf == nullptr ) {
        err = "WorldRuntime missing options or worldfactory";
        return kExitWorldIoError;
    }
    opt_mgr->init();
    opt_mgr->load();
    DynamicDataLoader::get_instance().bind_options( opt_mgr );
    domains::game::load_static_data( rt );
    wf->set_active_world( nullptr );
    wf->init();
    return initialize_existing_or_new_world( rt, *wf, opts, seed, err );
}

int arm_and_run_server_loop(
    sim::WorldRuntime &rt, cata_mp::world_session &mp_session,
    const DedicatedServerOptions &opts )
{
    ServerMaintenanceController state( rt, opts, server_shutdown_requested );
    cata_mp::server_wait_hooks wait_hooks;
    wait_hooks.should_abort = []() noexcept {
        return server_shutdown_requested != 0;
    };
    wait_hooks.on_wait_tick = [&state]() {
        state.on_wait_tick();
    };
    cata_mp::mp_set_host_wait_hooks( mp_session, wait_hooks );

    std::vector<std::string> mods;
    std::string content_hash;
    if( WORLD *const cur = rt.current_world(); cur != nullptr && rt.worlds() != nullptr ) {
        const mod_manager &mman = rt.worlds()->get_mod_manager();
        mods = cata_mp::ordered_mod_tokens( mman, cur->active_mod_order );
        content_hash = cata_mp::compute_content_hash( mman, cur->active_mod_order );
    }
    if( !cata_mp::mp_request_host_session(
            mp_session, static_cast<std::uint16_t>( opts.port ), opts.password,
            getVersionString(), opts.max_players, opts.bind_ip,
            /*host_has_avatar=*/false, std::move( mods ), std::move( content_hash ) ) ) {
        std::cerr << "ccb_server network error: unable to arm host session\n";
        return kExitNetworkError;
    }
    ccb::internal::mp_split::mp_start_pending_host( rt );
    if( !mp_session.hosting.running() ) {
        const std::string err = mp_session.hosting.error();
        std::cerr << "ccb_server network error: "
                  << ( err.empty() ? std::string( "failed to start multiplayer server" ) : err )
                  << '\n';
        return kExitNetworkError;
    }

    std::cout << "ccb_server listening on " << opts.bind_ip << ":" << opts.port
              << " world=\"" << opts.world << "\" max_players=" << opts.max_players << '\n'
              << std::flush;

    const auto tick_dur = std::chrono::milliseconds( opts.tick_ms );
    bool transport_lost = false;
    while( !state.should_exit() ) {
        const auto turn_start = std::chrono::steady_clock::now();
        domains::game::simulate_turn_prefix( rt );
        cata_mp::process_session_turn( rt );
        domains::game::simulate_turn_suffix( rt );
        domains::game::save_pending_dimension_checkpoint( rt );
        state.on_main_loop_turn();
        if( !state.should_exit() && !mp_session.hosting.running() ) {
            transport_lost = true;
            break;
        }
        const auto elapsed = std::chrono::steady_clock::now() - turn_start;
        if( !state.should_exit() && elapsed < tick_dur ) {
            std::this_thread::sleep_for( tick_dur - elapsed );
        }
    }
    const bool players_saved = cata_mp::mp_server_save_connected_players( rt );
    const bool shutdown_saved = cata_mp::mp_shutdown_host_session( rt, "Server shutting down" );
    if( transport_lost ) {
        std::cerr << "ccb_server network error: host transport stopped unexpectedly\n";
        return kExitNetworkError;
    }
    if( !players_saved || !shutdown_saved ) {
        std::cerr << "ccb_server save error during shutdown\n";
        return kExitWorldIoError;
    }
    return kExitOk;
}

} // namespace

int run_dedicated_server( const DedicatedServerOptions &opts )
{
    if( opts.show_help || opts.show_version ) {
        if( opts.show_help ) {
            std::cout << dedicated_server_usage_text();
        } else {
            std::cout << "Cataclysm-Cleanwater-Bomb Dedicated Server " << getVersionString() << '\n';
        }
        return kExitOk;
    }
    std::string err;
    if( !validate_dedicated_server_options( opts, err ) ) {
        std::cerr << "ccb_server error: " << err << '\n';
        return kExitConfigError;
    }
    ScopedSignalHandlers signal_guard;
    if( !init_server_paths( opts, err ) ) {
        std::cerr << "ccb_server error: " << err << '\n';
        return kExitWorldIoError;
    }
    setupDebug( DebugOutput::file );
    on_out_of_scope debug_guard( []() {
        deinitDebug();
    } );
    ensure_async_save_writer_backend_registered();
    domains::systems::set_debug_ui_screen_ready( false );
    domains::systems::init_sim_color_tables();
    const std::uint64_t seed = opts.seed.value_or(
                                   static_cast<std::uint64_t>( std::time( nullptr ) ) );
    auto mp_session = std::make_shared<cata_mp::world_session>();
    domains::game::BootstrapWorldConfig cfg;
    cfg.mp_hooks = mp::create_mp_session_hooks();
    cfg.multiplayer_session = mp_session;
    cfg.bind_global_singletons = true;
    cfg.seed = seed;
    std::unique_ptr<sim::WorldRuntime> rt = domains::game::bootstrap_world_runtime( std::move( cfg ) );
    if( !rt ) {
        std::cerr << "ccb_server error: Failed to bootstrap WorldRuntime\n";
        return kExitWorldIoError;
    }
    cata::lua_platform::mount_lua_script_hook_registry( rt.get() );
    shared_live_sim_session().bind_runtime( rt.get() );
    on_out_of_scope runtime_guard( [&rt, &mp_session]() {
        if( cata_mp::is_hosting( *mp_session ) || mp_session->hosting.running() ) {
            mp_session->hosting.shutdown_gracefully( "Server shutting down" );
        }
        ( void )domains::savegame::flush_async_saves( rt.get() );
        shared_live_sim_session().bind_runtime( nullptr );
        cata::lua_platform::unmount_lua_script_hook_registry( rt.get() );
        cata::lua_platform::shutdown();
        DynamicDataLoader::get_instance().unload_data();
        if( worldfactory *const wf = rt->worlds() ) {
            wf->set_active_world( nullptr );
        }
    } );
    try {
        const int prep_rc = load_or_create_server_world( *rt, opts, seed, err );
        if( prep_rc != kExitOk ) {
            std::cerr << "ccb_server error: " << err << '\n';
            return prep_rc;
        }
        return arm_and_run_server_loop( *rt, *mp_session, opts );
    } catch( const std::exception &ex ) {
        std::cerr << "ccb_server error: " << ex.what() << '\n';
        return kExitWorldIoError;
    }
}

int run_dedicated_server_cli( int argc, char **argv )
{
    cata::init_allocator();
    DedicatedServerOptions opts;
    std::string err;
    if( !parse_dedicated_server_args( argc, argv, opts, err ) ) {
        std::cerr << "ccb_server error: " << err << '\n'
                  << dedicated_server_usage_text();
        return kExitConfigError;
    }
    return run_dedicated_server( opts );
}

} // namespace ccb::session
