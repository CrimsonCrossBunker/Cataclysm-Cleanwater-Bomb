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
#include "avatar.h"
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
#include "game.h"
#include "domains/game/sim_world.h"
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
    return world_base_save_path( &wr ) / base64_encode( wr.u().get_save_id() );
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
    return current_dimension_save_path( wr ) / base64_encode( wr.u().get_save_id() );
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

// Load everything that will not depend on any mods
void game::load_static_data()
{
    // UI stuff, not mod-specific per definition
    ccb::sim::session::input_init();            // Load input config JSON
    // Init mappings for loading the json stuff
    DynamicDataLoader::get_instance();
    fullscreen = false;
    was_fullscreen = false;
    show_panel_adm = false;

    // These functions do not load stuff from json.
    // The content they load/initialize is hardcoded into the program.
    // Therefore they can be loaded here.
    // If this changes (if they load data from json), they have to
    // be moved to game::load_mod or game::load_core_data

    get_auto_pickup().load_global();
    get_auto_notes_settings().load( false, &runtime() );
    get_safemode().load_global();
}

bool game::check_mod_data( const std::vector<mod_id> &opts )
{
    const DynamicDataLoader::scoped_force_verification force_verify_guard;
    worldfactory *wf = runtime().worlds();
    mapbuffer *mb = runtime().submaps();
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
            load_core_data();
            DynamicDataLoader::get_instance().finalize_loaded_data();
        } catch( const std::exception &err ) {
            std::cerr << "Error loading data from json: " << err.what() << std::endl;
            data_valid = false;
        }

        std::string world_name = test_world->world_name;
        wf->delete_world( world_name, true );

        mb->clear();
        runtime().overmaps()->clear();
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
            load_core_data();
            on_out_of_scope restore_options( [this]() {
                if( options_manager *const opts = runtime().options() ) {
                    opts->restore_mod_world_options();
                }
            } );

            // Match normal world loading: dependencies first, then only the
            // interactions whose companion Mods are actually enabled.
            std::vector<mod_id> platform_order = tree.get_dependencies_of_X_as_strings( mod.ident );
            platform_order.push_back( mod.ident );
            canonicalize_mod_list( platform_order );
            test_world->active_mod_order = platform_order;
            load_packs( _( "Checking files" ), platform_order );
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
        runtime().overmaps()->clear();
        if( !mod_valid ) {
            return false;
        }
    }
    return data_valid;
}

bool game::is_core_data_loaded() const
{
    return DynamicDataLoader::get_instance().is_data_finalized();
}

