#include "sim/world/headless_verify_ops.h"
#include "sim/world/world_sim_ops.h"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <iostream>
#include <system_error>

#include "domains/systems/cached_options.h"

#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/coordinates.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character_components.h"
#include "domains/systems/dependency_tree.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/game/sim_world_bootstrap.h"
#include "domains/game/world_ops.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/global_vars.h"
#include "domains/game/init.h"
#include "item.h"
#include "domains/map/map.h"
#include "domains/map/mapbuffer.h"
#include "domains/character/martialarts.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/profession.h"
#include "domains/systems/rng.h"
#include "domains/systems/scenario.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "domains/game/worldfactory.h"

namespace ccb::sim
{

namespace
{

const matype_id style_none( "style_none" );
const std::string flag_SKIP_DEFAULT_BACKGROUND( "SKIP_DEFAULT_BACKGROUND" );

struct ScopedTempUserDir {
    std::filesystem::path path;
    bool owned = false;

    ~ScopedTempUserDir() {
        if( owned && !path.empty() ) {
            std::error_code ec;
            std::filesystem::remove_all( path, ec );
        }
    }
};

std::string resolve_user_dir( const HeadlessRunOptions &opts, ScopedTempUserDir &temp_guard )
{
    if( !opts.user_dir.empty() ) {
        return opts.user_dir;
    }
    std::error_code ec;
    const std::filesystem::path base = std::filesystem::temp_directory_path( ec );
    const std::filesystem::path root = ec ? std::filesystem::path( "build/tmp" ) : base;
    temp_guard.path = root / ( "ccb_headless_seed_" + std::to_string( opts.seed ) );
    temp_guard.owned = true;
    std::filesystem::remove_all( temp_guard.path, ec );
    return temp_guard.path.string();
}

bool init_headless_paths( const HeadlessRunOptions &opts, const std::string &user_dir,
                          std::string &error_out )
{
    PATH_INFO::init_base_path( "" );
    PATH_INFO::init_user_dir( user_dir );
    PATH_INFO::set_standard_filenames();
    if( !opts.datadir.empty() ) {
        PATH_INFO::set_datadir( opts.datadir );
    }
    if( !assure_dir_exist( user_dir ) ||
        !assure_dir_exist( PATH_INFO::config_dir() ) ||
        !assure_dir_exist( PATH_INFO::savedir() ) ||
        !assure_dir_exist( PATH_INFO::templatedir() ) ) {
        error_out = "Unable to initialize headless user directories under '" + user_dir + "'";
        return false;
    }
    return true;
}

void init_headless_avatar( WorldRuntime &rt, const std::uint64_t seed )
{
    SimWorld &sw = ccb::internal::game_split::sim_world_ref( rt );
    Character &u = sw.u;
    const scenario *const generic_scen = scenario::generic();
    sw.scen = generic_scen;
    rt.assign_scenario( generic_scen );
    random::seed( &rt, static_cast<unsigned int>( seed ) );
    u.set_wielded_item( item() );
    u.identity().prof = profession::generic();
    u.randomize( false, true );
    if( generic_scen != nullptr && !generic_scen->has_flag( flag_SKIP_DEFAULT_BACKGROUND ) ) {
        domains::character::add_default_background( u );
    }
    u.set_body();
    u.initialize();
    for( const matype_id &ma : u.identity().prof->ma_known() ) {
        if( !u.progression().martial_arts_data->has_martialart( ma ) ) {
            u.progression().martial_arts_data->add_martialart( ma );
        }
    }
    u.progression().martial_arts_data->set_style( style_none );
    random::seed( &rt, static_cast<unsigned int>( seed ) );
}

bool prepare_headless_world( WorldRuntime &rt, const HeadlessRunOptions &opts,
                             const std::string &world_name, std::string &error_out )
{
    options_manager *const opt_mgr = rt.options();
    worldfactory *const wf = rt.worlds();
    if( opt_mgr == nullptr || wf == nullptr ) {
        error_out = "WorldRuntime missing options or worldfactory";
        return false;
    }
    opt_mgr->init();
    opt_mgr->load();
    opt_mgr->get_option( "WORLD_MAP_GENERATION" ).setValue( "classic_random" );
    DynamicDataLoader::get_instance().bind_options( opt_mgr );
    domains::game::load_static_data( rt );
    wf->set_active_world( nullptr );
    wf->init();
    WORLD *const world = wf->make_new_world( world_name, wf->get_mod_manager().get_default_mods() );
    if( world == nullptr ) {
        error_out = "Failed to create headless world '" + world_name + "'";
        return false;
    }
    wf->set_active_world( world );
    calendar::set_eternal_season( rt, opt_mgr->get_option( "ETERNAL_SEASON" ).value_as<bool>() );
    calendar::set_season_length( rt, opt_mgr->get_option( "SEASON_LENGTH" ).value_as<int>() );
    domains::game::load_core_data( rt );
    domains::game::load_world_modfiles( rt );
    SimWorld &sw = ccb::internal::game_split::sim_world_ref( rt );
    sw.m = map();
    sw.m.bind_world( &rt );
    domains::game::reset_game_state( rt );
    calendar::set_eternal_season( rt, opt_mgr->get_option( "ETERNAL_SEASON" ).value_as<bool>() );
    calendar::set_season_length( rt, opt_mgr->get_option( "SEASON_LENGTH" ).value_as<int>() );
    init_headless_avatar( rt, opts.seed );
    return true;
}

std::vector<mod_id> resolve_list_hooks_mod_order(
    const mod_manager &mman, const std::vector<std::string> &mods )
{
    if( mods.empty() ) {
        return mman.get_default_mods();
    }
    dependency_tree &tree = const_cast<mod_manager &>( mman ).get_tree();
    std::vector<mod_id> order;
    auto append_unique = [&order]( const mod_id & id ) {
        if( std::find( order.begin(), order.end(), id ) == order.end() ) {
            order.push_back( id );
        }
    };
    for( const std::string &mod_name : mods ) {
        const mod_id requested( mod_name );
        if( mman.find_mod( requested ) == nullptr ) {
            throw std::runtime_error( "unknown mod '" + mod_name + "'" );
        }
        for( const mod_id &dep : tree.get_dependencies_of_X_as_strings( requested ) ) {
            append_unique( dep );
        }
        append_unique( requested );
    }
    return order;
}

int run_list_hooks_cli(
    ccb::sim::WorldRuntime &rt, worldfactory &wf,
    const HeadlessCliVerifyOptions &opts )
{
    try {
        const std::vector<mod_id> requested_order =
            resolve_list_hooks_mod_order( wf.get_mod_manager(), opts.mods );
        wf.set_active_world( nullptr );
        wf.init();
        WORLD *const world = wf.make_new_world( requested_order );
        if( world == nullptr ) {
            std::cerr << "ccb_headless --list-hooks error: Failed to create world\n";
            return 1;
        }
        wf.set_active_world( world );
        const std::string world_name = world->world_name;
        auto &script_port = ccb::sim::scripting::domain_script_port( &rt );
        on_out_of_scope cleanup( [&]() {
            script_port.shutdown();
            DynamicDataLoader::get_instance().unload_data();
            if( global_variables *const gvars = rt.global_vars() ) {
                gvars->migrations.clear();
            }
            wf.set_active_world( nullptr );
            wf.delete_world( world_name, true );
            rt.submaps()->clear();
            rt.overmaps()->clear();
        } );
        domains::game::load_core_data( rt );
        domains::game::load_world_modfiles( rt );
        std::string list_error;
        if( !script_port.list_registered_hooks(
                opts.mods, opts.list_hooks_json, std::cout, list_error ) ) {
            std::cerr << "ccb_headless --list-hooks error: " << list_error << '\n';
            return 1;
        }
        return 0;
    } catch( const std::exception &err ) {
        std::cerr << "ccb_headless --list-hooks error: " << err.what() << '\n';
        return 1;
    }
}

} // namespace

HeadlessRunResult execute_headless_simulation(
    const HeadlessRunOptions &opts,
    const std::function<void( WorldRuntime & )> &on_runtime_ready,
    const std::function<void( WorldRuntime & )> &on_runtime_shutdown )
{
    HeadlessRunResult result;
    result.world_name = "headless_seed_" + std::to_string( opts.seed );
    ScopedTempUserDir temp_dir_guard;
    const std::string user_dir = resolve_user_dir( opts, temp_dir_guard );
    if( !init_headless_paths( opts, user_dir, result.error ) ) {
        result.exit_code = 1;
        return result;
    }

    ccb::domains::systems::set_debug_ui_screen_ready( false );
    ccb::domains::systems::init_sim_color_tables();
    std::unique_ptr<WorldRuntime> rt = domains::game::bootstrap_world_runtime( {
        nullptr, nullptr, nullptr, nullptr, nullptr,
        nullptr, opts.multiplayer_session, true, opts.seed, 0
    } );
    if( !rt ) {
        result.exit_code = 1;
        result.error = "Failed to bootstrap WorldRuntime";
        return result;
    }
    if( on_runtime_ready ) {
        on_runtime_ready( *rt );
    }

    on_out_of_scope cleanup_guard( [&]() {
        if( on_runtime_shutdown ) {
            on_runtime_shutdown( *rt );
        }
        DynamicDataLoader::get_instance().unload_data();
        if( worldfactory *const wf = rt->worlds() ) {
            wf->set_active_world( nullptr );
            wf->delete_world( result.world_name, true );
        }
    } );

    try {
        if( !prepare_headless_world( *rt, opts, result.world_name, result.error ) ) {
            result.exit_code = 1;
            return result;
        }
        if( opts.verify_only ) {
            result.calendar_turn = to_turn<int>( calendar::now( *rt ) );
            return result;
        }
        if( !domains::game::start_game( *rt ) ) {
            result.exit_code = 1;
            result.error = "start_game failed in headless simulation";
            return result;
        }
        for( int i = 0; i < opts.turns; ++i ) {
            const bool game_over = domains::game::step_headless_turn( *rt, true );
            result.turns_executed = i + 1;
            if( game_over ) {
                break;
            }
        }
        result.calendar_turn = to_turn<int>( calendar::now( *rt ) );
        const tripoint_abs_ms pos = rt->u().pos_abs();
        result.avatar_x = pos.x();
        result.avatar_y = pos.y();
        result.avatar_z = pos.z();
    } catch( const std::exception &ex ) {
        result.exit_code = 1;
        result.error = ex.what();
    }
    return result;
}

int execute_headless_cli_verify(
    const HeadlessCliVerifyOptions &opts,
    const std::function<void( WorldRuntime & )> &on_runtime_ready,
    const std::function<void( WorldRuntime & )> &on_runtime_shutdown )
{
    if( opts.json_verify && !opts.check_mods && !opts.list_hooks ) {
        HeadlessRunOptions run_opts;
        run_opts.seed = opts.seed;
        run_opts.datadir = opts.datadir;
        run_opts.user_dir = opts.user_dir;
        run_opts.verify_only = true;
        run_opts.multiplayer_session = opts.multiplayer_session;
        const bool prev_test_mode = test_mode;
        test_mode = true;
        on_out_of_scope restore_test_mode( [prev_test_mode]() {
            test_mode = prev_test_mode;
        } );
        const HeadlessRunResult res = execute_headless_simulation(
                                          run_opts, on_runtime_ready, on_runtime_shutdown );
        if( res.exit_code != 0 ) {
            std::cerr << "ccb_headless error: " << res.error << '\n';
        }
        return res.exit_code;
    }

    ScopedTempUserDir temp_dir_guard;
    const std::string user_dir = resolve_user_dir(
                                     HeadlessRunOptions{ opts.seed, 0, opts.datadir, opts.user_dir, true, nullptr },
                                     temp_dir_guard );
    std::string init_error;
    if( !init_headless_paths(
            HeadlessRunOptions{ opts.seed, 0, opts.datadir, opts.user_dir, true, nullptr },
            user_dir, init_error ) ) {
        std::cerr << "ccb_headless error: " << init_error << '\n';
        return 1;
    }

    const bool prev_test_mode = test_mode;
    test_mode = true;
    setupDebug( DebugOutput::file );
    debug_reset_error_observed();
    ccb::domains::systems::set_debug_ui_screen_ready( false );
    ccb::domains::systems::init_sim_color_tables();
    std::unique_ptr<WorldRuntime> rt = domains::game::bootstrap_world_runtime( {
        nullptr, nullptr, nullptr, nullptr, nullptr,
        nullptr, opts.multiplayer_session, true, opts.seed, 0
    } );
    on_out_of_scope restore_state( [prev_test_mode]() {
        test_mode = prev_test_mode;
        deinitDebug();
    } );
    if( !rt ) {
        std::cerr << "ccb_headless error: Failed to bootstrap WorldRuntime\n";
        return 1;
    }
    if( on_runtime_ready ) {
        on_runtime_ready( *rt );
    }
    on_out_of_scope cleanup_guard( [&]() {
        if( on_runtime_shutdown ) {
            on_runtime_shutdown( *rt );
        }
        DynamicDataLoader::get_instance().unload_data();
    } );

    options_manager *const opt_mgr = rt->options();
    worldfactory *const wf = rt->worlds();
    if( opt_mgr == nullptr || wf == nullptr ) {
        std::cerr << "ccb_headless error: WorldRuntime missing options or worldfactory\n";
        return 1;
    }
    opt_mgr->init();
    opt_mgr->load();
    DynamicDataLoader::get_instance().bind_options( opt_mgr );
    domains::game::load_static_data( *rt );

    if( opts.list_hooks ) {
        return run_list_hooks_cli( *rt, *wf, opts );
    }
    std::vector<mod_id> mod_ids;
    mod_ids.reserve( opts.mods.size() );
    for( const std::string &mod : opts.mods ) {
        mod_ids.emplace_back( mod );
    }
    const bool ok = domains::game::check_mod_data( *rt, mod_ids ) &&
                    !debug_has_error_been_observed();
    return ok ? 0 : 1;
}

} // namespace ccb::sim
