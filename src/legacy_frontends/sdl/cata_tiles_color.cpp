#if defined(TILES)
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/legacy_world_globals.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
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

std::optional<uint32_t> pack_rgba_key( const std::optional<RGBColor> &c )
{
    if( !c.has_value() ) {
        return std::nullopt;
    }
    return ( static_cast<uint32_t>( c->r ) << 24 ) |
           ( static_cast<uint32_t>( c->g ) << 16 ) |
           ( static_cast<uint32_t>( c->b ) << 8 ) |
           static_cast<uint32_t>( c->a );
}

SDL_Surface_Ptr copy_surface_to_rgba32( const SDL_Surface *const src, const int w, const int h )
{
    if( src == nullptr || src->pixels == nullptr ||
        src->w <= 0 || src->h <= 0 || w <= 0 || h <= 0 ) {
        return nullptr;
    }
    SDL_Surface_Ptr dst = create_surface_32( w, h );
    if( !dst ) {
        return nullptr;
    }
    if( src->w == w && src->h == h && src->format == dst->format ) {
        const size_t row_bytes = static_cast<size_t>( w ) * 4U;
        const auto *src_bytes = static_cast<const Uint8 *>( src->pixels );
        auto *dst_bytes = static_cast<Uint8 *>( dst->pixels );
        for( int y = 0; y < h; ++y ) {
            std::memcpy( dst_bytes + static_cast<size_t>( y ) * static_cast<size_t>( dst->pitch ),
                         src_bytes + static_cast<size_t>( y ) * static_cast<size_t>( src->pitch ),
                         row_bytes );
        }
        return dst;
    }
    SDL_Color *dst_pix = static_cast<SDL_Color *>( dst->pixels );
    for( int y = 0; y < h; ++y ) {
        const int sy = ( y * src->h ) / h;
        for( int x = 0; x < w; ++x, ++dst_pix ) {
            const int sx = ( x * src->w ) / w;
            Uint8 r = 0;
            Uint8 g = 0;
            Uint8 b = 0;
            Uint8 a = 0;
            get_pixel_rgba( src, sx, sy, r, g, b, a );
            *dst_pix = SDL_Color{ r, g, b, a };
        }
    }
    return dst;
}

