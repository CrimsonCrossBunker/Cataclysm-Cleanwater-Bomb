#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/combat/explosion_light.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/profiling.h"
#include "legacy_frontends/render25d/render25d_capture.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/pixel_minimap.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/screen_shake.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/shockwave.h"
#include "legacy_frontends/sdl/smooth_camera.h"
#include "legacy_frontends/sdl/sprite_command_frame.h"
#include "legacy_frontends/sdl/tile_lookup.h"
#include "sim/session/sim_ui_marshal_port.h"

namespace
{
void maybe_request_snapshot_refresh(
    cata_tiles &self, const render_world_snapshot &snap, const point &dest,
    const int width, const int height, const int tile_w, const int tile_h,
    ccb::session::RenderViewportGeometry &last_req )
{
    const bool geom_stale =
        snap.header.captured_tile_w != tile_w ||
        snap.header.captured_tile_h != tile_h ||
        snap.header.viewport_width != width ||
        snap.header.viewport_height != height;
    if( !geom_stale ) {
        last_req = {};
        return;
    }
    if( !smooth_terrain_camera_active() ||
        tile_w < snap.header.captured_tile_w * 85 / 100 ) {
        if( last_req.width != width || last_req.height != height ||
            last_req.tile_w != tile_w || last_req.tile_h != tile_h ) {
            last_req.width = width;
            last_req.height = height;
            last_req.tile_w = tile_w;
            last_req.tile_h = tile_h;
            self.publish_viewport_geometry( dest, width, height );
            ccb::sim::session::request_snapshot_refresh_from_ui();
        }
    }
}
} // namespace

void cata_tiles::publish_viewport_geometry( const point &dest, const int width, const int height )
{
    render_viewport_seqlock::payload vp;
    vp.geom.dest_x = dest.x;
    vp.geom.dest_y = dest.y;
    vp.geom.width = width;
    vp.geom.height = height;
    vp.geom.tile_w = tile_width;
    vp.geom.tile_h = tile_height;
    vp.geom.draw_scale = current_draw_scale_;
    vp.geom.minimap_brightness = minimap->brightness();
    vp.geom.iso = tileset_ptr && is_isometric();
    vp.geom.pixel_minimap_enabled = pixel_minimap_option;
    vp.max_tile_extent = max_tile_extent;
    vp.zlevel_height = zlevel_height;
    vp.posx = ( width > 0 && tile_width > 0 ) ? ( width / tile_width ) / 2 : POSX;
    vp.posy = ( height > 0 && tile_height > 0 ) ? ( height / tile_height ) / 2 : POSY;
    const cata_shader::variant_pass *const vp_chk = get_shared_variant_pass();
    vp.smooth_lighting_available = vp_chk != nullptr && vp_chk->available();
    vp.has_shadow_tile = tileset_ptr != nullptr &&
                         tileset_ptr->find_tile_type( "shadow" ) != nullptr;
    vp.valid = width > 0 && height > 0 && tile_width > 0 && tile_height > 0;
    viewport_geom_.publish( vp );
}

ccb::session::RenderViewportGeometry cata_tiles::latest_viewport_geometry() const
{
    return viewport_geom_.load().geom;
}

bool cata_tiles::acquire_latest_snapshot()
{
    if( !snapshot_producer_ ) {
        return false;
    }
    return snapshot_producer_->channel.acquire_latest();
}

bool cata_tiles::has_published_snapshot() const
{
    return snapshot_producer_ && snapshot_producer_->channel.published_count() > 0;
}

std::uint64_t cata_tiles::published_snapshot_count() const
{
    return snapshot_producer_ ? snapshot_producer_->channel.published_count() : 0;
}

bool cata_tiles::has_pending_vfx_events() const
{
    return snapshot_producer_ && !snapshot_producer_->vfx_ring.empty();
}

bool cata_tiles::is_external_draw_cache_dirty() const
{
    return external_draw_cache_dirty_.load( std::memory_order_acquire );
}

std::optional<ccb::session::RenderFrameHeader> cata_tiles::latest_snapshot_header() const
{
    if( !snapshot_producer_ || snapshot_producer_->channel.consumed_count() == 0 ) {
        return std::nullopt;
    }
    return snapshot_producer_->channel.reader_buffer().header;
}

std::shared_ptr<const ccb::session::RenderSidebarSnapshot>
cata_tiles::latest_sidebar_snapshot() const
{
    if( !snapshot_producer_ || snapshot_producer_->channel.consumed_count() == 0 ) {
        return nullptr;
    }
    return snapshot_producer_->channel.reader_buffer().sidebar;
}

