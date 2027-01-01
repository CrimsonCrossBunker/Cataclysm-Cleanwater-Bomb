/**
* game-scale core loading and dimension rollback recovery.
*/

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/character/diary.h"
#include "domains/character/pimpl.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/game/game_io_internal.h"
#include "domains/game/gamemode.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/items/auto_pickup.h"
#include "domains/map/clzones.h"
#include "domains/map/map.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/savegame/save_snapshot.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/auto_note.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_variant.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/get_version.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/safemode_ui.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/zzip.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "item.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/stats/modifier_stack.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

using ccb::internal::game_io_split::world_base_save_path;

namespace ccb::domains::game
{

namespace
{

void finalize_loaded_world_entities( ccb::sim::WorldRuntime &wr, map &here )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    get_auto_pickup().load_character( &wr );
    get_auto_notes_settings().load( true, &wr );
    get_safemode( wr ).load_character( &wr );
    wr.zones()->load_zones();
    if( wr.services().load_session_ui_state != nullptr ) {
        wr.services().load_session_ui_state( wr );
    }
    bind_local_player_control( wr );
    reload_npcs( wr );
    if( wr.mp_hooks() != nullptr ) {
        wr.mp_hooks()->mp_cleanup_stale_npcs_after_load( wr );
    }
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
        ccb::domains::character::setID( sw.u, assign_npc_id( wr ) );
        if( sw.u.body_state().in_vehicle ) {
            if( const std::optional<vpart_reference> vp = here.veh_at(
                        sw.u.pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
                vp->part().passenger_id = sw.u.getID();
            }
        }
    }

    ccb::domains::character::ensure_player_id( sw.u );
    bind_local_player_control( wr );
}

struct saved_stat_bonuses {
    int str = 0;
    int dex = 0;
    int per = 0;
    int intel = 0;
};

void restore_loaded_stat_bonus_residuals( Character &u, const saved_stat_bonuses &saved )
{
    const auto restore_one = [&u]( const ccb::sim::StatId stat, const int target, const int cur ) {
        if( target != cur ) {
            ccb::domains::character::set_stat_modifier(
                u, stat, "loaded:turn_residual", "Loaded", static_cast<double>( target - cur ) );
        }
    };
    restore_one( ccb::sim::StatId::str, saved.str, u.get_str_bonus() );
    restore_one( ccb::sim::StatId::dex, saved.dex, u.get_dex_bonus() );
    restore_one( ccb::sim::StatId::per, saved.per, u.get_per_bonus() );
    restore_one( ccb::sim::StatId::intel, saved.intel, u.get_int_bonus() );
}

void finalize_loaded_world_caches( ccb::sim::WorldRuntime &wr, map &here, event_bus &ev_bus )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    calendar::set_eternal_season( wr, options_manager::get_option<bool>( wr.options(),
                                  "ETERNAL_SEASON" ) );
    calendar::set_season_length( wr, options_manager::get_option<int>( wr.options(),
                                 "SEASON_LENGTH" ) );
    calendar::set_eternal_night( wr,
                                 options_manager::get_option<std::string>( wr.options(),
                                         "ETERNAL_TIME_OF_DAY" ) == "night" );
    calendar::set_eternal_day( wr,
                               options_manager::get_option<std::string>( wr.options(),
                                       "ETERNAL_TIME_OF_DAY" ) == "day" );

    const saved_stat_bonuses saved_bonuses{
        sw.u.get_str_bonus(), sw.u.get_dex_bonus(),
        sw.u.get_per_bonus(), sw.u.get_int_bonus()
    };
    static const bool profile_load = std::getenv( "CCB_LOAD_PROFILE" ) != nullptr;
    using pclock = std::chrono::steady_clock;
    const pclock::time_point t_f0 = profile_load ? pclock::now() : pclock::time_point{};
    sw.u.reset();
    const pclock::time_point t_f1 = profile_load ? pclock::now() : pclock::time_point{};
    auto &script_port = ccb::sim::scripting::domain_script_port( &wr );
    script_port.on_world_ready_with_callback( &wr, false, [&sw]() {
        sw.u.recalculate_enchantment_cache();
        sw.u.enchantment_cache->activate_passive( sw.u );
    } );
    const pclock::time_point t_f2 = profile_load ? pclock::now() : pclock::time_point{};
    restore_loaded_stat_bonus_residuals( sw.u, saved_bonuses );
    for( const cata::event &event : wr.stats()->take_restored_avatar_events() ) {
        script_port.on_restored_avatar_event( event );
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
    const pclock::time_point t_f3 = profile_load ? pclock::now() : pclock::time_point{};
    ccb::domains::maps::build_map_cache( here, here.get_abs_sub().z() );
    if( profile_load ) {
        const auto ms = []( pclock::time_point a, pclock::time_point b ) {
            return std::chrono::duration<double, std::milli>( b - a ).count();
        };
        DebugLog( D_WARNING, D_MAIN )
                << "[load_profile] finalize_caches: u_reset_ms=" << ms( t_f0, t_f1 )
                << " lua_world_ready_ms=" << ms( t_f1, t_f2 )
                << " events_init_ms=" << ms( t_f2, t_f3 )
                << " build_map_cache_ms=" << ms( t_f3, pclock::now() );
    }

    if( wr.services().apply_loaded_session_ui_zoom != nullptr ) {
        wr.services().apply_loaded_session_ui_zoom( wr );
    }
}

bool load_character_save_entry( ccb::sim::WorldRuntime &wr, const save_t &name,
                                const cata_path &save_file_path )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    WORLD *cur = wr.current_world();
    sw.u = Character();
    sw.u.bind_world( &wr );
    ccb::domains::character::set_save_id( sw.u, name.decoded_name() );

