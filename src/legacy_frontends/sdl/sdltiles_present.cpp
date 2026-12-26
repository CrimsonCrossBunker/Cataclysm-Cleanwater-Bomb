#include "legacy_frontends/sdl/sdltiles_android_async.h"
#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "core/android_ui_mode.h"
#include "domains/character/character.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/color.h"
#include "game.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/imgui/android_hud.h"
#include "legacy_frontends/input/input_wait.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/frame_profiler.h"
#include "legacy_frontends/sdl/frame_profiler_overlay.h"
#include "legacy_frontends/sdl/screen_shake.h"
#include "legacy_frontends/sdl/sdl_font.h"
#include "legacy_frontends/sdl/sdl_gamepad.h"
#include "legacy_frontends/sdl/sdl_geometry.h"
#include "legacy_frontends/sdl/sdl_utils.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/shockwave.h"
#include "sim/prompts/gameplay_bridge_port.h"
#include "sim/session/sim_ui_marshal_port.h"
#if defined(SDL_SOUND)
    #include "legacy_frontends/audio/sdlsound.h"
    #include "legacy_frontends/audio/sound_backend.h"
#endif

using namespace sdltiles_shared;

namespace
{
// Draw-scope state. depth counts nested scopes. aborted lets an inner
// abort_unbind() inhibit the outermost dtor's detach (honoring the shader bind
// boundary). invalid is set when the outermost bind fails; per-scope.
// recovery_required is the sticky boundary latch: a failed target switch left
// SDL state undefined, held until the coordinator clears it on rebuild.
int display_buffer_scope_depth = 0;
bool display_buffer_scope_aborted = false;
bool display_buffer_scope_invalid = false;
bool display_buffer_scope_recovery_required = false;
bool deferred_recovery_prewarm_pending = false;
std::uint64_t display_present_seq = 0;

bool blit_display_buffer_warped( const point &shake )
{
    const std::vector<shockwave_state> &shockwaves = get_shockwaves();
    if( shockwaves.empty() || !display_buffer ) {
        return false;
    }
    bool any = false;
    for( const shockwave_state &sw : shockwaves ) {
        if( sw.active && sw.strength != 0.0f && sw.thickness > 0.0f ) {
            any = true;
            break;
        }
    }
    if( !any ) {
        return false;
    }
    int bw = 0;
    int bh = 0;
    get_display_buffer_dims( &bw, &bh );
    if( bw <= 0 || bh <= 0 ) {
        return false;
    }
    int rw = 0;
    int rh = 0;
    GetRenderCoordinateSpaceSize( renderer, &rw, &rh );
    if( rw <= 0 || rh <= 0 ) {
        return false;
    }

    constexpr int cols = 32;
    constexpr int rows = 24;
    constexpr point vertex_dims( cols + 1, rows + 1 );
    const int num_vertices = vertex_dims.x * vertex_dims.y;

    std::vector<float> xy( static_cast<size_t>( num_vertices ) * 2 );
    std::vector<float> uv( static_cast<size_t>( num_vertices ) * 2 );
    const float fbw = static_cast<float>( bw );
    const float fbh = static_cast<float>( bh );
    const float frw = static_cast<float>( rw );
    const float frh = static_cast<float>( rh );
    for( int j = 0; j < vertex_dims.y; j++ ) {
        for( int i = 0; i < vertex_dims.x; i++ ) {
            const int v = j * vertex_dims.x + i;
            const float u = static_cast<float>( i ) / static_cast<float>( cols );
            const float w = static_cast<float>( j ) / static_cast<float>( rows );
            const float bpx = fbw * u;
            const float bpy = fbh * w;
            xy[v * 2 + 0] = frw * u + static_cast<float>( shake.x );
            xy[v * 2 + 1] = frh * w + static_cast<float>( shake.y );
            float du = 0.0f;
            float dv = 0.0f;
            for( const shockwave_state &sw : shockwaves ) {
                float ddu = 0.0f;
                float ddv = 0.0f;
                shockwave_vertex_offset( bpx, bpy, sw, ddu, ddv );
                du += ddu;
                dv += ddv;
            }
            const float su = std::clamp( ( bpx + du ) / fbw, 0.0f, 1.0f );
            const float sv = std::clamp( ( bpy + dv ) / fbh, 0.0f, 1.0f );
            uv[v * 2 + 0] = su;
            uv[v * 2 + 1] = sv;
        }
    }

    static const std::vector<int> idx = []() {
        std::vector<int> out;
        out.reserve( static_cast<size_t>( cols ) * rows * 6 );
        for( int j = 0; j < rows; j++ ) {
            for( int i = 0; i < cols; i++ ) {
                const int tl = j * ( cols + 1 ) + i;
                const int tr = tl + 1;
                const int bl = tl + cols + 1;
                const int br = bl + 1;
                out.push_back( tl );
                out.push_back( tr );
                out.push_back( bl );
                out.push_back( tr );
                out.push_back( br );
                out.push_back( bl );
            }
        }
        return out;
    }
    ();

    return RenderTexturedMesh( renderer, display_buffer, xy.data(), uv.data(),
                               num_vertices, idx.data(), static_cast<int>( idx.size() ) );
}

bool shader_variants_available_now()
{
    const cata_shader::variant_pass *vp = get_shared_variant_pass();
    if( vp && vp->shader_fault() ) {
        return false;
    }
    if( test_shader_variants_override ) {
        return *test_shader_variants_override;
    }
    return vp && vp->available();
}

#if defined(__ANDROID__)
void present_android_hud_minimap()
{
    if( !android_ui_mode::is_new_ui_build() ) {
        return;
    }
    const android_hud::minimap_rect hud_minimap = android_hud::get_minimap_rect();
    if( !hud_minimap.visible || hud_minimap.width <= 0 || hud_minimap.height <= 0 ||
        hud_minimap.viewport_width <= 0 || hud_minimap.viewport_height <= 0 ||
        g == nullptr || tilecontext == nullptr ) {
        return;
    }
    int output_width = 0;
    int output_height = 0;
    GetRendererOutputSize( renderer, &output_width, &output_height );
    if( output_width <= 0 || output_height <= 0 ) {
        return;
    }
    const auto scale_edge = []( const int value, const int source_size,
    const int target_size ) {
        return static_cast<int>( std::lround(
                                     static_cast<double>( value ) * target_size / source_size ) );
    };
    const int left = scale_edge( hud_minimap.origin.x, hud_minimap.viewport_width, output_width );
    const int top = scale_edge( hud_minimap.origin.y, hud_minimap.viewport_height, output_height );
    const int right = scale_edge( hud_minimap.origin.x + hud_minimap.width,
                                  hud_minimap.viewport_width, output_width );
    const int bottom = scale_edge( hud_minimap.origin.y + hud_minimap.height,
                                   hud_minimap.viewport_height, output_height );
    const point mm_dest( left, top );
    const int mm_w = std::max( 1, right - left );
    const int mm_h = std::max( 1, bottom - top );
    if( !tilecontext->draw_minimap_from_latest_snapshot( mm_dest, mm_w, mm_h, true ) ) {
        if( ccb::sim::session::has_active_sim_thread() &&
            !ccb::sim::session::is_in_sim_ui_sync_call() ) {
            return;
        }
        const auto hdr = tilecontext->latest_snapshot_header();
        const tripoint_bub_ms mm_center = hdr.has_value()
                                          ? tripoint_bub_ms( hdr->observer_pos.xy(),
                                                  hdr->ter_view_p.z() )
                                          : tripoint_bub_ms::zero;
        tilecontext->draw_minimap( mm_dest, mm_center, mm_w, mm_h, true );
    }
}
#endif

void apply_display_buffer_scale_mode_if_changed( const int dst_w, const int dst_h )
{
    if( !display_buffer ) {
        return;
    }
    static SDL_Texture *cached_tex = nullptr;
    static std::optional<SDL_ScaleMode> cached_mode;
    int buf_w = 0;
    int buf_h = 0;
    get_display_buffer_dims( &buf_w, &buf_h );
#if defined(__ANDROID__)
    constexpr bool is_android = true;
#else
    constexpr bool is_android = false;
#endif
    const SDL_ScaleMode desired = resolve_display_buffer_scale_mode(
                                      get_option<std::string>( "SCALING_MODE" ),
                                      buf_w, buf_h, dst_w, dst_h, is_android );
    if( cached_tex != display_buffer.get() || !cached_mode || *cached_mode != desired ) {
        SDL_SetTextureScaleMode( display_buffer.get(), desired );
        cached_tex = display_buffer.get();
        cached_mode = desired;
    }
}

bool present_display_buffer( const point &shake )
{
#if defined(__ANDROID__)
    SDL_Rect dstrect = get_android_render_rect( TERMINAL_WIDTH * fontwidth,
                       TERMINAL_HEIGHT * fontheight );
    apply_display_buffer_scale_mode_if_changed( dstrect.w, dstrect.h );
    dstrect.x += shake.x;
    dstrect.y += shake.y;
    if( !RenderCopy( renderer, display_buffer, NULL, &dstrect ) ) {
        renderer_coordinator.request_recovery( renderer_recovery_severity::device_lost );
        needupdate = true;
        return false;
    }
    present_android_hud_minimap();
    return true;
#else
    if( blit_display_buffer_warped( shake ) ) {
        return true;
    }
    SDL_Rect dstrect = get_display_buffer_render_rect();
    apply_display_buffer_scale_mode_if_changed( dstrect.w, dstrect.h );
    if( dstrect.w > 0 && dstrect.h > 0 ) {
        dstrect.x += shake.x;
        dstrect.y += shake.y;
        if( !RenderCopy( renderer, display_buffer, nullptr, &dstrect ) ) {
            renderer_coordinator.request_recovery( renderer_recovery_severity::device_lost );
            needupdate = true;
            return false;
        }
    } else if( !RenderCopy( renderer, display_buffer, nullptr, nullptr ) ) {
        renderer_coordinator.request_recovery( renderer_recovery_severity::device_lost );
        needupdate = true;
        return false;
    }
    return true;
#endif
}

} // namespace

