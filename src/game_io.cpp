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
#include "map.h"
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
#include "uistate.h"
#include "vpart_position.h"
#include "worldfactory.h"
#include "vehicle.h"
#include "zzip.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_vision_ops.h"

#if defined(_WIN32)
    #if 1 // HACK: Hack to prevent reordering of #include "platform_win.h" by IWYU
        #include "platform_win.h"
    #endif
    #include <tchar.h>
#endif

static const dimension_id dimension_world_default( "default" );

static const mod_id MOD_INFORMATION_ccb( "ccb" );

// Global uistate storage anchored in game_io until WP6.4c retires remaining SIM globals
uistatedata uistate;

namespace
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

cata_path dimensions_save_path( const ccb::sim::WorldRuntime &wr )
{
    return world_base_save_path( &wr ) / "dimensions";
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

cata_path current_dimension_player_save_path( const ccb::sim::WorldRuntime &wr )
{
    return current_dimension_save_path( wr ) /
           base64_encode( ccb::domains::character::get_save_id( wr.u() ) );
}

} // namespace

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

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
    auto &session = *wr.multiplayer_session();
    if( here.is_reality_bubble() && session.has_regions() ) {
        const map_simulation_regions regions = session.simulation_regions( here );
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

namespace
{

void finalize_loaded_world_entities( ccb::sim::WorldRuntime &wr, map &here )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    get_auto_pickup().load_character( &wr ); // Load character auto pickup rules
    get_auto_notes_settings().load( true, &wr ); // Load character auto notes settings
    get_safemode().load_character( &wr ); // Load character safemode rules
    wr.zones()->load_zones(); // Load character world zones
    read_from_file_optional_json(
        world_base_save_path( &wr ) / "uistate.json",
    [&wr]( const JsonValue & jsin ) {
        jsin.bind_world( &wr );
        uistate.deserialize( jsin.get_object() );
    } );
    bind_local_player_control( wr );
    reload_npcs( wr );
    cata_mp::mp_cleanup_stale_npcs_after_load( wr );
    validate_npc_followers( wr );
    validate_mounted_npcs( wr );
    validate_camps( wr );
    validate_linked_vehicles( wr );
    update_map( wr, sw.u );
    for( item *&e : sw.u.inv_dump() ) {
        e->set_owner( sw.u );
    }
    // legacy, needs to be here as we access the map.
    if( !sw.u.getID().is_valid() ) {
        // player does not have a real id, so assign a new one,
        ccb::domains::character::setID( sw.u, assign_npc_id( wr ) );
        // The vehicle stores the IDs of the boarded players, so update it, too.
        if( sw.u.body_state().in_vehicle ) {
            if( const std::optional<vpart_reference> vp = here.veh_at(
                    sw.u.pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
                vp->part().passenger_id = sw.u.getID();
            }
        }
    }

    // Old saves acquire an identity once; the normal player
    // save persists it alongside its current Character.
    ccb::domains::character::ensure_player_id( sw.u );
    bind_local_player_control( wr );
}

void finalize_loaded_world_caches( ccb::sim::WorldRuntime &wr, map &here, event_bus &ev_bus )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    // populate calendar caches now, after active world is set, but before we do
    // anything else, to ensure they pick up the correct value from the save's
    // worldoptions
    calendar::set_eternal_season( options_manager::get_option<bool>( wr.options(),
            "ETERNAL_SEASON" ) );
    calendar::set_season_length( options_manager::get_option<int>( wr.options(),
            "SEASON_LENGTH" ) );

    calendar::set_eternal_night(
        options_manager::get_option<std::string>( wr.options(),
                "ETERNAL_TIME_OF_DAY" ) == "night" );
    calendar::set_eternal_day(
        options_manager::get_option<std::string>( wr.options(),
                "ETERNAL_TIME_OF_DAY" ) == "day" );

    sw.u.reset();
    cata::lua_platform::on_world_ready( false, &wr, [&sw]() {
        sw.u.recalculate_enchantment_cache();
        sw.u.enchantment_cache->activate_passive( sw.u );
    } );
    for( const cata::event &event : wr.stats()->take_restored_avatar_events() ) {
        cata::lua_platform::on_restored_avatar_event( event );
    }
    ev_bus.send<event_type::game_load>( getVersionString() );
    sw.time_of_last_load = std::chrono::steady_clock::now();
    sw.time_played_at_last_load = std::chrono::seconds( 0 );
    std::optional<event_multiset::summaries_type::value_type> last_save =
        wr.stats()->get_events( event_type::game_save ).last();
    if( last_save ) {
        auto time_played_it = last_save->first.find( "total_time_played" );
        if( time_played_it != last_save->first.end() &&
            time_played_it->second.type() == cata_variant_type::chrono_seconds ) {
            sw.time_played_at_last_load =
                time_played_it->second.get<std::chrono::seconds>();
        }
    }

    ccb::domains::character::init_existing_character( sw.u );
    // recalculate light level for correctly resuming crafting and disassembly
    ccb::domains::maps::build_map_cache( here, here.get_abs_sub().z() );

    ccb::sim::session::set_zoom( uistate.tileset_zoom );
    ccb::sim::session::set_overmap_zoom( uistate.overmap_tileset_zoom );
    // Ensure tileset display is synced with loaded zoom level
    ccb::sim::session::sync_tileset_zoom(
        uistate.tileset_zoom, uistate.overmap_tileset_zoom );
}

} // namespace

