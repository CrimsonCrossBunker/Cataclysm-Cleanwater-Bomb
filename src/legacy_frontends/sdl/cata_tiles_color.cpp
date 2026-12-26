#if defined(TILES)
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/legacy_world_globals.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "domains/systems/color_grading_mask.h"
#include "domains/systems/hsv_color.h"
#include "domains/systems/options.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdl_utils.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "domains/vehicles/vehicle.h"

namespace
{
// Quarantine slot for offscreen tint targets left potentially bound after a
// failed scoped_render_target switch or restore.
gpu_handle_graveyard &tint_target_quarantine()
{
    static gpu_handle_graveyard q;
    return q;
}

bool read_source_into_surface( const SDL_Renderer_Ptr &renderer, SDL_Texture_Ptr &target,
                               const texture *source, int w, int h, const SDL_Surface_Ptr &surf )
{
    scoped_render_target swap_target( renderer, target.get(), get_shared_variant_pass() );
    if( !swap_target.is_valid() ) {
        if( !swap_target.boundary_intact() ) {
            tint_target_quarantine().add( target.release() );
            display_buffer_scope_signal_recovery_required();
        }
        return false;
    }
    SetRenderDrawColor( renderer, 0, 0, 0, 0 );
    RenderClear( renderer );
    const SDL_Rect dst{ 0, 0, w, h };
    SDL_BlendMode source_blend = SDL_BLENDMODE_BLEND;
    SDL_GetTextureBlendMode( source->get_texture_ptr().get(), &source_blend );
    SetTextureBlendMode( source->get_texture_ptr(), SDL_BLENDMODE_NONE );
    source->render_copy_ex( renderer, &dst, 0.0, nullptr, SDL_FLIP_NONE );
    SetTextureBlendMode( source->get_texture_ptr(), source_blend );
    const SDL_Rect read_rect{ 0, 0, w, h };
    const bool read_ok = RenderReadPixels( renderer, &read_rect, GetSurfacePixelFormat( surf ),
                                           surf->pixels, surf->pitch );
    if( !swap_target.restore() ) {
        if( !swap_target.boundary_intact() ) {
            tint_target_quarantine().add( target.release() );
            display_buffer_scope_signal_recovery_required();
        }
        return false;
    }
    return read_ok;
}
} // namespace

const texture *tileset::get_tinted_tile( const SDL_Renderer_Ptr &renderer, const size_t index,
        const RGBColor &color, const texture *source ) const
{
    return get_color_graded_tile( renderer, index, color_grading_mask{ color, 1.0f, 1.0f }, source );
}

const texture *tileset::get_color_graded_tile( const SDL_Renderer_Ptr &renderer, const size_t index,
        const color_grading_mask &mask, const texture *source, const std::string &filter ) const
{
    if( source == nullptr ) {
        source = get_tile( index );
    }
    if( source == nullptr || renderer_boundary_recovery_pending() ) {
        return nullptr;
    }

    const std::optional<uint32_t> color_key = mask.color ?
            std::optional<uint32_t>( ( static_cast<uint32_t>( mask.color->r ) << 24 ) |
                                     ( static_cast<uint32_t>( mask.color->g ) << 16 ) |
                                     ( static_cast<uint32_t>( mask.color->b ) << 8 ) | mask.color->a ) :
            std::nullopt;
    const tint_key key{ reinterpret_cast<uintptr_t>( source ), color_key, mask.intensity, mask.opacity, filter };
    const auto cached = tinted_tile_values.find( key );
    if( cached != tinted_tile_values.end() ) {
        return &cached->second;
    }

    const std::pair<int, int> dim = source->dimension();
    const int w = dim.first;
    const int h = dim.second;
    if( w <= 0 || h <= 0 ) {
        return nullptr;
    }

    SDL_Texture_Ptr target = CreateTexture( renderer, SDL_PIXELFORMAT_RGBA8888,
                                            SDL_TEXTUREACCESS_TARGET, w, h );
    if( !target ) {
        return nullptr;
    }
    SetTextureBlendMode( target, SDL_BLENDMODE_BLEND );

    SDL_Surface_Ptr surf = create_surface_32( w, h );
    if( !surf || !read_source_into_surface( renderer, target, source, w, h, surf ) ) {
        return nullptr;
    }

    const color_pixel_function_pointer pixel_filter = filter.empty() ? nullptr :
            get_color_pixel_function( filter );
    // Recolor non-transparent pixels. create_surface_32 is tightly packed
    // (pitch == w*4), matching the linear walk used by apply_color_filter.
    SDL_Color *pix = static_cast<SDL_Color *>( surf->pixels );
    for( int y = 0, ey = surf->h; y < ey; ++y ) {
        for( int x = 0, ex = surf->w; x < ex; ++x, ++pix ) {
            if( pix->a == 0x00 ) {
                continue;
            }
            const RGBColor graded = mask.apply( RGBColor{ pix->r, pix->g, pix->b, pix->a } );
            *pix = SDL_Color{ graded.r, graded.g, graded.b, graded.a };
            if( pixel_filter ) {
                *pix = pixel_filter( *pix );
            }
        }
    }

    std::shared_ptr<SDL_Texture> tex_ptr = CreateTextureFromSurface( renderer, surf );
    if( !tex_ptr ) {
        return nullptr;
    }
    SetTextureBlendMode( tex_ptr, SDL_BLENDMODE_BLEND );
    texture baked( tex_ptr, SDL_Rect{ 0, 0, w, h }, source->get_opaque_rect(),
                   source->get_alpha_profile_3d() );
    const auto inserted = tinted_tile_values.emplace( key, std::move( baked ) );
    return &inserted.first->second;
}

