#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES)

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

#include "domains/systems/cata_assert.h"
#include "domains/systems/loading_ui.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/frame_clock.h"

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

void for_each_unique_tile_context( const std::function<void( cata_tiles & )> &fn )
{
    cata_tiles *ctxs[] = { tilecontext.get(), closetilecontext.get(),
                           fartilecontext.get(), overmap_tilecontext.get()
                         };
    cata_tiles *seen[4] = {};
    size_t n = 0;
    for( cata_tiles *c : ctxs ) {
        if( !c ) {
            continue;
        }
        bool dup = false;
        for( size_t i = 0; i < n; ++i ) {
            if( seen[i] == c ) {
                dup = true;
                break;
            }
        }
        if( dup ) {
            continue;
        }
        seen[n++] = c;
        fn( *c );
    }
}

void reset_context_minimaps( const bool device_lost = false )
{
    for_each_unique_tile_context( [device_lost]( cata_tiles & c ) {
        c.reset_minimap();
        c.reset_character_preview();
        if( device_lost ) {
            c.abandon_vehicle_compositor();
        } else {
            c.reset_vehicle_compositor();
        }
    } );
}

void reset_context_tint_masks()
{
    for_each_unique_tile_context( []( cata_tiles & c ) {
        c.reset_tint_mask();
        c.reset_snow_texture();
    } );
    reset_shared_lightmap();
}

void release_font_roots()
{
    for( Font_Ptr *f : {
             &font, &gui_font, &map_font, &overmap_font
         } ) {
        if( *f ) {
            ( *f )->release_gpu_resources();
        }
    }
}

void rebuild_font_roots()
{
    for( Font_Ptr *f : {
             &font, &gui_font, &map_font, &overmap_font
         } ) {
        if( *f ) {
            ( *f )->rebuild_for_renderer( renderer );
        }
    }
}

} // namespace

static_assert( std::atomic<uint64_t>::is_always_lock_free );
static_assert( std::atomic<uint32_t>::is_always_lock_free );
static_assert( std::atomic<renderer_recovery_severity>::is_always_lock_free );

void renderer_resource_coordinator::request_recovery( renderer_recovery_severity sev )
{
    renderer_recovery_severity cur = pending_severity_.load();
    while( static_cast<int>( sev ) > static_cast<int>( cur ) ) {
        if( pending_severity_.compare_exchange_weak( cur, sev ) ) {
            break;
        }
    }
}

void renderer_resource_coordinator::notify_resize()
{
    pending_resize_epoch_.fetch_add( 1 );
}

void renderer_resource_coordinator::notify_lifecycle( lifecycle_state ev )
{
    uint64_t cur = lifecycle_epoch_.load();
    uint64_t desired = 0;
    do {
        desired = make_lifecycle_epoch( lifecycle_seq_of( cur ) + 1, ev );
    } while( !lifecycle_epoch_.compare_exchange_weak( cur, desired ) );
}

bool renderer_resource_coordinator::is_render_allowed() const
{
    return planner_.state() == renderer_recovery_state::ready
           && pending_severity_.load() == renderer_recovery_severity::none
           && pending_resize_epoch_.load() == planner_.observed_resize_epoch()
           && lifecycle_state_of( lifecycle_epoch_.load() ) == lifecycle_state::active
           && !display_buffer_scope_recovery_pending();
}

bool renderer_resource_coordinator::external_inbox_blocks_render() const
{
    return pending_severity_.load() != renderer_recovery_severity::none
           || lifecycle_state_of( lifecycle_epoch_.load() ) != lifecycle_state::active
           || pending_resize_epoch_.load() != planner_.observed_resize_epoch()
           || display_buffer_scope_recovery_pending();
}

bool renderer_resource_coordinator::recovery_blank_blocked() const
{
    const uint64_t epoch = lifecycle_epoch_.load();
    const lifecycle_state ls = lifecycle_state_of( epoch );
    if( ls == lifecycle_state::paused ) {
        return true;
    }
    // The foreground epoch this drain services may blank; a newer one cannot.
    if( ls == lifecycle_state::resumed_pending_rebuild
        && lifecycle_seq_of( epoch ) != planner_.serviced_lifecycle_seq() ) {
        return true;
    }
    return pending_severity_.load() != renderer_recovery_severity::none
           || pending_resize_epoch_.load() != planner_.observed_resize_epoch()
           || display_buffer_scope_recovery_pending();
}

bool renderer_resource_coordinator::should_abort_frame() const
{
    return planner_.abort_latch() || external_inbox_blocks_render();
}

