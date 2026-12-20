#include "sim/session/viewport_presentation_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/translation.h"

#if defined(EMSCRIPTEN)
    #include <emscripten.h>
#endif

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_type.h"
#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_turn.h"
#include "domains/map/current_map.h"
#include "domains/character/player_control.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/systems/filesystem.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/game/game_io_internal.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/systems/game_constants.h"
#include "domains/game/gamemode.h"
#include "domains/items/item_wakeup.h"
#include "sim/prompts/session_prompt_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/lightmap.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "activities/player_activity.h"
#include "domains/systems/profiling.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"

class Creature;
#include "domains/game/do_turn_internal.h"

static const json_character_flag json_flag_NO_SCENT( "NO_SCENT" );

using namespace do_turn_detail;

namespace ccb::domains::game
{

namespace
{

struct prefix_activity_suppression_guard {
    ccb::sim::SimWorld &sw;
    bool prev_suppress = false;
    explicit prefix_activity_suppression_guard( ccb::sim::SimWorld &sim_world_ref,
            bool suppress_prefix_activity ) noexcept
        : sw( sim_world_ref ), prev_suppress( sim_world_ref.suppress_prefix_avatar_activity ) {
        sw.suppress_prefix_avatar_activity = suppress_prefix_activity;
    }
    ~prefix_activity_suppression_guard() noexcept {
        sw.suppress_prefix_avatar_activity = prev_suppress;
    }
};

void simulate_turn_prefix_clock( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    weather_manager &weather = *wr.weather();
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();

    // Increment game turn
    if( sw.new_game ) {
        sw.new_game = false;
        weather.on_game_start();
    } else {
        sw.gamemode->per_turn( &wr );
        // Only the authority advances the calendar; clients observe host time.
        if( hooks == nullptr || hooks->should_advance_calendar( wr ) ) {
            calendar::advance( wr, 1_turns );
        }
    }
}

void autosave_on_schedule_or_pressure( ccb::sim::WorldRuntime &wr,
                                       const ccb::sim::session::IMpSessionHooks *hooks, map &m )
{
    if( calendar::once_every( wr,
                              1_turns * options_manager::get_option<int>( wr.options(),
                                      "AUTOSAVE_TURNS" ) ) ) {
        ccb::domains::game::autosave( wr );
        return;
    }
    if( !calendar::once_every( wr, 1_minutes ) ) {
        return;
    }
    std::size_t resident_capacity = 0;
    const auto accumulate_capacity = [&]( const map & terrain ) {
        const std::size_t width = terrain.getmapsize();
        const std::size_t levels = terrain.supports_zlevels() ? OVERMAP_LAYERS : 1;
        resident_capacity += width * width * levels;
    };
    if( hooks != nullptr && hooks->has_regions( wr ) ) {
        hooks->visit_resident_maps( wr, m, accumulate_capacity );
    } else {
        accumulate_capacity( m );
    }
    if( wr.submaps()->submap_count() > 2 * resident_capacity ) {
        ccb::domains::game::autosave( wr );
    }
}

bool ensure_world_metadata_before_trim( ccb::sim::WorldRuntime &wr )
{
    if( wr.transient_state().save_loading_failed ) {
        return false;
    }
    if( wr.current_world() == nullptr ) {
        return true;
    }
    const cata_path worldpath = PATH_INFO::world_base_save_path( &wr );
    const cata_path dimpath = PATH_INFO::current_dimension_save_path( &wr );
    if( !file_exist( worldpath / SAVE_MASTER ) &&
        ( !assure_dir_exist( worldpath ) ||
          !ccb::domains::game::save_factions_missions_npcs( wr ) ) ) {
        return false;
    }
    if( !file_exist( dimpath / SAVE_DIMENSION_DATA ) &&
        ( !assure_dir_exist( dimpath ) ||
          !ccb::domains::game::save_dimension_data( wr ) ) ) {
        return false;
    }
    return true;
}

void reclaim_nonresident_submaps( ccb::sim::WorldRuntime &wr,
                                  const ccb::sim::session::IMpSessionHooks *hooks, map &m )
{
    if( wr.submaps() == nullptr ) {
        return;
    }
    auto &retry_after = wr.map_cache_trim_retry_after();
    const auto now = std::chrono::steady_clock::now();
    if( now < retry_after ) {
        return;
    }
    std::vector<std::reference_wrapper<const map>> resident;
    std::size_t resident_capacity = 0;
    const auto collect_resident = [&]( const map & terrain ) {
        resident.emplace_back( terrain );
        const std::size_t width = terrain.getmapsize() + 4;
        resident_capacity += width * width * OVERMAP_LAYERS;
    };
    if( hooks != nullptr && hooks->has_regions( wr ) ) {
        hooks->visit_resident_maps( wr, m, collect_resident );
    } else {
        collect_resident( m );
    }
    if( wr.submaps()->submap_count() <= resident_capacity + 512 ) {
        return;
    }
    if( !ensure_world_metadata_before_trim( wr ) ) {
        retry_after = now + std::chrono::seconds( 30 );
        return;
    }
    try {
        if( wr.submaps()->trim( resident ) == 0 ) {
            retry_after = now + std::chrono::seconds( 1 );
        }
    } catch( const std::exception &err ) {
        DebugLog( D_WARNING, D_GAME ) << "Map cache eviction deferred: " << err.what();
        retry_after = now + std::chrono::seconds( 30 );
    }
}

void process_suffix_regions( ccb::sim::WorldRuntime &wr,
                             const ccb::sim::session::IMpSessionHooks *hooks, map &m,
                             scent_map &scent, overmapbuffer &omb )
{
    hooks->with_simulation_regions( wr, m, [&]( const map_simulation_regions * const regions ) {
        if( regions == nullptr ) {
            return;
        }
        const auto views = hooks->active_maps( wr, m );
        for( map &terrain : views ) {
            if( &terrain != &m ) {
                const swap_map context( terrain );
                ccb::domains::maps::build_floor_caches( terrain );
            }
        }
        ccb::domains::maps::vehmove( m, views, *regions );
        ccb::domains::maps::process_fields( m, scent, *regions );
        ccb::domains::maps::process_items( m, regions );
        player_control_registry &controls = *wr.controls();
        hooks->for_each_active_region( wr, [&]( const ccb::sim::session::ResidentRegionView & region ) {
            map &terrain = *region.terrain;
            const swap_map context( terrain );
            if( const Character *actor = controls.find( player_id( region.player_id ) ).resolve( controls ) ) {
                const tripoint_bub_ms position = actor->pos_bub( terrain );
                if( !actor->has_flag( json_flag_NO_SCENT ) ) {
                    region.scent->set( position, actor->body_state().scent,
                                       ccb::domains::character::get_type_of_scent( *actor ) );
                    omb.set_scent( actor->pos_abs_omt(), actor->body_state().scent );
                }
                region.scent->update( position, terrain );
            }
            ccb::domains::maps::process_fields( terrain, *region.scent, *regions );
            ccb::domains::maps::process_items( terrain, regions );
            ccb::domains::maps::build_map_cache( terrain, terrain.get_abs_sub().z(), true );
        } );
    } );
}

static void update_player_vehicle_theft_and_position(
    map &m, ccb::sim::SimWorld &sw, const bool is_client )
{
    const ccb::sim::WorldRuntime *const wr = m.world();
    // If controlling a vehicle that is owned by someone else
    if( wr != nullptr && calendar::once_every( *wr, 1_minutes ) &&
        sw.u.body_state().in_vehicle && sw.u.body_state().controlling_vehicle ) {
        vehicle *veh = veh_pointer_or_null( m.veh_at( sw.u.pos_bub() ) );
        if( veh && !veh->handle_potential_theft( sw.u, true ) ) {
            veh->handle_potential_theft( sw.u, false, false );
        }
    }

    // If you're inside a wall or something and haven't been telefragged, let's get you out.
    // In client MP mode the server is authoritative for position.
    // Never eject a rider seated in a valid vehicle part just because a sub-tile closed door
    // or adjacent obstacle shares the same rounded world tile.
    const optional_vpart_position vp_u = m.veh_at( sw.u.pos_bub() );
    const bool safely_seated_in_vehicle = sw.u.body_state().in_vehicle && vp_u &&
                                          vp_u->vehicle().find_passenger_part( sw.u ) >= 0 &&
                                          m.passable_ter_furn( sw.u.pos_bub() );
    if( !is_client && !safely_seated_in_vehicle &&
        ( m.impassable( sw.u.pos_bub() ) &&
          !ccb::domains::maps::impassable_field_at( m, sw.u.pos_bub() ) ) &&
        !m.has_flag( ter_furn_flag::TFLAG_CLIMBABLE, sw.u.pos_bub() ) ) {
        ccb::domains::character::stagger( sw.u );
    }
}

void simulate_turn_prefix_systems( ccb::sim::WorldRuntime &wr );
void simulate_turn_suffix_body( ccb::sim::WorldRuntime &wr );

} // namespace

bool step_headless_turn( ccb::sim::WorldRuntime &wr, const bool process_avatar_activities )
{
    CATA_PROFILE_SCOPE();
    if( is_game_over( wr ) ) {
        return true;
    }

    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const prefix_activity_suppression_guard suppress_guard( sw, true );

    ccb::sim::TurnPhaseHooks hooks;
    hooks.on_advance_clock = []( ccb::sim::WorldRuntime & runtime ) {
        simulate_turn_prefix_clock( runtime );
    };
    hooks.on_pre_turn_systems = []( ccb::sim::WorldRuntime & runtime ) {
        if( is_game_over( runtime ) ) {
            return;
        }
        simulate_turn_prefix_systems( runtime );
    };
    hooks.on_actor_turns = [process_avatar_activities]( ccb::sim::WorldRuntime & runtime ) {
        if( is_game_over( runtime ) ) {
            return;
        }
        ccb::sim::SimWorld &sim = ccb::internal::game_split::sim_world_ref( runtime );
        if( process_avatar_activities && sim.u.mind().activity ) {
            process_avatar_activity( sim.u, runtime, /*poll_interrupt=*/false );
        }
    };
    hooks.on_world_systems = []( ccb::sim::WorldRuntime & runtime ) {
        if( is_game_over( runtime ) ) {
            return;
        }
        simulate_turn_suffix_body( runtime );
    };
    hooks.on_post_turn_commit = []( ccb::sim::WorldRuntime & runtime ) {
        if( is_game_over( runtime ) ) {
            return;
        }
        save_pending_dimension_checkpoint( runtime );
    };
    wr.turn_scheduler().execute_turn( wr, hooks );
    return is_game_over( wr );
}

void simulate_turn_prefix( ccb::sim::WorldRuntime &wr )
{
    wr.turn_scheduler().begin_turn();
    simulate_turn_prefix_clock( wr );
    wr.turn_scheduler().mark_phase( ccb::sim::TurnPhase::advance_clock );
    simulate_turn_prefix_systems( wr );
    wr.turn_scheduler().mark_phase( ccb::sim::TurnPhase::pre_turn_systems );
}

namespace
{

double slow_turn_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        if( raw == nullptr || raw[0] == '\0' ) {
            return 0.0;
        }
        char *end = nullptr;
        const double val = std::strtod( raw, &end );
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }();
    return threshold;
}

