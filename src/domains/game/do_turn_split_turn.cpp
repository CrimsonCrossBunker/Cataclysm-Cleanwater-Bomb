#include "sim/session/viewport_presentation_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/translation.h"

#if defined(EMSCRIPTEN)
    #include <emscripten.h>
#endif

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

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
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/systems/game_constants.h"
#include "domains/game/gamemode.h"
#include "domains/items/item_wakeup.h"
#include "sim/prompts/session_prompt_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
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
#include "domains/game/do_turn_split_internal.h"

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
    const auto accumulate_capacity = [&]( const map &terrain ) {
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

void process_suffix_regions( ccb::sim::WorldRuntime &wr,
                             const ccb::sim::session::IMpSessionHooks *hooks, map &m,
                             scent_map &scent, overmapbuffer &omb )
{
    hooks->with_simulation_regions( wr, m, [&]( const map_simulation_regions *const regions ) {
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
        hooks->for_each_active_region( wr, [&]( const ccb::sim::session::ResidentRegionView &region ) {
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
    hooks.on_advance_clock = []( ccb::sim::WorldRuntime &runtime ) {
        simulate_turn_prefix_clock( runtime );
    };
    hooks.on_pre_turn_systems = []( ccb::sim::WorldRuntime &runtime ) {
        if( is_game_over( runtime ) ) {
            return;
        }
        simulate_turn_prefix_systems( runtime );
    };
    hooks.on_actor_turns = [process_avatar_activities]( ccb::sim::WorldRuntime &runtime ) {
        if( is_game_over( runtime ) ) {
            return;
        }
        ccb::sim::SimWorld &sim = ccb::internal::game_split::sim_world_ref( runtime );
        if( process_avatar_activities && sim.u.mind().activity ) {
            process_avatar_activity( sim.u, runtime, /*poll_interrupt=*/false );
        }
    };
    hooks.on_world_systems = []( ccb::sim::WorldRuntime &runtime ) {
        if( is_game_over( runtime ) ) {
            return;
        }
        simulate_turn_suffix_body( runtime );
    };
    hooks.on_post_turn_commit = []( ccb::sim::WorldRuntime &runtime ) {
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
    const auto accumulate_capacity = [&]( const map &terrain ) {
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

void process_suffix_regions( ccb::sim::WorldRuntime &wr,
                             const ccb::sim::session::IMpSessionHooks *hooks, map &m,
                             scent_map &scent, overmapbuffer &omb )
{
    hooks->with_simulation_regions( wr, m, [&]( const map_simulation_regions *const regions ) {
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
        hooks->for_each_active_region( wr, [&]( const ccb::sim::session::ResidentRegionView &region ) {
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

void simulate_turn_prefix_systems( ccb::sim::WorldRuntime &wr )
{
    CATA_PROFILE_SCOPE();
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    weather_manager &weather = *wr.weather();
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool is_client = hooks != nullptr && hooks->is_client_mode( wr );
    ccb::sim::scripting::IDomainScriptPort &script_port =
        ccb::sim::scripting::active_domain_script_port( &wr );
    if( script_port.is_enabled() ) {
        script_port.on_turn();
    }
    //used for dimension swapping
    if( sw.swapping_dimensions ) {
        sw.swapping_dimensions = false;
    }
    ccb::sim::session::play_active_music();

    // starting a new turn, clear out temperature cache
    weather.temperature_cache.clear();

    if( sw.npcs_dirty ) {
        load_npcs( wr );
    }

    timed_event_manager &timed_events = *wr.timed_events();
    timed_events.process();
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

    // If riding a horse - chance to spook
    if( sw.u.is_mounted() ) {
        ccb::domains::character::check_mount_is_spooked( sw.u );
    }
    overmapbuffer &omb = *wr.overmaps();
    if( calendar::once_every( wr, 1_days ) ) {
        omb.process_mongroups();
    }

    // Move hordes every turn, move_hordes has its own rate limiting
    omb.move_hordes();
    if( !is_client &&
        calendar::once_every( wr, time_duration::from_minutes( 2.5 ) ) ) {
        omb.move_nemesis();
    }

    sw.debug_hour_timer.print_time( &wr );

    sw.local_player_control_ptr->update_body();

    // Use the normal character and map save cycle for eviction. Check cache
    // pressure at most once per game minute.
    if( !is_client &&
        options_manager::get_option<bool>( wr.options(),  "AUTOSAVE" ) &&
        !sw.u.is_dead_state() ) {
        autosave_on_schedule_or_pressure( wr, hooks, m );
    }

    weather.update_weather();

    reset_light_level( wr );
    for( int z = m.min_z(); z <= m.max_z(); z++ ) {
        ccb::domains::maps::set_lightmap_cache_dirty( m, z );
    }

    perhaps_add_random_npc( wr, /* ignore_spawn_timers_and_rates = */ false );

    // In server mode the avatar is a simulation host, not a controllable player.
    if( hooks != nullptr && hooks->is_server_mode( wr ) ) {
        sw.u.set_moves( 0 );
        sw.u.set_hunger( 0 );
        sw.u.set_thirst( 0 );
        sw.u.set_sleep_deprivation( 0 );
        sw.u.set_stamina( sw.u.get_stamina_max() );
        sw.u.healall( 100 );
    }

    // Clients use their host-clocked character phase in do_turn().
    if( !sw.suppress_prefix_avatar_activity ) {
        process_avatar_activity( sw.u, wr );
    }

    // Process NPC sound events before they move or they hear themselves talking
    process_npc_sounds( wr, sw.u );

    ccb::sim::session::deactivate_music_id( ccb::sim::session::SoundMusicId::sound );

    // Process sound events into sound markers for display to the player.
    sounds::process_sound_markers( &sw.u );

    if( sw.u.is_deaf() ) {
        sfx::do_hearing_loss( -1, &wr );
    }
}

void simulate_turn_suffix_body( ccb::sim::WorldRuntime &wr )
{
    CATA_PROFILE_SCOPE();
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    if( hooks != nullptr && hooks->is_hosting( wr ) ) {
        hooks->refresh_resident_regions( wr, false );
    }
    map &m = wr.current_map();

    if( sw.driving_view_offset.x() != 0 || sw.driving_view_offset.y() != 0 ) {
        // Still have a view offset, but might not be driving anymore,
        // or the option has been deactivated,
        // might also happen when someone dives from a moving car.
        // or when using the handbrake.
        vehicle *veh = veh_pointer_or_null( m.veh_at( sw.u.pos_bub() ) );
        calc_driving_offset( wr, veh );
    }

    scent_map &scent = *wr.scent();
    overmapbuffer &omb = *wr.overmaps();
    // No-scent debug mutation has to be processed here or else it takes time to start working
    if( !sw.u.has_flag( json_flag_NO_SCENT ) ) {
        scent.set( sw.u.pos_bub(), sw.u.body_state().scent, ccb::domains::character::get_type_of_scent( sw.u ) );
        omb.set_scent( sw.u.pos_abs_omt(), sw.u.body_state().scent );
    }
    scent.update( sw.u.pos_bub(), m );

    // We need floor cache before checking falling 'n stuff
    ccb::domains::maps::build_floor_caches( m );

    ccb::domains::maps::process_falling( m );
    const bool has_regions = hooks != nullptr && hooks->has_regions( wr );
    if( has_regions ) {
        process_suffix_regions( wr, hooks, m, scent, omb );
    } else {
        ccb::domains::maps::vehmove( m );
        ccb::domains::maps::process_fields( m );
        ccb::domains::maps::process_items( m );
    }
    explosion_handler::process_explosions( wr );
    ccb::domains::maps::creature_in_field( m,  sw.u );

    // Apply sounds from previous turn to monster and NPC AI.
    sounds::process_sounds( wr );
    const int levz = m.get_abs_sub().z();
    // Update vision caches for monsters. If this turns out to be expensive,
    // consider a stripped down cache just for monsters.
    ccb::domains::maps::build_map_cache( m, levz, true );
    wr.weather()->update_room_heat( m, sw.u.pos_bub( m ) );

    // Compute zones in original creature order. Optional workers prepare only
    // owned geometry values; no worker reads or mutates a live creature.
    wr.creatures()->precompute_all_zones();

    // Host waiting and sleep still advance every monster turn. Fast-forward
    // changes presentation cadence, never simulation or acknowledgements.
    if( hooks != nullptr && hooks->is_hosting( wr ) ) {
        hooks->wait_for_client_action( wr );
    }
    monmove( wr, sw.u );

    if( calendar::once_every( wr, time_between_npc_OM_moves ) ) {
        overmap_npc_move( wr, sw.u );
    }
    if( has_regions ) {
        hooks->with_simulation_regions( wr, m, [&]( const map_simulation_regions *const regions ) {
            hooks->visit_resident_maps( wr, m, [&]( map &terrain ) {
                const swap_map context( terrain );
                ccb::domains::maps::furniture_terrain_emit_fields( terrain, regions );
                ccb::domains::maps::process_indoor_crops( terrain, regions );
            } );
        } );
    } else {
        ccb::domains::maps::furniture_terrain_emit_fields( m );
        ccb::domains::maps::process_indoor_crops( m );
    }
    // required after monsters move and fields emit
    mon_info_update( wr );

    // Replenish moves through the current local character assignment.
    sw.local_player_control_ptr->process_turn();

    update_avatar_memory( sw.u, wr );

    // Per-turn world-state updates previously ran inside present_turn().
    // Moving them here keeps simulation advancing every tick regardless of
    // whether the renderer is gated.
    if( has_regions || ( levz >= 0 && !sw.u.is_underwater() ) ) {
        handle_weather_effects( *wr.weather(), wr.weather()->weather_id );
    }

    m.invalidate_visibility_cache();

    update_character_environment( sw.u, wr );
    if( calendar::once_every( wr, 1_minutes ) ) {
        for( npc &guy : all_npcs( wr ) ) {
            if( guy.has_native_player_control() ) {
                continue; // Already advanced with the owned character above.
            }
            ccb::domains::character::update_morale( guy );
            guy.check_and_recover_morale();
        }
    }

    finish_character_turn( sw.u );
    update_avatar_power_display( sw.u );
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
