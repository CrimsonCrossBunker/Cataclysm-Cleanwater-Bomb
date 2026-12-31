#include "legacy_frontends/game.h"

#if defined(EMSCRIPTEN)
    #include <emscripten.h>
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include "domains/game/action.h"
#include "activities/activity_type.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/display.h"
#include "domains/systems/distraction_manager.h"
#include "domains/character/character_actions.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_frontier_pregen.h"
#include "domains/map/map_vision_ops.h"
#include "domains/character/effect.h"
#include "domains/combat/explosion.h"
#include "session/input_replay.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/systems/options.h"
#include "domains/systems/perf.h"
#include "activities/player_activity.h"
#include "domains/systems/profiling.h"
#include "sim/prompts/gameplay_bridge_port.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/tileset_bridge.h"
#include "legacy_frontends/uistate.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "legacy_frontends/turn_timing.h"
#if defined(TILES)
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/frame_clock.h"
    #include "legacy_frontends/sdl/sdltiles.h"
    #include "session/render_snapshot_types.h"
#endif

static const activity_id ACT_AUTODRIVE( "ACT_AUTODRIVE" );
static const activity_id ACT_FIRSTAID( "ACT_FIRSTAID" );
static const efftype_id effect_sleep( "sleep" );

namespace
{

using ccb::legacy_frontends::scoped_sim_turn_phase;
using ccb::legacy_frontends::slow_turn_threshold_ms;

double elapsed_ms_since( const std::chrono::steady_clock::time_point start )
{
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - start ).count();
}

template<typename Fn>
void run_timed_turn_ui( const char *label, Fn &&fn )
{
    const double slow_ms = slow_turn_threshold_ms();
    if( slow_ms <= 0.0 ) {
        fn();
        return;
    }
    const auto started = std::chrono::steady_clock::now();
    fn();
    const double total_ms = elapsed_ms_since( started );
    if( total_ms >= slow_ms ) {
        DebugLog( D_WARNING, D_MAIN ) << label << ": total_ms=" << total_ms;
    }
}

void end_client_activity_turn( ccb::sim::WorldRuntime &rt, const std::string &ended_id,
                               const bool zero_moves )
{
    cata_mp::world_session &session = *rt.multiplayer_session();
    cata_mp::set_client_turn_activity( session, std::string() );
    cata_mp::client_send_activity_end( session, ended_id );
    if( !cata_mp::is_client_waiting_for_ack( session ) ) {
        if( zero_moves ) {
            rt.u().set_moves( 0 );
        }
        cata_mp::client_dispatch_wait_for_activity( rt, activity_id(), /*force_idle=*/true );
    }
}

struct frontier_motion_tracker {
    tripoint_abs_ms prev_pos = tripoint_abs_ms::invalid;
    tripoint_abs_sm prev_sub = tripoint_abs_sm::invalid;
    int move_streak = 0;

    void after_turn( game &g_inst ) {
        if( test_mode || g_inst.sim_world().uquit != QUIT_NO ||
            cata_mp::is_session_active( g_inst.multiplayer_session() ) ||
            input_replay::is_recording() || input_replay::is_replaying() ) {
            move_streak = 0;
            prev_pos = tripoint_abs_ms::invalid;
            prev_sub = tripoint_abs_sm::invalid;
            return;
        }
        const tripoint_abs_ms cur_pos = g_inst.sim_world().u.pos_abs();
        const tripoint_abs_sm cur_sub = g_inst.runtime().current_map().get_abs_sub();
        const int dx = cur_pos.x() - prev_pos.x();
        const int dy = cur_pos.y() - prev_pos.y();
        const int max_step = std::max( std::abs( dx ), std::abs( dy ) );
        const bool continuous_move = prev_pos != tripoint_abs_ms::invalid &&
                                     cur_pos.z() == prev_pos.z() &&
                                     max_step > 0 && max_step <= 12;
        if( continuous_move ) {
            ++move_streak;
            // Pace leading-edge OMT generation only on steady non-shift movement
            // turns so single-tap steps keep 60fps camera glide uninterrupted.
            if( move_streak >= 2 && prev_sub != tripoint_abs_sm::invalid &&
                cur_sub.xy() == prev_sub.xy() &&
                !ccb::sim::session::has_queued_hot_gameplay_input() ) {
                const int max_omts = max_step >= 3 ? 2 : 1;
                ccb::domains::maps::pregenerate_frontier_omts(
                    g_inst.runtime(), dx, dy, /*leading_edge_only=*/true,
                    max_omts, 18.0 );
            }
        } else if( cur_pos != prev_pos ) {
            move_streak = 0;
        }
        prev_pos = cur_pos;
        prev_sub = cur_sub;
    }
};

