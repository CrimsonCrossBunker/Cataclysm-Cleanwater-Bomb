/**
* game-scale core saving/loading only.
* See savegame.cpp for game component IO
*/

#include <algorithm>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/items/ammo.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/auto_note.h"
#include "domains/items/auto_pickup.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/systems/dependency_tree.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/filesystem.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/savegame/savegame.h"
#include "domains/game/init.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_id_compat.h"
#include "domains/systems/mod_manager.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/perf.h"
#include "domains/crafting/requirements.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/safemode_ui.h"
#include "domains/savegame/save_snapshot.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"

#include "domains/game/game_io_internal.h"
#include "domains/map/map.h"

static const dimension_id dimension_world_default( "default" );

static const mod_id MOD_INFORMATION_ccb( "ccb" );

namespace
{
cata_path dimensions_save_path( const ccb::sim::WorldRuntime &wr )
{
    return ccb::internal::game_io_split::world_base_save_path( &wr ) / "dimensions";
}

cata_path current_dimension_player_save_path( const ccb::sim::WorldRuntime &wr )
{
    return ccb::internal::game_io_split::current_dimension_save_path( wr ) /
           base64_encode( ccb::domains::character::get_save_id( wr.u() ) );
}
} // namespace

namespace ccb::internal::game_io_split
{
cata_path world_base_save_path( const ccb::sim::WorldRuntime *const wr )
{
    WORLD *cur = wr != nullptr ? wr->current_world() : nullptr;
    if( cur == nullptr ) {
        return PATH_INFO::savedir_path();
    }
    return cur->folder_path();
}

cata_path player_base_save_path( const ccb::sim::WorldRuntime &wr )
{
    return world_base_save_path( &wr ) /
           base64_encode( ccb::domains::character::get_save_id( wr.u() ) );
}

cata_path current_dimension_save_path( const ccb::sim::WorldRuntime &wr )
{
    const dimension_id dimension_prefix = wr.sim_ops() != nullptr ?
                                          dimension_id( wr.sim_ops()->dimension_prefix_str() ) : dimension_world_default;
    if( dimension_prefix != dimension_world_default ) {
        return dimensions_save_path( wr ) / dimension_prefix.str();
    }
    return world_base_save_path( &wr );
}
} // namespace ccb::internal::game_io_split

using ccb::internal::game_io_split::current_dimension_save_path;
using ccb::internal::game_io_split::world_base_save_path;

static std::vector<ccb::sim::scripting::ModSource> lua_platform_sources(
    const mod_manager *const mman, const std::vector<mod_id> &mods )
{
    std::vector<ccb::sim::scripting::ModSource> result;
    if( mman == nullptr ) {
        return result;
    }
    std::vector<ccb::sim::scripting::ModSource> interactions;
    std::set<mod_id> seen;
    for( const mod_id &id : mods ) {
        const MOD_INFORMATION *const mod_ptr = seen.insert( id ).second ? mman->find_mod( id ) : nullptr;
        if( mod_ptr == nullptr ) {
            continue;
        }
        const MOD_INFORMATION &mod = *mod_ptr;
        if( mod.lua_platform_version == 0 ) {
            continue;
        }
        if( !mod.lua_platform_error.empty() ) {
            throw std::runtime_error( "Lua-first Mod '" + mod.ident.str() +
                                      "' is unavailable: " + mod.lua_platform_error );
        }
        if( mod.lua_load_with_data ) {
            continue;
        }
        if( !mod.lua_platform_entry.empty() ) {
            result.push_back( {
                mod.ident.str(), mod.mod_root_path.get_unrelative_path(),
                mod.lua_platform_entry.get_unrelative_path()
            } );
        }

        // Like JSON interaction data, visit each owner's selected companions
        // in canonical ID order. Lua interaction content follows all base entries.
        const cata_path root = mod.path / "mod_interactions";
        if( !dir_exist( root.get_unrelative_path() ) ) {
            continue;
        }
        std::multimap<mod_id, cata_path> entries;
        for( const cata_path &folder : get_directories( root, false ) ) {
            const mod_id companion = canonical_mod_id( mod_id( folder.get_unrelative_path()
                                     .filename().string() ) );
            const cata_path entry = folder / "main.lua";
            if( mman->has_mod( companion ) &&
                std::find( mods.begin(), mods.end(), companion ) != mods.end() &&
                file_exist( entry.get_unrelative_path() ) ) {
                entries.emplace( companion, entry );
            }
        }
        for( const auto &[companion, entry] : entries ) {
            interactions.push_back( {
                mod.ident.str() + "#" + companion.str(), mod.mod_root_path.get_unrelative_path(),
                entry.get_unrelative_path(), ccb::sim::scripting::ModSourceType::interaction_content
            } );
        }
    }
    result.insert( result.end(), std::make_move_iterator( interactions.begin() ),
                   std::make_move_iterator( interactions.end() ) );
    return result;
}