namespace sdltiles_shared
{

bool request_tile_repair_if_needed()
{
    if( !ts_cache.any_live_bundle_needs_repair( applied_atlas_config.mode,
            applied_atlas_config.fingerprint, shader_variants_available_now() ) ) {
        return false;
    }
    renderer_coordinator.request_recovery( renderer_recovery_severity::device_reset );
    return true;
}

bool present_gate()
{
    if( renderer_coordinator.should_abort_frame() || recovery_redraw_pending ) {
        needupdate = true;
        return false;
    }
    if( request_tile_repair_if_needed() ) {
        needupdate = true;
        return false;
    }
    return true;
}

void try_sdl_update()
{
    bool due = ccb::frame_clock::present_due();
#if defined(__ANDROID__)
    if( !due && android_imgui_fast_frames_requested() ) {
        const uint32_t now = static_cast<uint32_t>( ccb::frame_clock::monotonic_now_ms() );
        due = ( now - lastupdate ) >= android_imgui_frame_interval;
    }
#endif
    if( due ) {
        refresh_display();
    } else {
        needupdate = true;
    }
}

void reset_shared_lightmap()
{
    if( !shared_lightmap ) {
        return;
    }
    if( shared_variant_pass ) {
        shared_variant_pass->drop_lit();
    }
    shared_lightmap->reset();
}

cata_shader::variant_pass *shared_variant_pass_or_null()
{
    return get_shared_variant_pass();
}

void reset_display_buffer_scope_for_test()
{
    cata_assert( display_buffer_scope_depth == 0 );
    display_buffer_scope_aborted = false;
    display_buffer_scope_invalid = false;
    display_buffer_scope_recovery_required = false;
}

} // namespace sdltiles_shared