bool is_progress_overlay_fast_forward( const avatar &u )
{
    if( u.has_effect( effect_sleep ) ) {
        return true;
    }
    if( !u.mind().activity || u.mind().activity.id() == ACT_AUTODRIVE ) {
        return false;
    }
    return static_cast<bool>( u.mind().activity.get_progress_message( u ) );
}

std::optional<float> parse_trailing_percent_ratio( const std::string &text )
{
    const std::size_t pct_pos = text.rfind( '%' );
    if( pct_pos == std::string::npos || pct_pos == 0 ) {
        return std::nullopt;
    }
    std::size_t start = pct_pos;
    while( start > 0 && std::isdigit( static_cast<unsigned char>( text[start - 1] ) ) ) {
        --start;
    }
    if( start == pct_pos ) {
        return std::nullopt;
    }
    const int pct = std::atoi( text.substr( start, pct_pos - start ).c_str() );
    return std::clamp( static_cast<float>( pct ) / 100.0f, 0.0f, 1.0f );
}

std::optional<float> compute_activity_progress_ratio(
    const player_activity &act, const map &here, const std::string &caption )
{
    if( act.actor ) {
        const std::optional<int> counter = act.actor->explicit_progress_counter( here );
        if( counter ) {
            return std::clamp( static_cast<float>( *counter ) / 10000000.0f, 0.0f, 1.0f );
        }
    }
    if( act.moves_total > 1 && act.moves_total < calendar::INDEFINITELY_LONG / 2 &&
        act.moves_left >= 0 && act.moves_left <= act.moves_total ) {
        const float done = static_cast<float>( act.moves_total - act.moves_left );
        const float total = static_cast<float>( act.moves_total );
        return std::clamp( done / total, 0.0f, 1.0f );
    }
    return parse_trailing_percent_ratio( caption );
}

