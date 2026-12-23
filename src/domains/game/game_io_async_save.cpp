#include "domains/game/world_ops.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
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

#include "domains/character/character.h"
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

double async_save_slow_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        if( raw == nullptr || raw[0] == '\0' ) {
            return 0.0;
        }
        char *end = nullptr;
        const double val = std::strtod( raw, &end );
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}

struct async_save_timings {
    double player_ms = 0.0;
    double mem_ms = 0.0;
    double dim_ms = 0.0;
    double om_ms = 0.0;
    double sm_ms = 0.0;
    double aux_ms = 0.0;
    double master_ms = 0.0;
};

template<typename Fn>
auto timed_step( const double slow_ms, double &out_ms, Fn &&fn )
{
    if( slow_ms <= 0.0 ) {
        return fn();
    }
    const auto t0 = std::chrono::steady_clock::now();
    auto res = fn();
    out_ms += std::chrono::duration<double, std::milli>(
                  std::chrono::steady_clock::now() - t0 ).count();
    return res;
}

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
                              ccb::domains::savegame::async_save_writer &writer,
                              const double slow_ms, async_save_timings &timings )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const cata_path playerfile = player_base_save_path( wr );
    WORLD *const cur = wr.current_world();
    const bool queued = timed_step( slow_ms, timings.player_ms, [&]() {
        auto player_payload = std::make_shared<std::string>();
        serialize_json( wr, *player_payload );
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
            return writer.enqueue_zzip_batch( save_path, {}, std::move( ops ), 2.0 );
        }
        return writer.enqueue_file_write(
                   ( playerfile + SAVE_EXTENSION ).get_unrelative_path(),
                   std::move( player_payload ), true );
    } );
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
    const bool saved_memory = timed_step( slow_ms, timings.mem_ms, [&]() {
        return ccb::domains::character::save_map_memory( sw.u );
    } );
    const bool saved_diary = ccb::domains::character::get_avatar_diary( sw.u )->store();
    return saved_memory && saved_diary;
}

bool enqueue_world_and_map_payloads( ccb::sim::WorldRuntime &wr,
                                     ccb::domains::savegame::async_save_writer &writer,
                                     const double slow_ms, async_save_timings &timings )
{
    const bool dim_ok = timed_step( slow_ms, timings.dim_ms, [&]() {
        auto dim_payload = std::make_shared<std::string>();
        serialize_dimension_data( wr, *dim_payload );
        if( !writer.enqueue_file_write(
                ( current_dimension_save_path( wr ) / SAVE_DIMENSION_DATA ).get_unrelative_path(),
                std::move( dim_payload ), true ) ) {
            return false;
        }
        return writer.enqueue_file_write(
                   ( world_base_save_path( &wr ) / PATH_INFO::external_options() ).get_unrelative_path(),
                   std::make_shared<std::string>( build_external_options_payload( wr ) ), true );
    } );
    if( !dim_ok ) {
        return false;
    }

    const std::vector<std::reference_wrapper<const map>> resident =
                ccb::internal::game_io_split::save_and_collect_resident_maps( wr );
    ( void )timed_step( slow_ms, timings.om_ms, [&]() {
        wr.overmaps()->save( true );
        return true;
    } );
    ( void )timed_step( slow_ms, timings.sm_ms, [&]() {
        wr.submaps()->save_async( false, resident );
        return true;
    } );
    return true;
}

bool enqueue_master_commit_record( ccb::sim::WorldRuntime &wr,
                                   ccb::domains::savegame::async_save_writer &writer,
                                   const std::uint64_t save_gen )
{
    auto master_payload = std::make_shared<std::string>();
    serialize_master( wr, *master_payload );
    const std::weak_ptr<void> weak_slot =
        wr.domain_slot( ccb::sim::WorldDomainSlot::async_save_writer );
    return writer.enqueue_file_write(
               ( world_base_save_path( &wr ) / SAVE_MASTER ).get_unrelative_path(),
               std::move( master_payload ), true,
    [weak_slot, save_gen]() {
        if( const std::shared_ptr<void> locked = weak_slot.lock() ) {
            auto *const port =
                static_cast<ccb::domains::savegame::ISaveWriterPort *>( locked.get() );
            if( !port->has_failed_entries() ) {
                port->note_generation_committed( save_gen );
            }
        }
    } );
}

