/**
* game-scale core saving/loading only.
* See savegame.cpp for game component IO
*/

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <functional>
#include <iostream>
#include <iterator>
#include <locale>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "domains/savegame/async_save_writer.h"
#include "domains/systems/auto_note.h"
#include "domains/items/auto_pickup.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/char_validity_check.h"
#include "domains/map/clzones.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/filesystem.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/savegame/savegame.h"
#include "domains/game/init.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/game/game_io_internal.h"
#include "domains/map/mapbuffer.h"
#include "protocol/command.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/choice_session.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/crafting/requirements.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/safemode_ui.h"
#include "domains/savegame/save_snapshot.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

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
        std::replace_copy_if( std::begin( sw.u.identity().name ),
                              std::begin( sw.u.identity().name ) + truncated_name_len,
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

namespace
{
void mark_pending_manual_quicksave(
    ccb::domains::savegame::save_generation_state &gen_state,
    const cata_path &world_folder )
{
    gen_state.pending_manual_quicksave = true;
    if( !gen_state.pending_async_saves.empty() ) {
        gen_state.pending_async_saves.back().manual_quicksave = true;
    }
    if( save_snapshot::dimension_rollback_exists( world_folder ) ) {
        gen_state.pending_discard_dimension_rollback = true;
        if( !gen_state.pending_async_saves.empty() ) {
            gen_state.pending_async_saves.back().discard_dimension_rollback = true;
        }
    }
}
} // namespace

void quicksave( ccb::sim::WorldRuntime &wr, bool automatic )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    // Android can pump focus events from loading screens and save popups.
    // Only save a running session, never a half-loaded character/map or a save
    // already in progress. Check this here so every quicksave caller is safe.
    WORLD *cur = wr.current_world();
    if( cur == nullptr || sw.new_game ||
        !sw.should_draw || sw.uquit != QUIT_NO ||
        wr.transient_state().save_loading_failed ||
        sw.save_in_progress || sw.quicksave_in_progress ) {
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
    ccb::internal::game_io_split::poll_async_save_completion( wr );
    ccb::domains::savegame::save_generation_state &gen_state =
        ccb::domains::savegame::get_save_generation_state( &wr );
    // Don't autosave if the player hasn't done anything since the last autosave/quicksave;
    // manual quicksaves always persist 0-move changes (notes, zones, autopickup, diary, Lua state).
    if( automatic && !sw.moves_since_last_save && !sw.dimension_checkpoint_pending &&
        !cur->world_saves.empty() ) {
        return;
    }
    // Avoid re-serializing identical state when an autosave for the same turn is already queued.
    if( automatic && gen_state.pending_async_gen != 0 &&
        sw.moves_since_last_save <= gen_state.pending_moves_snapshot &&
        !sw.dimension_checkpoint_pending ) {
        ccb::internal::game_io_split::poll_async_save_completion( wr );
        return;
    }

    time_t now = std::time( nullptr ); //timestamp for start of saving procedure

    //perform save
    bool saved = false;
    const bool use_async_pipeline =
        !sw.dimension_checkpoint_pending &&
        ccb::domains::savegame::get_async_save_writer_or_null( wr ) != nullptr;
    if( use_async_pipeline ) {
        ccb::sim::messages::push( &wr, m_info,
                                  automatic ? _( "Saving game, this may take a while." )
                                  : _( "Saving game in background…" ) );
        saved = save_async_background( wr );
        if( saved ) {
            if( !automatic ) {
                mark_pending_manual_quicksave( gen_state, cur->folder_path() );
            }
            // Poll immediately in case the worker already drained or fell back synchronously.
            ccb::internal::game_io_split::poll_async_save_completion( wr );
        }
    } else {
        ccb::sim::messages::push( &wr, m_info, _( "Saving game, this may take a while." ) );
        ccb::sim::prompts::with_gameplay_static_popup(
            _( "Saving game, this may take a while." ),
        [&]() {
            ccb::sim::session::redraw_viewport();
            ccb::sim::session::refresh_display();
            saved = save( wr );
        } );
        if( saved && !automatic ) {
            discard_dimension_rollback_snapshot( wr );
            sw.moves_since_last_save = 0;
        }
    }
    if( !saved ) {
        return;
    }
    sw.last_save_timestamp = now;
}

void quickload( ccb::sim::WorldRuntime &wr )
{
    if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
        debugmsg( "Failed to flush pending async saves before quickload." );
    }
    ccb::internal::game_io_split::poll_async_save_completion( wr );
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
        ccb::sim::messages::push( &wr, m_info, "%s", _( "No saves for current character yet." ) );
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
            ccb::sim::messages::push( &wr, m_info, "%s", _( "Failed to restore the pre-travel save." ) );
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
        ccb::sim::messages::push( &wr, m_info, "%s", _( "Quick load failed!" ) );
    }
}