void update_async_fast_forward_ui(
    game &g_inst, const bool player_is_sleeping, const std::string &caption,
    const std::string &hint_text )
{
    ccb::sim::SimWorld &sw = g_inst.sim_world();
    const auto now = std::chrono::steady_clock::now();
    const int cur_turn = to_turn<int>( calendar::now( &g_inst.runtime() ) );
    const bool first_frame = sw.first_redraw_since_waiting_started;
    if( first_frame ) {
        g_inst.wait_popup_reset();
        sw.ff_rate_sample_wall = now;
        sw.ff_rate_sample_turn = cur_turn;
        sw.ff_smoothed_speed_x = 0.0f;
        sw.ff_adaptive_render_interval_ms = player_is_sleeping ? 100 : 16;
    } else {
        const auto rate_dt = now - sw.ff_rate_sample_wall;
        const auto rate_dt_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                    rate_dt ).count();
        if( rate_dt_ms >= 80 ) {
            const int delta_turns = std::max( 0, cur_turn - sw.ff_rate_sample_turn );
            const float instant_x = static_cast<float>( delta_turns ) * 1000.0f /
                                    static_cast<float>( rate_dt_ms );
            const float prev_x = sw.ff_smoothed_speed_x;
            sw.ff_smoothed_speed_x =
                prev_x <= 0.1f ? instant_x : ( prev_x * 0.65f + instant_x * 0.35f );
            sw.ff_rate_sample_wall = now;
            sw.ff_rate_sample_turn = cur_turn;
        }
    }

    const auto hud_dt_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                               now - sw.last_ff_hud_pub ).count();
    if( first_frame || hud_dt_ms >= 16 ) {
        ccb::sim::session::ActivityProgressSnapshot snap;
        snap.active = true;
        snap.sleeping = player_is_sleeping;
        if( !player_is_sleeping ) {
            const player_activity &act = sw.u.mind().activity;
            map &here = g_inst.runtime().current_map();
            const std::optional<float> ratio =
                compute_activity_progress_ratio( act, here, caption );
            if( ratio ) {
                snap.has_progress_ratio = true;
                snap.progress_ratio = *ratio;
            }
        }
        snap.speed_multiplier = sw.ff_smoothed_speed_x;
        snap.caption = caption;
        snap.clock_text = display::time_string( sw.u );
        snap.hint_text = hint_text;
        ccb::sim::session::set_activity_progress( snap );
        sw.last_ff_hud_pub = now;
    }

    const int min_interval_ms = player_is_sleeping ? 100 : 16;
    const int max_interval_ms = player_is_sleeping ? 250 : 50;
    const int interval_ms = std::clamp( sw.ff_adaptive_render_interval_ms,
                                        min_interval_ms, max_interval_ms );
    const auto render_dt_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                  now - sw.last_async_render_pub ).count();
    if( first_frame || render_dt_ms >= interval_ms ) {
        const auto sidebar_dt_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                       now - sw.last_async_sidebar_pub ).count();
        const int sidebar_budget_ms = player_is_sleeping ? 100 : 80;
        const bool sidebar_due = first_frame || sidebar_dt_ms >= sidebar_budget_ms;
        const auto cap_start = std::chrono::steady_clock::now();
        g_inst.publish_gameplay_render_snapshot( /*map_cache_ready=*/false, sidebar_due );
        ccb::sim::session::request_viewport_invalidation_from_sim();
        const auto cap_end = std::chrono::steady_clock::now();
        const int cap_ms = static_cast<int>(
                               std::chrono::duration_cast<std::chrono::milliseconds>(
                                   cap_end - cap_start ).count() );
        sw.ff_adaptive_render_interval_ms = player_is_sleeping
                                            ? std::clamp( cap_ms * 8, 100, 250 )
                                            : std::clamp( cap_ms * 5, 16, 50 );
        sw.last_async_render_pub = cap_end;
        if( sidebar_due ) {
            sw.last_async_sidebar_pub = cap_end;
        }
    }
    sw.first_redraw_since_waiting_started = false;
}

frontier_motion_tracker g_frontier_motion;

} // namespace