double elapsed_ms_since( const std::chrono::steady_clock::time_point start )
{
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - start ).count();
}

template<typename Fn>
double timed_phase_ms( const double slow_ms, Fn &&fn )
{
    if( slow_ms <= 0.0 ) {
        fn();
        return 0.0;
    }
    const auto t0 = std::chrono::steady_clock::now();
    fn();
    return elapsed_ms_since( t0 );
}

struct VehFieldItemTimings {
    double veh_ms = 0.0;
    double fields_ms = 0.0;
    double items_ms = 0.0;
    double sounds_ms = 0.0;
};

struct PostSuffixTimings {
    double emit_crops_ms = 0.0;
    double mon_info_ms = 0.0;
    double proc_turn_ms = 0.0;
    double memory_ms = 0.0;
    double env_ms = 0.0;
};

void emit_suffix_fields_and_crops( ccb::sim::WorldRuntime &wr,
                                   const ccb::sim::session::IMpSessionHooks *const hooks,
                                   map &m, const bool has_regions )
{
    if( has_regions ) {
        hooks->with_simulation_regions( wr, m, [&]( const map_simulation_regions * const regions ) {
            hooks->visit_resident_maps( wr, m, [&]( map & terrain ) {
                const swap_map context( terrain );
                ccb::domains::maps::furniture_terrain_emit_fields( terrain, regions );
                ccb::domains::maps::process_indoor_crops( terrain, regions );
            } );
        } );
    } else {
        ccb::domains::maps::furniture_terrain_emit_fields( m );
        ccb::domains::maps::process_indoor_crops( m );
    }
}