std::shared_ptr<const ccb::session::RenderMinimapSnapshot>
cata_tiles::latest_minimap_snapshot() const
{
    if( !snapshot_producer_ || snapshot_producer_->channel.consumed_count() == 0 ) {
        return nullptr;
    }
    return snapshot_producer_->channel.reader_buffer().minimap;
}

void cata_tiles::enqueue_vfx_event( ccb::session::RenderVfxEvent ev )
{
    if( snapshot_producer_ ) {
        std::lock_guard<std::mutex> lock( snapshot_producer_->vfx_mutex );
        snapshot_producer_->vfx_ring.try_push( std::move( ev ) );
    }
}

void cata_tiles::drain_vfx_events()
{
    if( !snapshot_producer_ ) {
        return;
    }
    std::vector<ccb::session::RenderVfxEvent> pending;
    {
        std::lock_guard<std::mutex> lock( snapshot_producer_->vfx_mutex );
        snapshot_producer_->vfx_ring.drain( [&pending]( ccb::session::RenderVfxEvent && ev ) {
            pending.push_back( std::move( ev ) );
        } );
    }
    using ccb::session::RenderVfxKind;
    for( ccb::session::RenderVfxEvent &ev : pending ) {
        switch( ev.kind ) {
            case RenderVfxKind::creature_hit:
                init_draw_hit( ev.creature_stable_id, ev.abs_pos, ev.fparam0, ev.delta,
                               ev.flag0, ev.flag1 );
                break;
            case RenderVfxKind::creature_move:
                start_creature_move_anim( ev.abs_pos,
                                          ev.abs_pos + tripoint_rel_ms( ev.delta.x, ev.delta.y, 0 ),
                                          ev.flag0 );
                break;
            case RenderVfxKind::creature_attack:
                start_creature_attack_anim( ev.abs_pos, ev.delta, ev.flag0 );
                break;
            case RenderVfxKind::explosion_light: {
                std::map<tripoint_bub_ms, float> radial;
                for( const auto &kv : ev.radial_tiles ) {
                    radial.emplace( kv.first, kv.second );
                }
                const explosion_light_str_id eff_id( ev.text );
                init_explosion_light( radial, eff_id, ev.bub_pos, ev.fparam0, ev.fparam1,
                                      ev.fparam2, ev.flag0,
                                      static_cast<shockwave_state::sw_shape>( ev.iparam0 ),
                                      ev.target_pos, ev.fparam3 );
                break;
            }
            case RenderVfxKind::bullet_anim:
                init_bullet_anim( ev.points, ev.sprites, ev.rotations, ev.flag0, ev.fparam0 );
                break;
            case RenderVfxKind::sct_text:
                init_sct( ev.bub_pos, ev.text, nc_color::from_color_pair_index( ev.iparam0 ),
                          ev.fparam0 );
                break;
            case RenderVfxKind::highlight:
                add_highlight( ev.bub_pos, ev.fparam0 );
                break;
            case RenderVfxKind::screen_shake:
                maybe_trigger_screen_shake_recipe( ev.fparam0, ev.fparam1,
                                                   static_cast<std::uint32_t>( ev.iparam0 ) );
                break;
            case RenderVfxKind::async_anim_tile:
                init_draw_async_anim( ev.bub_pos, ev.text );
                break;
            case RenderVfxKind::void_async_anim:
                void_async_anim();
                break;
        }
    }
}