bool save_aux_metadata_and_finalize( ccb::sim::WorldRuntime &wr,
                                     const std::chrono::seconds total_time_played,
                                     const std::uint64_t save_gen,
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

    // Generational commit barrier: master.gsav is always enqueued LAST for this generation.
    if( !enqueue_master_commit_record( wr, writer, save_gen ) ) {
        if( script_port.is_enabled() ) {
            script_port.after_save( false, "failed to enqueue master save commit" );
        }
        return false;
    }

    ccb::domains::savegame::save_generation_state &gen_state =
        ccb::domains::savegame::get_save_generation_state( &wr );
    int queued_moves_sum = 0;
    for( const auto &rec : gen_state.pending_async_saves ) {
        queued_moves_sum += rec.moves_snapshot;
    }
    const int delta_moves = std::max( 0, sw.moves_since_last_save - queued_moves_sum );
    gen_state.pending_async_saves.push_back( ccb::domains::savegame::pending_async_save_record{
        save_gen,
        delta_moves,
        platform_state_saved,
        false,
        false,
        std::move( platform_state_error )
    } );
    gen_state.pending_async_gen = save_gen;
    gen_state.pending_moves_snapshot = sw.moves_since_last_save;
    gen_state.pending_platform_ok = platform_state_saved;
    gen_state.pending_platform_error = gen_state.pending_async_saves.back().platform_error;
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

    const double slow_ms = async_save_slow_ms();
    async_save_timings timings;
    const auto started = std::chrono::steady_clock::now();
    on_out_of_scope record_save_io( [&]() {
        const double total_ms = std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - started ).count();
        wr.transient_state().turn_save_io_ms += total_ms;
        if( slow_ms > 0.0 && total_ms >= slow_ms ) {
            DebugLog( D_WARNING, DC_ALL )
                    << "slow async_save_detail: total_ms=" << total_ms
                    << " player_ms=" << timings.player_ms
                    << " mem_ms=" << timings.mem_ms
                    << " dim_ms=" << timings.dim_ms
                    << " om_ms=" << timings.om_ms
                    << " sm_ms=" << timings.sm_ms
                    << " aux_ms=" << timings.aux_ms
                    << " master_ms=" << timings.master_ms;
        }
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

    ccb::domains::savegame::async_save_writer *const writer_ptr =
        ccb::domains::savegame::get_async_save_writer_or_null( wr );
    if( writer_ptr == nullptr ) {
        // Headless or test run without an L2 save backend: fall back synchronously
        // BEFORE sending before_save/game_save hooks so they run exactly once.
        sw.save_in_progress = false;
        return save( wr );
    }

    auto &script_port = ccb::sim::scripting::domain_script_port( &wr );
    if( script_port.is_enabled() ) {
        script_port.before_save();
    }
    wr.events()->send<event_type::game_save>( time_since_load, total_time_played );
    ccb::domains::savegame::async_save_writer &writer = *writer_ptr;
    ccb::internal::game_io_split::poll_async_save_completion( wr );
    if( writer.has_error() ) {
        const std::string prev_err = writer.take_last_error();
        if( !prev_err.empty() ) {
            ccb::sim::messages::push(
                &wr, m_warning, "%s",
                string_format( _( "Previous background save failed: %s" ), prev_err ) );
        }
    }

    ccb::domains::savegame::save_generation_state &gen_state =
        ccb::domains::savegame::get_save_generation_state( &wr );
    const std::uint64_t save_gen =
        std::max( gen_state.current_generation, writer.committed_generation() ) + 1;
    gen_state.current_generation = save_gen;
    ccb::domains::savegame::scoped_async_file_sink async_sink( &writer );

    try {
        if( ( wr.mp_hooks() != nullptr && !wr.mp_hooks()->mp_save_remote_player( wr ) ) ||
            !enqueue_player_payloads( wr, writer, slow_ms, timings ) ||
            !enqueue_world_and_map_payloads( wr, writer, slow_ms, timings ) ) {
            if( script_port.is_enabled() ) {
                script_port.after_save( false, "background async save failed" );
            }
            return false;
        }
        return timed_step( slow_ms, timings.aux_ms, [&]() {
            return save_aux_metadata_and_finalize( wr, total_time_played, save_gen, writer, script_port );
        } );
    } catch( const std::exception &err ) {
        if( script_port.is_enabled() ) {
            script_port.after_save( false, err.what() );
        }
        debugmsg( "Failed to queue async game save data: %s", err.what() );
        return false;
    }
}

} // namespace ccb::domains::game