bool load( ccb::sim::WorldRuntime &wr, const save_t &name )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    WORLD *cur = wr.current_world();

    const cata_path worldpath = world_base_save_path( &wr );
    const bool recovering_transition = save_snapshot::dimension_transition_pending( worldpath );
    if( recovering_transition ) {
        if( cata_mp::is_client_mode( *wr.multiplayer_session() ) ) {
            ccb::sim::prompts::notify_gameplay_popup(
                "game_io::dimension_transition",
                _( "Load this character in single-player first to recover an interrupted dimension transition." ) );
            return false;
        }
        if( !save_snapshot::recover_dimension_transition( worldpath ) ) {
            debugmsg( "Could not recover interrupted dimension travel; refusing to load a partial save." );
            return false;
        }
    }
    const cata_path save_file_path = world_base_save_path( &wr ) /
                                     ( name.base_path() + SAVE_EXTENSION );

    cata::lua_platform::on_world_load_started();
    bool abort = false;

    using named_entry = std::pair<std::string, std::function<void()>>;
    const std::vector<named_entry> entries = {{
            {
                _( "Master save" ), [&]()
                {
                    // Now load up the master game data; factions (and more?)
                    load_master( wr );
                }
            },
            {
                _( "Dimension data" ), [&]()
                {
                    // Load up dimension specific data (ie; weather, overmapstate)
                    load_dimension_data( wr );
                }
            },
            {
                _( "Character save" ), [&]()
                {
                    sw.u = Character();
                    ccb::domains::character::set_save_id( sw.u, name.decoded_name() );

                    if( cur->has_compression_enabled() ) {
                        std::optional<zzip> z = zzip::load( ( save_file_path + zzip_suffix ).get_unrelative_path() );
                        abort = !z.has_value() ||
                                  !read_from_zzip_optional( z.value(), save_file_path.get_unrelative_path().filename(),
                        [&wr]( std::string_view sv ) {
                            unserialize( wr, std::string{ sv } );
                        } );
                    } else {
                        abort = !read_from_file(
                                    save_file_path,
                        [&wr, &save_file_path]( std::istream & is ) {
                            unserialize( wr, is, save_file_path );
                        } );
                    }
                }
            },
            {
                _( "Map memory" ), [&]()
                {
                    if( !cata_mp::is_client_mode( *wr.multiplayer_session() ) ) {
                        ccb::domains::character::load_map_memory( sw.u );
                    }
                }
            },
            {
                _( "Diary" ), [&]()
                {
                    ccb::domains::character::get_avatar_diary( sw.u )->load();
                }
            },
            {
                _( "Memorial" ), [&]()
                {
                    const cata_path log_filename =
                    worldpath / ( name.base_path() + SAVE_EXTENSION_LOG );
                    read_from_file_optional(
                        log_filename.get_unrelative_path(),
                    [&wr]( std::istream & is ) {
                        wr.memorial()->load( is );
                    } );
                }
            },
            {
                _( "Finalizing" ), [&]()
                {
#if defined(__ANDROID__)
                    const cata_path shortcuts_filename =
                    worldpath / ( name.base_path() + SAVE_EXTENSION_SHORTCUTS );
                    if( file_exist( shortcuts_filename ) ) {
                        load_shortcuts( wr, shortcuts_filename );
                    }
#endif
                    // Now that the player's worn items are updated, their sight limits need to be
                    // recalculated. (This would be cleaner if u.worn were private.)
                    sw.weather.update_solar_location();
                    ccb::domains::character::recalc_sight_limits( sw.u );

                    if( !sw.gamemode ) {
                        sw.gamemode = std::make_unique<special_game>();
                    }
                    sw.mostseen = 0; // ...and mostseen is 0, we haven't seen any monsters yet.
                    init_autosave( wr );
                    finalize_loaded_world_entities( wr, here );
                    finalize_loaded_world_caches( wr, here, *wr.events() );
                }
            },
        }
    };

    for( const named_entry &e : entries ) {
        ccb::sim::session::loading_ui_show( _( "Loading the save…" ), e.first );
        e.second();
        if( abort ) {
            ccb::sim::session::loading_ui_done();
            return false;
        }
    }

    ccb::sim::session::loading_ui_done();
    if( recovering_transition ) {
        ccb::sim::messages::push( here.world(),  m_warning,
                 _( "Interrupted dimension travel was recovered from the pre-travel rollback save." ) );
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

//Saves all factions and missions and npcs.
bool save_factions_missions_npcs( ccb::sim::WorldRuntime &wr )
{
    cata_path masterfile = world_base_save_path( &wr ) / SAVE_MASTER;
    return write_to_file( masterfile, [&]( std::ostream & fout ) {
        serialize_master( wr, fout );
    }, _( "factions data" ) );
}
//Saves per-dimension data like Weather and overmapbuffer state
bool save_dimension_data( ccb::sim::WorldRuntime &wr )
{
    cata_path data_file = current_dimension_save_path( wr ) / SAVE_DIMENSION_DATA;
    return write_to_file( data_file, [&]( std::ostream & fout ) {
        serialize_dimension_data( wr, fout );
    }, _( "dimension data" ) );
}
bool save_maps( ccb::sim::WorldRuntime &wr )
{
    try {
        map &primary = ccb::internal::game_split::sim_world_ref( wr ).m;
        auto &session = *wr.multiplayer_session();
        std::vector<std::reference_wrapper<const map>> resident{ std::cref( primary ) };
        if( session.has_regions() ) {
            const map_simulation_regions regions = session.simulation_regions( primary );
            for( const auto &entry : session.active_maps( primary ) ) {
                entry.get().save( &regions );
                if( &entry.get() != &primary ) {
                    resident.emplace_back( entry.get() );
                }
            }
        } else {
            primary.save();
        }
        wr.overmaps()->save(); // can throw
        wr.submaps()->save( false, resident ); // can throw
        return true;
    } catch( const std::exception &err ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "game_io::save_maps_failed",
            string_format( _( "Failed to save the maps: %s" ), err.what() ) );
        return false;
    }
}

