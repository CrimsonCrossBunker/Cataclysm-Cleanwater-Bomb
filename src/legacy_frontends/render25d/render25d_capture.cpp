#include "legacy_frontends/render25d/render25d_capture.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cmath>

#include "domains/map/mapdata.h"
#include "legacy_frontends/sdl/cata_tiles_types.h"
#include "legacy_frontends/sdl/sprite_draw_command.h"
#include "legacy_frontends/sdl/sprite_submission.h"

namespace render25d
{
namespace
{

constexpr double PI_VAL = 3.14159265358979323846;

thread_local frame_25d *tls_active_frame = nullptr;
thread_local sprite_semantic_hint tls_hint{};

std::array<float, 4> compute_color_mod( const sprite_draw_command &command,
                                        const sprite_semantic_hint &hint ) noexcept
{
    std::array<float, 4> mod{ 1.0f, 1.0f, 1.0f, 1.0f };
    if( command.texture_mod ) {
        const auto &tm = *command.texture_mod;
        mod[0] = static_cast<float>( tm[0] ) / 255.0f;
        mod[1] = static_cast<float>( tm[1] ) / 255.0f;
        mod[2] = static_cast<float>( tm[2] ) / 255.0f;
        mod[3] = static_cast<float>( tm[3] ) / 255.0f;
    }
    if( hint.is_memory ) {
        // Temporary M1 legibility tint until M2 lighting/memory shaders arrive.
        mod[0] *= 0.42f;
        mod[1] *= 0.46f;
        mod[2] *= 0.56f;
    } else if( hint.is_low_light && !hint.is_night_vision && !hint.is_fixed_light ) {
        mod[0] *= 0.62f;
        mod[1] *= 0.65f;
        mod[2] *= 0.74f;
    } else if( hint.is_night_vision && !hint.is_fixed_light ) {
        mod[0] *= 0.52f;
        mod[1] *= 1.00f;
        mod[2] *= 0.58f;
    }
    return mod;
}

} // namespace

bool capture_is_active() noexcept
{
    return tls_active_frame != nullptr;
}

void set_capture_hint( const sprite_semantic_hint &hint ) noexcept
{
    tls_hint = hint;
}

scoped_capture::scoped_capture( frame_25d &target ) noexcept
    : prev_frame_( tls_active_frame ), prev_hint_( tls_hint )
{
    tls_active_frame = &target;
    tls_hint = sprite_semantic_hint{};
}

scoped_capture::~scoped_capture() noexcept
{
    tls_active_frame = prev_frame_;
    tls_hint = prev_hint_;
}

void capture_overlay_rect( const SDL_Rect &rect, const SDL_Color &color )
{
    if( !tls_active_frame || rect.w <= 0 || rect.h <= 0 || color.a == 0 ) {
        return;
    }
    rect_25d out;
    out.x = static_cast<float>( rect.x );
    out.y = static_cast<float>( rect.y );
    out.w = static_cast<float>( rect.w );
    out.h = static_cast<float>( rect.h );
    out.color = { color.r, color.g, color.b, color.a };
    tls_active_frame->overlay_rects.push_back( out );
}

bool capture_submit_sprite( const sprite_draw_command &command,
                            const sprite_asset_binding &binding,
                            int &height_3d )
{
    if( !tls_active_frame || !binding.sprite ) {
        return false;
    }
    const auto &tex_ptr = binding.sprite->get_texture_ptr();
    SDL_Texture *sdl_tex = tex_ptr.get();
    if( !sdl_tex ) {
        tls_active_frame->capture_valid = false;
        return false;
    }
    SDL_GPUTexture *gpu_tex = static_cast<SDL_GPUTexture *>(
                                  SDL_GetPointerProperty( SDL_GetTextureProperties( sdl_tex ),
                                          SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr ) );
    if( !gpu_tex ) {
        tls_active_frame->capture_valid = false;
        return false;
    }
    float tex_w = 0.0f;
    float tex_h = 0.0f;
    if( !SDL_GetTextureSize( sdl_tex, &tex_w, &tex_h ) || tex_w <= 0.0f || tex_h <= 0.0f ) {
        tls_active_frame->capture_valid = false;
        return false;
    }

    const SDL_Rect &src = binding.sprite->get_source_rect();
    const sprite_geometry_result &geom = command.geometry;
    sprite_25d entry;
    entry.atlas_gpu = gpu_tex;
    entry.dst_rect = {
        static_cast<float>( geom.destination.origin.x - tls_active_frame->origin_x ),
        static_cast<float>( geom.destination.origin.y - tls_active_frame->origin_y ),
        static_cast<float>( geom.destination.size.x ),
        static_cast<float>( geom.destination.size.y )
    };
    entry.uv_rect = {
        static_cast<float>( src.x ) / tex_w,
        static_cast<float>( src.y ) / tex_h,
        static_cast<float>( src.x + src.w ) / tex_w,
        static_cast<float>( src.y + src.h ) / tex_h
    };
    entry.color_mod = compute_color_mod( command, tls_hint );
    entry.angle_rad = static_cast<float>( geom.angle * PI_VAL / 180.0 );
    float flip_bits = 0.0f;
    if( geom.flip_horizontal ) {
        flip_bits += 1.0f;
    }
    if( geom.flip_vertical ) {
        flip_bits += 2.0f;
    }
    entry.flip_flags = flip_bits;
    entry.height_25d = std::clamp( static_cast<float>( tls_hint.height_3d ) / 64.0f, 0.0f, 1.0f );
    entry.material_flag = static_cast<float>( tls_hint.is_fg ? material_kind::entity
                          : material_kind::ground );
    entry.z_delta = tls_hint.z_delta;
    entry.tile_x = tls_hint.tile_x;
    entry.tile_y = tls_hint.tile_y;

    tls_active_frame->sprites.push_back( entry );
    height_3d += command.height_delta;
    return true;
}

} // namespace render25d

#endif // TILES
