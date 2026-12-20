#include "domains/game/world_ops.h"

#include <chrono>
#include <exception>
#include <filesystem>
#include <functional>
#include <locale>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/diary.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/game/game_io_internal.h"
#include "domains/game/sim_world.h"
#include "domains/game/worldfactory.h"
#include "domains/items/auto_pickup.h"
#include "domains/map/clzones.h"
#include "domains/map/current_map.h"
#include "domains/map/mapbuffer.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/auto_note.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/debug.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/json.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/safemode_ui.h"
#include "domains/systems/translations.h"
#include "domains/systems/zzip.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

namespace ccb::domains::game
{
namespace
{

using ccb::internal::game_io_split::current_dimension_save_path;
using ccb::internal::game_io_split::player_base_save_path;
using ccb::internal::game_io_split::world_base_save_path;

std::string build_external_options_payload( ccb::sim::WorldRuntime &wr )
{
    std::string out;
    out.reserve( 65536U );
    out.append( "# This is saved for debugging purposes only.  Nothing in this file is ever read by the game.\n" );
    out.append( "# This includes the values of all options, including externals, at the exact time of saving.\n" );
    out.append( "# Externals 'forced on' by mods or user edits to data/core/external_options.data.lua would not normally be visible in the save.\n" );
    JsonOut jout( out );
    jout.start_array();
    for( const auto &elem : wr.options()->get_raw_options() ) {
        jout.start_object();
        jout.member( "info", elem.second.getTooltip() );
        jout.member( "default", elem.second.getDefaultText( false ) );
        jout.member( "name", elem.first );
        jout.member( "value", elem.second.getValue( true ) );
        jout.end_object();
    }
    jout.end_array();
    return out;
}

bool enqueue_player_payloads( ccb::sim::WorldRuntime &wr,
                              ccb::domains::savegame::async_save_writer &writer )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const cata_path playerfile = player_base_save_path( wr );
    WORLD *const cur = wr.current_world();
    auto player_payload = std::make_shared<std::string>();
    serialize_json( wr, *player_payload );

    bool queued = false;
    if( cur != nullptr && cur->has_compression_enabled() ) {
        const std::filesystem::path save_path =
            ( playerfile + SAVE_EXTENSION + zzip_suffix ).get_unrelative_path();
        std::vector<ccb::domains::savegame::zzip_entry_op> ops;
        ops.push_back( {
            ( playerfile + SAVE_EXTENSION ).get_unrelative_path().filename(),
            std::move( player_payload ),
            false,
            false
        } );
        queued = writer.enqueue_zzip_batch( save_path, {}, std::move( ops ), 2.0 );
    } else {
        queued = writer.enqueue_file_write(
                     ( playerfile + SAVE_EXTENSION ).get_unrelative_path(),
                     std::move( player_payload ), true );
    }
    if( !queued ) {
        return false;
    }

    std::ostringstream log_ss;
    wr.memorial()->save( log_ss );
    if( !writer.enqueue_file_write(
            ( playerfile + SAVE_EXTENSION_LOG ).get_unrelative_path(),
            std::make_shared<std::string>( std::move( log_ss ).str() ), true ) ) {
        return false;
    }
#if defined(__ANDROID__)
    std::ostringstream sc_ss;
    save_shortcuts( wr, sc_ss );
    if( !writer.enqueue_file_write(
            ( playerfile + SAVE_EXTENSION_SHORTCUTS ).get_unrelative_path(),
            std::make_shared<std::string>( std::move( sc_ss ).str() ), true ) ) {
        return false;
    }
#endif
    const bool saved_memory = ccb::domains::character::save_map_memory( sw.u );
    const bool saved_diary = ccb::domains::character::get_avatar_diary( sw.u )->store();
    return saved_memory && saved_diary;
}

bool enqueue_world_and_map_payloads( ccb::sim::WorldRuntime &wr,
                                     ccb::domains::savegame::async_save_writer &writer )
{
    auto master_payload = std::make_shared<std::string>();
    serialize_master( wr, *master_payload );
    if( !writer.enqueue_file_write(
            ( world_base_save_path( &wr ) / SAVE_MASTER ).get_unrelative_path(),
            std::move( master_payload ), true ) ) {
        return false;
    }

    auto dim_payload = std::make_shared<std::string>();
    serialize_dimension_data( wr, *dim_payload );
    if( !writer.enqueue_file_write(
            ( current_dimension_save_path( wr ) / SAVE_DIMENSION_DATA ).get_unrelative_path(),
            std::move( dim_payload ), true ) ) {
        return false;
    }

    if( !writer.enqueue_file_write(
            ( world_base_save_path( &wr ) / PATH_INFO::external_options() ).get_unrelative_path(),
            std::make_shared<std::string>( build_external_options_payload( wr ) ), true ) ) {
        return false;
    }

    const std::vector<std::reference_wrapper<const map>> resident =
        ccb::internal::game_io_split::save_and_collect_resident_maps( wr );
    wr.overmaps()->save( true );
    wr.submaps()->save_async( false, resident );
    return true;
}

bool save_aux_metadata_and_finalize( ccb::sim::WorldRuntime &wr,
                                     const std::chrono::seconds total_time_played,
                                     ccb::domains::savegame::async_save_writer &writer,
                                     ccb::sim::scripting::IDomainScriptPort &script_port )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( !save_achievements( wr ) ||
        !get_auto_pickup().save_character( &wr ) ||
        !get_auto_notes_settings().save( true, &wr ) ||
        !get_safemode( wr ).save_character( &wr ) ||
        !wr.zones()->save_zones() ||
        ( wr.services().save_session_ui_state != nullptr &&
          !wr.services().save_session_ui_state( wr ) ) ) {
        if( script_port.is_enabled() ) {
            script_port.after_save( false, "background aux save failed" );
        }
        return false;
    }