bool save_player_data( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const cata_path playerfile = player_base_save_path( wr );
    WORLD *cur = wr.current_world();

    bool saved_data;
    if( cur->has_compression_enabled() ) {
        std::stringstream save;
        serialize_json( wr, save );
        std::filesystem::path save_path = ( playerfile + SAVE_EXTENSION +
                                            zzip_suffix ).get_unrelative_path();
        std::filesystem::path tmp_path = save_path;
        tmp_path.concat( ".tmp" ); // NOLINT(cata-u8-path)
        std::optional<zzip> z = zzip::load( save_path );
        if( !z ) {
            return false;
        }
        saved_data = z->add_file( ( playerfile + SAVE_EXTENSION ).get_unrelative_path().filename(),
                                  save.str() );
        if( saved_data && z->compact_to( tmp_path, 2.0 ) ) {
            z.reset();
            saved_data = rename_file( tmp_path, save_path );
        }
    } else {
        saved_data = write_to_file( playerfile + SAVE_EXTENSION, [&]( std::ostream & fout ) {
            serialize_json( wr, fout );
        }, _( "player data" ) );
    }
    const bool saved_map_memory = ccb::domains::character::save_map_memory( sw.u );
    const bool saved_log = write_to_file( playerfile + SAVE_EXTENSION_LOG, [&](
    std::ostream & fout ) {
        wr.memorial()->save( fout );
    }, _( "player memorial" ) );
#if defined(__ANDROID__)
    const bool saved_shortcuts = write_to_file( playerfile + SAVE_EXTENSION_SHORTCUTS, [&](
    std::ostream & fout ) {
        save_shortcuts( wr, fout );
    }, _( "quick shortcuts" ) );
#endif
    const bool saved_diary = ccb::domains::character::get_avatar_diary( sw.u )->store();
    return saved_data && saved_map_memory && saved_log && saved_diary
#if defined(__ANDROID__)
           && saved_shortcuts
#endif
           ;
}

bool save_achievements( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const std::string &achievement_dir = PATH_INFO::achievementdir();

    //Check if achievement dir exists
    if( !assure_dir_exist( achievement_dir ) ) {
        dbg( D_ERROR ) << "game:save_achievements: Unable to make achievement directory.";
        debugmsg( "Could not make '%s' directory", achievement_dir );
        return false;
    }

    // This sets the maximum length for the filename
    constexpr size_t suffix_len = 24 + 1;
    constexpr size_t max_name_len = FILENAME_MAX - suffix_len;

    const size_t name_len = sw.u.identity().name.size();
    // Here -1 leaves space for the ~
    const size_t truncated_name_len = ( name_len >= max_name_len ) ? ( max_name_len - 1 ) : name_len;

    std::ostringstream achievement_file_path;

    achievement_file_path << achievement_dir;

    if( options_manager::has_option( wr.options(), "ENCODING_CONV" ) &&
        !options_manager::get_option<bool>( wr.options(), "ENCODING_CONV" ) ) {
        // Use the default locale to replace non-printable characters with _ in the player name.
        std::locale locale{ "C" };
        std::replace_copy_if( std::begin( sw.u.identity().name ), std::begin( sw.u.identity().name ) + truncated_name_len,
                              std::ostream_iterator<char>( achievement_file_path ),
        [&]( const char c ) {
            return !std::isgraph( c, locale ) || !is_char_allowed( c );
        }, '_' );
    } else {
        std::replace_copy_if( std::begin( sw.u.identity().name ), std::end( sw.u.identity().name ),
                              std::ostream_iterator<char>( achievement_file_path ),
        [&]( const char c ) {
            return !is_char_allowed( c );
        }, '_' );
    }

    // Add a ~ if the player name was actually truncated.
    achievement_file_path << ( ( truncated_name_len != name_len ) ? "~-" : "-" );

    // Add world timestamp to distinguish characters from different worlds with the same name
    WORLD *cur = wr.current_world();
    achievement_file_path << cur->timestamp << "-";

    const int character_id = sw.u.getID().get_value();
    const std::string json_path_string = achievement_file_path.str() + std::to_string(
            character_id ) + ".json";

    return write_to_file( json_path_string, [&]( std::ostream & fout ) {
        wr.achievements()->write_json_achievements( fout, sw.u.identity().name );
    }, _( "player achievements" ) );

}