bool cata_tiles::draw_from_published_snapshot(
    const point &dest, const int width, const int height,
    std::multimap<point, formatted_text> &overlay_strings,
    color_block_overlay_container &color_blocks )
{
    display_buffer_draw_scope draw_scope;
    if( display_buffer_scope_is_invalid() || !tileset_ptr || tile_width == 0 || tile_height == 0 ||
        !snapshot_producer_ ) {
        return false;
    }
    snapshot_producer_->channel.acquire_latest();
    if( snapshot_producer_->channel.consumed_count() == 0 ) {
        return false;
    }
    CATA_PROFILE_SCOPE_NAMED( "tiles.draw" );
    ccb::frame_clock::scoped_frame_tick frame_tick;
    tileset_ptr->trim_tinted_tiles();
    std::optional<int> invalid_silhouette_sprite;
    has_animated_tiles_ = false;
    restore_on_out_of_scope restore_tile_binding( m_cur_tile );
    restore_on_out_of_scope restore_bounds_binding( m_cur_bounds );
    restore_on_out_of_scope restore_tint_binding( m_cur_tint_sprites );
    m_cur_tile = nullptr;
    m_cur_bounds = nullptr;
    m_cur_tint_sprites = nullptr;

    render_world_snapshot &snap = snapshot_producer_->channel.reader_buffer();
    restore_on_out_of_scope restore_active_snap( active_snapshot_ );
    active_snapshot_ = &snap;
    nv_goggles_activated = snap.header.nv_goggles_activated;

    drain_vfx_events();
    advance_all_transient_effects( &snap.header );

    tile_lookup_frame lookup( tileset_ptr, snap.header.season, true, snap.header.foliage_season );
    restore_on_out_of_scope restore_lookup( lookup_frame_ );
    lookup_frame_ = &lookup;
    sprite_command_frame command_frame( tileset_ptr );
    restore_on_out_of_scope restore_commands( command_frame_ );
    command_frame_ = &command_frame;

    {
        SDL_Rect clipRect = { dest.x, dest.y, width, height };
        RenderSetClipRect( renderer, &clipRect );
        if( !render25d::capture_is_active() ) {
            flush_sprite_shader_for_untextured_draw();
            geometry->rect( renderer, clipRect, SDL_Color{ 0, 0, 0, 255 } );
        }
    }

    const tripoint_bub_ms &center = snap.header.center;
    tile_layer_view layer_capture{ std::string{}, TILE_CATEGORY::NONE, std::string{}, center,
                                   0, 0, lit_level::LIT, false, snap.header.abs_pos( center ) };
    restore_on_out_of_scope restore_layer_capture( layer_capture_ );
    layer_capture_ = &layer_capture;

    o = snap.header.captured_o;
    op = dest;
    apply_smooth_terrain_camera( center, snap.header.abs_pos( center ), width, height, dest,
                                 snap.header.camera_subtile_dx, snap.header.camera_subtile_dy );
    maybe_request_snapshot_refresh( *this, snap, dest, width, height, tile_width, tile_height,
                                    last_refresh_req_geom_ );
    const point s = get_window_base_tile_counts( point( width, height ) );
    screentile_width = s.x;
    screentile_height = s.y;
    CATA_PROFILE_PLOT( "tiles.tile_width_px", static_cast<int64_t>( tile_width ) );
    CATA_PROFILE_PLOT( "tiles.viewport_slots",
                       static_cast<int64_t>( s.x ) * static_cast<int64_t>( s.y ) );

    if( snap.overlay_strings ) {
        overlay_strings = *snap.overlay_strings;
    } else {
        overlay_strings.clear();
    }
    if( snap.color_blocks ) {
        color_blocks = *snap.color_blocks;
    } else {
        color_blocks = {};
    }

    const bool lit_this_frame = begin_smooth_lighting( snap, snap.light_fill_area,
                                snap.header.draw_min_z, center.z() );
    on_out_of_scope end_smooth_lighting( [this, lit_this_frame]() {
        smooth_lighting_active = false;
        lit_ground_dy = 0;
        lit_level_height_3d = 0;
        if( lit_this_frame ) {
            if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
                vp->end_lit();
            }
        }
    } );

    if( !snap.z_any_tile_range.empty() ) {
        const half_open_rectangle<point> &top_any_tile_range = snap.z_any_tile_range.front();
        bool draw_aborted = false;
        draw_z_levels_and_overlays( snap, center, width, height, top_any_tile_range,
                                    snap.z_any_tile_range, command_frame, draw_aborted,
                                    invalid_silhouette_sprite );
        ( void )draw_aborted;
        draw_post_layer_animations( snap, center, top_any_tile_range, overlay_strings );
    }

    RenderSetClipRect( renderer, nullptr );
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        if( !vp->flush() ) {
            draw_scope.abort_unbind();
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error(
                "cata_tiles::draw: variant_pass flush failed at end of frame; renderer in undefined state" );
        }
    }
    return true;
}

void cata_tiles::draw( const point &dest, const tripoint_bub_ms &center, const int width,
                       const int height,
                       std::multimap<point, formatted_text> &overlay_strings,
                       color_block_overlay_container &color_blocks )
{
    if( display_buffer_scope_is_invalid() || !tileset_ptr || tile_width == 0 || tile_height == 0 ) {
        return;
    }
    publish_viewport_geometry( dest, width, height );
    capture_sim_snapshot( dest, center, width, height, point::zero, nullptr,
                          pixel_minimap_option );
    draw_from_published_snapshot( dest, width, height, overlay_strings, color_blocks );
}

#endif // TILES