    std::string platform_state_error;
    bool platform_state_saved = true;
    if( script_port.is_enabled() ) {
        platform_state_saved = script_port.save_persistent_state( &wr, platform_state_error );
        if( !platform_state_saved ) {
            ccb::sim::messages::push( &wr, m_warning,
                                      _( "Game saved, but Lua-first Platform state could not be saved: %s" ),
                                      platform_state_error );
        }
    }

    worldfactory *const wf = wr.worlds();
    WORLD *const cur = wr.current_world();
    wf->last_world_name = cur->world_name;
    wf->last_character_name = sw.u.identity().name;
    wf->save_last_world_info();
    const std::string save_id = ccb::domains::character::get_save_id( sw.u );
    cur->add_save( save_t::from_save_id( save_id ) );

    if( !writer.enqueue_file_write(
            ( world_base_save_path( &wr ) / ( base64_encode( save_id ) + ".pt" ) ).get_unrelative_path(),
            std::make_shared<std::string>( std::to_string( total_time_played.count() ) ), true ) ) {
        if( script_port.is_enabled() ) {
            script_port.after_save( false, "failed to enqueue play-time save" );
        }
        return false;
    }

    if( script_port.is_enabled() ) {
        script_port.after_save( platform_state_saved, platform_state_error );
    }
    return true;
}

} // namespace

bool save_async_background( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( sw.save_in_progress || wr.transient_state().save_loading_failed ) {
        return false;
    }
    if( sw.dimension_checkpoint_pending ||
        ( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) ) {
        return save( wr );
    }

    const auto started = std::chrono::steady_clock::now();
    on_out_of_scope record_save_io( [&]() {
        wr.transient_state().turn_save_io_ms += std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - started ).count();
    } );

    restore_on_out_of_scope restore_saving( sw.save_in_progress );
    sw.save_in_progress = true;

    std::optional<swap_map> primary_context;
    if( &wr.current_map() != &sw.m ) {
        primary_context.emplace( sw.m );
    }

    const std::chrono::seconds time_since_load =
        replay_mode == replay_mode_t::replay
        ? std::chrono::seconds( 0 )
        : std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - sw.time_of_last_load );
    const std::chrono::seconds total_time_played = sw.time_played_at_last_load + time_since_load;

    auto &script_port = ccb::sim::scripting::domain_script_port( &wr );
    if( script_port.is_enabled() ) {
        script_port.before_save();
    }
    wr.events()->send<event_type::game_save>( time_since_load, total_time_played );

    ccb::domains::savegame::async_save_writer *const writer_ptr =
        ccb::domains::savegame::get_async_save_writer_or_null( wr );
    if( writer_ptr == nullptr ) {
        // Headless or test run without an L2 save backend: fall back synchronously.
        sw.save_in_progress = false;
        return save( wr );
    }
    ccb::domains::savegame::async_save_writer &writer = *writer_ptr;
    if( writer.has_error() ) {
        const std::string prev_err = writer.take_last_error();
        if( !prev_err.empty() ) {
            ccb::sim::messages::push(
                &wr, m_warning, "%s",
                string_format( _( "Previous background save failed: %s" ), prev_err ) );
        }
    }

    try {
        if( ( wr.mp_hooks() != nullptr && !wr.mp_hooks()->mp_save_remote_player( wr ) ) ||
            !enqueue_player_payloads( wr, writer ) ||
            !enqueue_world_and_map_payloads( wr, writer ) ) {
            if( script_port.is_enabled() ) {
                script_port.after_save( false, "background async save failed" );
            }
            return false;
        }
        return save_aux_metadata_and_finalize( wr, total_time_played, writer, script_port );
    } catch( const std::exception &err ) {
        if( script_port.is_enabled() ) {
            script_port.after_save( false, err.what() );
        }
        debugmsg( "Failed to queue async game save data: %s", err.what() );
        return false;
    }
}

} // namespace ccb::domains::game