void game::handle_progress_ui()
{
    const bool player_is_sleeping = sim_world().u.has_effect( effect_sleep );
    bool wait_redraw = false;
    std::string wait_caption;
    std::string wait_hint;
    std::string wait_message;
    time_duration wait_refresh_rate;
    if( player_is_sleeping ) {
        wait_redraw = true;
        wait_caption = _( "Wait till you wake up…" );
        wait_message = wait_caption;
        wait_refresh_rate = 30_minutes;
    } else if( const std::optional<std::string> progress =
                   sim_world().u.mind().activity.get_progress_message( sim_world().u ) ) {
        wait_redraw = true;
        wait_caption = *progress;
        if( ( cata_mp::is_client_mode( multiplayer_session() ) ||
              cata_mp::is_hosting( multiplayer_session() ) ) &&
            sim_world().u.mind().activity.id().str() == "ACT_HELP_PARTNER" ) {
            wait_caption = string_format( _( "%s: %d%%" ),
                                          sim_world().u.mind().activity.get_verb().translated(),
                                          cata_mp::partner_activity_pct( runtime() ) );
        }
        wait_message = wait_caption;
        if( sim_world().u.mind().activity.is_interruptible() &&
            sim_world().u.mind().activity.interruptable_with_kb ) {
            wait_hint = string_format( _( "%s to interrupt" ), press_x( ACTION_PAUSE ) );
            wait_message += "\n" + wait_hint;
        }
        if( sim_world().u.mind().activity.id() == ACT_AUTODRIVE ) {
            wait_refresh_rate = 1_turns;
        } else if( sim_world().u.mind().activity.id() == ACT_FIRSTAID ) {
            wait_refresh_rate = 5_turns;
        } else {
            wait_refresh_rate = 5_minutes;
        }
        if( cata_mp::is_client_mode( multiplayer_session() ) ||
            cata_mp::is_hosting( multiplayer_session() ) ) {
            if( !cata_mp::should_fast_forward( runtime() ) ) {
                wait_refresh_rate = 1_turns;
            }
        }
    }
    if( wait_redraw ) {
        const bool use_async_ff =
            !test_mode &&
            ccb::sim::session::on_sim_thread() &&
            ccb::legacy_frontends::is_tileset_render_active() &&
            !cata_mp::is_session_active( multiplayer_session() ) &&
            is_progress_overlay_fast_forward( sim_world().u );
        if( use_async_ff ) {
            update_async_fast_forward_ui( *this, player_is_sleeping, wait_caption, wait_hint );
            return;
        }
        const bool ff_active = cata_mp::should_fast_forward( runtime() );
        const bool throttle_by_wall_clock = !test_mode && wait_refresh_rate > 1_turns;
        const auto now = std::chrono::steady_clock::now();
        const auto overlay_elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                            now - sim_world().last_wait_overlay_redraw ).count();
        const auto terrain_elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                            now - sim_world().last_wait_terrain_redraw ).count();
        const bool overlay_due =
            first_redraw_since_waiting_started ||
            ( ff_active
              ? overlay_elapsed_ms >= 100
              : ( calendar::once_every( runtime(), std::min( 1_minutes, wait_refresh_rate ) ) &&
                  ( !throttle_by_wall_clock || overlay_elapsed_ms >= 100 ) ) );
        if( overlay_due ) {
            const bool terrain_due =
                first_redraw_since_waiting_started || ff_active ||
                ( calendar::once_every( runtime(), wait_refresh_rate ) &&
                  ( !throttle_by_wall_clock || terrain_elapsed_ms >= 250 ) );
            if( terrain_due ) {
                ccb::sim::prompts::redraw_gameplay_ui();
                sim_world().last_wait_terrain_redraw = std::chrono::steady_clock::now();
            }

            ccb::sim::prompts::show_gameplay_wait_overlay( wait_message );
            sim_world().last_wait_overlay_redraw = std::chrono::steady_clock::now();
            first_redraw_since_waiting_started = false;
        }
    } else {
        const bool was_async_ff = ccb::sim::session::is_activity_progress_active();
        wait_popup_reset();
        if( was_async_ff ) {
            sim_world().ff_rate_sample_wall = {};
            sim_world().ff_smoothed_speed_x = 0.0f;
            sim_world().ff_adaptive_render_interval_ms = 16;
            if( ccb::sim::session::on_sim_thread() &&
                ccb::legacy_frontends::is_tileset_render_active() ) {
                publish_gameplay_render_snapshot( /*map_cache_ready=*/false,
                        /*refresh_sidebar=*/true );
                ccb::sim::session::request_viewport_invalidation_from_sim();
                sim_world().last_async_render_pub = std::chrono::steady_clock::now();
                sim_world().last_async_sidebar_pub = sim_world().last_async_render_pub;
            }
        }
        first_redraw_since_waiting_started = true;
    }
}