void run_suffix_veh_field_items( ccb::sim::WorldRuntime &wr, ccb::sim::SimWorld &sw,
                                 const ccb::sim::session::IMpSessionHooks *const hooks,
                                 map &m, scent_map &scent, overmapbuffer &omb,
                                 const bool has_regions, const double slow_ms,
                                 VehFieldItemTimings &timings )
{
    if( has_regions ) {
        process_suffix_regions( wr, hooks, m, scent, omb );
    } else {
        timings.veh_ms = timed_phase_ms( slow_ms, [&]() {
            ccb::domains::maps::vehmove( m );
        } );
        timings.fields_ms = timed_phase_ms( slow_ms, [&]() {
            ccb::domains::maps::process_fields( m );
        } );
        timings.items_ms = timed_phase_ms( slow_ms, [&]() {
            ccb::domains::maps::process_items( m );
        } );
    }
    explosion_handler::process_explosions( wr );
    wr.weather()->clear_local_temp_cache();
    ccb::domains::maps::creature_in_field( m, sw.u );
    timings.sounds_ms = timed_phase_ms( slow_ms, [&]() {
        sounds::process_sounds( wr );
    } );
}

void finish_suffix_world_and_avatar( ccb::sim::WorldRuntime &wr, ccb::sim::SimWorld &sw,
                                     const ccb::sim::session::IMpSessionHooks *const hooks,
                                     map &m, const bool has_regions, const int levz,
                                     const double slow_ms, PostSuffixTimings &timings )
{
    if( calendar::once_every( wr, time_between_npc_OM_moves ) ) {
        overmap_npc_move( wr, sw.u );
    }
    timings.emit_crops_ms = timed_phase_ms( slow_ms, [&]() {
        emit_suffix_fields_and_crops( wr, hooks, m, has_regions );
    } );
    timings.mon_info_ms = timed_phase_ms( slow_ms, [&]() {
        mon_info_update( wr );
    } );
    bool process_turn_ok = true;
    timings.proc_turn_ms = timed_phase_ms( slow_ms, [&]() {
        process_turn_ok = sw.local_player_control_ptr->process_turn();
    } );
    if( !process_turn_ok ) {
        return;
    }
    timings.memory_ms = timed_phase_ms( slow_ms, [&]() {
        update_avatar_memory( sw.u, wr );
    } );
    if( has_regions || ( levz >= 0 && !sw.u.is_underwater() ) ) {
        handle_weather_effects( *wr.weather(), wr.weather()->weather_id );
    }
    timings.env_ms = timed_phase_ms( slow_ms, [&]() {
        const bool actor_valid = update_character_environment( sw.u, wr );
        constexpr int64_t kMoralePeriod = to_turns<int64_t>( 1_minutes );
        const int64_t turn_bucket =
            to_turns<int64_t>( calendar::now( wr ) - calendar::turn_zero ) % kMoralePeriod;
        for( npc &guy : all_npcs( wr ) ) {
            if( !guy.has_native_player_control() ) {
                const int64_t npc_slot =
                    ( static_cast<int64_t>( guy.getID().get_value() ) % kMoralePeriod +
                      kMoralePeriod ) % kMoralePeriod;
                if( npc_slot == turn_bucket ) {
                    ccb::domains::character::update_morale( guy );
                    guy.check_and_recover_morale();
                }
            }
        }
        if( actor_valid ) {
            finish_character_turn( sw.u );
            update_avatar_power_display( sw.u );
        }
    } );
}

