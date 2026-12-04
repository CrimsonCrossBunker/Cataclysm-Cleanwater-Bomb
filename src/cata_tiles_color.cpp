#if defined(TILES)
#include "cata_tiles.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "color_grading_mask.h"
#include "hsv_color.h"
#include "options.h"
#include "sdl_utils.h"
#include "sdl_wrappers.h"
#include "sdltiles.h"
#include "vehicle.h"

namespace
{
// Quarantine slot for offscreen tint targets left potentially bound after a
// failed scoped_render_target switch or restore.
gpu_handle_graveyard &tint_target_quarantine()
{
    static gpu_handle_graveyard q;
    return q;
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
    if( source == nullptr ) {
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

    if( renderer_boundary_recovery_pending() ) {
        return nullptr;
    }

    // Copy the source without a sprite shader before applying pixel transforms.
    SDL_Texture_Ptr target = CreateTexture( renderer, SDL_PIXELFORMAT_RGBA8888,
                                            SDL_TEXTUREACCESS_TARGET, w, h );
    if( !target ) {
        return nullptr;
    }
    SetTextureBlendMode( target, SDL_BLENDMODE_BLEND );

    SDL_Surface_Ptr surf = create_surface_32( w, h );
    if( !surf ) {
        return nullptr;
    }
    {
        scoped_render_target swap_target( renderer, target.get(), get_shared_variant_pass() );
        if( !swap_target.is_valid() ) {
            if( !swap_target.boundary_intact() ) {
                tint_target_quarantine().add( target.release() );
                display_buffer_scope_signal_recovery_required();
            }
            return nullptr;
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
            return nullptr;
        }
        if( !read_ok ) {
            return nullptr;
        }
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
            *pix = static_cast<SDL_Color>( mask.apply( RGBColor( *pix ) ) );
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
    texture baked( tex_ptr, SDL_Rect{ 0, 0, w, h }, source->get_opaque_rect() );
    const auto inserted = tinted_tile_values.emplace( key, std::move( baked ) );
    return &inserted.first->second;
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