bool game::do_turn()
{
    CATA_PROFILE_SCOPE();
    if( input_replay::replay_just_finished() ) {
        if( input_replay::had_input_failure() || !save() ) {
            throw input_replay::replay_error( "Replay did not reach a successful save boundary" );
        }
        discard_dimension_rollback_snapshot();
        sim_world().uquit = QUIT_SAVED;
    }

    if( is_game_over() ) {
        return turn_handler::cleanup_at_end_for_runtime( runtime() );
    }

    ccb::sim::session::drain_renderer_recovery();

    if( cata_mp::is_client_mode( multiplayer_session() ) ) {
        bool advance_view = false;
        {
            scoped_sim_turn_phase prof_turn( runtime() );
            ccb::legacy_frontends::menus::run_with_interactive_choices( runtime(), [&]() {
                cata_mp::process_session_turn( runtime() );
            } );
            if( is_game_over() ) {
                return turn_handler::cleanup_at_end_for_runtime( runtime() );
            }
            cata_mp::client_finish_ready_firearm_activity( runtime() );
            ccb::legacy_frontends::menus::run_with_interactive_choices( runtime(), [&]() {
                cata_mp::client_update_inventory_activity_view( runtime() );
            } );
            flush_pending_world_ui_requests_to_uistate( runtime() );
            advance_view = cata_mp::client_begin_simulation_turn( multiplayer_session() );
            map &here = runtime().current_map();
            if( advance_view ) {
                if( sim_world().new_game ) {
                    sim_world().new_game = false;
                    runtime().weather()->on_game_start();
                }
                runtime().weather()->clear_local_temp_cache();
                runtime().weather()->update_weather();
                reset_light_level();
                for( int z = here.min_z(); z <= here.max_z(); ++z ) {
                    ccb::domains::maps::set_lightmap_cache_dirty( here, z );
                }
                const bool sleeping = sim_world().u.has_effect( effect_sleep );
                const int moves = sim_world().u.get_moves();
                const activity_id activity = sim_world().u.mind().activity.id();
                cata_mp::set_client_turn_activity(
                    multiplayer_session(),
                    sim_world().u.mind().activity ? activity.str() : "" );
                ccb::domains::game::process_avatar_activity( sim_world().u, runtime() );
                if( moves > 0 && ( sleeping || sim_world().u.has_effect( effect_sleep ) ) ) {
                    sim_world().u.set_moves( 0 );
                }
                if( moves > 0 && sim_world().u.get_moves() <= 0 ) {
                    cata_mp::client_dispatch_wait_for_activity( runtime(), activity, true );
                }
            }
        }
        if( do_avatar_action_loop() ) {
            return turn_handler::cleanup_at_end_for_runtime( runtime() );
        }
        if( sim_world().u.get_moves() <= 0 ) {
            ccb::sim::session::pump_input_events();
            ccb::domains::game::handle_key_blocking_activity( 0 );
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
        }
        if( advance_view ) {
            scoped_sim_turn_phase prof_turn( runtime() );
            map &here = runtime().current_map();
            ccb::domains::game::update_avatar_memory( sim_world().u, runtime() );
            here.invalidate_visibility_cache();
            sim_world().u.body_state().volume = 0;
            ccb::domains::game::update_avatar_power_display( sim_world().u );
            sounds::process_sound_markers( &sim_world().u );
        }
        present_turn();
        return false;
    }

    {
        scoped_sim_turn_phase prof_turn( runtime() );
        simulate_turn_prefix();

        if( cata_mp::is_session_active( multiplayer_session() ) ) {
            ccb::legacy_frontends::menus::run_with_interactive_choices( runtime(), [&]() {
                cata_mp::process_session_turn( runtime() );
            } );
        }
    }

    if( do_avatar_action_loop() ) {
        return turn_handler::cleanup_at_end_for_runtime( runtime() );
    }
    {
        scoped_sim_turn_phase prof_turn( runtime() );
        simulate_turn_suffix();
        save_pending_dimension_checkpoint();
    }
#if defined(TILES)
    ccb::frame_clock::advance_sim_step();
#endif
    run_timed_turn_ui( "slow present_turn", [&]() {
        present_turn();
    } );
    {
        scoped_sim_turn_phase prof_turn( runtime() );
        g_frontier_motion.after_turn( *this );
    }

    return false;
}

static void finalize_client_avatar_loop( ccb::sim::WorldRuntime &rt,
        cata_mp::world_session &session, avatar &u,
        int pre_act_moves, bool pre_act_had_activity )
{
    const std::string &post_loop_act = cata_mp::get_client_turn_activity( session );
    const bool post_orphan = !post_loop_act.empty() && !u.mind().activity;
    const bool activity_just_ended =
        ( pre_act_had_activity || post_orphan ) && !u.mind().activity;
    const bool moves_consumed = pre_act_moves > 0 && u.get_moves() <= 0;
    if( cata_mp::is_client_mode( session ) && activity_just_ended ) {
        const std::string ended_id = pre_act_had_activity ?
                                     u.mind().activity ?
                                     activity_id::NULL_ID().str() : "" : post_loop_act;
        cata_mp::set_client_turn_activity( session, std::string() );
        if( !ended_id.empty() ) {
            cata_mp::client_send_activity_end( session, ended_id );
        }
    }
    if( cata_mp::is_client_mode( session ) &&
        ( moves_consumed || activity_just_ended ) &&
        !cata_mp::is_client_waiting_for_ack( session ) ) {
        cata_mp::client_dispatch_wait_for_activity(
            rt, u.mind().activity ? u.mind().activity.id() :
            activity_id::NULL_ID(), /*force_idle=*/true );
    }
}

