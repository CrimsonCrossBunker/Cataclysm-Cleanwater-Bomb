#include "legacy_frontends/sdl/sdltiles_split_internal.h"

#if defined(TILES)

#include <cstdint>
#include <string>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "legacy_frontends/menus/game_ui.h"
#include "legacy_frontends/menus/ui_manager.h"

using namespace sdltiles_shared;

namespace
{
constexpr uint64_t make_lifecycle_epoch( uint64_t seq, lifecycle_state s )
{
    return recovery_drain_planner::make_lifecycle_epoch( seq, s );
}

constexpr uint64_t lifecycle_seq_of( uint64_t epoch )
{
    return recovery_drain_planner::lifecycle_seq_of( epoch );
}

constexpr lifecycle_state lifecycle_state_of( uint64_t epoch )
{
    return recovery_drain_planner::lifecycle_state_of( epoch );
}
} // namespace

void renderer_resource_coordinator::record_display_buffer_dims()
{
    const point d = compute_display_buffer_dims();
    display_buffer_w_ = d.x;
    display_buffer_h_ = d.y;
}

void renderer_resource_coordinator::release_live_atlases() const
{
    ts_cache.release_live_atlases();
}

atlas_upload_interrupt renderer_resource_coordinator::replay_poll()
{
    if( test_replay_pause_countdown_ > 0 ) {
        --test_replay_pause_countdown_;
        if( test_replay_pause_countdown_ == 0 ) {
            notify_lifecycle( lifecycle_state::paused );
            return atlas_upload_interrupt::paused;
        }
    }
    const uint64_t epoch = lifecycle_epoch_.load();
    const lifecycle_state ls = lifecycle_state_of( epoch );
    if( ls == lifecycle_state::paused ) {
        return atlas_upload_interrupt::paused;
    }
    if( ls == lifecycle_state::resumed_pending_rebuild
        && lifecycle_seq_of( epoch ) != planner_.serviced_lifecycle_seq() ) {
        return atlas_upload_interrupt::texture_resources_invalidated;
    }
    const renderer_recovery_severity sev = pending_severity_.load();
    if( sev == renderer_recovery_severity::device_lost
        || display_buffer_scope_recovery_pending() ) {
        return atlas_upload_interrupt::renderer_invalidated;
    }
    if( sev == renderer_recovery_severity::device_reset ) {
        return atlas_upload_interrupt::texture_resources_invalidated;
    }
    return atlas_upload_interrupt::none;
}

atlas_upload_interrupt renderer_resource_coordinator::mode2_upload_poll()
{
    if( test_mode2_interrupt_countdown_ > 0 ) {
        --test_mode2_interrupt_countdown_;
        if( test_mode2_interrupt_countdown_ == 0 ) {
            const atlas_upload_interrupt injected = test_mode2_interrupt_;
            test_mode2_interrupt_ = atlas_upload_interrupt::none;
            switch( injected ) {
                case atlas_upload_interrupt::paused:
                    notify_lifecycle( lifecycle_state::paused );
                    break;
                case atlas_upload_interrupt::texture_resources_invalidated:
                    request_recovery( renderer_recovery_severity::device_reset );
                    break;
                case atlas_upload_interrupt::renderer_invalidated:
                case atlas_upload_interrupt::shader_boundary_lost:
                    request_recovery( renderer_recovery_severity::device_lost );
                    break;
                case atlas_upload_interrupt::none:
                    break;
            }
            return injected;
        }
    }
    const uint64_t epoch = lifecycle_epoch_.load();
    const lifecycle_state ls = lifecycle_state_of( epoch );
    if( ls == lifecycle_state::paused ) {
        return atlas_upload_interrupt::paused;
    }
    if( ls == lifecycle_state::resumed_pending_rebuild ) {
        return atlas_upload_interrupt::texture_resources_invalidated;
    }
    const renderer_recovery_severity sev = pending_severity_.load();
    if( sev == renderer_recovery_severity::device_lost
        || display_buffer_scope_recovery_pending() ) {
        return atlas_upload_interrupt::renderer_invalidated;
    }
    if( sev == renderer_recovery_severity::device_reset ) {
        return atlas_upload_interrupt::texture_resources_invalidated;
    }
    return atlas_upload_interrupt::none;
}

atlas_upload_interrupt renderer_resource_coordinator::replay_live_atlases()
{
    return ts_cache.replay_live_atlases( renderer, renderer_instance_generation_,
                                         gpu_textures_generation_,
    [this]() {
        return replay_poll();
    },
    replay_quarantine_ );
}