void refresh_display()
{
    needupdate = false;
    lastupdate = static_cast<uint32_t>( ccb::frame_clock::monotonic_now_ms() );

    if( test_mode || !present_gate() ) {
        return;
    }

#if defined(SDL_SOUND)
    sfx::process_queued_sounds();
    sound_backend::poll();
#endif

    cata_shader::variant_pass *present_vp = get_shared_variant_pass();
    {
        const bind_result r = permanent_render_target_bind( renderer, nullptr, present_vp );
        if( r == bind_result::failed_in_switch ) {
            display_buffer_scope_signal_recovery_required();
            return;
        }
        if( r != bind_result::ok ) {
            return;
        }
    }
    ClearScreen();
    point shake;
    screen_shake_offset_now( shake.x, shake.y );
    if( !present_display_buffer( shake ) ) {
        return;
    }
    clear_shockwaves();

#if defined(__ANDROID__)
    draw_terminal_size_preview();
    if( android_legacy_shortcuts_enabled() && g ) {
        draw_quick_shortcuts();
    }
    if( android_legacy_shortcuts_enabled() ) {
        draw_virtual_joystick();
    }
#endif
    draw_gamepad_radial_menu();
    ccb::frame_profiler::draw_perf_overlay();
    {
        const ccb::sim::session::LoadingProgressSnapshot prog =
            ccb::sim::session::read_loading_progress();
        if( prog.active && sdltiles_shared::renderer && sdltiles_shared::font &&
            sdltiles_shared::geometry ) {
            int rw = 0;
            int rh = 0;
            GetRenderCoordinateSpaceSize( sdltiles_shared::renderer, &rw, &rh );
            if( rw > 0 && rh > 0 ) {
                const int box_w = std::min( 420, std::max( 220, rw / 2 ) );
                const int box_h = std::max( 52, sdltiles_shared::font->height * 2 + 24 );
                const int x0 = ( rw - box_w ) / 2;
                const int y0 = std::max( 16, rh - box_h - 48 );
                SDL_BlendMode prev_blend = SDL_BLENDMODE_NONE;
                GetRenderDrawBlendMode( sdltiles_shared::renderer, prev_blend );
                SetRenderDrawBlendMode( sdltiles_shared::renderer, SDL_BLENDMODE_BLEND );
                sdltiles_shared::geometry->rect(
                    sdltiles_shared::renderer, SDL_Rect{ x0, y0, box_w, box_h },
                    SDL_Color{ 14, 18, 28, 225 } );
                SetRenderDrawColor( sdltiles_shared::renderer, 110, 150, 200, 210 );
                const SDL_Rect border{ x0, y0, box_w, box_h };
                RenderDrawRect( sdltiles_shared::renderer, &border );
                const std::string caption = prog.label.empty() ? std::string( "Loading..." ) : prog.label;
                sdltiles_shared::draw_string(
                    *sdltiles_shared::font, sdltiles_shared::renderer, caption,
                    point( x0 + 12, y0 + 8 ),
                    static_cast<unsigned char>( c_white.to_color_pair_index() ) );
                if( prog.total > 0 ) {
                    const int bar_x = x0 + 12;
                    const int bar_y = y0 + sdltiles_shared::font->height + 16;
                    const int bar_w = std::max( 40, box_w - 24 );
                    const int bar_h = 10;
                    sdltiles_shared::geometry->rect(
                        sdltiles_shared::renderer, SDL_Rect{ bar_x, bar_y, bar_w, bar_h },
                        SDL_Color{ 40, 48, 66, 220 } );
                    const float ratio = std::clamp(
                                            static_cast<float>( prog.completed ) / static_cast<float>( prog.total ),
                                            0.0f, 1.0f );
                    const int fill_w = std::max( 1, static_cast<int>( bar_w * ratio ) );
                    sdltiles_shared::geometry->rect(
                        sdltiles_shared::renderer, SDL_Rect{ bar_x, bar_y, fill_w, bar_h },
                        SDL_Color{ 90, 180, 255, 240 } );
                }
                SetRenderDrawBlendMode( sdltiles_shared::renderer, prev_blend );
            }
        }
    }
    int64_t present_dur_us = 0;
    {
        ccb::frame_profiler::scoped_phase prof_present( ccb::frame_profiler::frame_phase::present );
        const int64_t present_start_us = ccb::frame_clock::monotonic_now_us();
        RenderPresent( renderer );
        ++display_present_seq;
        present_dur_us = ccb::frame_clock::monotonic_now_us() - present_start_us;
    }
    const int64_t now_us = ccb::frame_clock::monotonic_now_us();
    ccb::frame_clock::record_present( now_us, present_dur_us );
    lastupdate = static_cast<uint32_t>( now_us / 1000 );
    if( ccb::frame_profiler::profiler().enabled() ) {
        ccb::frame_profiler::profiler().end_frame( now_us );
    }
    if( deferred_recovery_prewarm_pending && !renderer_should_abort_frame() &&
        !renderer_coordinator.lifecycle_paused() ) {
        static thread_local bool in_recovery_prewarm = false;
        if( !in_recovery_prewarm ) {
            deferred_recovery_prewarm_pending = false;
            in_recovery_prewarm = true;
            on_out_of_scope reset_guard( []() {
                in_recovery_prewarm = false;
            } );
            prewarm_renderer_resources();
        }
    }
}

