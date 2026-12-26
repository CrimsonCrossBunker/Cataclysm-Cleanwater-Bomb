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
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/achievement.h"
#include "domains/systems/auto_note.h"
#include "domains/items/auto_pickup.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_variant.h"
#include "domains/systems/catacharset.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/char_validity_check.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/character/diary.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/filesystem.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/savegame/savegame.h"
#include "domains/game/gamemode.h"
#include "domains/systems/get_version.h"
#include "domains/game/init.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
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
#include "domains/vehicles/vpart_position.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/zzip.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_vision_ops.h"
#include "sim/stats/modifier_stack.h"

#include "domains/game/game_io_internal.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

using ccb::internal::game_io_split::current_dimension_save_path;
using ccb::internal::game_io_split::player_base_save_path;
using ccb::internal::game_io_split::world_base_save_path;

namespace ccb::domains::game
{

namespace
{

void finalize_loaded_world_entities( ccb::sim::WorldRuntime &wr, map &here )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    get_auto_pickup().load_character( &wr ); // Load character auto pickup rules
    get_auto_notes_settings().load( true, &wr ); // Load character auto notes settings
    get_safemode( wr ).load_character( &wr ); // Load character safemode rules
    wr.zones()->load_zones(); // Load character world zones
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
    // populate calendar caches now, after active world is set, but before we do
    // anything else, to ensure they pick up the correct value from the save's
    // worldoptions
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
    sw.u.reset();
    auto &script_port = ccb::sim::scripting::domain_script_port( &wr );
    script_port.on_world_ready_with_callback( &wr, false, [&sw]() {
        sw.u.recalculate_enchantment_cache();
        sw.u.enchantment_cache->activate_passive( sw.u );
    } );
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
    // recalculate light level for correctly resuming crafting and disassembly
    ccb::domains::maps::build_map_cache( here, here.get_abs_sub().z() );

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
    ccb::domains::character::set_save_id( sw.u, name.decoded_name() );

