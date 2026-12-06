/**
* game-scale core saving/loading only.
* See savegame.cpp for game component IO
*/

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <iterator>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <ratio>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "achievement.h"
#include "ammo.h"
#include "auto_note.h"
#include "auto_pickup.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_path.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "cata_variant.h"
#include "catacharset.h"
#include "lua_platform_loader.h"
#include "char_validity_check.h"
#include "character_id.h"
#include "clzones.h"
#include "coordinates.h"
#include "current_map.h"
#include "debug.h"
#include "dependency_tree.h"
#include "diary.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "filesystem.h"
#include "flexbuffer_json.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "savegame.h"
#include "gamemode.h"
#include "get_version.h"
#include "hash_utils.h"
#include "init.h"
#include "json.h"
#include "loading_ui.h"
#include "magic_enchantment.h"
#include "map_simulation_regions.h"
#include "mapbuffer.h"
#include "mp_world_session.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "memorial_logger.h"
#include "messages.h"
#include "mod_id_compat.h"
#include "mod_manager.h"
#include "mp_client_conn.h"
#include "mp_gamestate.h"
#include "options.h"
#include "output.h"
#include "overmapbuffer.h"
#include "path_info.h"
#include "perf.h"
#include "pimpl.h"
#include "requirements.h"
#include "sim/session/viewport_presentation_port.h"
#include "safemode_ui.h"
#include "save_snapshot.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "stats_tracker.h"
#include "string_formatter.h"
#include "translations.h"
#include "type_id.h"
#include "vpart_position.h"
#include "worldfactory.h"
#include "zzip.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_vision_ops.h"

#include "game_io_split_internal.h"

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

static std::vector<cata::lua_platform::mod_source> lua_platform_sources(
    const mod_manager *const mman, const std::vector<mod_id> &mods )
{
    std::vector<cata::lua_platform::mod_source> result;
    if( mman == nullptr ) {
        return result;
    }
    std::vector<cata::lua_platform::mod_source> interactions;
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
                entry.get_unrelative_path(), cata::lua_platform::mod_source_type::interaction_content
            } );
        }
    }
    result.insert( result.end(), std::make_move_iterator( interactions.begin() ),
                   std::make_move_iterator( interactions.end() ) );
    return result;
}

static bool prepare_lua_platform_mods( const mod_manager *const mman,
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
    const bool ok = cata::lua_platform::prepare_mods( lua_platform_sources( mman, mods ), error,
        selected_ids );
    cata::lua_platform::flush_bytecode_cache();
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
    get_safemode().load_global();
}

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

        std::string world_name = test_world->world_name;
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

        std::cout << "Checking mod " << mod.name() << " [" << mod.ident.str() << "]" << std::endl;

        bool mod_valid = true;
        try {
            load_core_data( mutable_wr );
            on_out_of_scope restore_options( [&wr]() {
                if( options_manager *const opts = wr.options() ) {
                    opts->restore_mod_world_options();
                }
            } );

            // Match normal world loading: dependencies first, then only the
            // interactions whose companion Mods are actually enabled.
            std::vector<mod_id> platform_order = tree.get_dependencies_of_X_as_strings( mod.ident );
            platform_order.push_back( mod.ident );
            canonicalize_mod_list( platform_order );
            test_world->active_mod_order = platform_order;
            load_packs( mutable_wr, _( "Checking files" ), platform_order );
            std::string platform_error;
            if( !prepare_lua_platform_mods( &mman, platform_order, platform_error ) ) {
                throw std::runtime_error( "Error loading Lua-first Platform Mods: " +
                                          platform_error );
            }
            on_out_of_scope discard_platform_candidate( []() {
                cata::lua_platform::discard_prepared_mods();
            } );
            if( !cata::lua_platform::apply_prepared_content( platform_error ) ) {
                throw std::runtime_error( "Error applying Lua-first native content: " +
                                          platform_error );
            }
            DynamicDataLoader::get_instance().finalize_loaded_data();
            if( !cata::lua_platform::validate_finalized_prepared_content( platform_error ) ) {
                throw std::runtime_error( "Error finalizing Lua-first native content: " +
                                          platform_error );
            }

        } catch( const std::exception &err ) {
            std::cerr << "Error loading data: " << err.what() << std::endl;
            mod_valid = false;
        }

        std::string world_name = test_world->world_name;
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
    std::shared_ptr<cata::lua_platform::ordered_data_session> core_session;
    DynamicDataLoader::get_instance().load_data_from_path( core_path, "core",
    [&core_path, &core_session]( const std::string & source, const cata_path & entry ) {
        if( !core_session ) {
            core_session = std::make_shared<cata::lua_platform::ordered_data_session>(
                               "core", core_path.get_unrelative_path(), std::set<std::string> {},
                               cata::lua_platform::mod_source_type::core_content );
        }
        core_session->load_file( source, entry.get_unrelative_path() );
    } );
    cata::lua_platform::load_core_content( core_path.get_unrelative_path() );
    cata::lua_platform::flush_bytecode_cache();
    cata::lua_platform::flush_static_fb_cache();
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
    auto *const session = wr.multiplayer_session();
    if( here.is_reality_bubble() && session != nullptr && session->has_regions() ) {
        const map_simulation_regions regions = session->simulation_regions( here );
        here.save( &regions );
        here.load( pos_sm, true, false, &regions );
    } else {
        here.load( pos_sm, true, pump_events );
    }
}