void drain_renderer_recovery()
{
    const uint64_t before_tex_gen = renderer_coordinator.textures_generation();
    renderer_coordinator.drain_pending();
    const uint64_t after_tex_gen = renderer_coordinator.textures_generation();
    if( should_schedule_recovery_prewarm( before_tex_gen, after_tex_gen ) && !test_mode ) {
        deferred_recovery_prewarm_pending = true;
    }
}

void pump_until_renderer_foreground()
{
    while( renderer_coordinator.lifecycle_paused() ) {
        inp_mngr.pump_events();
    }
}

bool renderer_should_abort_frame()
{
    return renderer_coordinator.should_abort_frame();
}

uint64_t renderer_resource_generation()
{
    return renderer_coordinator.resource_generation();
}

void get_display_buffer_dims( int *w, int *h )
{
    int buf_w = 0;
    int buf_h = 0;
    if( display_buffer ) {
        SDL_PropertiesID props = SDL_GetTextureProperties( display_buffer.get() );
        if( props ) {
            buf_w = static_cast<int>( SDL_GetNumberProperty( props,
                                      SDL_PROP_TEXTURE_WIDTH_NUMBER, 0 ) );
            buf_h = static_cast<int>( SDL_GetNumberProperty( props,
                                      SDL_PROP_TEXTURE_HEIGHT_NUMBER, 0 ) );
        }
    }
    if( w ) {
        *w = buf_w;
    }
    if( h ) {
        *h = buf_h;
    }
}