void on_tiles_options_changed()
{
    apply_tile_atlas_options();
    for_each_unique_tile_context( []( cata_tiles & ctx ) {
        ctx.on_options_changed();
    } );
    request_tile_repair_if_needed();
}

recipe_result renderer_resource_coordinator::run_recipe_for( renderer_recovery_severity sev )
{
    const uint64_t resource_gen_before = renderer_resource_generation_;
    const renderer_texture_generations gens_before{
        renderer_instance_generation_, gpu_textures_generation_ };
    recipe_result r{ recipe_outcome::success };
    switch( sev ) {
        case renderer_recovery_severity::targets_reset:
            r = recipe_targets_reset();
            break;
        case renderer_recovery_severity::device_reset:
            r = recipe_device_reset();
            break;
        case renderer_recovery_severity::device_lost:
            r = recipe_device_lost();
            break;
        case renderer_recovery_severity::none:
            return r;
    }
    if( r.outcome == recipe_outcome::success ) {
        assert_recipe_postcondition( resource_gen_before, gens_before );
    }
    return r;
}

void renderer_resource_coordinator::assert_recipe_postcondition(
    [[maybe_unused]] const uint64_t resource_gen_before,
    [[maybe_unused]] const renderer_texture_generations gens_before ) const
{
    cata_assert( renderer );
    cata_assert( display_buffer );
    cata_assert( !display_buffer_scope_recovery_pending() );
    cata_assert( renderer_resource_generation_ >= resource_gen_before );
    cata_assert( renderer_instance_generation_ >= gens_before.instance );
    cata_assert( gpu_textures_generation_ >= gens_before.textures );
}

bool renderer_resource_coordinator::check_pause_abort()
{
    if( test_phase_action_ != test_phase_action::none && test_phase_countdown_ > 0 ) {
        --test_phase_countdown_;
        if( test_phase_countdown_ == 0 ) {
            const test_phase_action action = test_phase_action_;
            test_phase_action_ = test_phase_action::none;
            test_phase_fault_fired_ = true;
            if( action == test_phase_action::fail_retry ) {
                planner_.note_pause_abort();
                return true;
            }
            request_recovery( renderer_recovery_severity::device_reset );
        }
    }
    if( lifecycle_state_of( lifecycle_epoch_.load() ) == lifecycle_state::paused ) {
        planner_.note_pause_abort();
        return true;
    }
    return false;
}

bool renderer_resource_coordinator::safe_pre_teardown_unbind( recipe_result &out )
{
    const bind_result r = permanent_render_target_bind( renderer, nullptr,
                          shared_variant_pass_or_null() );
    if( r == bind_result::failed_in_switch ) {
        out = { recipe_outcome::restart_required, renderer_recovery_severity::device_lost };
        return false;
    }
    return true;
}

void renderer_resource_coordinator::run_post_success_full_invalidation()
{
    if( !recovery_blank_blocked() ) {
        display_buffer_draw_scope draw_scope( /*allow_during_recovery=*/true );
        if( !display_buffer_scope_is_invalid() ) {
            ClearScreen();
        }
    }
    ui_manager::invalidate_all_ui_adaptors();
    cata_cursesport::bump_curses_render_epoch();
    recovery_redraw_pending = true;
    needupdate = true;
}