static bool prepare_lua_platform_mods( ccb::sim::WorldRuntime &wr,
                                       const mod_manager *const mman,
                                       const std::vector<mod_id> &mods, std::string &error )
{
    std::set<std::string> selected_ids;
    if( mman != nullptr ) {
        for( const mod_id &id : mods ) {
            if( mman->has_mod( id ) ) {
                selected_ids.insert( id.str() );
            }
        }
    }
    auto &script_port = ccb::sim::scripting::domain_script_port( &wr );
    const bool ok = script_port.prepare_mods( lua_platform_sources( mman, mods ), error,
                    selected_ids );
    script_port.flush_bytecode_cache();
    return ok;
}

namespace ccb::domains::game
{

// Load everything that will not depend on any mods
void load_static_data( ccb::sim::WorldRuntime &wr )
{
    // UI stuff, not mod-specific per definition
    ccb::sim::session::input_init();            // Load input config JSON
    // Init mappings for loading the json stuff
    DynamicDataLoader::get_instance();
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    sw.fullscreen = false;
    sw.was_fullscreen = false;
    sw.show_panel_adm = false;

    // These functions do not load stuff from json.
    // The content they load/initialize is hardcoded into the program.
    // Therefore they can be loaded here.
    // If this changes (if they load data from json), they have to
    // be moved to load_packs or load_core_data

    get_auto_pickup().load_global();
    get_auto_notes_settings().load( false, &wr );
    get_safemode( wr ).load_global();
}

namespace
{

bool verify_single_mod_entry( ccb::sim::WorldRuntime &mutable_wr, const mod_manager &mman,
                              dependency_tree &tree, WORLD &test_world,
                              const MOD_INFORMATION &mod )
{
    std::cout << "Checking mod " << mod.name() << " [" << mod.ident.str() << "]" << std::endl;

    bool mod_valid = true;
    try {
        auto &script_port = ccb::sim::scripting::domain_script_port( &mutable_wr );
        script_port.shutdown();
        ccb::domains::game::load_core_data( mutable_wr );
        on_out_of_scope teardown_checked_data( [&mutable_wr, &script_port]() {
            script_port.shutdown();
            DynamicDataLoader::get_instance().unload_data();
            if( global_variables *const gvars = mutable_wr.global_vars() ) {
                gvars->migrations.clear();
            }
        } );
        on_out_of_scope restore_options( [&mutable_wr]() {
            if( options_manager *const opts = mutable_wr.options() ) {
                opts->restore_mod_world_options();
            }
        } );

        // Match normal world loading: dependencies first, then only the
        // interactions whose companion Mods are actually enabled.
        std::vector<mod_id> platform_order = tree.get_dependencies_of_X_as_strings( mod.ident );
        platform_order.push_back( mod.ident );
        canonicalize_mod_list( platform_order );
        test_world.active_mod_order = platform_order;
        ccb::domains::game::load_packs( mutable_wr, _( "Checking files" ), platform_order );
        std::string platform_error;
        if( !prepare_lua_platform_mods( mutable_wr, &mman, platform_order, platform_error ) ) {
            throw std::runtime_error( "Error loading Lua-first Platform Mods: " +
                                      platform_error );
        }
        if( !script_port.apply_prepared_content( platform_error, &mutable_wr ) ) {
            script_port.discard_prepared_mods();
            throw std::runtime_error( "Error applying Lua-first native content: " +
                                      platform_error );
        }
        DynamicDataLoader::get_instance().finalize_loaded_data();
        if( !script_port.validate_finalized_prepared_content( platform_error ) ) {
            throw std::runtime_error( "Error finalizing Lua-first native content: " +
                                      platform_error );
        }
        script_port.commit_prepared_mods( &mutable_wr );
    } catch( const std::exception &err ) {
        std::cerr << "Error loading data: " << err.what() << std::endl;
        mod_valid = false;
    }
    return mod_valid;
}

} // namespace

bool check_mod_data( const ccb::sim::WorldRuntime &wr, const std::vector<mod_id> &opts )
{
    ccb::sim::WorldRuntime &mutable_wr = const_cast<ccb::sim::WorldRuntime &>( wr );
    const DynamicDataLoader::scoped_force_verification force_verify_guard;
    worldfactory *wf = wr.worlds();
    mapbuffer *mb = wr.submaps();
    dependency_tree &tree = wf->get_mod_manager().get_tree();
    bool data_valid = true;

    // deduplicated list of mods to check
    std::set<mod_id> check( opts.begin(), opts.end() );

    // if no specific mods specified check all non-obsolete mods
    const mod_manager &mman = wf->get_mod_manager();
    if( check.empty() ) {
        for( const mod_id &e : mman.all_mods() ) {
            const MOD_INFORMATION *const mod_info = mman.find_mod( e );
            if( mod_info != nullptr && !mod_info->obsolete ) {
                check.emplace( e );
            }
        }
    }

    if( check.empty() ) {
        wf->set_active_world( nullptr );
        wf->init();
        const std::vector<mod_id> mods_empty;
        WORLD *test_world = wf->make_new_world( mods_empty );
        wf->set_active_world( test_world );

        // if no loadable mods then test core data only
        try {
            load_core_data( mutable_wr );
            DynamicDataLoader::get_instance().finalize_loaded_data();
        } catch( const std::exception &err ) {
            std::cerr << "Error loading data from json: " << err.what() << std::endl;
            data_valid = false;
        }

        const std::string world_name = test_world->world_name;
        wf->delete_world( world_name, true );

        mb->clear();
        wr.overmaps()->clear();
    }

    for( const auto &e : check ) {
        wf->set_active_world( nullptr );
        wf->init();
        const std::vector<mod_id> mods_empty;
        WORLD *test_world = wf->make_new_world( mods_empty );
        wf->set_active_world( test_world );

        const MOD_INFORMATION *const mod_ptr = mman.find_mod( e );
        if( mod_ptr == nullptr ) {
            std::cerr << "Unknown mod: " << e.str() << std::endl;
            return false;
        }

        const MOD_INFORMATION &mod = *mod_ptr;
        if( !tree.is_available( mod.ident ) ) {
            std::cerr << "Missing dependencies: " << mod.name() << "\n"
                      << tree.get_node( mod.ident )->s_errors() << std::endl;
            return false;
        }

        const bool mod_valid = verify_single_mod_entry( mutable_wr, mman, tree, *test_world, mod );
        const std::string world_name = test_world->world_name;
        wf->delete_world( world_name, true );

        mb->clear();
        wr.overmaps()->clear();
        if( !mod_valid ) {
            return false;
        }
    }
    return data_valid;
}

bool is_core_data_loaded( const ccb::sim::WorldRuntime & /*wr*/ )
{
    return DynamicDataLoader::get_instance().is_data_finalized();
}

void load_core_data( ccb::sim::WorldRuntime &wr )
{
    // core data can be loaded only once and must be first
    // anyway.
    DynamicDataLoader::get_instance().unload_data();
    if( options_manager *const opts = wr.options() ) {
        opts->restore_mod_world_options();
    }

    const cata_path core_path = PATH_INFO::jsondir();
    auto &script_port = ccb::sim::scripting::domain_script_port( &wr );
    std::shared_ptr<ccb::sim::scripting::IOrderedDataSession> core_session;
    DynamicDataLoader::get_instance().load_data_from_path( core_path, "core",
    [&core_path, &core_session, &script_port]( const std::string & source, const cata_path & entry ) {
        if( !core_session ) {
            core_session = script_port.create_ordered_data_session(
                               "core", core_path.get_unrelative_path(), std::set<std::string> {},
                               ccb::sim::scripting::ModSourceType::core_content );
        }
        core_session->load_file( source, entry.get_unrelative_path() );
    } );
    script_port.load_core_content( core_path.get_unrelative_path() );
    script_port.flush_bytecode_cache();
    script_port.flush_static_fb_cache();
}

namespace
{

void load_mod_data_from_dir( const cata_path &path, const std::string &src )
{
    DynamicDataLoader::get_instance().load_mod_data_from_path( path, src );
}

void load_mod_interaction_data_from_dir( const cata_path &path, const std::string &src )
{
    DynamicDataLoader::get_instance().load_mod_interaction_files_from_path( path, src );
}

} // namespace

void load_map( ccb::sim::WorldRuntime &wr, const tripoint_abs_sm &pos_sm,
               const bool pump_events )
{
    map &here = wr.current_map();
    const auto *const mp_hooks = wr.mp_hooks();
    if( here.is_reality_bubble() && mp_hooks != nullptr && mp_hooks->has_regions( wr ) ) {
        mp_hooks->with_simulation_regions(
        wr, here, [&]( const map_simulation_regions * const regions ) {
            here.save( regions );
            here.load( pos_sm, true, false, regions );
        } );
    } else {
        here.load( pos_sm, true, pump_events );
    }
}

void move_save_to_graveyard( ccb::sim::WorldRuntime &wr )
{
    if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
        debugmsg( "Failed to flush pending async saves before moving save to graveyard." );
    }
    const cata_path save_dir      = world_base_save_path( &wr );
    const cata_path graveyard_dir = PATH_INFO::graveyarddir_path() / timestamp_now();
    const std::string prefix      =
        base64_encode( ccb::domains::character::get_save_id(
                           ccb::internal::game_split::sim_world_ref( wr ).u ) ) + ".";