bool is_mouse_active_for_edge_scrolling()
{
#if defined(__ANDROID__)
    return android_hover_mouse_input.active();
#else
    return true;
#endif
}

SDL_Point window_to_display_buffer_coords( SDL_Point window_pt )
{
    if( !sdltiles_shared::window ) {
        return window_pt;
    }
    int buf_w = 0;
    int buf_h = 0;
    get_display_buffer_dims( &buf_w, &buf_h );
    if( buf_w <= 0 || buf_h <= 0 ) {
        return window_pt;
    }
#if defined(__ANDROID__)
    const SDL_Rect dstrect = get_android_render_rect( TERMINAL_WIDTH * fontwidth,
                             TERMINAL_HEIGHT * fontheight );
    if( dstrect.w <= 0 || dstrect.h <= 0 ) {
        return window_pt;
    }
    return SDL_Point{
        static_cast<int>( static_cast<int64_t>( window_pt.x - dstrect.x ) * buf_w / dstrect.w ),
        static_cast<int>( static_cast<int64_t>( window_pt.y - dstrect.y ) * buf_h / dstrect.h )
    };
#else
    int win_w = 0;
    int win_h = 0;
    GetWindowSize( sdltiles_shared::window.get(), &win_w, &win_h );
    const point draw = compute_drawable_dims();
    const SDL_Rect dst = get_display_buffer_render_rect();
    if( win_w <= 0 || win_h <= 0 || draw.x <= 0 || draw.y <= 0 || dst.w <= 0 || dst.h <= 0 ) {
        return window_pt;
    }
    const point p{
        static_cast<int>( static_cast<int64_t>( window_pt.x ) * draw.x / win_w ),
        static_cast<int>( static_cast<int64_t>( window_pt.y ) * draw.y / win_h )
    };
    return SDL_Point{
        static_cast<int>( static_cast<int64_t>( p.x - dst.x ) * buf_w / dst.w ),
        static_cast<int>( static_cast<int64_t>( p.y - dst.y ) * buf_h / dst.h )
    };
#endif
}