    if( cur->has_compression_enabled() ) {
        std::optional<zzip> z = zzip::load( ( save_file_path + zzip_suffix ).get_unrelative_path() );
        return z.has_value() &&
               read_from_zzip_optional( z.value(), save_file_path.get_unrelative_path().filename(),
        [&wr]( std::string_view sv ) {
            unserialize( wr, std::string{ sv } );
        } );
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

bool run_save_component_writes( ccb::sim::WorldRuntime &wr,
                                ccb::sim::scripting::IDomainScriptPort &script_port )
{
    if( ( wr.mp_hooks() != nullptr && !wr.mp_hooks()->mp_save_remote_player( wr ) ) ||
        !save_player_data( wr ) ||
        !save_achievements( wr ) ||
        !save_external_options_record( wr ) ||
        !save_dimension_data( wr ) ||
        !save_maps( wr ) ||
        !get_auto_pickup().save_character( &wr ) ||
        !get_auto_notes_settings().save( true, &wr ) ||
        !get_safemode( wr ).save_character( &wr ) ||
        !wr.zones()->save_zones() ||
        ( wr.services().save_session_ui_state != nullptr &&
          !wr.services().save_session_ui_state( wr ) ) ||
        !save_factions_missions_npcs( wr ) ) {
        debugmsg( "game not saved" );
        if( script_port.is_enabled() ) {
            script_port.after_save( false, "main game save failed" );
        }
        return false;
    }
    return true;
}

bool finalize_saved_world_state( ccb::sim::WorldRuntime &wr,
                                 const std::chrono::seconds total_time_played,
                                 ccb::sim::scripting::IDomainScriptPort &script_port )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    std::string platform_state_error;
    bool platform_state_saved = true;
    if( script_port.is_enabled() ) {
        platform_state_saved = script_port.save_persistent_state( &wr, platform_state_error );
        if( !platform_state_saved ) {
            ccb::sim::messages::push( &wr, m_warning,
                                      _( "Game saved, but Lua-first Platform state could not be saved: %s" ),
                                      platform_state_error );
            if( sw.dimension_checkpoint_pending ) {
                script_port.after_save( false, platform_state_error );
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
    EM_ASM( window.game_unsaved = false; );
#endif
    if( sw.dimension_checkpoint_pending &&
        !save_snapshot::finish_dimension_transition( world_base_save_path( &wr ) ) ) {
        ccb::sim::messages::push( ( wf != nullptr ? wf->world() : nullptr ), m_warning,
                                  _( "Could not complete the dimension travel checkpoint.  Saving will be retried." ) );
        if( script_port.is_enabled() ) {
            script_port.after_save( false, "dimension recovery marker could not be removed" );
        }
        return false;
    }
    sw.dimension_checkpoint_pending = false;
    if( script_port.is_enabled() ) {
        script_port.after_save( platform_state_saved, platform_state_error );
    }
    return true;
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
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    const cata_path worldpath = world_base_save_path( &wr );
    const bool recovering_transition = save_snapshot::dimension_transition_pending( worldpath );
    if( recovering_transition ) {
        if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) {
            ccb::sim::messages::push(
                &wr, m_info, "%s",
                _( "Load this character in single-player first to recover an interrupted dimension transition." ) );
            return false;
        }
        if( !save_snapshot::recover_dimension_transition( worldpath ) ) {
            debugmsg( "Could not recover interrupted dimension travel; refusing to load a partial save." );
            return false;
        }
    }
    const cata_path save_file_path = worldpath / ( name.base_path() + SAVE_EXTENSION );

    ccb::sim::scripting::domain_script_port( &wr ).on_world_load_started();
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

    for( const named_entry &e : entries ) {
        ccb::sim::session::loading_ui_show( _( "Loading the save…" ), e.first );
        e.second();
        if( abort ) {
            ccb::sim::session::loading_ui_done();
            return false;
        }
    }

    ccb::sim::session::loading_ui_done();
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
        if( mismatch ) {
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
    }
    if( recovering_transition ) {
        ccb::sim::messages::push( here.world(), m_warning,
                                  _( "Interrupted dimension travel was recovered from the pre-travel rollback save." ) );
    }
    mark_failed.cancel();
    return true;
}

bool save_factions_missions_npcs( ccb::sim::WorldRuntime &wr )
{
    if( wr.transient_state().save_loading_failed ) {
        return false;
    }
    cata_path masterfile = world_base_save_path( &wr ) / SAVE_MASTER;
    return write_to_file( masterfile, [&]( std::ostream & fout ) {
        serialize_master( wr, fout );
    }, _( "factions data" ) );
}
//Saves per-dimension data like Weather and overmapbuffer state
bool save_dimension_data( ccb::sim::WorldRuntime &wr )
{
    if( wr.transient_state().save_loading_failed ) {
        return false;
    }
    cata_path data_file = current_dimension_save_path( wr ) / SAVE_DIMENSION_DATA;
    return write_to_file( data_file, [&]( std::ostream & fout ) {
        serialize_dimension_data( wr, fout );
    }, _( "dimension data" ) );
}
bool save_maps( ccb::sim::WorldRuntime &wr )
{
    if( wr.transient_state().save_loading_failed ) {
        return false;
    }
    const auto started = std::chrono::steady_clock::now();
    on_out_of_scope record_save_io( [&]() {
        wr.transient_state().turn_save_io_ms += std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - started ).count();
    } );
    try {
        const std::vector<std::reference_wrapper<const map>> resident =
                    ccb::internal::game_io_split::save_and_collect_resident_maps( wr );
        wr.overmaps()->save(); // can throw
        wr.submaps()->save( false, resident ); // can throw
        return true;
    } catch( const std::exception &err ) {
        ccb::sim::messages::push(
            &wr, m_info, "%s",
            string_format( _( "Failed to save the maps: %s" ), err.what() ) );
        return false;
    }
}

bool save_player_data( ccb::sim::WorldRuntime &wr )
{
    if( wr.transient_state().save_loading_failed ) {
        return false;
    }
    const auto started = std::chrono::steady_clock::now();
    on_out_of_scope record_save_io( [&]() {
        wr.transient_state().turn_save_io_ms += std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - started ).count();
    } );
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
            debugmsg( "Failed to open compressed player save %s", save_path.generic_u8string() );
            return false;
        }
        saved_data = z->add_file( ( playerfile + SAVE_EXTENSION ).get_unrelative_path().filename(),
                                  save.str() );
        if( saved_data && z->compact_to( tmp_path, 2.0 ) ) {
            z.reset();
            saved_data = rename_file( tmp_path, save_path );
        }
        if( !saved_data ) {
            debugmsg( "Failed to write compressed player save %s", save_path.generic_u8string() );
            return false;
        }
    } else {
        saved_data = write_to_file( playerfile + SAVE_EXTENSION, [&]( std::ostream & fout ) {
            serialize_json( wr, fout );
        }, _( "player data" ) );
    }
    if( !saved_data ) {
        return false;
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
    if( wr.transient_state().save_loading_failed ) {
        return false;
    }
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
        std::replace_copy_if( std::begin( sw.u.identity().name ),
                              std::begin( sw.u.identity().name ) + truncated_name_len,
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
    if( sw.save_in_progress || wr.transient_state().save_loading_failed ) {
        return false;
    }
    restore_on_out_of_scope restore_saving( sw.save_in_progress );
    sw.save_in_progress = true;
    if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) {
        return !ccb::domains::character::has_guest_map_memory( sw.u ) ||
               ccb::domains::character::save_map_memory( sw.u );
    }
    std::optional<swap_map> primary_context;
    if( &wr.current_map() != &sw.m ) {
        primary_context.emplace( sw.m );
    }
    std::chrono::seconds time_since_load =
        replay_mode == replay_mode_t::replay
        ? std::chrono::seconds( 0 )
        : std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - sw.time_of_last_load );
    std::chrono::seconds total_time_played = sw.time_played_at_last_load + time_since_load;
    auto &script_port = ccb::sim::scripting::domain_script_port( &wr );
    if( script_port.is_enabled() ) {
        script_port.before_save();
    }
    wr.events()->send<event_type::game_save>( time_since_load, total_time_played );
    try {
        if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
            if( script_port.is_enabled() ) {
                script_port.after_save( false, "previous background async save failed" );
            }
            return false;
        }
        ccb::internal::game_io_split::poll_async_save_completion( wr );
        ++ccb::domains::savegame::get_save_generation_state( &wr ).current_generation;
        if( !run_save_component_writes( wr, script_port ) ) {
            return false;
        }
        if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
            if( script_port.is_enabled() ) {
                script_port.after_save( false, "background async save failed" );
            }
            return false;
        }
        return finalize_saved_world_state( wr, total_time_played, script_port );
    } catch( const std::exception &err ) {
        if( script_port.is_enabled() ) {
            script_port.after_save( false, err.what() );
        }
        debugmsg( "Failed to save game data: %s", err.what() );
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

} // namespace ccb::domains::game

namespace ccb::internal::game_io_split
{
std::vector<std::reference_wrapper<const map>> save_and_collect_resident_maps(
            ccb::sim::WorldRuntime &wr )
{
    map &primary = ccb::internal::game_split::sim_world_ref( wr ).m;
    const auto *const mp_hooks = wr.mp_hooks();
    std::vector<std::reference_wrapper<const map>> resident{ std::cref( primary ) };
    if( mp_hooks != nullptr && mp_hooks->has_regions( wr ) ) {
        mp_hooks->with_simulation_regions(
        wr, primary, [&]( const map_simulation_regions * const regions ) {
            for( const auto &entry : mp_hooks->active_maps( wr, primary ) ) {
                entry.get().save( regions );
                if( &entry.get() != &primary ) {
                    resident.emplace_back( entry.get() );
                }
            }
        } );
    } else {
        primary.save();
    }
    return resident;
}
} // namespace ccb::internal::game_io_split