recipe_result renderer_resource_coordinator::recipe_targets_reset()
{
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        if( !vp->flush() ) {
            return { recipe_outcome::restart_required, renderer_recovery_severity::device_lost };
        }
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    recipe_result restart { recipe_outcome::failure };
    if( !safe_pre_teardown_unbind( restart ) ) {
        return restart;
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    reset_context_minimaps();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    display_buffer.reset();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    const recipe_result setup = setup_target_phase();
    if( setup.outcome != recipe_outcome::success ) {
        return setup;
    }
    ++renderer_resource_generation_;
    display_buffer_scope_clear_recovery_required();
    run_post_success_full_invalidation();
    return { recipe_outcome::success };
}

recipe_result renderer_resource_coordinator::recipe_device_reset()
{
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        if( !vp->flush() ) {
            return { recipe_outcome::restart_required, renderer_recovery_severity::device_lost };
        }
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    recipe_result restart { recipe_outcome::failure };
    if( !safe_pre_teardown_unbind( restart ) ) {
        return restart;
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    sdltiles_3d::on_renderer_destroyed();
    reset_context_minimaps();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    reset_context_tint_masks();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    release_live_atlases();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    replay_quarantine_.drain_live_renderer();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    release_font_roots();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    if( geometry ) {
        geometry->release_gpu_resources();
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
#if defined(__ANDROID__)
    touch_joystick.reset();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
#endif
    loading_ui::release_gpu_resources();
    display_buffer.reset();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        vp->release_gpu_resources();
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    if( imclient ) {
        imclient->destroy_backend_device_objects();
    }
    ++gpu_textures_generation_;
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        vp->rebind_renderer( renderer.get() );
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    const recipe_result setup = setup_target_phase();
    if( setup.outcome != recipe_outcome::success ) {
        return setup;
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    if( geometry ) {
        geometry->rebuild_for_renderer( renderer );
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    rebuild_font_roots();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
#if defined(__ANDROID__)
    touch_joystick = CreateTextureFromSurface( renderer, load_image( "android/joystick.png" ) );
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
#endif
    const atlas_upload_interrupt replay = replay_live_atlases();
    if( replay != atlas_upload_interrupt::none ) {
        return map_replay_interrupt( replay );
    }
    ++renderer_resource_generation_;
    display_buffer_scope_clear_recovery_required();
    run_post_success_full_invalidation();
    return { recipe_outcome::success };
}

bool renderer_resource_coordinator::install_renderer_with_fallback()
{
    for( const bool software : {
             software_renderer_, true
         } ) {
        if( check_pause_abort() ) {
            return false;
        }
        if( imclient ) {
            imclient->shutdown_renderer_backend();
            if( check_pause_abort() ) {
                return false;
            }
            imclient->shutdown_platform_backend();
        }
        if( check_pause_abort() ) {
            return false;
        }
        sdltiles_3d::on_renderer_destroyed();
        if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
            vp->release_gpu_resources( true );
        }
        renderer.reset();
        if( check_pause_abort() ) {
            return false;
        }
        renderer = create_game_renderer( renderer_name_, software );
        if( !renderer ) {
            continue;
        }
        if( check_pause_abort() ) {
            return false;
        }
        detect_renderer_backend();
        if( check_pause_abort() ) {
            return false;
        }
        if( imclient ) {
            imclient->init_platform_backend();
            if( check_pause_abort() ) {
                return false;
            }
            imclient->init_renderer_backend();
        }
        if( check_pause_abort() ) {
            return false;
        }
        if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
            vp->rebind_renderer( renderer.get() );
        }
        if( check_pause_abort() ) {
            return false;
        }
        display_buffer_scope_clear_recovery_required();
        if( !SetupRenderTarget() ) {
            continue;
        }
        if( check_pause_abort() ) {
            return false;
        }
        record_display_buffer_dims();
        software_renderer_ = IsRendererSoftware( renderer );
        ccb::frame_clock::set_display_refresh_hz(
            GetWindowDisplayRefreshRate( sdltiles_shared::window.get() ) );
        ccb::frame_clock::set_vsync_enabled( !software_renderer_ );
        ccb::frame_clock::sync_from_options();
        ++renderer_instance_generation_;
        ++gpu_textures_generation_;
        return true;
    }
    return false;
}

recipe_result renderer_resource_coordinator::recipe_device_lost()
{
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        if( !vp->flush() ) {
            vp->force_abandon_gpu_resources();
        }
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    if( renderer ) {
        permanent_render_target_bind( renderer, nullptr, shared_variant_pass_or_null() );
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    reset_context_minimaps( /*device_lost=*/true );
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    reset_context_tint_masks();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    release_live_atlases();
    replay_quarantine_.abandon_pre_lost_renderer();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    release_font_roots();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    if( geometry ) {
        geometry->release_gpu_resources();
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
#if defined(__ANDROID__)
    touch_joystick.reset();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
#endif
    loading_ui::release_gpu_resources();
    display_buffer.reset();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        vp->release_gpu_resources( true );
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    if( !install_renderer_with_fallback() ) {
        return { recipe_outcome::failure };
    }
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    rebuild_geometry_strategy( software_renderer_ );
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
    rebuild_font_roots();
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
#if defined(__ANDROID__)
    touch_joystick = CreateTextureFromSurface( renderer, load_image( "android/joystick.png" ) );
    if( check_pause_abort() ) {
        return { recipe_outcome::failure };
    }
#endif
    const atlas_upload_interrupt replay = replay_live_atlases();
    if( replay != atlas_upload_interrupt::none ) {
        return map_replay_interrupt( replay );
    }
    ++renderer_resource_generation_;
    display_buffer_scope_clear_recovery_required();
    run_post_success_full_invalidation();
    return { recipe_outcome::success };
}

#endif // TILES