void convert_event_to_display_buffer_coords( SDL_Event *event )
{
    if( !event ) {
        return;
    }
    const auto remap = []( float & x, float & y ) {
        const SDL_Point c = window_to_display_buffer_coords(
                                SDL_Point { static_cast<int>( x ), static_cast<int>( y ) } );
        x = static_cast<float>( c.x );
        y = static_cast<float>( c.y );
    };
    if( event->type == CATA_MOUSEMOTION ) {
        remap( event->motion.x, event->motion.y );
    } else if( event->type == CATA_MOUSEBUTTONDOWN || event->type == CATA_MOUSEBUTTONUP ) {
        remap( event->button.x, event->button.y );
    } else if( event->type == CATA_MOUSEWHEEL ) {
        remap( event->wheel.mouse_x, event->wheel.mouse_y );
    }
}

cata_shader::variant_pass *get_shared_variant_pass()
{
    return shared_variant_pass.get();
}

smooth_lightmap *get_shared_lightmap()
{
    return shared_lightmap.get();
}

bool unbind_sprite_shader()
{
    cata_shader::variant_pass *vp = get_shared_variant_pass();
    if( vp && !vp->flush() ) {
        display_buffer_scope_signal_recovery_required();
        return false;
    }
    return true;
}

bool display_buffer_scope_is_invalid()
{
    return display_buffer_scope_invalid;
}

bool display_buffer_scope_recovery_pending()
{
    return display_buffer_scope_recovery_required;
}

bool renderer_recovery_redraw_pending()
{
    return recovery_redraw_pending;
}

void renderer_recovery_redraw_complete()
{
    if( !renderer_should_abort_frame() && !display_buffer_scope_is_invalid() ) {
        recovery_redraw_pending = false;
    }
}

void display_buffer_scope_signal_recovery_required()
{
    display_buffer_scope_recovery_required = true;
    display_buffer_scope_invalid = true;
}

bool renderer_boundary_recovery_pending()
{
    return display_buffer_scope_recovery_pending();
}

void renderer_boundary_signal_recovery_required()
{
    display_buffer_scope_signal_recovery_required();
}

void display_buffer_scope_clear_recovery_required()
{
    display_buffer_scope_recovery_required = false;
}

display_buffer_draw_scope::display_buffer_draw_scope( const bool allow_during_recovery )
{
    if( display_buffer_scope_depth++ != 0 ) {
        return;
    }
    outermost_ = true;
    display_buffer_scope_aborted = false;
    display_buffer_scope_invalid = display_buffer_scope_recovery_required;
    if( !allow_during_recovery && renderer_should_abort_frame() ) {
        display_buffer_scope_invalid = true;
        return;
    }
    if( !renderer || !display_buffer ) {
        display_buffer_scope_invalid = true;
        return;
    }
    if( display_buffer_scope_recovery_required ) {
        return;
    }
    cata_shader::variant_pass *vp = get_shared_variant_pass();
    const bind_result r = permanent_render_target_bind( renderer, display_buffer.get(), vp );
    if( r == bind_result::failed_in_switch ) {
        display_buffer_scope_recovery_required = true;
        display_buffer_scope_invalid = true;
        return;
    }
    if( r != bind_result::ok ) {
        display_buffer_scope_invalid = true;
        return;
    }
    active_ = true;
}

void display_buffer_draw_scope::abort_unbind()
{
    display_buffer_scope_aborted = true;
}

display_buffer_draw_scope::~display_buffer_draw_scope()
{
    --display_buffer_scope_depth;
    if( !outermost_ ) {
        return;
    }
    const bool was_active = active_;
    const bool was_aborted = display_buffer_scope_aborted;
    display_buffer_scope_invalid = display_buffer_scope_recovery_required;
    if( !was_active || was_aborted || !renderer
        || display_buffer_scope_recovery_required ) {
        return;
    }
    cata_shader::variant_pass *vp = get_shared_variant_pass();
    if( permanent_render_target_bind( renderer, nullptr, vp )
        == bind_result::failed_in_switch ) {
        display_buffer_scope_recovery_required = true;
    }
}

bool display_buffer_draw_scope::should_draw() const
{
    return !display_buffer_scope_invalid && !renderer_should_abort_frame();
}