recipe_result renderer_resource_coordinator::map_replay_interrupt(
    const atlas_upload_interrupt reason )
{
    switch( reason ) {
        case atlas_upload_interrupt::paused:
            planner_.note_pause_abort();
            return { recipe_outcome::failure };
        case atlas_upload_interrupt::texture_resources_invalidated:
            return { recipe_outcome::restart_required, renderer_recovery_severity::device_reset };
        case atlas_upload_interrupt::renderer_invalidated:
        case atlas_upload_interrupt::shader_boundary_lost:
            return { recipe_outcome::restart_required, renderer_recovery_severity::device_lost };
        case atlas_upload_interrupt::none:
            break;
    }
    return { recipe_outcome::success };
}

recipe_result renderer_resource_coordinator::setup_target_phase()
{
    if( SetupRenderTarget() ) {
        record_display_buffer_dims();
        return { recipe_outcome::success };
    }
    if( display_buffer_scope_recovery_pending() ) {
        return { recipe_outcome::restart_required, renderer_recovery_severity::device_lost };
    }
    return { recipe_outcome::failure };
}

void renderer_resource_coordinator::seed_renderer_policy( const std::string &renderer_name )
{
    renderer_name_ = renderer_name;
    software_renderer_ = IsRendererSoftware( renderer );
    record_display_buffer_dims();
}

void renderer_resource_coordinator::finish_bootstrap()
{
    planner_.finish_bootstrap();
}

bool renderer_resource_coordinator::lifecycle_paused() const
{
    return lifecycle_state_of( lifecycle_epoch_.load() ) == lifecycle_state::paused;
}

void renderer_resource_coordinator::begin_atlas_upload()
{
    ++atlas_upload_depth_;
}

void renderer_resource_coordinator::end_atlas_upload()
{
    cata_assert( atlas_upload_depth_ > 0 );
    --atlas_upload_depth_;
}

bool renderer_resource_coordinator::apply_resize_only( const uint32_t serviced_resize_epoch )
{
    if( check_pause_abort() ) {
        return false;
    }
    int logical_w = 0;
    int logical_h = 0;
    GetWindowSize( sdltiles_shared::window.get(), &logical_w, &logical_h );
    const bool terminal_relaid = apply_resize_layout( logical_w, logical_h );
    const point want = compute_display_buffer_dims();
    const bool buffer_changed = !display_buffer || want.x != display_buffer_w_
                                || want.y != display_buffer_h_;
    if( buffer_changed ) {
        const bind_result r = permanent_render_target_bind( renderer, nullptr,
                              shared_variant_pass_or_null() );
        if( r == bind_result::failed_in_switch ) {
            request_recovery( renderer_recovery_severity::device_lost );
            return false;
        }
        if( check_pause_abort() ) {
            return false;
        }
        display_buffer.reset();
        if( check_pause_abort() ) {
            return false;
        }
        if( !SetupRenderTarget() ) {
            if( display_buffer_scope_recovery_pending() ) {
                request_recovery( renderer_recovery_severity::device_lost );
            }
            return false;
        }
        record_display_buffer_dims();
        ++renderer_resource_generation_;
        display_buffer_scope_clear_recovery_required();
    }
    planner_.acknowledge_resize( serviced_resize_epoch );
    if( terminal_relaid && !test_mode ) {
        game_ui::init_ui();
        ui_manager::screen_resized();
    }
    needupdate = true;
    if( buffer_changed ) {
        run_post_success_full_invalidation();
    }
    return true;
}

void renderer_resource_coordinator::attempt_serviced_seq_cas( const uint64_t serviced_seq )
{
    uint64_t latest = lifecycle_epoch_.load();
    if( lifecycle_seq_of( latest ) == serviced_seq
        && lifecycle_state_of( latest ) == lifecycle_state::resumed_pending_rebuild ) {
        const uint64_t desired = make_lifecycle_epoch( serviced_seq, lifecycle_state::active );
        lifecycle_epoch_.compare_exchange_strong( latest, desired );
    }
}