namespace ccb::internal::game_io_split
{

void poll_async_save_completion( ccb::sim::WorldRuntime &wr )
{
    ccb::domains::savegame::save_generation_state &gen_state =
        ccb::domains::savegame::get_save_generation_state( &wr );
    if( gen_state.pending_async_saves.empty() ) {
        gen_state.pending_async_gen = 0;
        return;
    }
    ccb::domains::savegame::async_save_writer *const writer =
        ccb::domains::savegame::find_async_save_writer( &wr );
    if( writer == nullptr ) {
        gen_state.pending_async_saves.clear();
        gen_state.pending_async_gen = 0;
        gen_state.pending_moves_snapshot = 0;
        return;
    }
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    auto &script_port = ccb::sim::scripting::domain_script_port( &wr );
    const std::uint64_t committed_gen = writer->committed_generation();
    while( !gen_state.pending_async_saves.empty() &&
           committed_gen >= gen_state.pending_async_saves.front().generation ) {
        ccb::domains::savegame::pending_async_save_record rec =
            std::move( gen_state.pending_async_saves.front() );
        gen_state.pending_async_saves.pop_front();
        const bool had_err = writer->has_error() || writer->has_failed_entries();
        if( had_err ) {
            const std::string err = writer->take_last_error();
            if( !err.empty() ) {
                ccb::sim::messages::push(
                    &wr, m_warning, "%s",
                    string_format( _( "Background save completed with errors: %s" ), err ) );
            }
            if( script_port.is_enabled() ) {
                script_port.after_save( false, err.empty() ? "background save error" : err );
            }
            continue;
        }
        if( sw.moves_since_last_save >= rec.moves_snapshot ) {
            sw.moves_since_last_save -= rec.moves_snapshot;
        } else {
            sw.moves_since_last_save = 0;
        }
        if( rec.discard_dimension_rollback ) {
            ccb::domains::game::discard_dimension_rollback_snapshot( wr );
        }
        if( rec.manual_quicksave ) {
            ccb::sim::messages::push( &wr, m_good, _( "Quick save complete." ) );
        }
        if( script_port.is_enabled() ) {
            script_port.after_save( rec.platform_ok, rec.platform_error );
        }
    }
    if( gen_state.pending_async_saves.empty() ) {
        gen_state.pending_async_gen = 0;
        gen_state.pending_moves_snapshot = 0;
        gen_state.pending_platform_ok = true;
        gen_state.pending_manual_quicksave = false;
        gen_state.pending_discard_dimension_rollback = false;
        gen_state.pending_platform_error.clear();
        return;
    }
    gen_state.pending_async_gen = gen_state.pending_async_saves.back().generation;
    int remaining_moves_sum = 0;
    for( const auto &rec : gen_state.pending_async_saves ) {
        remaining_moves_sum += rec.moves_snapshot;
    }
    gen_state.pending_moves_snapshot = remaining_moves_sum;
    if( writer->has_error() && writer->inspect().queued_ops == 0 &&
        writer->inspect().in_flight_ops == 0 ) {
        const std::string err = writer->take_last_error();
        std::deque<ccb::domains::savegame::pending_async_save_record> failed_recs =
            std::move( gen_state.pending_async_saves );
        gen_state.pending_async_saves.clear();
        gen_state.pending_async_gen = 0;
        gen_state.pending_moves_snapshot = 0;
        gen_state.pending_platform_ok = true;
        gen_state.pending_manual_quicksave = false;
        gen_state.pending_discard_dimension_rollback = false;
        gen_state.pending_platform_error.clear();
        if( !err.empty() ) {
            ccb::sim::messages::push(
                &wr, m_warning, "%s",
                string_format( _( "Background save failed: %s" ), err ) );
        }
        if( script_port.is_enabled() ) {
            for( std::size_t i = 0; i < failed_recs.size(); ++i ) {
                script_port.after_save( false, err.empty() ? "background save error" : err );
            }
        }
    }
}

} // namespace ccb::internal::game_io_split