    if( !assure_dir_exist( graveyard_dir ) ) {
        debugmsg( "could not create graveyard path '%s'", graveyard_dir );
    }

    const auto save_files = get_files_from_path( prefix, save_dir );
    if( save_files.empty() ) {
        debugmsg( "could not find save files in '%s'", save_dir );
    }

    for( const cata_path &src_path : save_files ) {
        const cata_path dst_path = graveyard_dir / src_path.get_relative_path().filename();

        if( rename_file( src_path, dst_path ) ) {
            continue;
        }

        debugmsg( "could not rename file '%s' to '%s'", src_path, dst_path );

        if( remove_file( src_path ) ) {
            continue;
        }

        debugmsg( "could not remove file '%s'", src_path );
    }
}

namespace
{
bool world_has_save_data( const cata_path &worldpath )
{
    if( !std::filesystem::exists( worldpath.get_unrelative_path() ) ) {
        return false;
    }
    if( !dir_exist( worldpath.get_unrelative_path() ) ) {
        return true;
    }
    for( const std::filesystem::directory_entry &entry :
         std::filesystem::directory_iterator( worldpath.get_unrelative_path() ) ) {
        const std::string filename = entry.path().filename().u8string();
        const std::string extension = entry.path().extension().u8string();
        if( extension == ".gsav" || extension == SAVE_EXTENSION || extension == zzip_suffix ||
            extension == ".pt" || filename.compare( 0, 2, "o." ) == 0 ) {
            return true;
        }
        if( filename == "maps" || filename == "overmaps" || filename == "dimensions" ||
            filename == "snapshots" ) {
            if( !entry.is_directory() || !std::filesystem::is_empty( entry.path() ) ) {
                return true;
            }
        }
    }
    return false;
}
} // namespace