    if( cur->has_compression_enabled() ) {
        std::optional<zzip> z = zzip::load( ( save_file_path + zzip_suffix ).get_unrelative_path() );
        if( !z.has_value() ) {
            return false;
        }
        const std::string entry_name =
            save_file_path.get_unrelative_path().filename().generic_u8string();
        std::string payload;
        if( !z->get_file_string( entry_name, payload ) ) {
            return false;
        }
        try {
            unserialize( wr, std::move( payload ) );
            return true;
        } catch( const std::exception &err ) {
            debugmsg( _( "Failed to read from \"%1$s\": %2$s" ), entry_name.c_str(), err.what() );
            return false;
        }
    }
    return read_from_file( save_file_path, [&wr, &save_file_path]( std::istream & is ) {
        unserialize( wr, is, save_file_path );
    } );
}

void finalize_loaded_character_session( ccb::sim::WorldRuntime &wr, const save_t &name,
                                        const cata_path &worldpath )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
#if defined(__ANDROID__)
    const cata_path shortcuts_filename = worldpath / ( name.base_path() + SAVE_EXTENSION_SHORTCUTS );
    if( file_exist( shortcuts_filename ) ) {
        load_shortcuts( wr, shortcuts_filename );
    }
#endif
    static_cast<void>( name );
    static_cast<void>( worldpath );
    sw.weather.update_solar_location();
    ccb::domains::character::recalc_sight_limits( sw.u );

    if( !sw.gamemode ) {
        sw.gamemode = std::make_unique<special_game>();
    }
    sw.mostseen = 0;
    init_autosave( wr );
    finalize_loaded_world_entities( wr, here );
    finalize_loaded_world_caches( wr, here, *wr.events() );
}

bool restore_pending_dimension_rollback( ccb::sim::WorldRuntime &wr,
        const cata_path &worldpath,
        bool &recovering_transition,
        bool &restored_rollback )
{
    recovering_transition = save_snapshot::dimension_transition_pending( worldpath );
    const bool has_rollback = save_snapshot::dimension_rollback_exists( worldpath );
    if( !recovering_transition && !has_rollback ) {
        return true;
    }
    if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) {
        if( recovering_transition ) {
            ccb::sim::messages::push(
                &wr, m_info, "%s",
                _( "Load this character in single-player first to recover an interrupted dimension transition." ) );
            return false;
        }
        return true;
    }
    if( wr.submaps() != nullptr ) {
        wr.submaps()->clear();
    }
    if( wr.overmaps() != nullptr ) {
        wr.overmaps()->clear();
    }
    ccb::internal::game_split::sim_world_ref( wr ).m = map();
    ccb::internal::game_split::sim_world_ref( wr ).m.bind_world( &wr );

    const bool ok = recovering_transition
                    ? save_snapshot::recover_dimension_transition( worldpath )
                    : ( save_snapshot::begin_dimension_transition( worldpath ) &&
                        save_snapshot::restore_dimension_rollback( worldpath ) &&
                        save_snapshot::finish_dimension_transition( worldpath ) );
    if( !ok ) {
        if( recovering_transition ) {
            debugmsg( "Could not recover interrupted dimension travel; refusing to load a partial save." );
            return false;
        }
        ccb::sim::messages::push( &wr, m_info, "%s",
                                  _( "Failed to restore the pre-travel save." ) );
        return true;
    }
    if( WORLD *const cur = wr.current_world() ) {
        cur->invalidate_compression_cache();
    }
    restored_rollback = !recovering_transition;
    return true;
}