bool save_external_options_record( ccb::sim::WorldRuntime &wr )
{
    const cata_path externals = world_base_save_path( &wr ) / PATH_INFO::external_options();
    const bool saved_externals = write_to_file( externals, [&]( std::ostream & fout ) {
        JsonOut jout( fout );
        fout << "# This is saved for debugging purposes only.  Nothing in this file is ever read by the game."
             << std::endl;

        fout << "# This includes the values of all options, including externals, at the exact time of saving.  The purpose of this is to store a record of the game state as it existed."
             << std::endl;

        fout << "# Externals 'forced on' by mods or user edits to data/core/external_options.data.lua would not normally be visible in the save."
             << std::endl;

        jout.start_array();

        const options_manager::options_container &options = wr.options()->get_raw_options();

        for( const auto &elem : options ) {
            jout.start_object();

            jout.member( "info", elem.second.getTooltip() );
            jout.member( "default", elem.second.getDefaultText( false ) );
            jout.member( "name", elem.first );
            jout.member( "value", elem.second.getValue( true ) );

            jout.end_object();
        }

        jout.end_array();
    }, _( "external options record" ) );

    return saved_externals;
}

bool save( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    // Saving can pump UI events. These guards cover nested callbacks even if a
    // callback tries to enter through a different save entry point.
    if( sw.save_in_progress ) {
        return false;
    }
    restore_on_out_of_scope restore_saving( sw.save_in_progress );
    sw.save_in_progress = true;
    if( cata_mp::is_client_mode( *wr.multiplayer_session() ) ) {
        return !ccb::domains::character::has_guest_map_memory( sw.u ) ||
               ccb::domains::character::save_map_memory( sw.u );
    }
    std::optional<swap_map> primary_context;
    if( &wr.current_map() != &sw.m ) {
        primary_context.emplace( sw.m );
    }
    // total_time_played accumulates real wall-clock seconds, which is inherently
    // non-deterministic. Under input replay we freeze the delta at 0 so the
    // persisted playtime (written to both .pt and the character .sav) is
    // reproducible -- otherwise two A/B replay runs differ by the seconds they
    // happened to take. This is the only non-sim source the replay harness found.
    std::chrono::seconds time_since_load =
        replay_mode == replay_mode_t::replay
        ? std::chrono::seconds( 0 )
        : std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - sw.time_of_last_load );
    std::chrono::seconds total_time_played = sw.time_played_at_last_load + time_since_load;
    if constexpr( cata::lua_platform::is_enabled() ) {
        cata::lua_platform::before_save();
    }
    wr.events()->send<event_type::game_save>( time_since_load, total_time_played );
    try {
        if( !cata_mp::mp_save_remote_player( wr ) ||
            !save_player_data( wr ) ||
            !save_achievements( wr ) ||
            !save_factions_missions_npcs( wr ) ||
            !save_external_options_record( wr ) ||
            !save_dimension_data( wr ) ||
            !save_maps( wr ) ||
            !get_auto_pickup().save_character( &wr ) ||
            !get_auto_notes_settings().save( true, &wr ) ||
            !get_safemode().save_character( &wr ) ||
            !wr.zones()->save_zones() ||
            !write_to_file( world_base_save_path( &wr ) / "uistate.json", [&](
        std::ostream & fout ) {
        JsonOut jsout( fout );
            uistate.serialize( jsout );
        }, _( "uistate data" ) ) ) {
            debugmsg( "game not saved" );
            if constexpr( cata::lua_platform::is_enabled() ) {
                cata::lua_platform::after_save( false, "main game save failed" );
            }
            return false;
        } else {
            std::string platform_state_error;
            bool platform_state_saved = true;
            if constexpr( cata::lua_platform::is_enabled() ) {
                platform_state_saved = cata::lua_platform::save_persistent_state(
                                           &wr, platform_state_error );
                if( !platform_state_saved ) {
                    ccb::sim::messages::push( &wr,  m_warning,
                             _( "Game saved, but Lua-first Platform state could not be saved: %s" ),
                             platform_state_error );
                    if( sw.dimension_checkpoint_pending ) {
                        cata::lua_platform::after_save( false, platform_state_error );
                        return false;
                    }
                }
            }
            worldfactory *wf = wr.worlds();
            WORLD *cur = wr.current_world();
            wf->last_world_name = cur->world_name;
            wf->last_character_name = sw.u.identity().name;
            wf->save_last_world_info();
            const std::string save_id = ccb::domains::character::get_save_id( sw.u );
            cur->add_save( save_t::from_save_id( save_id ) );
            write_to_file( world_base_save_path( &wr ) / ( base64_encode(
            save_id ) + ".pt" ), [&total_time_played]( std::ostream & fout ) {
                fout.imbue( std::locale::classic() );
                fout << total_time_played.count();
            } );
#if defined(EMSCRIPTEN)
            // This will allow the window to be closed without a prompt, until do_turn()
            // is called.
            EM_ASM( window.game_unsaved = false; );
#endif
            if( sw.dimension_checkpoint_pending &&
                !save_snapshot::finish_dimension_transition( world_base_save_path( &wr ) ) ) {
                ccb::sim::messages::push( ( wf != nullptr ? wf->world() : nullptr ),  m_warning,
                         _( "Could not complete the dimension travel checkpoint.  Saving will be retried." ) );
                if constexpr( cata::lua_platform::is_enabled() ) {
                    cata::lua_platform::after_save( false, "dimension recovery marker could not be removed" );
                }
                return false;
            }
            sw.dimension_checkpoint_pending = false;
            if constexpr( cata::lua_platform::is_enabled() ) {
                cata::lua_platform::after_save( platform_state_saved,
                                                platform_state_error );
            }
            return true;
        }
    } catch( std::ios::failure & ) {
        if constexpr( cata::lua_platform::is_enabled() ) {
            cata::lua_platform::after_save( false, "I/O failure while saving game" );
        }
        ccb::sim::prompts::notify_gameplay_popup(
            "game_io::save_player_data_failed", _( "Failed to save game data" ) );
        return false;
    }
}