bool load_master( ccb::sim::WorldRuntime &wr )
{
    if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
        debugmsg( "Failed to flush pending async saves before loading master save." );
    }
    const cata_path worldpath = world_base_save_path( &wr );
    const cata_path datafile = worldpath / SAVE_MASTER;
    WORLD *const cur = wr.current_world();
    if( !file_exist( datafile ) ) {
        if( ( cur == nullptr || cur->world_saves.empty() ) && !world_has_save_data( worldpath ) ) {
            return true;
        }
        debugmsg( "Missing master save %s", datafile.generic_u8string() );
        wr.transient_state().save_loading_failed = true;
        return false;
    }
    const bool loaded = read_from_file( datafile, [&wr, &datafile]( std::istream & is ) {
        unserialize_master( wr, datafile, is );
    } );
    if( !loaded ) {
        wr.transient_state().save_loading_failed = true;
    }
    return loaded;
}

bool load_dimension_data( ccb::sim::WorldRuntime &wr, bool allow_new_dimension )
{
    if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
        debugmsg( "Failed to flush pending async saves before loading dimension data." );
    }
    const cata_path dimensionpath = current_dimension_save_path( wr );
    const cata_path datafile = dimensionpath / SAVE_DIMENSION_DATA;
    const bool exists = file_exist( datafile );
    if( !exists && allow_new_dimension && !world_has_save_data( dimensionpath ) ) {
        return false;
    }
    const bool previous_failure = wr.transient_state().save_loading_failed;
    wr.transient_state().save_loading_failed = true;
    if( !exists ) {
        const cata_path masterfile = world_base_save_path( &wr ) / SAVE_MASTER;
        if( get_dimension_prefix( wr ) == dimension_world_default && file_exist( masterfile ) ) {
            bool legacy_loaded = false;
            const bool loaded = read_from_file( masterfile, [&wr, &masterfile, &legacy_loaded](
            std::istream & is ) {
                legacy_loaded = unserialize_legacy_dimension_data( wr, masterfile, is );
            } );
            if( loaded && legacy_loaded ) {
                wr.transient_state().save_loading_failed = previous_failure;
                return true;
            }
        }
        debugmsg( "Missing dimension save %s", datafile.generic_u8string() );
        return false;
    }
    const bool loaded = read_from_file( datafile, [&wr, &datafile]( std::istream & is ) {
        unserialize_dimension_data( wr, datafile, is );
    } );
    if( loaded ) {
        wr.transient_state().save_loading_failed = previous_failure;
    }
    return loaded;
}