void snapshot_menu( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) {
        ccb::sim::messages::push( &wr, m_info, "%s",
                                  _( "Only the co-op host can manage world snapshots." ) );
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
            // Persist current progress (save() drains pending async saves), then
            // snapshot the whole world directory.
            if( !save( wr ) ) {
                ccb::sim::messages::push(
                    &wr, m_info, "%s",
                    _( "Could not save the game before taking a snapshot." ) );
                continue;
            }
            discard_dimension_rollback_snapshot( wr );
            if( save_snapshot::make_snapshot( world_dir, sel.new_name, sw.u.get_name(),
                                              to_turn<int>( calendar::now( wr ) ) ) ) {
                ccb::sim::messages::push( &wr,  _( "Snapshot \"%s\" saved." ), sel.new_name );
            } else {
                ccb::sim::messages::push( &wr, m_info, "%s",
                                          _( "Failed to create the snapshot." ) );
            }
            continue;
        }

        if( sel.action == save_snapshot::menu_action::remove ) {
            if( ccb::sim::prompts::confirm_gameplay_yn(
                    "game_io::snapshot_delete",
                    string_format( _( "Permanently delete snapshot \"%s\"?" ), sel.chosen.name ) ) ) {
                if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
                    ccb::sim::messages::push(
                        &wr, m_warning, "%s",
                        _( "Background save failed while flushing before deleting snapshot." ) );
                    continue;
                }
                ccb::internal::game_io_split::poll_async_save_completion( wr );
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

        if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
            debugmsg( "Failed to flush pending async saves before restoring snapshot." );
        }
        ccb::internal::game_io_split::poll_async_save_completion( wr );
        // Drop in-memory map/overmap buffers BEFORE touching the files on disk.
        // On Windows the prefetcher can hold mmap handles on maps/*.zzip, which
        // would make the restore's deletes fail; clearing here releases them.
        wr.submaps()->clear();
        wr.overmaps()->clear();
        sw.m = map();

        if( !save_snapshot::restore_snapshot( world_dir, sel.chosen.dir_name ) ) {
            ccb::sim::messages::push( &wr, m_info, "%s", _( "Failed to restore the snapshot." ) );
            return;
        }
        // The on-disk compression state may differ from before; force a re-probe
        // so load() picks the right codec.
        cur->invalidate_compression_cache();

        const save_t save_file = save_t::from_save_id( ccb::domains::character::get_save_id( sw.u ) );
        if( reload_active_save( wr, save_file ) ) {
            ccb::sim::messages::push( &wr,  _( "Snapshot \"%s\" loaded." ), sel.chosen.name );
        } else {
            ccb::sim::messages::push( &wr, m_info, "%s",
                                      _( "Snapshot restored on disk, but reloading failed." ) );
        }
        return; // game state reloaded (or bailed to menu); leave the menu
    }
}

void quit_to_last_snapshot( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) {
        ccb::sim::messages::push( &wr, m_info, "%s",
                                  _( "Only the co-op host can restore a world snapshot." ) );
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
        ccb::sim::messages::push( &wr, m_info, "%s", _( "There are no snapshots to return to." ) );
        return;
    }

    // list_snapshots() is sorted newest-first.
    const save_snapshot::snapshot_info &latest = snaps.front();

    const ccb::protocol::ChoiceAnswer *const confirm_ans = ccb::sim::ChoiceSession::query_active(
                &wr,
                ccb::protocol::ChoiceSpec::confirm(
                    "game_io::quit_snapshot_confirm",
                    string_format(
                        _( "Quit to the most recent snapshot \"%s\"?  Progress since then will be lost." ),
                        latest.name ), false ) );
    if( confirm_ans == nullptr || confirm_ans->cancelled || !confirm_ans->confirmed ) {
        return;
    }

    if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
        debugmsg( "Failed to flush pending async saves before quitting to snapshot." );
    }
    ccb::internal::game_io_split::poll_async_save_completion( wr );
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
        ccb::sim::messages::push( &wr, m_info, "%s", _( "Failed to restore the snapshot." ) );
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
        sw.new_game || !sw.should_draw || sw.uquit != QUIT_NO ||
        wr.transient_state().save_loading_failed || sw.save_in_progress ||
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
    if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
        ccb::sim::messages::push(
            &wr, m_warning,
            _( "Background save failed before creating the dimension rollback snapshot." ) );
        return;
    }
    ccb::internal::game_io_split::poll_async_save_completion( wr );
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