std::vector<std::string> list_active_saves( ccb::sim::WorldRuntime &wr )
{
    WORLD *cur = wr.current_world();
    std::vector<std::string> saves;
    for( save_t &worldsave : cur->world_saves ) {
        saves.push_back( worldsave.decoded_name() );
    }
    return saves;
}

/**
 * Writes information about the character out to a text file timestamped with
 * the time of the file was made. This serves as a record of the character's
 * state at the time the memorial was made (usually upon death) and
 * accomplishments in a human-readable format.
 */
void write_memorial_file( ccb::sim::WorldRuntime &wr, std::string sLastWords )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    WORLD *cur = wr.current_world();
    const std::string &memorial_dir = PATH_INFO::memorialdir();
    const std::string &memorial_active_world_dir = memorial_dir +
        cur->world_name + "/";

    //Check if both dirs exist. Nested assure_dir_exist fails if the first dir of the nested dir does not exist.
    if( !assure_dir_exist( memorial_dir ) ) {
        dbg( D_ERROR ) << "game:write_memorial_file: Unable to make memorial directory.";
        debugmsg( "Could not make '%s' directory", memorial_dir );
        return;
    }

    if( !assure_dir_exist( memorial_active_world_dir ) ) {
        dbg( D_ERROR ) <<
        "game:write_memorial_file: Unable to make active world directory in memorial directory.";
        debugmsg( "Could not make '%s' directory", memorial_active_world_dir );
        return;
    }

    // <name>-YYYY-MM-DD-HH-MM-SS.txt
    //       123456789012345678901234 ~> 24 chars + a null
    constexpr size_t suffix_len   = 24 + 1;
    constexpr size_t max_name_len = FILENAME_MAX - suffix_len;

    const size_t name_len = sw.u.identity().name.size();
    // Here -1 leaves space for the ~
    const size_t truncated_name_len = ( name_len >= max_name_len ) ? ( max_name_len - 1 ) : name_len;

    std::ostringstream memorial_file_path;
    memorial_file_path << memorial_active_world_dir;

    if( options_manager::has_option( wr.options(), "ENCODING_CONV" ) &&
        !options_manager::get_option<bool>( wr.options(), "ENCODING_CONV" ) ) {
        // Use the default locale to replace non-printable characters with _ in the player name.
        std::locale locale {"C"};
        std::replace_copy_if( std::begin( sw.u.identity().name ), std::begin( sw.u.identity().name ) + truncated_name_len,
                              std::ostream_iterator<char>( memorial_file_path ),
        [&]( const char c ) {
            return !std::isgraph( c, locale ) || !is_char_allowed( c );
        }, '_' );
    } else {
        std::replace_copy_if( std::begin( sw.u.identity().name ), std::end( sw.u.identity().name ),
                              std::ostream_iterator<char>( memorial_file_path ),
        [&]( const char c ) {
            return !is_char_allowed( c );
        }, '_' );
    }

    // Add a ~ if the player name was actually truncated.
    memorial_file_path << ( ( truncated_name_len != name_len ) ? "~-" : "-" );

    // Add a timestamp for uniqueness.