void game::load_core_data()
{
    // core data can be loaded only once and must be first
    // anyway.
    DynamicDataLoader::get_instance().unload_data();
    if( options_manager *const opts = runtime().options() ) {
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

void game::load_data_from_dir( const cata_path &path, const std::string &src )
{
    DynamicDataLoader::get_instance().load_data_from_path( path, src );
}

void game::load_mod_data_from_dir( const cata_path &path, const std::string &src )
{
    DynamicDataLoader::get_instance().load_mod_data_from_path( path, src );
}
void game::load_mod_interaction_data_from_dir( const cata_path &path, const std::string &src )
{
    DynamicDataLoader::get_instance().load_mod_interaction_files_from_path( path, src );
}

void game::load_map( const tripoint_abs_sm &pos_sm,
                     const bool pump_events )
{
    map &here = runtime().current_map();
    if( here.is_reality_bubble() && multiplayer_session().has_regions() ) {
        const map_simulation_regions regions = multiplayer_session().simulation_regions( here );
        here.save( &regions );
        here.load( pos_sm, true, false, &regions );
    } else {
        here.load( pos_sm, true, pump_events );
    }
}

void game::move_save_to_graveyard()
{
    const cata_path save_dir      = world_base_save_path( &runtime() );
    const cata_path graveyard_dir = PATH_INFO::graveyarddir_path() / timestamp_now();
    const std::string prefix      = base64_encode( sim_world().u.get_save_id() ) + ".";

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

void game::load_master()
{
    const cata_path datafile = world_base_save_path( &runtime() ) / SAVE_MASTER;
    read_from_file_optional( datafile, [this, &datafile]( std::istream & is ) {
        unserialize_master( datafile, is );
    } );
}

bool game::load_dimension_data()
{
    const cata_path datafile = current_dimension_save_path( runtime() ) / SAVE_DIMENSION_DATA;
    // If dimension_data.gsav doesn't exist, return false
    return read_from_file_optional( datafile, [this, &datafile]( std::istream & is ) {
        unserialize_dimension_data( datafile, is );
    } );
}

bool game::load( const std::string &world )
{
    worldfactory *wf = runtime().worlds();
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
        if( !setup() ) {
            return false;
        }
        load( wptr->world_saves.front() );
    } catch( const std::exception &err ) {
        debugmsg( "cannot load world '%s': %s", world, err.what() );
        return false;
    }

    return true;
}

namespace
{

void finalize_loaded_world_entities( game &gm, map &here )
{
    get_auto_pickup().load_character( &gm.runtime() ); // Load character auto pickup rules
    get_auto_notes_settings().load( true, &gm.runtime() ); // Load character auto notes settings
    get_safemode().load_character( &gm.runtime() ); // Load character safemode rules
    gm.runtime().zones()->load_zones(); // Load character world zones
    read_from_file_optional_json(
        world_base_save_path( &gm.runtime() ) / "uistate.json",
    [&gm]( const JsonValue & jsin ) {
        jsin.bind_world( &gm.runtime() );
        uistate.deserialize( jsin.get_object() );
    } );
    gm.bind_local_player_control();
    gm.reload_npcs();
    cata_mp::mp_cleanup_stale_npcs_after_load( gm.runtime() );
    gm.validate_npc_followers();
    gm.validate_mounted_npcs();
    gm.validate_camps();
    gm.validate_linked_vehicles();
    gm.update_map( gm.sim_world().u );
    for( item *&e : gm.sim_world().u.inv_dump() ) {
        e->set_owner( gm.sim_world().u );
    }
    // legacy, needs to be here as we access the map.
    if( !gm.sim_world().u.getID().is_valid() ) {
        // player does not have a real id, so assign a new one,
        ccb::domains::character::setID( gm.sim_world().u, gm.assign_npc_id() );
        // The vehicle stores the IDs of the boarded players, so update it, too.
        if( gm.sim_world().u.body_state().in_vehicle ) {
            if( const std::optional<vpart_reference> vp = here.veh_at(
                    gm.sim_world().u.pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
                vp->part().passenger_id = gm.sim_world().u.getID();
            }
        }
    }

    // Old saves acquire an identity once; the normal player
    // save persists it alongside its current Character.
    gm.sim_world().u.ensure_player_id();
    gm.bind_local_player_control();
}

void finalize_loaded_world_caches( game &gm, map &here, event_bus &ev_bus )
{
    // populate calendar caches now, after active world is set, but before we do
    // anything else, to ensure they pick up the correct value from the save's
    // worldoptions
    calendar::set_eternal_season( options_manager::get_option<bool>( gm.runtime().options(),
            "ETERNAL_SEASON" ) );
    calendar::set_season_length( options_manager::get_option<int>( gm.runtime().options(),
            "SEASON_LENGTH" ) );

    calendar::set_eternal_night(
        options_manager::get_option<std::string>( gm.runtime().options(),
                "ETERNAL_TIME_OF_DAY" ) == "night" );
    calendar::set_eternal_day(
        options_manager::get_option<std::string>( gm.runtime().options(),
                "ETERNAL_TIME_OF_DAY" ) == "day" );

    gm.sim_world().u.reset();
    cata::lua_platform::on_world_ready( false, &gm.runtime(), [&gm]() {
        gm.sim_world().u.recalculate_enchantment_cache();
        gm.sim_world().u.enchantment_cache->activate_passive( gm.sim_world().u );
    } );
    for( const cata::event &event : gm.stats().take_restored_avatar_events() ) {
        cata::lua_platform::on_restored_avatar_event( event );
    }
    ev_bus.send<event_type::game_load>( getVersionString() );
    gm.sim_world().time_of_last_load = std::chrono::steady_clock::now();
    gm.sim_world().time_played_at_last_load = std::chrono::seconds( 0 );
    std::optional<event_multiset::summaries_type::value_type> last_save =
        gm.stats().get_events( event_type::game_save ).last();
    if( last_save ) {
        auto time_played_it = last_save->first.find( "total_time_played" );
        if( time_played_it != last_save->first.end() &&
            time_played_it->second.type() == cata_variant_type::chrono_seconds ) {
            gm.sim_world().time_played_at_last_load =
                time_played_it->second.get<std::chrono::seconds>();
        }
    }

    ccb::domains::character::init_existing_character( gm.sim_world().u );
    // recalculate light level for correctly resuming crafting and disassembly
    ccb::domains::maps::build_map_cache( here, here.get_abs_sub().z() );

    ccb::sim::session::set_zoom( uistate.tileset_zoom );
    ccb::sim::session::set_overmap_zoom( uistate.overmap_tileset_zoom );
    // Ensure tileset display is synced with loaded zoom level
    ccb::sim::session::sync_tileset_zoom(
        uistate.tileset_zoom, uistate.overmap_tileset_zoom );
}

} // namespace

bool game::load( const save_t &name )
{
    map &here = runtime().current_map();
    WORLD *cur = runtime().current_world();

    const cata_path worldpath = world_base_save_path( &runtime() );
    const bool recovering_transition = save_snapshot::dimension_transition_pending( worldpath );
    if( recovering_transition ) {
        if( cata_mp::is_client_mode( multiplayer_session() ) ) {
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
    const cata_path save_file_path = world_base_save_path( &runtime() ) /
                                     ( name.base_path() + SAVE_EXTENSION );

    cata::lua_platform::on_world_load_started();
    bool abort = false;

    using named_entry = std::pair<std::string, std::function<void()>>;
    const std::vector<named_entry> entries = {{
            {
                _( "Master save" ), [&]()
                {
                    // Now load up the master game data; factions (and more?)
                    load_master();
                }
            },
            {
                _( "Dimension data" ), [&]()
                {
                    // Load up dimension specific data (ie; weather, overmapstate)
                    load_dimension_data();
                }
            },
            {
                _( "Character save" ), [&]()
                {
                    sim_world().u = avatar();
                    sim_world().u.set_save_id( name.decoded_name() );

                    if( cur->has_compression_enabled() ) {
                        std::optional<zzip> z = zzip::load( ( save_file_path + zzip_suffix ).get_unrelative_path() );
                        abort = !z.has_value() ||
                                  !read_from_zzip_optional( z.value(), save_file_path.get_unrelative_path().filename(),
                        [this]( std::string_view sv ) {
                            unserialize( std::string{ sv } );
                        } );
                    } else {
                        abort = !read_from_file(
                                    save_file_path,
                        [this, &save_file_path]( std::istream & is ) {
                            unserialize( is, save_file_path );
                        } );
                    }
                }
            },
            {
                _( "Map memory" ), [&]()
                {
                    if( !cata_mp::is_client_mode( multiplayer_session() ) ) {
                        sim_world().u.load_map_memory();
                    }
                }
            },
            {
                _( "Diary" ), [&]()
                {
                    sim_world().u.get_avatar_diary()->load();
                }
            },
            {
                _( "Memorial" ), [&]()
                {
                    const cata_path log_filename =
                    worldpath / ( name.base_path() + SAVE_EXTENSION_LOG );
                    read_from_file_optional(
                        log_filename.get_unrelative_path(),
                    [this]( std::istream & is ) {
                        memorial().load( is );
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
                        load_shortcuts( shortcuts_filename );
                    }
#endif
                    // Now that the player's worn items are updated, their sight limits need to be
                    // recalculated. (This would be cleaner if u.worn were private.)
                    sim_world().weather.update_solar_location();
                    ccb::domains::character::recalc_sight_limits( sim_world().u );

                    if( !sim_world().gamemode ) {
                        sim_world().gamemode = std::make_unique<special_game>();
                    }
                    sim_world().mostseen = 0; // ...and mostseen is 0, we haven't seen any monsters yet.
                    init_autosave();
                    finalize_loaded_world_entities( *this, here );
                    finalize_loaded_world_caches( *this, here, events() );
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

void game::load_world_modfiles()
{
    WORLD *cur = runtime().current_world();
    auto &mods = cur->active_mod_order;
    on_out_of_scope restore_options( [this]() {
        if( options_manager *const opts = runtime().options() ) {
            opts->restore_mod_world_options();
        }
    } );

    canonicalize_mod_list( mods );

    // require at least one core mod (saves before version 6 may implicitly require dda pack)
    const mod_manager *const mman = runtime().worlds() != nullptr ?
                                    &runtime().worlds()->get_mod_manager() : nullptr;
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
    load_packs( _( "Loading files" ), mods );

    // Load additional mods from that world-specific folder
    load_mod_data_from_dir( world_base_save_path( &runtime() ) / "mods", "custom" );
    load_mod_interaction_data_from_dir( world_base_save_path( &runtime() ) / "mods" /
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
    cata::lua_platform::commit_prepared_mods( &runtime() );
    restore_options.cancel();
}

void game::load_packs( const std::string &msg, const std::vector<mod_id> &packs )
{
    auto canonical_packs = packs;
    canonicalize_mod_list( canonical_packs );
    ammunition_type::set_mod_load_order( canonical_packs );
    requirement_data::set_mod_load_order( canonical_packs );
    DynamicDataLoader::get_instance().set_mod_load_order( canonical_packs );
    worldfactory *const wf = runtime().worlds();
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
        if( options_manager *const opts = runtime().options() ) {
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
bool game::save_factions_missions_npcs()
{
    cata_path masterfile = world_base_save_path( &runtime() ) / SAVE_MASTER;
    return write_to_file( masterfile, [&]( std::ostream & fout ) {
        serialize_master( fout );
    }, _( "factions data" ) );
}
//Saves per-dimension data like Weather and overmapbuffer state
bool game::save_dimension_data()
{
    cata_path data_file = current_dimension_save_path( runtime() ) / SAVE_DIMENSION_DATA;
    return write_to_file( data_file, [&]( std::ostream & fout ) {
        serialize_dimension_data( fout );
    }, _( "dimension data" ) );
}
bool game::save_maps()
{
    try {
        map &primary = sim_world().m;
        auto &session = multiplayer_session();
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
        runtime().overmaps()->save(); // can throw
        runtime().submaps()->save( false, resident ); // can throw
        return true;
    } catch( const std::exception &err ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "game_io::save_maps_failed",
            string_format( _( "Failed to save the maps: %s" ), err.what() ) );
        return false;
    }
}

bool game::save_player_data()
{
    const cata_path playerfile = player_base_save_path( runtime() );
    WORLD *cur = runtime().current_world();

    bool saved_data;
    if( cur->has_compression_enabled() ) {
        std::stringstream save;
        serialize_json( save );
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
            serialize_json( fout );
        }, _( "player data" ) );
    }
    const bool saved_map_memory = sim_world().u.save_map_memory();
    const bool saved_log = write_to_file( playerfile + SAVE_EXTENSION_LOG, [&](
    std::ostream & fout ) {
        memorial().save( fout );
    }, _( "player memorial" ) );
#if defined(__ANDROID__)
    const bool saved_shortcuts = write_to_file( playerfile + SAVE_EXTENSION_SHORTCUTS, [&](
    std::ostream & fout ) {
        save_shortcuts( fout );
    }, _( "quick shortcuts" ) );
#endif
    const bool saved_diary = sim_world().u.get_avatar_diary()->store();
    return saved_data && saved_map_memory && saved_log && saved_diary
#if defined(__ANDROID__)
           && saved_shortcuts
#endif
           ;
}

bool game::save_achievements()
{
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

    const size_t name_len = sim_world().u.identity().name.size();
    // Here -1 leaves space for the ~
    const size_t truncated_name_len = ( name_len >= max_name_len ) ? ( max_name_len - 1 ) : name_len;

    std::ostringstream achievement_file_path;

    achievement_file_path << achievement_dir;

    if( options_manager::has_option( runtime().options(), "ENCODING_CONV" ) &&
        !options_manager::get_option<bool>( runtime().options(), "ENCODING_CONV" ) ) {
        // Use the default locale to replace non-printable characters with _ in the player name.
        std::locale locale{ "C" };
        std::replace_copy_if( std::begin( sim_world().u.identity().name ), std::begin( sim_world().u.identity().name ) + truncated_name_len,
                              std::ostream_iterator<char>( achievement_file_path ),
        [&]( const char c ) {
            return !std::isgraph( c, locale ) || !is_char_allowed( c );
        }, '_' );
    } else {
        std::replace_copy_if( std::begin( sim_world().u.identity().name ), std::end( sim_world().u.identity().name ),
                              std::ostream_iterator<char>( achievement_file_path ),
        [&]( const char c ) {
            return !is_char_allowed( c );
        }, '_' );
    }

    // Add a ~ if the player name was actually truncated.
    achievement_file_path << ( ( truncated_name_len != name_len ) ? "~-" : "-" );

    // Add world timestamp to distinguish characters from different worlds with the same name
    WORLD *cur = runtime().current_world();
    achievement_file_path << cur->timestamp << "-";

    const int character_id = sim_world().u.getID().get_value();
    const std::string json_path_string = achievement_file_path.str() + std::to_string(
            character_id ) + ".json";

    return write_to_file( json_path_string, [&]( std::ostream & fout ) {
        runtime().achievements()->write_json_achievements( fout, sim_world().u.identity().name );
    }, _( "player achievements" ) );

}

bool game::save_external_options_record()
{
    const cata_path externals = world_base_save_path( &runtime() ) / PATH_INFO::external_options();
    const bool saved_externals = write_to_file( externals, [&]( std::ostream & fout ) {
        JsonOut jout( fout );
        fout << "# This is saved for debugging purposes only.  Nothing in this file is ever read by the game."
             << std::endl;

        fout << "# This includes the values of all options, including externals, at the exact time of saving.  The purpose of this is to store a record of the game state as it existed."
             << std::endl;

        fout << "# Externals 'forced on' by mods or user edits to data/core/external_options.data.lua would not normally be visible in the save."
             << std::endl;

        jout.start_array();

        const options_manager::options_container &options = runtime().options()->get_raw_options();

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

// Saving can pump UI events. These guards cover nested callbacks even if a
// callback tries to enter through a different save entry point.
static bool save_in_progress = false;

bool game::save()
{
    if( save_in_progress ) {
        return false;
    }
    restore_on_out_of_scope restore_saving( save_in_progress );
    save_in_progress = true;
    if( cata_mp::is_client_mode( multiplayer_session() ) ) {
        return !sim_world().u.has_guest_map_memory() || sim_world().u.save_map_memory();
    }
    std::optional<swap_map> primary_context;
    if( &runtime().current_map() != &sim_world().m ) {
        primary_context.emplace( sim_world().m );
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
            std::chrono::steady_clock::now() - sim_world().time_of_last_load );
    std::chrono::seconds total_time_played = sim_world().time_played_at_last_load + time_since_load;
    if constexpr( cata::lua_platform::is_enabled() ) {
        cata::lua_platform::before_save();
    }
    events().send<event_type::game_save>( time_since_load, total_time_played );
    try {
        if( !cata_mp::mp_save_remote_player( runtime() ) ||
            !save_player_data() ||
            !save_achievements() ||
            !save_factions_missions_npcs() ||
            !save_external_options_record() ||
            !save_dimension_data() ||
            !save_maps() ||
            !get_auto_pickup().save_character( &runtime() ) ||
            !get_auto_notes_settings().save( true, &runtime() ) ||
            !get_safemode().save_character( &runtime() ) ||
            !runtime().zones()->save_zones() ||
            !write_to_file( world_base_save_path( &runtime() ) / "uistate.json", [&](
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
                                           &runtime(), platform_state_error );
                if( !platform_state_saved ) {
                    ccb::sim::messages::push( &runtime(),  m_warning,
                             _( "Game saved, but Lua-first Platform state could not be saved: %s" ),
                             platform_state_error );
                    if( sim_world().dimension_checkpoint_pending ) {
                        cata::lua_platform::after_save( false, platform_state_error );
                        return false;
                    }
                }
            }
            worldfactory *wf = runtime().worlds();
            WORLD *cur = runtime().current_world();
            wf->last_world_name = cur->world_name;
            wf->last_character_name = sim_world().u.identity().name;
            wf->save_last_world_info();
            cur->add_save( save_t::from_save_id( sim_world().u.get_save_id() ) );
            write_to_file( world_base_save_path( &runtime() ) / ( base64_encode(
            sim_world().u.get_save_id() ) + ".pt" ), [&total_time_played]( std::ostream & fout ) {
                fout.imbue( std::locale::classic() );
                fout << total_time_played.count();
            } );
#if defined(EMSCRIPTEN)
            // This will allow the window to be closed without a prompt, until do_turn()
            // is called.
            EM_ASM( window.game_unsaved = false; );
#endif
            if( sim_world().dimension_checkpoint_pending &&
                !save_snapshot::finish_dimension_transition( world_base_save_path( &runtime() ) ) ) {
                ccb::sim::messages::push( ( wf != nullptr ? wf->world() : nullptr ),  m_warning,
                         _( "Could not complete the dimension travel checkpoint.  Saving will be retried." ) );
                if constexpr( cata::lua_platform::is_enabled() ) {
                    cata::lua_platform::after_save( false, "dimension recovery marker could not be removed" );
                }
                return false;
            }
            sim_world().dimension_checkpoint_pending = false;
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

std::vector<std::string> game::list_active_saves()
{
    WORLD *cur = runtime().current_world();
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
void game::write_memorial_file( std::string sLastWords )
{
    WORLD *cur = runtime().current_world();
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

    const size_t name_len = sim_world().u.identity().name.size();
    // Here -1 leaves space for the ~
    const size_t truncated_name_len = ( name_len >= max_name_len ) ? ( max_name_len - 1 ) : name_len;

    std::ostringstream memorial_file_path;
    memorial_file_path << memorial_active_world_dir;

    if( options_manager::has_option( runtime().options(), "ENCODING_CONV" ) &&
        !options_manager::get_option<bool>( runtime().options(), "ENCODING_CONV" ) ) {
        // Use the default locale to replace non-printable characters with _ in the player name.
        std::locale locale {"C"};
        std::replace_copy_if( std::begin( sim_world().u.identity().name ), std::begin( sim_world().u.identity().name ) + truncated_name_len,
                              std::ostream_iterator<char>( memorial_file_path ),
        [&]( const char c ) {
            return !std::isgraph( c, locale ) || !is_char_allowed( c );
        }, '_' );
    } else {
        std::replace_copy_if( std::begin( sim_world().u.identity().name ), std::end( sim_world().u.identity().name ),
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
        memorial().write_text_memorial( fout, sLastWords );
    }, _( "player memorial" ) );

    write_to_file( json_path_string, [&]( std::ostream & fout ) {
        memorial().write_json_memorial( fout );
    }, _( "player memorial" ) );
}

void game::init_autosave()
{
    sim_world().moves_since_last_save = 0;
    sim_world().last_save_timestamp = std::time( nullptr );
}

void game::quicksave( bool automatic )
{
    static bool quicksave_in_progress = false;
    // Android can pump focus events from loading screens and save popups.
    // Only save a running session, never a half-loaded avatar/map or a save
    // already in progress. Check this here so every quicksave caller is safe.
    WORLD *cur = runtime().current_world();
    if( cur == nullptr || sim_world().new_game ||
        !should_draw || sim_world().uquit != QUIT_NO || save_in_progress || quicksave_in_progress ) {
        return;
    }
    restore_on_out_of_scope restore_quicksaving( quicksave_in_progress );
    quicksave_in_progress = true;
    if( cata_mp::is_client_mode( multiplayer_session() ) ) {
        if( !save() ) {
            ccb::sim::messages::push( &runtime(),  m_bad, _( "Could not save your exploration memory." ) );
        }
        return;
    }
    const bool finishing_dimension_rollback = !automatic &&
        save_snapshot::dimension_rollback_exists( cur->folder_path() );
    //Don't autosave if the player hasn't done anything since the last autosave/quicksave,
    if( !sim_world().moves_since_last_save && !sim_world().dimension_checkpoint_pending &&
        !cur->world_saves.empty() && !finishing_dimension_rollback ) {
        return;
    }
    ccb::sim::messages::push( &runtime(),  m_info, _( "Saving game, this may take a while." ) );

    time_t now = std::time( nullptr ); //timestamp for start of saving procedure

    //perform save
    bool saved = false;
    ccb::sim::prompts::with_gameplay_static_popup(
        _( "Saving game, this may take a while." ),
    [&]() {
        ccb::sim::prompts::redraw_gameplay_ui();
        ccb::sim::session::refresh_display();
        saved = save();
    } );
    if( !saved ) {
        return;
    }
    if( !automatic ) {
        discard_dimension_rollback_snapshot();
    }
    //Now reset counters for autosaving, so we don't immediately autosave after a quicksave or autosave.
    sim_world().moves_since_last_save = 0;
    sim_world().last_save_timestamp = now;
}

void game::quickload()
{
    if( cata_mp::is_client_mode( multiplayer_session() ) ) {
        return;
    }
    WORLD *cur = runtime().current_world();
    if( cur == nullptr ) {
        return;
    }

    const std::string &save_id = sim_world().u.get_save_id();
    const save_t save_file = save_t::from_save_id( save_id );

    if( !cur->save_exists( save_file ) ) {
        ccb::sim::prompts::prompt_gameplay_getkey(
            "game_io::quickload_missing", _( "No saves for current character yet." ) );
        return;
    }

    const cata_path world_dir = cur->folder_path();
    const bool restore_dimension_rollback = save_snapshot::dimension_rollback_exists( world_dir );
    if( sim_world().moves_since_last_save == 0 && !restore_dimension_rollback ) {
        // Nothing has happened since the last save; no need to reload.
        return;
    }

    if( restore_dimension_rollback ) {
        // Dimension travel writes maps before its safety checkpoint.  Restore
        // the complete pre-travel world, not just its older character file.
        runtime().submaps()->clear();
        runtime().overmaps()->clear();
        sim_world().m = map();
        if( !save_snapshot::restore_dimension_rollback( world_dir ) ) {
            ccb::sim::prompts::prompt_gameplay_getkey(
                "game_io::quickload_rollback_failed", _( "Failed to restore the pre-travel save." ) );
            reload_active_save( save_file );
            return;
        }
        cur->invalidate_compression_cache();
    }

    if( reload_active_save( save_file ) ) {
        ccb::sim::messages::push( &runtime(),  _( "Quick load successful!" ) );
        sim_world().moves_since_last_save = 0;
        sim_world().last_save_timestamp = std::time( nullptr );
    } else {
        ccb::sim::prompts::prompt_gameplay_getkey(
            "game_io::quickload_failed", _( "Quick load failed!" ) );
    }
}

void game::snapshot_menu()
{
    if( cata_mp::is_client_mode( multiplayer_session() ) ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "game_io::snapshot_host_only", _( "Only the co-op host can manage world snapshots." ) );
        return;
    }
    WORLD *cur = runtime().current_world();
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
            if( !save() ) {
                ccb::sim::prompts::prompt_gameplay_getkey(
                    "game_io::snapshot_save_failed", _( "Could not save the game before taking a snapshot." ) );
                continue;
            }
            discard_dimension_rollback_snapshot();
            if( save_snapshot::make_snapshot( world_dir, sel.new_name, sim_world().u.get_name(),
                                              to_turn<int>( calendar::now( runtime() ) ) ) ) {
                ccb::sim::messages::push( &runtime(),  _( "Snapshot \"%s\" saved." ), sel.new_name );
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
        runtime().submaps()->clear();
        runtime().overmaps()->clear();
        sim_world().m = map();

        if( !save_snapshot::restore_snapshot( world_dir, sel.chosen.dir_name ) ) {
            ccb::sim::prompts::prompt_gameplay_getkey(
                "game_io::snapshot_restore_failed", _( "Failed to restore the snapshot." ) );
            return;
        }
        // The on-disk compression state may differ from before; force a re-probe
        // so load() picks the right codec.
        cur->invalidate_compression_cache();

        const save_t save_file = save_t::from_save_id( sim_world().u.get_save_id() );
        if( reload_active_save( save_file ) ) {
            ccb::sim::messages::push( &runtime(),  _( "Snapshot \"%s\" loaded." ), sel.chosen.name );
        } else {
            ccb::sim::prompts::prompt_gameplay_getkey(
                "game_io::snapshot_reload_failed", _( "Snapshot restored on disk, but reloading failed." ) );
        }
        return; // game state reloaded (or bailed to menu); leave the menu
    }
}

void game::quit_to_last_snapshot()
{
    if( cata_mp::is_client_mode( multiplayer_session() ) ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "game_io::quit_snapshot_host_only", _( "Only the co-op host can restore a world snapshot." ) );
        return;
    }
    WORLD *cur = runtime().current_world();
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
    runtime().submaps()->clear();
    runtime().overmaps()->clear();
    sim_world().m = map();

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

    sim_world().u.set_moves( 0 );
    sim_world().uquit = QUIT_NOSAVED;
}

void game::save_pending_dimension_checkpoint()
{
    WORLD *cur = runtime().current_world();
    if( !sim_world().dimension_checkpoint_pending || cur == nullptr ||
        sim_world().new_game || !should_draw || sim_world().uquit != QUIT_NO || save_in_progress ||
        cata_mp::is_client_mode( multiplayer_session() ) || sim_world().u.is_dead_state() ) {
        return;
    }
    // Bypass periodic autosave settings: source maps have already been written,
    // so an older avatar save no longer describes those maps. On failure the
    // pending flag remains set, allowing a retry at the next safe boundary.
    save();
}

void game::ensure_dimension_rollback_snapshot()
{
    WORLD *cur = runtime().current_world();
    if( cur == nullptr || cur->world_saves.empty() ) {
        return;
    }
    const cata_path world_dir = cur->folder_path();
    if( !save_snapshot::dimension_rollback_exists( world_dir ) &&
        !save_snapshot::make_dimension_rollback( world_dir, sim_world().u.get_name(),
                to_turn<int>( calendar::now( runtime() ) ) ) ) {
        ccb::sim::messages::push( &runtime(),  m_warning,
                                  _( "Could not preserve the last save before dimension travel." ) );
    }
}

void game::discard_dimension_rollback_snapshot()
{
    WORLD *cur = runtime().current_world();
    if( cur == nullptr ) {
        return;
    }
    const cata_path world_dir = cur->folder_path();
    if( save_snapshot::dimension_transition_pending( world_dir ) ) {
        return;
    }
    if( save_snapshot::dimension_rollback_exists( world_dir ) &&
        !save_snapshot::delete_dimension_rollback( world_dir ) ) {
        ccb::sim::messages::push( &runtime(),  m_warning,
                                  _( "Could not remove the outdated dimension rollback save." ) );
    }
}

void game::autosave()
{
    //Don't autosave if the min-autosave interval has not passed since the last autosave/quicksave.
    if( std::time( nullptr ) < sim_world().last_save_timestamp + 60 * options_manager::get_option<int>
        ( runtime().options(), "AUTOSAVE_MINUTES" ) ) {
        return;
    }
    quicksave( true );    //Driving checks are handled by quicksave()
}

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