void move_save_to_graveyard( ccb::sim::WorldRuntime &wr )
{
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

void load_master( ccb::sim::WorldRuntime &wr )
{
    const cata_path datafile = world_base_save_path( &wr ) / SAVE_MASTER;
    read_from_file_optional( datafile, [&wr, &datafile]( std::istream & is ) {
        unserialize_master( wr, datafile, is );
    } );
}

bool load_dimension_data( ccb::sim::WorldRuntime &wr )
{
    const cata_path datafile = current_dimension_save_path( wr ) / SAVE_DIMENSION_DATA;
    // If dimension_data.gsav doesn't exist, return false
    return read_from_file_optional( datafile, [&wr, &datafile]( std::istream & is ) {
        unserialize_dimension_data( wr, datafile, is );
    } );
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
        load( wr, wptr->world_saves.front() );
    } catch( const std::exception &err ) {
        debugmsg( "cannot load world '%s': %s", world, err.what() );
        return false;
    }

    return true;
}

void load_world_modfiles( ccb::sim::WorldRuntime &wr )
{
    WORLD *cur = wr.current_world();
    auto &mods = cur->active_mod_order;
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
    if( !prepare_lua_platform_mods( mman, mods, platform_error ) ) {
        throw std::runtime_error( "Error loading Lua-first Platform Mods: " + platform_error );
    }
    if( !cata::lua_platform::apply_prepared_content( platform_error ) ) {
        cata::lua_platform::discard_prepared_mods();
        throw std::runtime_error( "Error applying Lua-first native content: " + platform_error );
    }
    try {
        DynamicDataLoader::get_instance().finalize_loaded_data();
    } catch( ... ) {
        cata::lua_platform::discard_prepared_mods();
        throw;
    }
    if( !cata::lua_platform::validate_finalized_prepared_content( platform_error ) ) {
        cata::lua_platform::discard_prepared_mods();
        throw std::runtime_error( "Error finalizing Lua-first native content: " +
                                  platform_error );
    }
    cata::lua_platform::commit_prepared_mods( &wr );
    restore_options.cancel();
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
    const auto ordered_data_loader = [&selected_mod_ids]( const MOD_INFORMATION & mod ) {
        DynamicDataLoader::lua_data_loader load;
        if( mod.lua_ordered_data_files ) {
            auto session = std::make_shared<std::unique_ptr<cata::lua_platform::ordered_data_session>>();
            load = [root = mod.path.get_unrelative_path(), id = mod.ident.str(),
                    &selected_mod_ids, session](
            const std::string & source, const cata_path & entry ) {
                if( !*session ) {
                    *session = std::make_unique<cata::lua_platform::ordered_data_session>(
                                   id, root, selected_mod_ids,
                                   cata::lua_platform::mod_source_type::mod );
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
            cata::lua_platform::load_mod_content_with_data( {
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
            load_lua = [mod_info, &selected_mod_ids]( const std::string & source, const cata_path & entry ) {
                cata::lua_platform::load_mod_content_with_data( {
                    source, mod_info->mod_root_path.get_unrelative_path(), entry.get_unrelative_path(),
                    cata::lua_platform::mod_source_type::interaction_content
                }, selected_mod_ids );
            };
        }
        DynamicDataLoader::get_instance().load_mod_interaction_files_from_path(
            mod_info->path / "mod_interactions", mod.str(), mod_info->lua_interaction_world_options, load_lua,
            ordered_data_loader( *mod_info ) );
    }
    cata::lua_platform::flush_bytecode_cache();
    cata::lua_platform::flush_static_fb_cache();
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