bool load( ccb::sim::WorldRuntime &wr, const std::string &world )
{
    worldfactory *wf = wr.worlds();
    wf->init();
    WORLD *const wptr = wf->get_world( world );
    if( !wptr ) {
        return false;
    }
    if( wptr->world_saves.empty() ) {
        debugmsg( "world '%s' contains no saves", world );
        return false;
    }

    try {
        wf->set_active_world( wptr );
        if( !setup( wr ) ) {
            return false;
        }
        return load( wr, wptr->world_saves.front() );
    } catch( const std::exception &err ) {
        debugmsg( "cannot load world '%s': %s", world, err.what() );
        return false;
    }
}

void load_world_modfiles( ccb::sim::WorldRuntime &wr )
{
    WORLD *cur = wr.current_world();
    auto &mods = cur->active_mod_order;
    if( options_manager *const opts = wr.options() ) {
        opts->restore_mod_world_options();
    }
    const std::string base_options_sig =
        DynamicDataLoader::compute_setup_options_signature( wr.options(), cur );
    on_out_of_scope restore_options( [&wr]() {
        if( options_manager *const opts = wr.options() ) {
            opts->restore_mod_world_options();
        }
    } );

    canonicalize_mod_list( mods );

    // require at least one core mod (saves before version 6 may implicitly require dda pack)
    const mod_manager *const mman = wr.worlds() != nullptr ?
                                    &wr.worlds()->get_mod_manager() : nullptr;
    if( std::none_of( mods.begin(), mods.end(), [mman]( const mod_id & e ) {
    const MOD_INFORMATION *const mod_info = mman != nullptr ? mman->find_mod( e ) : nullptr;
        return mod_info != nullptr && mod_info->core;
    } ) ) {
        mods.insert( mods.begin(), MOD_INFORMATION_ccb );
    }

    // this code does not care about mod dependencies,
    // it assumes that those dependencies are static and
    // are resolved during the creation of the world.
    // That means world->active_mod_order contains a list
    // of mods in the correct order.
    load_packs( wr, _( "Loading files" ), mods );

    // Load additional mods from that world-specific folder
    load_mod_data_from_dir( world_base_save_path( &wr ) / "mods", "custom" );
    load_mod_interaction_data_from_dir( world_base_save_path( &wr ) / "mods" /
                                        "mod_interactions", "custom" );

    std::string platform_error;
    auto &script_port = ccb::sim::scripting::domain_script_port( &wr );
    if( !prepare_lua_platform_mods( wr, mman, mods, platform_error ) ) {
        throw std::runtime_error( "Error loading Lua-first Platform Mods: " + platform_error );
    }
    if( !script_port.apply_prepared_content( platform_error, &wr ) ) {
        script_port.discard_prepared_mods();
        throw std::runtime_error( "Error applying Lua-first native content: " + platform_error );
    }
    try {
        DynamicDataLoader::get_instance().finalize_loaded_data();
    } catch( ... ) {
        script_port.discard_prepared_mods();
        throw;
    }
    if( !script_port.validate_finalized_prepared_content( platform_error ) ) {
        script_port.discard_prepared_mods();
        throw std::runtime_error( "Error finalizing Lua-first native content: " +
                                  platform_error );
    }
    script_port.commit_prepared_mods( &wr );
    restore_options.cancel();
    const std::filesystem::path custom_mods =
        ( ( cur != nullptr ? cur->folder_path() : world_base_save_path( &wr ) ) / "mods" )
        .get_unrelative_path();
    const bool has_custom_mods = dir_exist( custom_mods ) || file_exist( custom_mods );
#if defined(LOCALIZE)
    const std::string lang = TranslationManager::GetInstance().GetCurrentLanguage();
#else
    const std::string lang = "en";
#endif
    DynamicDataLoader::get_instance().record_reusable_setup_stamp(
        mods, has_custom_mods, lang, base_options_sig );
}