void simulate_turn_prefix_systems( ccb::sim::WorldRuntime &wr )
{
    CATA_PROFILE_SCOPE();
    const double slow_ms = slow_turn_threshold_ms();
    const auto prefix_t0 = slow_ms > 0.0 ? std::chrono::steady_clock::now()
                           : std::chrono::steady_clock::time_point{};
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    weather_manager &weather = *wr.weather();
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool is_client = hooks != nullptr && hooks->is_client_mode( wr );
    ccb::sim::scripting::IDomainScriptPort &script_port =
        ccb::sim::scripting::active_domain_script_port( &wr );
    const double on_turn_ms = script_port.is_enabled()
                              ? timed_phase_ms( slow_ms, [&]() {
        script_port.on_turn();
    } )
                              : 0.0;
    if( sw.swapping_dimensions ) {
        sw.swapping_dimensions = false;
    }
    ccb::sim::session::play_active_music();
    weather.clear_local_temp_cache();
    if( sw.npcs_dirty ) {
        load_npcs( wr );
    }
    wr.timed_events()->process();
    wr.item_wakeups()->process( calendar::now( wr ) );
    if( calendar::once_every( wr, 1_hours ) ) {
        get_craft_reservations( &wr ).sweep_expired_records();
    }
    wr.missions()->process_all();
    map &m = wr.current_map();
    if( calendar::once_every( wr, 1_days ) && !sw.u.in_sleep_state() ) {
        ccb::domains::character::maybe_gain_insensitivity( sw.u );
    }
    update_player_vehicle_theft_and_position( m, sw, is_client );
    if( sw.u.is_mounted() ) {
        ccb::domains::character::check_mount_is_spooked( sw.u );
    }
    overmapbuffer &omb = *wr.overmaps();
    if( calendar::once_every( wr, 1_days ) ) {
        omb.process_mongroups();
    }
    omb.move_hordes();
    if( !is_client &&
        calendar::once_every( wr, time_duration::from_minutes( 2.5 ) ) ) {
        omb.move_nemesis();
    }
    sw.debug_hour_timer.print_time( &wr );
    sw.local_player_control_ptr->update_body();
    ccb::internal::game_io_split::poll_async_save_completion( wr );
    const double autosave_ms = ( !is_client &&
                                 options_manager::get_option<bool>( wr.options(), "AUTOSAVE" ) &&
                                 !sw.u.is_dead_state() )
                               ? timed_phase_ms( slow_ms, [&]() {
        autosave_on_schedule_or_pressure( wr, hooks, m );
    } )
                               : 0.0;
    double reclaim_ms = 0.0;
    if( !is_client && !sw.u.is_dead_state() ) {
        const auto reclaim_t0 = std::chrono::steady_clock::now();
        reclaim_nonresident_submaps( wr, hooks, m );
        reclaim_ms = std::chrono::duration<double, std::milli>(
                         std::chrono::steady_clock::now() - reclaim_t0 ).count();
        wr.transient_state().turn_save_io_ms += reclaim_ms;
    }
    const weather_type_id prev_weather = weather.weather_id;
    const float prev_surface_light = sw.latest_lightlevels[0];
    weather.update_weather();
    reset_light_level( wr );
    const float new_surface_light = natural_light_level( wr, 0 );
    const time_point now = calendar::now( wr );
    const auto surface_light_bucket = []( const float v ) -> int {
        return v >= 20.0f ? static_cast<int>( std::floor( v * 2.0f ) )
               : static_cast<int>( std::floor( v * 10.0f ) );
    };
    const bool natural_light_changed =
        prev_surface_light <= std::numeric_limits<float>::lowest() ||
        prev_weather != weather.weather_id ||
        LIGHT_RANGE( new_surface_light ) != LIGHT_RANGE( prev_surface_light ) ||
        surface_light_bucket( new_surface_light ) != surface_light_bucket( prev_surface_light ) ||
        is_twilight( &wr, now ) ||
        ( now > calendar::turn_zero && is_twilight( &wr, now - 1_turns ) );
    if( natural_light_changed ) {
        for( int z = m.min_z(); z <= m.max_z(); z++ ) {
            ccb::domains::maps::set_lightmap_cache_dirty( m, z );
        }
    }
    perhaps_add_random_npc( wr, /* ignore_spawn_timers_and_rates = */ false );
    if( hooks != nullptr && hooks->is_server_mode( wr ) ) {
        sw.u.set_moves( 0 );
        sw.u.set_hunger( 0 );
        sw.u.set_thirst( 0 );
        sw.u.set_sleep_deprivation( 0 );
        sw.u.set_stamina( sw.u.get_stamina_max() );
        sw.u.healall( 100 );
    }
    if( !sw.suppress_prefix_avatar_activity ) {
        process_avatar_activity( sw.u, wr );
    }
    process_npc_sounds( wr, sw.u );
    ccb::sim::session::deactivate_music_id( ccb::sim::session::SoundMusicId::sound );
    sounds::process_sound_markers( &sw.u );
    if( sw.u.is_deaf() ) {
        sfx::do_hearing_loss( -1, &wr );
    }
    if( slow_ms > 0.0 ) {
        const double total_ms = elapsed_ms_since( prefix_t0 );
        if( total_ms >= slow_ms ) {
            DebugLog( D_WARNING, D_MAIN )
                    << "slow turn_prefix: total_ms=" << total_ms
                    << " on_turn_ms=" << on_turn_ms
                    << " autosave_ms=" << autosave_ms
                    << " reclaim_ms=" << reclaim_ms
                    << " other_ms=" << ( total_ms - on_turn_ms - autosave_ms - reclaim_ms );
        }
    }
}