const warp_surface_entry *tileset::get_or_build_warp_composite(
    const character_state_snapshot &snap, const std::vector<bool> &signature ) const
{
    const std::string state_key = build_modifier_state_cache_key( snap, state_modifiers, signature );
    const std::pair<std::vector<bool>, std::string> cache_key{ signature, state_key };
    const auto existing = warp_surface_cache.find( cache_key );
    if( existing != warp_surface_cache.end() ) {
        return existing->second.surface ? &existing->second : nullptr;
    }
    warp_surface_entry entry = build_composite_uv_modifier(
                                   snap, state_modifiers, modifier_sprite_surfaces,
                                   tile_width, tile_height, signature );
    const auto inserted = warp_surface_cache.emplace( cache_key, std::move( entry ) );
    return inserted.first->second.surface ? &inserted.first->second : nullptr;
}

warped_texture_result tileset::get_warped_tile( const SDL_Renderer_Ptr &renderer,
        const texture *source, const active_uv_warp &warp, const point &sprite_offset ) const
{
    if( renderer_boundary_recovery_pending() ) {
        return warped_texture_result{ nullptr, point::zero };
    }
    if( source == nullptr || warp.surface == nullptr || !*warp.surface ||
        warp.hash == TILESET_NO_WARP ) {
        return warped_texture_result{ source, point::zero };
    }
    const warped_tile_key key{
        reinterpret_cast<uintptr_t>( source ), warp.hash, sprite_offset.x, sprite_offset.y
    };
    const auto cached = warped_tile_values.find( key );
    if( cached != warped_tile_values.end() ) {
        return warped_texture_result{ &cached->second.tex, cached->second.warp_offset };
    }
    const auto [w, h] = source->dimension();
    if( w <= 0 || h <= 0 ) {
        return warped_texture_result{ source, point::zero };
    }
    SDL_Texture_Ptr target = CreateTexture( renderer, SDL_PIXELFORMAT_RGBA8888,
                                            SDL_TEXTUREACCESS_TARGET, w, h );
    if( !target ) {
        return warped_texture_result{ source, point::zero };
    }
    SetTextureBlendMode( target, SDL_BLENDMODE_BLEND );

    SDL_Surface_Ptr src_surf = create_surface_32( w, h );
    if( !src_surf || !read_source_into_surface( renderer, target, source, w, h, src_surf ) ) {
        return warped_texture_result{ nullptr, point::zero };
    }
    int out_w = w;
    int out_h = h;
    point warp_output_offset = point::zero;
    compute_uv_output_bounds( w, h, warp, sprite_offset, out_w, out_h, warp_output_offset );
    SDL_Surface_Ptr dst_surf = create_surface_32( out_w, out_h );
    if( !dst_surf ) {
        return warped_texture_result{ source, point::zero };
    }
    apply_uv_remap( dst_surf, src_surf, warp, sprite_offset, warp_output_offset );
    std::shared_ptr<SDL_Texture> tex_ptr = CreateTextureFromSurface( renderer, dst_surf );
    if( !tex_ptr ) {
        return warped_texture_result{ source, point::zero };
    }
    SetTextureBlendMode( tex_ptr, SDL_BLENDMODE_BLEND );
    texture baked( tex_ptr, SDL_Rect{ 0, 0, out_w, out_h }, SDL_Rect{ 0, 0, out_w, out_h },
                   nullptr );
    const auto inserted = warped_tile_values.emplace(
                              key, warped_texture_entry{ std::move( baked ), warp_output_offset } );
    return warped_texture_result{ &inserted.first->second.tex, inserted.first->second.warp_offset };
}

std::optional<RGBColor> cata_tiles::get_vpart_tint( const vehicle &veh,
        const tripoint_rel_ms &mount ) const
{
    if( !get_option<bool>( "VEHICLE_PART_COLOR" ) ) {
        return std::nullopt;
    }
    const int part_idx = veh.part_displayed_at( mount, true );
    if( part_idx < 0 ) {
        return std::nullopt;
    }
    const vehicle_part &vp = veh.part( part_idx );
    if( vp.has_custom_color() ) {
        return vp.get_color( true ).fg;
    }
    return vp.info().default_tint_color;
}

#endif // TILES