namespace
{
void finish_avatar_activity_step( game &g_inst )
{
    avatar &u = g_inst.sim_world().u;
    const activity_id iter_pre_act = u.mind().activity ?
                                     u.mind().activity.id() : activity_id::NULL_ID();
    ccb::domains::game::process_avatar_activity( u, g_inst.runtime() );
    flush_pending_world_ui_requests_to_uistate( g_inst.runtime() );
    cata_mp::world_session &session = g_inst.multiplayer_session();
    const std::string &mid_iter_act = cata_mp::get_client_turn_activity( session );
    const bool mid_iter_orphan = !mid_iter_act.empty() && !u.mind().activity;
    if( cata_mp::is_client_mode( session ) && ( iter_pre_act || mid_iter_orphan ) &&
        !u.mind().activity ) {
        const std::string ended_id = iter_pre_act ? iter_pre_act.str() : mid_iter_act;
        end_client_activity_turn( g_inst.runtime(), ended_id, true );
    }
}
} // namespace

bool game::do_avatar_action_loop()
{
    CATA_PROFILE_SCOPE();
    map &m = runtime().current_map();

    const int pre_act_moves = sim_world().u.get_moves();
    const bool pre_act_had_activity = static_cast<bool>( sim_world().u.mind().activity );

    if( sim_world().u.has_effect( effect_sleep ) && sim_world().uquit != QUIT_WATCH &&
        !runtime().activity_choices().has_pending_choice() ) {
        return false;
    }
    if( sim_world().u.get_moves() > 0 || sim_world().uquit == QUIT_WATCH ||
        runtime().activity_choices().has_pending_choice() ) {
        tripoint_bub_ms last_memorized_pos = sim_world().u.pos_bub( m );
        while( sim_world().u.get_moves() > 0 || sim_world().uquit == QUIT_WATCH ||
               runtime().activity_choices().has_pending_choice() ) {
            {
                scoped_sim_turn_phase prof_turn( runtime() );
                ccb::domains::maps::process_falling( m );
                cleanup_dead();

                mon_info_update();
                ccb::domains::game::process_npc_sounds( runtime(), sim_world().u );
                explosion_handler::process_explosions( runtime() );
                sounds::process_sound_markers( &sim_world().u );
                if( !sim_world().u.mind().activity && sim_world().uquit != QUIT_WATCH
                    && ( !ccb::domains::character::has_distant_destination( sim_world().u ) ||
                         calendar::once_every( runtime(), 10_seconds ) ) ) {
                    run_timed_turn_ui( "slow render_mid_step", [&]() {
                        render_mid_step( sim_world().u, m, last_memorized_pos );
                    } );
                }
            }

            if( queue_screenshot ) {
                ccb::sim::session::take_screenshot();
                queue_screenshot = false;
            }

            {
                save_pending_dimension_checkpoint();
                const bool had_pending_choice = runtime().activity_choices().has_pending_choice();
                if( ccb::sim::prompts::handle_player_turn_action() ) {
                    ++sim_world().moves_since_last_save;
                    ccb::domains::character::action_taken( sim_world().u );
                    if( cata_mp::is_hosting( multiplayer_session() ) ) {
                        cata_mp::host_broadcast_post_action( runtime() );
                    }
                } else if( had_pending_choice &&
                           runtime().activity_choices().has_pending_choice() ) {
                    break;
                }
            }

            scoped_sim_turn_phase prof_post_action( runtime() );
            if( cata_mp::is_hosting( multiplayer_session() ) ) {
                cata_mp::process_mp_events( runtime() );
                ccb::sim::session::ensure_mp_hud();
            }

            if( is_game_over() ) {
                return true;
            }

            if( sim_world().uquit == QUIT_WATCH ) {
                break;
            }

            finish_avatar_activity_step( *this );
        }
        {
            scoped_sim_turn_phase prof_turn( runtime() );
            finalize_client_avatar_loop( runtime(), multiplayer_session(), sim_world().u,
                                         pre_act_moves, pre_act_had_activity );
            sounds::reset_markers( runtime() );
        }
        return false;
    }

    std::chrono::steady_clock::time_point &last_poll = runtime().activity_interrupt_poll_time();
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    const bool async_ff_active = ccb::sim::session::is_activity_progress_active();
    bool interrupt_signaled = false;
    if( async_ff_active ) {
        const bool key_int = ccb::sim::session::consume_key_interrupt_from_sim();
        const bool cancel_int = ccb::sim::session::consume_cancel_from_sim();
        interrupt_signaled = key_int || cancel_int;
    }
    const bool periodic_poll =
        !async_ff_active && now - last_poll >= std::chrono::milliseconds( 100 );
    if( interrupt_signaled || periodic_poll ) {
        cata_mp::world_session &session = multiplayer_session();
        const bool had_act_pre = cata_mp::is_client_mode( session ) &&
                                 sim_world().u.mind().activity;
        ccb::domains::game::handle_key_blocking_activity( 0 );
        if( cata_mp::is_client_mode( session ) && had_act_pre &&
            !sim_world().u.mind().activity ) {
            end_client_activity_turn( runtime(), "", false );
        }
        last_poll = std::chrono::steady_clock::now();
    }

    mon_info_update();

    if( sim_world().u.mind().activity ) {
        for( std::pair<const distraction_type, std::string> &dist :
             sim_world().u.mind().activity.get_distractions( sim_world().u ) ) {
            if( ccb::legacy_frontends::menus::run_with_interactive_choices(
            runtime(), [&]() {
            return cancel_activity_or_ignore_query( dist.first, dist.second );
            } ) ) {
                break;
            }
        }
    }
    return false;
}

