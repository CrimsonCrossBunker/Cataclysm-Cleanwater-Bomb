#include "legacy_frontends/game.h"

#if defined(EMSCRIPTEN)
    #include <emscripten.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <utility>

#include "domains/game/action.h"
#include "activities/activity_type.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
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
#include "domains/map/map_scale_constants.h"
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
                cur_sub.xy() == prev_sub.xy() ) {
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

frontier_motion_tracker g_frontier_motion;

} // namespace

void game::handle_progress_ui()
{
    const bool player_is_sleeping = sim_world().u.has_effect( effect_sleep );
    bool wait_redraw = false;
    std::string wait_message;
    time_duration wait_refresh_rate;
    if( player_is_sleeping ) {
        wait_redraw = true;
        wait_message = _( "Wait till you wake up…" );
        wait_refresh_rate = 30_minutes;
    } else if( const std::optional<std::string> progress =
                   sim_world().u.mind().activity.get_progress_message( sim_world().u ) ) {
        wait_redraw = true;
        wait_message = *progress;
        if( ( cata_mp::is_client_mode( multiplayer_session() ) ||
              cata_mp::is_hosting( multiplayer_session() ) ) &&
            sim_world().u.mind().activity.id().str() == "ACT_HELP_PARTNER" ) {
            wait_message = string_format( _( "%s: %d%%" ),
                                          sim_world().u.mind().activity.get_verb().translated(),
                                          cata_mp::partner_activity_pct( runtime() ) );
        }
        if( sim_world().u.mind().activity.is_interruptible() &&
            sim_world().u.mind().activity.interruptable_with_kb ) {
            wait_message += string_format( _( "\n%s to interrupt" ), press_x( ACTION_PAUSE ) );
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
        static std::chrono::steady_clock::time_point s_last_ff_redraw =
            std::chrono::steady_clock::time_point{};
        const bool ff_active = cata_mp::should_fast_forward( runtime() );
        const bool ff_redraw_due = [&] {
            if( !ff_active )
            {
                return false;
            }
            const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            if( first_redraw_since_waiting_started ||
                std::chrono::duration_cast<std::chrono::milliseconds>( now - s_last_ff_redraw ).count() >= 100 )
            {
                s_last_ff_redraw = now;
                return true;
            }
            return false;
        }();
        if( ff_redraw_due ||
            ( !ff_active && ( first_redraw_since_waiting_started ||
                              calendar::once_every( runtime(), std::min( 1_minutes, wait_refresh_rate ) ) ) ) ) {
            if( ff_redraw_due || first_redraw_since_waiting_started ||
                calendar::once_every( runtime(), wait_refresh_rate ) ) {
                ccb::sim::prompts::redraw_gameplay_ui();
            }

            ccb::sim::prompts::show_gameplay_wait_overlay( wait_message );
            first_redraw_since_waiting_started = false;
        }
    } else {
        wait_popup_reset();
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
                for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                    ccb::domains::maps::set_lightmap_cache_dirty( here, z );
                }
                const bool sleeping = sim_world().u.has_effect( effect_sleep );
                const int moves = sim_world().u.get_moves();
                const activity_id activity = sim_world().u.mind().activity.id();
                cata_mp::set_client_turn_activity( multiplayer_session(),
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
                } else if( had_pending_choice && runtime().activity_choices().has_pending_choice() ) {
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

    static auto start = std::chrono::time_point_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() );
    const auto now = std::chrono::time_point_cast<std::chrono::milliseconds>(
                         std::chrono::steady_clock::now() );
    if( ( now - start ).count() > 100 ) {
        cata_mp::world_session &session = multiplayer_session();
        const bool had_act_pre = cata_mp::is_client_mode( session ) &&
                                 sim_world().u.mind().activity;
        ccb::domains::game::handle_key_blocking_activity( 0 );
        if( cata_mp::is_client_mode( session ) && had_act_pre &&
            !sim_world().u.mind().activity ) {
            end_client_activity_turn( runtime(), "", false );
        }
        start = now;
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

void game::publish_gameplay_render_snapshot( const bool map_cache_ready,
        const bool refresh_sidebar )
{
#if defined(TILES)
    if( test_mode || !use_tiles || !tilecontext ) {
        return;
    }
    map &here = runtime().current_map();
    avatar &u = sim_world().u;
    const int prev_z = u.posz();
    ter_view_p = u.pos_bub( here ) + u.mind().view_offset;
    if( !map_cache_ready || ter_view_p.z() != prev_z ) {
        ccb::domains::maps::build_map_cache( here, ter_view_p.z() );
        here.update_visibility_cache( ter_view_p.z() );
    }
    std::shared_ptr<ccb::session::RenderSidebarSnapshot> sidebar;
    if( refresh_sidebar ) {
        sidebar = std::make_shared<ccb::session::RenderSidebarSnapshot>();
        ScopedSidebarCapture cap( *sidebar );
        draw_panels( true );
    }
    std::shared_ptr<const ccb::session::RenderWeatherSnapshot> weather_snap;
    if( get_option<bool>( "ANIMATIONS" ) && get_option<bool>( "ANIMATION_RAIN" ) ) {
        const weather_type_id wid = sim_world().weather.weather_id;
        const weather_animation_t &winfo = wid->weather_animation;
        if( winfo.symbol != NULL_UNICODE ) {
            static thread_local std::shared_ptr<const ccb::session::RenderWeatherSnapshot> s_weather_cache;
            static thread_local std::chrono::steady_clock::time_point s_weather_last{};
            static thread_local weather_type_id s_weather_last_id;
            static thread_local int s_weather_last_z = 0;
            static thread_local std::mt19937 s_weather_rng( 0x5eed1234u );
            const auto now = std::chrono::steady_clock::now();
            const bool due = !s_weather_cache || s_weather_last_id != wid ||
                             s_weather_last_z != ter_view_p.z() ||
                             std::chrono::duration_cast<std::chrono::milliseconds>(
                                 now - s_weather_last ).count() >= 125;
            if( due ) {
                auto next_w = std::make_shared<ccb::session::RenderWeatherSnapshot>();
                next_w->anim_name = wid->tiles_animation;
                const ccb::sim::prompts::ScreenDims2D tdims =
                    ccb::sim::prompts::gameplay_terrain_window_dims();
                const int tw_w = std::max( 1, tdims.width );
                const int tw_h = std::max( 1, tdims.height );
                const int total_view = MAX_VIEW_DISTANCE * 2 + 1;
                point iStart( tw_w > total_view ? ( tw_w - total_view ) / 2 : 0,
                              tw_h > total_view ? ( tw_h - total_view ) / 2 : 0 );
                point iEnd( tw_w > total_view ? tw_w - ( tw_w - total_view ) / 2 : tw_w,
                            tw_h > total_view ? tw_h - ( tw_h - total_view ) / 2 : tw_h );
                if( fullscreen ) {
                    iStart = point::zero;
                    iEnd = point( tw_w, tw_h );
                }
                const tripoint_bub_ms pos = u.pos_bub( here );
                point offset = u.mind().view_offset.xy().raw() +
                               point( -tw_w / 2 + pos.x(), -tw_h / 2 + pos.y() );
                if( is_tileset_isometric() ) {
                    iStart = point::zero;
                    iEnd = point( MAPSIZE_X, MAPSIZE_Y );
                    offset = point::zero;
                }
                const int drop_count = ( iEnd.x > iStart.x && iEnd.y > iStart.y )
                                       ? static_cast<int>( iEnd.x * iEnd.y * winfo.factor )
                                       : 0;
                const visibility_variables &vcache = here.get_visibility_variables_cache();
                const auto &vis = here.get_cache_ref( pos.z() ).visibility_cache;
                creature_tracker &creatures = get_creature_tracker();
                const auto roll = [&]( int lo, int hi ) {
                    if( lo > hi ) {
                        std::swap( lo, hi );
                    }
                    return std::uniform_int_distribution<int>( lo, hi )( s_weather_rng );
                };
                for( int i = 0; i < drop_count; ++i ) {
                    const point rpt( roll( iStart.x, iEnd.x - 1 ), roll( iStart.y, iEnd.y - 1 ) );
                    const point mpt( rpt + offset );
                    const tripoint_bub_ms mp( mpt.x, mpt.y, pos.z() );
                    if( here.inbounds( mp ) && here.is_outside( mp ) &&
                        here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, mp + tripoint::above ) &&
                        ccb::domains::maps::get_visibility( here, vis[mp.x()][mp.y()], vcache ) ==
                        visibility_type::CLEAR && !creatures.creature_at( mp, true ) ) {
                        next_w->vdrops.emplace_back( rpt.x, rpt.y );
                    }
                }
                s_weather_cache = std::move( next_w );
                s_weather_last = now;
                s_weather_last_id = wid;
                s_weather_last_z = ter_view_p.z();
            }
            weather_snap = s_weather_cache;
        }
    }
    tilecontext->capture_sim_snapshot_async(
        ter_view_p, std::move( sidebar ), std::move( weather_snap ) );
#else
    ( void )map_cache_ready;
    ( void )refresh_sidebar;
#endif
}

void game::present_turn()
{
    CATA_PROFILE_SCOPE();

    const avatar &u = sim_world().u;
    const bool slowed_time = sim_world().uquit == QUIT_NO &&
                             std::max( u.get_speed(), 100 ) * 2 < u.get_moves();
    ccb::sim::session::set_time_slowed_hint( slowed_time );

    if( ccb::sim::session::on_sim_thread() ) {
        static std::chrono::steady_clock::time_point s_last_async_pub{};
        const bool next_turn_skips_mid_step =
            ( u.get_moves() + u.get_speed() <= 0 ) ||
            u.has_effect( effect_sleep ) ||
            static_cast<bool>( u.mind().activity ) ||
            sim_world().uquit == QUIT_WATCH ||
            ccb::domains::character::has_distant_destination( u );
        if( next_turn_skips_mid_step ) {
            const auto now = std::chrono::steady_clock::now();
            if( std::chrono::duration_cast<std::chrono::milliseconds>(
                    now - s_last_async_pub ).count() >= 16 ) {
                publish_gameplay_render_snapshot();
                ccb::sim::session::request_viewport_invalidation_from_sim();
                s_last_async_pub = now;
            }
        }
    } else if( sim_world().u.get_moves() < 0 &&
               options_manager::get_option<bool>( runtime().options(), "FORCE_REDRAW" ) ) {
        ccb::sim::prompts::redraw_gameplay_ui();
        ccb::sim::session::refresh_display();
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

void game::render_mid_step( Character &u, map &m, tripoint_bub_ms &last_memorized_pos )
{
    CATA_PROFILE_SCOPE_NAMED( "game.mid_step" );
    flush_pending_world_ui_requests_to_uistate( runtime() );
    ccb::domains::maps::build_map_cache( m, u.posz() );
    m.update_visibility_cache( u.posz() );

    const bool slowed_time = sim_world().uquit == QUIT_NO &&
                             std::max( u.get_speed(), 100 ) * 2 < u.get_moves();
    ccb::sim::session::set_time_slowed_hint( slowed_time );

    if( !skip_mid_step_render ) {
        wait_popup_reset();
        if( ccb::sim::session::on_sim_thread() ) {
            publish_gameplay_render_snapshot( /*map_cache_ready=*/true );
            ccb::sim::session::request_viewport_invalidation_from_sim();
        } else {
            const bool input_owns_redraw = options_manager::get_option<bool>( runtime().options(),
                                           "ANIMATIONS" ) &&
                                           !u.has_destination() && !ccb::domains::character::has_destination_activity( u ) &&
                                           !uistate.open_menu &&
                                           !cata_mp::is_hosting( *runtime().multiplayer_session() ) &&
                                           !cata_mp::is_client_mode( *runtime().multiplayer_session() );
            if( input_owns_redraw && !queue_screenshot ) {
                ccb::sim::session::invalidate_main_ui();
            } else {
                ccb::sim::prompts::redraw_gameplay_ui();
            }
        }
    }

    const tripoint_bub_ms mem_pos = u.pos_bub( m );
    if( mem_pos != last_memorized_pos ) {
        ccb::domains::maps::update_map_memory( m, u );
        last_memorized_pos = mem_pos;
    }
}