void load_packs( ccb::sim::WorldRuntime &wr, const std::string &msg,
                 const std::vector<mod_id> &packs )
{
    auto canonical_packs = packs;
    canonicalize_mod_list( canonical_packs );
    ammunition_type::set_mod_load_order( canonical_packs );
    requirement_data::set_mod_load_order( canonical_packs );
    DynamicDataLoader::get_instance().set_mod_load_order( canonical_packs );
    worldfactory *const wf = wr.worlds();
    const mod_manager *const mman = wf != nullptr ? &wf->get_mod_manager() : nullptr;
    std::set<std::string> selected_mod_ids;
    for( const mod_id &mod : canonical_packs ) {
        if( mman != nullptr && mman->has_mod( mod ) ) {
            selected_mod_ids.insert( mod.str() );
        }
    }
    auto &script_port = ccb::sim::scripting::domain_script_port( &wr );
    const auto ordered_data_loader = [&selected_mod_ids, &script_port]( const MOD_INFORMATION & mod ) {
        DynamicDataLoader::lua_data_loader load;
        if( mod.lua_ordered_data_files ) {
            auto session = std::make_shared<std::unique_ptr<ccb::sim::scripting::IOrderedDataSession>>();
            load = [root = mod.path.get_unrelative_path(), id = mod.ident.str(),
                         &selected_mod_ids, &script_port, session](
            const std::string & source, const cata_path & entry ) {
                if( !*session ) {
                    *session = script_port.create_ordered_data_session(
                                   id, root, selected_mod_ids,
                                   ccb::sim::scripting::ModSourceType::mod );
                }
                ( *session )->load_file( source, entry.get_unrelative_path() );
            };
        }
        return load;
    };
    for( const auto &mod : canonical_packs ) {
        // Suppress missing mods the player chose to leave in the modlist
        const MOD_INFORMATION *const mod_info = mman != nullptr ? mman->find_mod( mod ) : nullptr;
        if( mod_info == nullptr ) {
            continue;
        }
        ccb::sim::session::loading_ui_show( msg, mod_info->name() );
        restore_on_out_of_scope restore_check_plural( check_plural );
        if( mod.str() == "test_data" ) {
            check_plural = check_plural_t::none;
        }
        cata_timer pack_timer( string_format( "%s pack load time:", mod_info->name() ) );
        DynamicDataLoader::get_instance().load_mod_data_from_path( mod_info->path, mod.str(),
                ordered_data_loader( *mod_info ) );
        if( mod_info->lua_load_with_data && !mod_info->lua_platform_entry.empty() ) {
            script_port.load_mod_content_with_data( {
                mod.str(), mod_info->mod_root_path.get_unrelative_path(),
                mod_info->lua_platform_entry.get_unrelative_path()
            }, selected_mod_ids );
        }
        if( !mod_info->lua_world_options.empty() ) {
            auto &loader = DynamicDataLoader::get_instance();
            loader.record_loaded_content_token( "mod_world_options", mod.str() );
            for( const auto &[opt_key, opt_val] : mod_info->lua_world_options ) {
                loader.record_loaded_content_token( "mod_opt_key", opt_key );
                std::visit( [&loader]( const auto & v ) {
                    std::ostringstream oss;
                    oss << v;
                    loader.record_loaded_content_token( "mod_opt_val", oss.str() );
                }, opt_val );
            }
        }
        if( options_manager *const opts = wr.options() ) {
            opts->apply_mod_world_options( mod.str(), mod_info->lua_world_options );
        }
    }
    cata_timer::print_stats();

    for( const auto &mod : canonical_packs ) {
        const MOD_INFORMATION *const mod_info = mman != nullptr ? mman->find_mod( mod ) : nullptr;
        if( mod_info == nullptr ) {
            continue;
        }
        ccb::sim::session::loading_ui_show( msg, mod_info->name() );
        DynamicDataLoader::lua_data_loader load_lua;
        if( mod_info->lua_load_with_data ) {
            load_lua = [mod_info, &selected_mod_ids, &script_port](
            const std::string & source, const cata_path & entry ) {
                script_port.load_mod_content_with_data( {
                    source, mod_info->mod_root_path.get_unrelative_path(), entry.get_unrelative_path(),
                    ccb::sim::scripting::ModSourceType::interaction_content
                }, selected_mod_ids );
            };
        }
        DynamicDataLoader::get_instance().load_mod_interaction_files_from_path(
            mod_info->path / "mod_interactions", mod.str(), mod_info->lua_interaction_world_options, load_lua,
            ordered_data_loader( *mod_info ) );
    }
    script_port.flush_bytecode_cache();
    script_port.flush_static_fb_cache();
}

} // namespace ccb::domains::game

cata_path PATH_INFO::player_base_save_path( const ccb::sim::WorldRuntime *const world )
{
    return world != nullptr ? ccb::internal::game_io_split::player_base_save_path( *world ) :
           PATH_INFO::savedir_path();
}

cata_path PATH_INFO::world_base_save_path( const ccb::sim::WorldRuntime *const world )
{
    return ccb::internal::game_io_split::world_base_save_path( world );
}

cata_path PATH_INFO::dimensions_save_path( const ccb::sim::WorldRuntime *const world )
{
    return world != nullptr ? ::dimensions_save_path( *world ) :
           ( PATH_INFO::savedir_path() / "dimensions" );
}

cata_path PATH_INFO::current_dimension_save_path( const ccb::sim::WorldRuntime *const world )
{
    return world != nullptr ? ccb::internal::game_io_split::current_dimension_save_path( *world ) :
           PATH_INFO::savedir_path();
}

cata_path PATH_INFO::current_dimension_player_save_path( const ccb::sim::WorldRuntime *const world )
{
    return world != nullptr ? ::current_dimension_player_save_path( *world ) :
           PATH_INFO::savedir_path();
}