void simulate_turn_suffix_body( ccb::sim::WorldRuntime &wr )
{
    CATA_PROFILE_SCOPE();
    const double slow_ms = slow_turn_threshold_ms();
    const auto suffix_t0 = slow_ms > 0.0 ? std::chrono::steady_clock::now()
                           : std::chrono::steady_clock::time_point{};
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    if( hooks != nullptr && hooks->is_hosting( wr ) ) {
        hooks->refresh_resident_regions( wr, false );
    }
    map &m = wr.current_map();
    if( sw.driving_view_offset.x() != 0 || sw.driving_view_offset.y() != 0 ) {
        vehicle *veh = veh_pointer_or_null( m.veh_at( sw.u.pos_bub() ) );
        calc_driving_offset( wr, veh );
    }
    scent_map &scent = *wr.scent();
    overmapbuffer &omb = *wr.overmaps();
    const double scent_floor_ms = timed_phase_ms( slow_ms, [&]() {
        if( !sw.u.has_flag( json_flag_NO_SCENT ) ) {
            scent.set( sw.u.pos_bub(), sw.u.body_state().scent,
                       ccb::domains::character::get_type_of_scent( sw.u ) );
            omb.set_scent( sw.u.pos_abs_omt(), sw.u.body_state().scent );
        }
        scent.update( sw.u.pos_bub(), m );
        ccb::domains::maps::build_floor_caches( m );
        ccb::domains::maps::process_falling( m );
    } );
    const bool has_regions = hooks != nullptr && hooks->has_regions( wr );
    VehFieldItemTimings vfi;
    const double veh_field_item_ms = timed_phase_ms( slow_ms, [&]() {
        run_suffix_veh_field_items( wr, sw, hooks, m, scent, omb, has_regions, slow_ms, vfi );
    } );
    const int levz = m.get_abs_sub().z();
    const double map_cache_ms = timed_phase_ms( slow_ms, [&]() {
        ccb::domains::maps::build_map_cache( m, levz, true );
    } );
    const double room_heat_ms = timed_phase_ms( slow_ms, [&]() {
        wr.weather()->update_room_heat( m, sw.u.pos_bub( m ) );
    } );
    const double monmove_ms = timed_phase_ms( slow_ms, [&]() {
        wr.creatures()->precompute_all_zones();
        if( hooks != nullptr && hooks->is_hosting( wr ) ) {
            hooks->wait_for_client_action( wr );
        }
        monmove( wr, sw.u );
    } );
    PostSuffixTimings post;
    const double post_ms = timed_phase_ms( slow_ms, [&]() {
        finish_suffix_world_and_avatar( wr, sw, hooks, m, has_regions, levz, slow_ms, post );
    } );
    if( slow_ms > 0.0 ) {
        const double total_ms = elapsed_ms_since( suffix_t0 );
        if( total_ms >= slow_ms ) {
            DebugLog( D_WARNING, D_MAIN )
                    << "slow turn_suffix: total_ms=" << total_ms
                    << " scent_floor_ms=" << scent_floor_ms
                    << " veh_field_item_ms=" << veh_field_item_ms
                    << " veh_ms=" << vfi.veh_ms
                    << " fields_ms=" << vfi.fields_ms
                    << " items_ms=" << vfi.items_ms
                    << " sounds_ms=" << vfi.sounds_ms
                    << " map_cache_ms=" << map_cache_ms
                    << " room_heat_ms=" << room_heat_ms
                    << " monmove_ms=" << monmove_ms
                    << " post_ms=" << post_ms
                    << " emit_crops_ms=" << post.emit_crops_ms
                    << " mon_info_ms=" << post.mon_info_ms
                    << " proc_turn_ms=" << post.proc_turn_ms
                    << " memory_ms=" << post.memory_ms
                    << " env_ms=" << post.env_ms;
        }
    }
}

} // namespace

void simulate_turn_suffix( ccb::sim::WorldRuntime &wr )
{
    wr.turn_scheduler().mark_phase( ccb::sim::TurnPhase::actor_turns );
    simulate_turn_suffix_body( wr );
    wr.turn_scheduler().mark_phase( ccb::sim::TurnPhase::world_systems );
    wr.turn_scheduler().mark_phase( ccb::sim::TurnPhase::post_turn_commit );
    wr.turn_scheduler().finish_turn( wr );
}

} // namespace ccb::domains::game