#if defined(_WIN32)
    SYSTEMTIME current_time;
    GetLocalTime( &current_time );
    memorial_file_path << string_format( "%d-%02d-%02d-%02d-%02d-%02d",
                                         current_time.wYear, current_time.wMonth, current_time.wDay,
                                         current_time.wHour, current_time.wMinute, current_time.wSecond );
#else
    // NOLINTNEXTLINE(modernize-avoid-c-arrays)
    char buffer[suffix_len] {};
    std::time_t t = std::time( nullptr );
    tm current_time;
    localtime_r( &t, &current_time );
    size_t result = std::strftime( buffer, suffix_len, "%Y-%m-%d-%H-%M-%S", &current_time );
    if( result == 0 ) {
        cata_fatal( "Could not construct filename" );
    }
    memorial_file_path << buffer;
#endif

    const std::string text_path_string = memorial_file_path.str() + ".txt";
    const std::string json_path_string = memorial_file_path.str() + ".json";

    write_to_file( text_path_string, [&]( std::ostream & fout ) {
        wr.memorial()->write_text_memorial( fout, sLastWords );
    }, _( "player memorial" ) );

    write_to_file( json_path_string, [&]( std::ostream & fout ) {
        wr.memorial()->write_json_memorial( fout );
    }, _( "player memorial" ) );
}

void init_autosave( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    sw.moves_since_last_save = 0;
    sw.last_save_timestamp = std::time( nullptr );
}

void quicksave( ccb::sim::WorldRuntime &wr, bool automatic )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    // Android can pump focus events from loading screens and save popups.
    // Only save a running session, never a half-loaded character/map or a save
    // already in progress. Check this here so every quicksave caller is safe.
    WORLD *cur = wr.current_world();
    if( cur == nullptr || sw.new_game ||
        !sw.should_draw || sw.uquit != QUIT_NO || sw.save_in_progress || sw.quicksave_in_progress ) {
        return;
    }
    restore_on_out_of_scope restore_quicksaving( sw.quicksave_in_progress );
    sw.quicksave_in_progress = true;
    if( cata_mp::is_client_mode( *wr.multiplayer_session() ) ) {
        if( !save( wr ) ) {
            ccb::sim::messages::push( &wr,  m_bad, _( "Could not save your exploration memory." ) );
        }
        return;
    }
    const bool finishing_dimension_rollback = !automatic &&
        save_snapshot::dimension_rollback_exists( cur->folder_path() );
    //Don't autosave if the player hasn't done anything since the last autosave/quicksave,
    if( !sw.moves_since_last_save && !sw.dimension_checkpoint_pending &&
        !cur->world_saves.empty() && !finishing_dimension_rollback ) {
        return;
    }
    ccb::sim::messages::push( &wr,  m_info, _( "Saving game, this may take a while." ) );

    time_t now = std::time( nullptr ); //timestamp for start of saving procedure

    //perform save
    bool saved = false;
    ccb::sim::prompts::with_gameplay_static_popup(
        _( "Saving game, this may take a while." ),
    [&]() {
        ccb::sim::prompts::redraw_gameplay_ui();
        ccb::sim::session::refresh_display();
        saved = save( wr );
    } );
    if( !saved ) {
        return;
    }
    if( !automatic ) {
        discard_dimension_rollback_snapshot( wr );
    }
    //Now reset counters for autosaving, so we don't immediately autosave after a quicksave or autosave.
    sw.moves_since_last_save = 0;
    sw.last_save_timestamp = now;
}

void quickload( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( cata_mp::is_client_mode( *wr.multiplayer_session() ) ) {
        return;
    }
    WORLD *cur = wr.current_world();
    if( cur == nullptr ) {
        return;
    }

    const std::string &save_id = ccb::domains::character::get_save_id( sw.u );
    const save_t save_file = save_t::from_save_id( save_id );

    if( !cur->save_exists( save_file ) ) {
        ccb::sim::prompts::prompt_gameplay_getkey(
            "game_io::quickload_missing", _( "No saves for current character yet." ) );
        return;
    }

    const cata_path world_dir = cur->folder_path();
    const bool restore_dimension_rollback = save_snapshot::dimension_rollback_exists( world_dir );
    if( sw.moves_since_last_save == 0 && !restore_dimension_rollback ) {
        // Nothing has happened since the last save; no need to reload.
        return;
    }

    if( restore_dimension_rollback ) {
        // Dimension travel writes maps before its safety checkpoint.  Restore
        // the complete pre-travel world, not just its older character file.
        wr.submaps()->clear();
        wr.overmaps()->clear();
        sw.m = map();
        if( !save_snapshot::restore_dimension_rollback( world_dir ) ) {
            ccb::sim::prompts::prompt_gameplay_getkey(
                "game_io::quickload_rollback_failed", _( "Failed to restore the pre-travel save." ) );
            reload_active_save( wr, save_file );
            return;
        }
        cur->invalidate_compression_cache();
    }

    if( reload_active_save( wr, save_file ) ) {
        ccb::sim::messages::push( &wr,  _( "Quick load successful!" ) );
        sw.moves_since_last_save = 0;
        sw.last_save_timestamp = std::time( nullptr );
    } else {
        ccb::sim::prompts::prompt_gameplay_getkey(
            "game_io::quickload_failed", _( "Quick load failed!" ) );
    }
}