void renderer_resource_coordinator::drain_pending()
{
    if( planner_.state() == renderer_recovery_state::bootstrapping
        || planner_.state() == renderer_recovery_state::recovering
        || atlas_upload_depth_ > 0 ) {
        return;
    }
    using action_kind = recovery_drain_planner::action_kind;
    recovery_drain_planner::action a = planner_.begin();
    for( ;; ) {
        switch( a.kind ) {
            case action_kind::load_entry_epoch:
                a = planner_.advance_entry_epoch( lifecycle_epoch_.load() );
                break;
            case action_kind::claim_initial_inbox: {
                const renderer_recovery_severity pulled =
                    pending_severity_.exchange( renderer_recovery_severity::none );
                const bool boundary = display_buffer_scope_recovery_pending();
                const uint32_t resize_epoch = pending_resize_epoch_.load();
                a = planner_.advance_initial_inbox( pulled, resize_epoch, boundary );
                break;
            }
            case action_kind::run_recipe:
                a = planner_.advance_recipe( run_recipe_for( a.severity ) );
                break;
            case action_kind::attempt_seq_cas:
                attempt_serviced_seq_cas( a.serviced_seq );
                a = planner_.advance_seq_cas_done();
                break;
            case action_kind::claim_after_success: {
                const renderer_recovery_severity pulled =
                    pending_severity_.exchange( renderer_recovery_severity::none );
                const uint64_t live = lifecycle_epoch_.load();
                a = planner_.advance_after_success( pulled, live );
                break;
            }
            case action_kind::claim_after_restart: {
                const uint64_t live = lifecycle_epoch_.load();
                const renderer_recovery_severity pulled =
                    pending_severity_.exchange( renderer_recovery_severity::none );
                a = planner_.advance_after_restart( live, pulled );
                break;
            }
            case action_kind::load_post_resize:
                a = planner_.advance_post_resize( pending_resize_epoch_.load() );
                break;
            case action_kind::apply_resize:
                a = planner_.advance_resize( apply_resize_only( a.resize_epoch ) );
                break;
            case action_kind::finish_ready:
            case action_kind::finish_retry:
                return;
        }
    }
}

recovery_drain_planner::action recovery_drain_planner::begin()
{
    state_ = renderer_recovery_state::recovering;
    abort_latch_ = true;
    current_claimed_ = renderer_recovery_severity::none;
    entry_epoch_implied_ = renderer_recovery_severity::none;
    restart_severity_pending_ = renderer_recovery_severity::none;
    recipe_pause_aborted_ = false;
    resize_fast_path_ = false;
    return { action_kind::load_entry_epoch, renderer_recovery_severity::none, 0, 0 };
}

recovery_drain_planner::action recovery_drain_planner::advance_entry_epoch(
    const uint64_t entry_epoch )
{
    const lifecycle_state entry_state = lifecycle_state_of( entry_epoch );
    if( entry_state == lifecycle_state::paused ) {
        // Suspended: no rendering. Severity stays queued (never exchanged) for
        // the next foreground.
        return finish_ready_action();
    }
    // resumed_pending_rebuild implies an effective severity of at least
    // device_reset until the post-success seq-CAS clears it.
    entry_epoch_implied_ = ( entry_state == lifecycle_state::resumed_pending_rebuild )
                           ? renderer_recovery_severity::device_reset
                           : renderer_recovery_severity::none;
    serviced_lifecycle_seq_ = lifecycle_seq_of( entry_epoch );
    return { action_kind::claim_initial_inbox };
}

recovery_drain_planner::action recovery_drain_planner::advance_initial_inbox(
    const renderer_recovery_severity pulled, const uint32_t resize_epoch,
    const bool boundary_recovery_pending )
{
    renderer_recovery_severity claimed = severity_max( merge_retry( pulled ), entry_epoch_implied_ );
    if( boundary_recovery_pending ) {
        // A draw-path boundary loss raised the sticky latch without queuing
        // inbox work. Escalate to a full device-loss rebuild.
        claimed = severity_max( claimed, renderer_recovery_severity::device_lost );
    }
    if( claimed == renderer_recovery_severity::none ) {
        // Resize-only fast path; otherwise nothing to recover, but still re-read
        // the resize epoch after the empty recipe loop.
        if( resize_epoch != observed_resize_epoch_ ) {
            return emit_apply_resize( resize_epoch, true );
        }
        return { action_kind::load_post_resize };
    }
    return emit_run_recipe( claimed );
}

recovery_drain_planner::action recovery_drain_planner::advance_recipe( const recipe_result r )
{
    if( recipe_pause_aborted_ ) {
        // A mid-recipe pause already set retry_needed and persisted the severity.
        return finish_retry_action();
    }
    if( r.outcome == recipe_outcome::failure ) {
        retry_severity_ = current_claimed_;
        return finish_retry_action();
    }
    if( r.outcome == recipe_outcome::restart_required ) {
        restart_severity_pending_ = r.restart_severity;
        return { action_kind::claim_after_restart };
    }
    return { action_kind::attempt_seq_cas, renderer_recovery_severity::none, 0,
             serviced_lifecycle_seq_ };
}