bool run_character_load_stages( ccb::sim::WorldRuntime &wr, const save_t &name,
                                const cata_path &worldpath, const cata_path &save_file_path )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    bool abort = false;
    using named_entry = std::pair<std::string, std::function<void()>>;
    const std::vector<named_entry> entries = {{
            {
                _( "Master save" ), [&]()
                {
                    abort = !load_master( wr );
                }
            },
            {
                _( "Character save" ), [&]()
                {
                    abort = !load_character_save_entry( wr, name, save_file_path );
                }
            },
            {
                _( "Map memory" ), [&]()
                {
                    if( wr.mp_hooks() == nullptr || !wr.mp_hooks()->is_client_mode( wr ) ) {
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
                    const cata_path log_filename = worldpath / ( name.base_path() + SAVE_EXTENSION_LOG );
                    read_from_file_optional( log_filename.get_unrelative_path(), [&wr]( std::istream & is ) {
                        wr.memorial()->load( is );
                    } );
                }
            },
            {
                _( "Finalizing" ), [&]()
                {
                    finalize_loaded_character_session( wr, name, worldpath );
                }
            },
        }
    };

    static const bool profile_load = std::getenv( "CCB_LOAD_PROFILE" ) != nullptr;
    for( const named_entry &e : entries ) {
        ccb::sim::session::loading_ui_show( _( "Loading the save…" ), e.first );
        const auto t0 = profile_load ? std::chrono::steady_clock::now()
                        : std::chrono::steady_clock::time_point{};
        e.second();
        if( profile_load ) {
            const double dt = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - t0 ).count();
            DebugLog( D_WARNING, D_MAIN )
                    << "[load_profile] stage " << e.first << ": " << dt << " ms";
        }
        if( abort ) {
            ccb::sim::session::loading_ui_done();
            return false;
        }
    }
    ccb::sim::session::loading_ui_done();
    return true;
}

void verify_loaded_save_generations( ccb::sim::WorldRuntime &wr, map &here )
{
    ccb::domains::savegame::save_generation_state &gen_state =
        ccb::domains::savegame::get_save_generation_state( &wr );
    const std::uint64_t mg = gen_state.loaded_master_generation;
    const std::uint64_t pg = gen_state.loaded_player_generation;
    const std::uint64_t dg = gen_state.loaded_dimension_generation;
    gen_state.current_generation = std::max( { mg, pg, dg } );
    const bool mismatch =
        ( mg > 0 && pg > 0 && mg != pg ) ||
        ( mg > 0 && dg > 0 && mg != dg ) ||
        ( pg > 0 && dg > 0 && pg != dg );
    if( !mismatch ) {
        return;
    }
    dbg( D_WARNING ) << "Save generation mismatch on load (master=" << mg
                     << ", player=" << pg << ", dimension=" << dg << ")";
    ccb::sim::messages::push(
        here.world(), m_warning, "%s",
        string_format(
            _( "Save files have mismatched generations (master=%llu, player=%llu, dimension=%llu); "
               "the previous save may have been interrupted before completing." ),
            static_cast<unsigned long long>( mg ),
            static_cast<unsigned long long>( pg ),
            static_cast<unsigned long long>( dg ) ) );
}

} // namespace

bool load( ccb::sim::WorldRuntime &wr, const save_t &name )
{
    if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
        debugmsg( "Failed to flush pending async saves before loading character save." );
    }
    wr.transient_state().save_loading_failed = false;
    on_out_of_scope mark_failed( [&wr]() {
        wr.transient_state().save_loading_failed = true;
    } );

    const cata_path worldpath = world_base_save_path( &wr );
    bool recovering_transition = false;
    bool restored_rollback = false;
    if( !restore_pending_dimension_rollback( wr, worldpath, recovering_transition,
            restored_rollback ) ) {
        return false;
    }

    const cata_path save_file_path = worldpath / ( name.base_path() + SAVE_EXTENSION );
    ccb::sim::scripting::domain_script_port( &wr ).on_world_load_started();
    if( !run_character_load_stages( wr, name, worldpath, save_file_path ) ) {
        return false;
    }

    map &here = wr.current_map();
    verify_loaded_save_generations( wr, here );
    if( recovering_transition || restored_rollback ) {
        discard_dimension_rollback_snapshot( wr );
    }
    if( recovering_transition ) {
        ccb::sim::messages::push(
            here.world(), m_warning,
            _( "Interrupted dimension travel was recovered from the pre-travel rollback save." ) );
    } else if( restored_rollback ) {
        ccb::sim::messages::push(
            here.world(), m_info,
            _( "Loaded the last save from before dimension travel." ) );
    }
    mark_failed.cancel();
    return true;
}

} // namespace ccb::domains::game