void snapshot_menu( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( cata_mp::is_client_mode( *wr.multiplayer_session() ) ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "game_io::snapshot_host_only", _( "Only the co-op host can manage world snapshots." ) );
        return;
    }
    WORLD *cur = wr.current_world();
    if( cur == nullptr ) {
        return;
    }
    const cata_path world_dir = cur->folder_path();

    while( true ) {
        const save_snapshot::menu_selection sel =
            save_snapshot::query_snapshot_menu( world_dir, _( "Snapshots" ),
                                                _( "Load this snapshot" ) );

        if( sel.action == save_snapshot::menu_action::none ) {
            return;
        }

        if( sel.action == save_snapshot::menu_action::create ) {
            // Persist current progress, then snapshot the whole world directory.
            if( !save( wr ) ) {
                ccb::sim::prompts::prompt_gameplay_getkey(
                    "game_io::snapshot_save_failed", _( "Could not save the game before taking a snapshot." ) );
                continue;
            }
            discard_dimension_rollback_snapshot( wr );
            if( save_snapshot::make_snapshot( world_dir, sel.new_name, sw.u.get_name(),
                                              to_turn<int>( calendar::now( wr ) ) ) ) {
                ccb::sim::messages::push( &wr,  _( "Snapshot \"%s\" saved." ), sel.new_name );
            } else {
                ccb::sim::prompts::prompt_gameplay_getkey(
                    "game_io::snapshot_create_failed", _( "Failed to create the snapshot." ) );
            }
            continue;
        }

        if( sel.action == save_snapshot::menu_action::remove ) {
            if( ccb::sim::prompts::confirm_gameplay_yn(
                    "game_io::snapshot_delete",
                    string_format( _( "Permanently delete snapshot \"%s\"?" ), sel.chosen.name ) ) ) {
                save_snapshot::delete_snapshot( world_dir, sel.chosen.dir_name );
            }
            continue;
        }

        // menu_action::load
        if( !ccb::sim::prompts::confirm_gameplay_yn(
                "game_io::snapshot_load",
                string_format( _( "Load snapshot \"%s\"?  Unsaved progress will be lost." ),
                               sel.chosen.name ) ) ) {
            continue;
        }

        // Drop in-memory map/overmap buffers BEFORE touching the files on disk.
        // On Windows the prefetcher can hold mmap handles on maps/*.zzip, which
        // would make the restore's deletes fail; clearing here releases them.
        wr.submaps()->clear();
        wr.overmaps()->clear();
        sw.m = map();

        if( !save_snapshot::restore_snapshot( world_dir, sel.chosen.dir_name ) ) {
            ccb::sim::prompts::prompt_gameplay_getkey(
                "game_io::snapshot_restore_failed", _( "Failed to restore the snapshot." ) );
            return;
        }
        // The on-disk compression state may differ from before; force a re-probe
        // so load() picks the right codec.
        cur->invalidate_compression_cache();

        const save_t save_file = save_t::from_save_id( ccb::domains::character::get_save_id( sw.u ) );
        if( reload_active_save( wr, save_file ) ) {
            ccb::sim::messages::push( &wr,  _( "Snapshot \"%s\" loaded." ), sel.chosen.name );
        } else {
            ccb::sim::prompts::prompt_gameplay_getkey(
                "game_io::snapshot_reload_failed", _( "Snapshot restored on disk, but reloading failed." ) );
        }
        return; // game state reloaded (or bailed to menu); leave the menu
    }
}