SDL_Surface_Ptr read_tile_pixels_prefer_surface(
    const tileset &ts, const SDL_Renderer_Ptr &renderer, const size_t index,
    const texture *const source, const int w, const int h, const bool prefer_surface_cache )
{
    if( prefer_surface_cache ) {
        if( const SDL_Surface *cached_src = ts.get_vehicle_source_surface( index ) ) {
            if( SDL_Surface_Ptr copied = copy_surface_to_rgba32( cached_src, w, h ) ) {
                return copied;
            }
        }
    }
    if( source == nullptr ) {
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
    return surf;
}

Uint8 blend_channel_u8( const float base_v, const float pri_v, const float sec_v,
                        const float w_base, const float w_pri, const float w_sec )
{
    const float blended = base_v * w_base + pri_v * w_pri + sec_v * w_sec;
    return static_cast<Uint8>( std::clamp<long>( std::lround( blended ), 0L, 255L ) );
}

const SDL_Surface *resolve_mask_surface_rgba32(
    const tileset &ts, const SDL_Renderer_Ptr &renderer, const size_t mask_idx,
    const int w, const int h, const SDL_PixelFormat target_fmt, SDL_Surface_Ptr &owned_out )
{
    if( const SDL_Surface *cached_mask = ts.get_vehicle_source_surface( mask_idx ) ) {
        if( cached_mask->w == w && cached_mask->h == h && cached_mask->format == target_fmt ) {
            return cached_mask;
        }
        owned_out = copy_surface_to_rgba32( cached_mask, w, h );
        return owned_out.get();
    }
    const texture *const mask_tex = ts.get_tile( mask_idx );
    if( mask_tex == nullptr ) {
        return nullptr;
    }
    const auto [mw, mh] = mask_tex->dimension();
    if( mw <= 0 || mh <= 0 ) {
        return nullptr;
    }
    SDL_Surface_Ptr raw_mask = read_tile_pixels_prefer_surface(
                                   ts, renderer, mask_idx, mask_tex, mw, mh, false );
    if( !raw_mask ) {
        return nullptr;
    }
    owned_out = ( mw == w && mh == h ) ? std::move( raw_mask )
                : copy_surface_to_rgba32( raw_mask.get(), w, h );
    return owned_out.get();
}

void shade_masked_pixel( SDL_Color &pix, const SDL_Color &m,
                         const std::optional<RGBColor> &primary_tint,
                         const std::optional<RGBColor> &secondary_tint )
{
    const float allow = 1.0f - static_cast<float>( m.b ) / 255.0f;
    float w_pri = primary_tint.has_value()
                  ? ( static_cast<float>( m.r ) / 255.0f ) * allow : 0.0f;
    float w_sec = secondary_tint.has_value()
                  ? ( static_cast<float>( m.g ) / 255.0f ) * allow : 0.0f;
    const float w_sum = w_pri + w_sec;
    if( w_sum > 1.0f ) {
        const float inv = 1.0f / w_sum;
        w_pri *= inv;
        w_sec *= inv;
    }
    if( w_pri <= 0.0f && w_sec <= 0.0f ) {
        return;
    }
    const float w_base = std::max( 0.0f, 1.0f - w_pri - w_sec );
    const RGBColor base_rgb{ pix.r, pix.g, pix.b, pix.a };
    const RGBColor pri_rgb = w_pri > 0.0f ? tint_blend( base_rgb, *primary_tint ) : base_rgb;
    const RGBColor sec_rgb = w_sec > 0.0f ? tint_blend( base_rgb, *secondary_tint ) : base_rgb;
    pix.r = blend_channel_u8( base_rgb.r, pri_rgb.r, sec_rgb.r, w_base, w_pri, w_sec );
    pix.g = blend_channel_u8( base_rgb.g, pri_rgb.g, sec_rgb.g, w_base, w_pri, w_sec );
    pix.b = blend_channel_u8( base_rgb.b, pri_rgb.b, sec_rgb.b, w_base, w_pri, w_sec );
}

bool apply_masked_tint_surface(
    SDL_Surface &base_surf, const SDL_Surface *const mask_direct,
    const std::optional<RGBColor> &primary_tint,
    const std::optional<RGBColor> &secondary_tint,
    const bool emissive_only )
{
    bool any_emissive = false;
    SDL_Color *pix = static_cast<SDL_Color *>( base_surf.pixels );
    const auto *mask_bytes = mask_direct != nullptr
                             ? static_cast<const Uint8 *>( mask_direct->pixels ) : nullptr;
    const int mask_pitch = mask_direct != nullptr ? mask_direct->pitch : 0;

    for( int y = 0; y < base_surf.h; ++y ) {
        const SDL_Color *mask_row =
            mask_bytes != nullptr
            ? reinterpret_cast<const SDL_Color *>( mask_bytes + y * mask_pitch )
            : nullptr;
        for( int x = 0; x < base_surf.w; ++x, ++pix ) {
            if( pix->a == 0x00 ) {
                if( emissive_only ) {
                    *pix = SDL_Color{ 0, 0, 0, 0 };
                }
                continue;
            }
            if( emissive_only ) {
                const Uint8 ma = mask_row != nullptr ? mask_row[x].a : 0;
                // Ignore sentinel alpha (e.g. 1/255 PNG preservation channel) on non-emissive hull.
                if( ma < 4 ) {
                    *pix = SDL_Color{ 0, 0, 0, 0 };
                    continue;
                }
                const int out_a =
                    ( static_cast<int>( pix->a ) * static_cast<int>( ma ) + 127 ) / 255;
                pix->a = static_cast<Uint8>( std::clamp( out_a, 0, 255 ) );
                if( pix->a == 0 ) {
                    *pix = SDL_Color{ 0, 0, 0, 0 };
                } else {
                    any_emissive = true;
                }
                continue;
            }
            if( mask_row != nullptr ) {
                shade_masked_pixel( *pix, mask_row[x], primary_tint, secondary_tint );
            } else if( primary_tint.has_value() ) {
                const RGBColor tinted = tint_blend( RGBColor{ pix->r, pix->g, pix->b, pix->a },
                                                    *primary_tint );
                pix->r = tinted.r;
                pix->g = tinted.g;
                pix->b = tinted.b;
            }
        }
    }
    return !emissive_only || any_emissive;
}
} // namespace