void clear_window_area( const catacurses::window &win_ )
{
    display_buffer_draw_scope draw_scope;
    if( !draw_scope.should_draw() ) {
        return;
    }
    cata_cursesport::WINDOW *const win = win_.get<cata_cursesport::WINDOW>();
    geometry->rect( renderer, point( win->pos.x * fontwidth, win->pos.y * fontheight ),
                    win->width * fontwidth, win->height * fontheight, color_as_sdl( catacurses::black ) );
}

bool present_published_gameplay_frame_from_ui_loop()
{
    if( test_mode ) {
        return false;
    }
    if( !ccb::sim::session::is_top_level_input_ready() ) {
        SDL_PumpEvents();
        SDL_Event peeked[8];
        const int n_keys = SDL_PeepEvents(
                               peeked, 8, SDL_PEEKEVENT, SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN );
        if( n_keys > 0 ) {
            ccb::sim::session::signal_key_interrupt_from_ui();
            for( int i = 0; i < n_keys; ++i ) {
                if( peeked[i].key.key == SDLK_ESCAPE ) {
                    ccb::sim::session::signal_cancel_from_ui();
                    break;
                }
            }
        }
#if defined(__ANDROID__)
        SDL_Event touch_peek[1];
        if( SDL_PeepEvents( touch_peek, 1, SDL_PEEKEVENT,
                            SDL_EVENT_FINGER_DOWN, SDL_EVENT_FINGER_DOWN ) > 0 ) {
            ccb::sim::session::signal_key_interrupt_from_ui();
        }
#endif
        SDL_Event quit_ev;
        if( SDL_PeepEvents( &quit_ev, 1, SDL_PEEKEVENT, SDL_EVENT_QUIT, SDL_EVENT_QUIT ) > 0 ) {
            ccb::sim::session::signal_cancel_from_ui();
            ccb::sim::session::signal_key_interrupt_from_ui();
        }
    }
    if( ccb::sim::prompts::is_gameplay_wait_popup_active() || ui_adaptor::ui_stack_size() > 1 ||
        !use_tiles || !tilecontext ) {
        return false;
    }
    drain_renderer_recovery();
    if( renderer_should_abort_frame() || renderer_coordinator.lifecycle_paused() ) {
        return false;
    }
    static bool last_loading = false, last_gp_overlay = false;
    static std::uint64_t last_gp_present_seq = 0;
    const bool loading_now = ccb::sim::session::read_loading_progress().active;
    const bool gp_overlay = gamepad::is_active() &&
                            ( gamepad::get_left_stick_direction() != gamepad::direction::NONE ||
                              ( gamepad::is_alt_held() &&
                                ( gamepad::is_radial_left_open() || gamepad::is_radial_right_open() ) ) );
    bool force_present = renderer_recovery_redraw_pending() ||
                         display_present_seq != last_gp_present_seq || !get_shockwaves().empty() ||
                         ccb::frame_profiler::profiler().overlay_enabled() || loading_now ||
                         last_loading || gp_overlay || last_gp_overlay;
#if defined(__ANDROID__)
    static bool last_android_overlay = false;
    const bool android_overlay = finger_down_time > 0 ||
                                 preview_terminal_width != get_option<int>( "TERMINAL_X" ) * fontwidth ||
                                 preview_terminal_height != get_option<int>( "TERMINAL_Y" ) * fontheight ||
                                 ( preview_terminal_change_time > 0 && GetTicks() - preview_terminal_change_time < 1000 );
    force_present = force_present || android_overlay || last_android_overlay;
#endif
    if( !render_published_gameplay_frame( force_present ) ) {
#if defined(SDL_SOUND)
        sfx::process_queued_sounds();
        sound_backend::poll();
#endif
        return false;
    }
    last_loading = loading_now;
    last_gp_overlay = gp_overlay;
#if defined(__ANDROID__)
    last_android_overlay = android_overlay;
#endif
    if( should_complete_recovery_redraw_after_published_frame(
            renderer_recovery_redraw_pending(), ui_adaptor::ui_stack_size() ) ) {
        renderer_recovery_redraw_complete();
    }
    refresh_display();
    last_gp_present_seq = display_present_seq;
    return true;
}

#endif // TILES