recovery_drain_planner::action recovery_drain_planner::advance_seq_cas_done()
{
    return { action_kind::claim_after_success };
}

recovery_drain_planner::action recovery_drain_planner::advance_after_success(
    const renderer_recovery_severity pulled, const uint64_t live_epoch )
{
    const renderer_recovery_severity new_work = merge_retry( pulled );
    renderer_recovery_severity next_epoch_implied = renderer_recovery_severity::none;
    if( lifecycle_state_of( live_epoch ) == lifecycle_state::resumed_pending_rebuild
        && lifecycle_seq_of( live_epoch ) != serviced_lifecycle_seq_ ) {
        // A newer foreground raced the seq-CAS: re-service it as a device reset.
        next_epoch_implied = renderer_recovery_severity::device_reset;
        serviced_lifecycle_seq_ = lifecycle_seq_of( live_epoch );
    }
    const renderer_recovery_severity claimed = severity_max( new_work, next_epoch_implied );
    if( claimed == renderer_recovery_severity::none ) {
        return { action_kind::load_post_resize };
    }
    return emit_run_recipe( claimed );
}

recovery_drain_planner::action recovery_drain_planner::advance_after_restart(
    const uint64_t live_epoch, const renderer_recovery_severity pulled )
{
    if( lifecycle_state_of( live_epoch ) == lifecycle_state::resumed_pending_rebuild ) {
        // A newer foreground triggered the restart (e.g. a replay interrupt);
        // adopt its sequence so the next replay does not interrupt on the same
        // epoch forever.
        serviced_lifecycle_seq_ = lifecycle_seq_of( live_epoch );
    }
    const renderer_recovery_severity claimed =
        severity_max( merge_retry( pulled ), restart_severity_pending_ );
    if( claimed == renderer_recovery_severity::none ) {
        return { action_kind::load_post_resize };
    }
    return emit_run_recipe( claimed );
}

recovery_drain_planner::action recovery_drain_planner::advance_post_resize(
    const uint32_t resize_epoch )
{
    if( resize_epoch != observed_resize_epoch_ ) {
        return emit_apply_resize( resize_epoch, false );
    }
    return finish_ready_action();
}

recovery_drain_planner::action recovery_drain_planner::advance_resize( const bool applied )
{
    if( applied ) {
        return finish_ready_action();
    }
    if( resize_fast_path_ ) {
        // The entry resize fast path carries no recipe severity, so a failure
        // must not persist a stale one as the retry.
        retry_severity_ = renderer_recovery_severity::none;
    }
    return finish_retry_action();
}

void recovery_drain_planner::note_pause_abort()
{
    retry_severity_ = severity_max( retry_severity_, current_claimed_ );
    state_ = renderer_recovery_state::retry_needed;
    recipe_pause_aborted_ = true;
}

renderer_recovery_severity recovery_drain_planner::merge_retry( const renderer_recovery_severity
        pulled )
{
    const renderer_recovery_severity claimed = severity_max( pulled, retry_severity_ );
    retry_severity_ = renderer_recovery_severity::none;
    return claimed;
}

recovery_drain_planner::action recovery_drain_planner::emit_run_recipe(
    const renderer_recovery_severity sev )
{
    current_claimed_ = sev;
    return { action_kind::run_recipe, sev };
}

recovery_drain_planner::action recovery_drain_planner::emit_apply_resize(
    const uint32_t resize_epoch, const bool fast_path )
{
    // Resize carries no recipe severity; clear current_claimed_ so a pause inside
    // apply_resize_only persists nothing.
    current_claimed_ = renderer_recovery_severity::none;
    resize_fast_path_ = fast_path;
    return { action_kind::apply_resize, renderer_recovery_severity::none, resize_epoch };
}

recovery_drain_planner::action recovery_drain_planner::finish_ready_action()
{
    state_ = renderer_recovery_state::ready;
    abort_latch_ = false;
    return { action_kind::finish_ready };
}

recovery_drain_planner::action recovery_drain_planner::finish_retry_action()
{
    state_ = renderer_recovery_state::retry_needed;
    return { action_kind::finish_retry };
}

#endif // TILES