const SDL_Surface *tileset::get_vehicle_source_surface( const size_t index ) const
{
    const auto it = vehicle_source_surfaces.find( index );
    return it != vehicle_source_surfaces.end() ? it->second.get() : nullptr;
}

void tileset::cache_vehicle_source_surface( const size_t index, SDL_Surface_Ptr surf )
{
    if( surf ) {
        vehicle_source_surfaces[index] = std::move( surf );
    } else {
        vehicle_source_surfaces.erase( index );
    }
}

const texture *tileset::get_tinted_tile( const SDL_Renderer_Ptr &renderer, const size_t index,
        const RGBColor &color, const texture *source ) const
{
    return get_color_graded_tile( renderer, index, color_grading_mask{ color, 1.0f, 1.0f }, source );
}

const texture *tileset::get_color_graded_tile( const SDL_Renderer_Ptr &renderer, const size_t index,
        const color_grading_mask &mask, const texture *source, const std::string &filter ) const
{
    const texture *const base_tile = get_tile( index );
    if( source == nullptr ) {
        source = base_tile;
    }
    if( source == nullptr || renderer_boundary_recovery_pending() ) {
        return nullptr;
    }

    const std::optional<uint32_t> color_key = pack_rgba_key( mask.color );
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

    const bool prefer_surface_cache = ( source == base_tile );
    SDL_Surface_Ptr surf = read_tile_pixels_prefer_surface(
                               *this, renderer, index, source, w, h, prefer_surface_cache );
    if( !surf ) {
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

const texture *tileset::get_masked_tinted_tile(
    const SDL_Renderer_Ptr &renderer, const size_t base_index,
    const std::optional<size_t> mask_index,
    const std::optional<RGBColor> &primary_tint,
    const std::optional<RGBColor> &secondary_tint,
    const bool emissive_only ) const
{
    const texture *const base_tex = get_tile( base_index );
    if( base_tex == nullptr || renderer_boundary_recovery_pending() ) {
        return nullptr;
    }
    if( !emissive_only && !primary_tint.has_value() && !secondary_tint.has_value() ) {
        return base_tex;
    }
    if( emissive_only && !mask_index.has_value() ) {
        return nullptr;
    }

    const masked_tint_key key{
        base_index, mask_index, pack_rgba_key( primary_tint ),
        pack_rgba_key( secondary_tint ), emissive_only
    };
    const auto cached = masked_tinted_tile_values.find( key );
    if( cached != masked_tinted_tile_values.end() ) {
        return &cached->second;
    }

    const auto [w, h] = base_tex->dimension();
    if( w <= 0 || h <= 0 ) {
        return nullptr;
    }

    SDL_Surface_Ptr base_surf = read_tile_pixels_prefer_surface(
                                    *this, renderer, base_index, base_tex, w, h, true );
    if( !base_surf ) {
        return nullptr;
    }

    SDL_Surface_Ptr mask_owned;
    const SDL_Surface *mask_direct = mask_index.has_value()
                                     ? resolve_mask_surface_rgba32(
                                         *this, renderer, *mask_index, w, h,
                                         base_surf->format, mask_owned )
                                     : nullptr;
    if( emissive_only && mask_direct == nullptr ) {
        return nullptr;
    }
    if( !apply_masked_tint_surface( *base_surf, mask_direct, primary_tint, secondary_tint,
                                    emissive_only ) ) {
        return nullptr;
    }

    std::shared_ptr<SDL_Texture> tex_ptr = CreateTextureFromSurface( renderer, base_surf );
    if( !tex_ptr ) {
        return nullptr;
    }
    SetTextureBlendMode( tex_ptr, SDL_BLENDMODE_BLEND );
    const SDL_Rect opaque = emissive_only ? SDL_Rect{ 0, 0, w, h } :
                            base_tex->get_opaque_rect();
    texture baked( tex_ptr, SDL_Rect{ 0, 0, w, h }, opaque, base_tex->get_alpha_profile_3d() );
    const auto inserted = masked_tinted_tile_values.emplace( key, std::move( baked ) );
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