void quit_to_last_snapshot( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( cata_mp::is_client_mode( *wr.multiplayer_session() ) ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "game_io::quit_snapshot_host_only", _( "Only the co-op host can restore a world snapshot." ) );
        return;
    }
    WORLD *cur = wr.current_world();
    if( cur == nullptr ) {
        return;
    }
    const cata_path world_dir = cur->folder_path();

    const std::vector<save_snapshot::snapshot_info> snaps =
        save_snapshot::list_snapshots( world_dir );
    if( snaps.empty() ) {
        ccb::sim::prompts::prompt_gameplay_getkey(
            "game_io::quit_snapshot_none", _( "There are no snapshots to return to." ) );
        return;
    }

    // list_snapshots() is sorted newest-first.
    const save_snapshot::snapshot_info &latest = snaps.front();

    if( !ccb::sim::prompts::confirm_gameplay_yn(
            "game_io::quit_snapshot_confirm",
            string_format(
                _( "Quit to the most recent snapshot \"%s\"?  Progress since then will be lost." ),
                latest.name ) ) ) {
        return;
    }

    // Drop in-memory buffers and the live map BEFORE touching files: it releases
    // any mmap handles (so the restore's deletes succeed on Windows) and avoids
    // leaving the map holding freed submap pointers.
    wr.submaps()->clear();
    wr.overmaps()->clear();
    sw.m = map();

    // Restore the snapshot's files over the world, then quit WITHOUT saving so
    // the discarded progress is never written back. The on-disk world is now a
    // consistent snapshot state, which avoids the corruption risk of a plain
    // "quit without saving". The restored save is loaded next time the world is
    // opened from the main menu. restore_snapshot is atomic: on failure the
    // world is rolled back intact, but our in-memory state is already torn down,
    // so quit to the main menu regardless.
    if( !save_snapshot::restore_snapshot( world_dir, latest.dir_name ) ) {
        ccb::sim::prompts::prompt_gameplay_getkey(
            "game_io::quit_snapshot_restore_failed", _( "Failed to restore the snapshot." ) );
    }
    cur->invalidate_compression_cache();

    sw.u.set_moves( 0 );
    sw.uquit = QUIT_NOSAVED;
}

void save_pending_dimension_checkpoint( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    WORLD *cur = wr.current_world();
    if( !sw.dimension_checkpoint_pending || cur == nullptr ||
        sw.new_game || !sw.should_draw || sw.uquit != QUIT_NO || sw.save_in_progress ||
        cata_mp::is_client_mode( *wr.multiplayer_session() ) || sw.u.is_dead_state() ) {
        return;
    }
    // Bypass periodic autosave settings: source maps have already been written,
    // so an older character save no longer describes those maps. On failure the
    // pending flag remains set, allowing a retry at the next safe boundary.
    save( wr );
}

void ensure_dimension_rollback_snapshot( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    WORLD *cur = wr.current_world();
    if( cur == nullptr || cur->world_saves.empty() ) {
        return;
    }
    const cata_path world_dir = cur->folder_path();
    if( !save_snapshot::dimension_rollback_exists( world_dir ) &&
        !save_snapshot::make_dimension_rollback( world_dir, sw.u.get_name(),
                to_turn<int>( calendar::now( wr ) ) ) ) {
        ccb::sim::messages::push( &wr,  m_warning,
                                  _( "Could not preserve the last save before dimension travel." ) );
    }
}

void discard_dimension_rollback_snapshot( ccb::sim::WorldRuntime &wr )
{
    WORLD *cur = wr.current_world();
    if( cur == nullptr ) {
        return;
    }
    const cata_path world_dir = cur->folder_path();
    if( save_snapshot::dimension_transition_pending( world_dir ) ) {
        return;
    }
    if( save_snapshot::dimension_rollback_exists( world_dir ) &&
        !save_snapshot::delete_dimension_rollback( world_dir ) ) {
        ccb::sim::messages::push( &wr,  m_warning,
                                  _( "Could not remove the outdated dimension rollback save." ) );
    }
}

void autosave( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    //Don't autosave if the min-autosave interval has not passed since the last autosave/quicksave.
    if( std::time( nullptr ) < sw.last_save_timestamp + 60 * options_manager::get_option<int>
        ( wr.options(), "AUTOSAVE_MINUTES" ) ) {
        return;
    }
    quicksave( wr, true );    //Driving checks are handled by quicksave()
}

} // namespace ccb::domains::game

cata_path PATH_INFO::player_base_save_path( const ccb::sim::WorldRuntime *const world )
{
    return world != nullptr ? ::player_base_save_path( *world ) : PATH_INFO::savedir_path();
}

cata_path PATH_INFO::world_base_save_path( const ccb::sim::WorldRuntime *const world )
{
    return ::world_base_save_path( world );
}

cata_path PATH_INFO::dimensions_save_path( const ccb::sim::WorldRuntime *const world )
{
    return world != nullptr ? ::dimensions_save_path( *world ) :
           ( PATH_INFO::savedir_path() / "dimensions" );
}

cata_path PATH_INFO::current_dimension_save_path( const ccb::sim::WorldRuntime *const world )
{
    return world != nullptr ? ::current_dimension_save_path( *world ) : PATH_INFO::savedir_path();
}

cata_path PATH_INFO::current_dimension_player_save_path( const ccb::sim::WorldRuntime *const world )
{
    return world != nullptr ? ::current_dimension_player_save_path( *world ) :
           PATH_INFO::savedir_path();
}