void game::present_turn()
{
    CATA_PROFILE_SCOPE();

    const avatar &u = sim_world().u;
    const bool slowed_time = sim_world().uquit == QUIT_NO &&
                             std::max( u.get_speed(), 100 ) * 2 < u.get_moves();
    ccb::sim::session::set_time_slowed_hint( slowed_time );

    const bool next_turn_skips_mid_step =
        ( u.get_moves() + u.get_speed() <= 0 ) ||
        u.has_effect( effect_sleep ) ||
        static_cast<bool>( u.mind().activity ) ||
        sim_world().uquit == QUIT_WATCH ||
        ccb::domains::character::has_distant_destination( u );
    if( ccb::sim::session::on_sim_thread() &&
        ccb::legacy_frontends::is_tileset_render_active() ) {
        if( next_turn_skips_mid_step && !is_progress_overlay_fast_forward( u ) ) {
            const auto now = std::chrono::steady_clock::now();
            if( std::chrono::duration_cast<std::chrono::milliseconds>(
                    now - sim_world().last_async_render_pub ).count() >= 16 ) {
                publish_gameplay_render_snapshot();
                ccb::sim::session::request_viewport_invalidation_from_sim();
                sim_world().last_async_render_pub = std::chrono::steady_clock::now();
            }
        }
    } else if( sim_world().u.get_moves() < 0 &&
               options_manager::get_option<bool>( runtime().options(), "FORCE_REDRAW" ) ) {
        const bool anim_loop_owns_present =
            ccb::legacy_frontends::is_tileset_render_active() &&
            options_manager::get_option<bool>( runtime().options(), "ANIMATIONS" ) &&
            !next_turn_skips_mid_step;
        if( !anim_loop_owns_present ) {
            ccb::sim::prompts::redraw_gameplay_ui();
            ccb::sim::session::refresh_display();
        }
    }

    handle_progress_ui();

    if( !sim_world().u.is_deaf() ) {
        sfx::remove_hearing_loss( &runtime() );
    }
    sfx::do_danger_music( &runtime() );
    sfx::do_vehicle_engine_sfx( &runtime() );
    sfx::do_vehicle_exterior_engine_sfx( &runtime() );
    sfx::do_low_stamina_sfx( &runtime() );

#if defined(EMSCRIPTEN)
    EM_ASM( window.game_unsaved = true; );
#endif

    debug_menu::debug_capture::tick_if_active();
    CATA_PROFILE_FRAME();
}
