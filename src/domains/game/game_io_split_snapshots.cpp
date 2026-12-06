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

#include "domains/systems/achievement.h"
#include "domains/items/ammo.h"
#include "domains/systems/auto_note.h"
#include "domains/items/auto_pickup.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_variant.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/char_validity_check.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/systems/dependency_tree.h"
#include "domains/character/diary.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/savegame/savegame.h"
#include "domains/game/gamemode.h"
#include "domains/systems/get_version.h"
#include "domains/systems/hash_utils.h"
#include "domains/game/init.h"
#include "domains/systems/json.h"
#include "domains/systems/loading_ui.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/game/game_io_split_internal.h"
#include "domains/map/mapbuffer.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_id_compat.h"
#include "domains/systems/mod_manager.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/perf.h"
#include "domains/character/pimpl.h"
#include "domains/crafting/requirements.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/safemode_ui.h"
#include "domains/savegame/save_snapshot.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/zzip.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_vision_ops.h"

#if defined(_WIN32)
    #if 1 // HACK: Hack to prevent reordering of #include "platform_win.h" by IWYU
        #include "domains/systems/platform_win.h"
    #endif
    #include <tchar.h>
#endif

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

namespace ccb::domains::game
{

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
    if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) {
        if( !save( wr ) ) {
            ccb::sim::messages::push( &wr,  m_bad, _( "Could not save your exploration memory." ) );
        }
        return;
    }
    const bool finishing_dimension_rollback = !automatic &&
        save_snapshot::dimension_transition_pending( cur->folder_path() );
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
    if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) {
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
    if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) {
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
    if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) {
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
        ( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) ||
        sw.u.is_dead_state() ) {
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
