#include "legacy_frontends/render3d/render3d_postprocess.h"

#if defined(TILES)

#include <algorithm>
#include <cmath>
#include <string>

#include "legacy_frontends/sdl/sdltiles.h"

namespace render3d::detail
{

namespace
{

float smooth01( const float value )
{
    const float t = std::clamp( value, 0.0f, 1.0f );
    return t * t * ( 3.0f - 2.0f * t );
}

} // namespace

void init_postprocess( SDL_Renderer *renderer, SDL_GPUDevice *device )
{
    g_ctx.tilt_shift_shader = cata_shader::shader::load_fragment( device, "tiltshift.frag", 1, 0 );
    if( g_ctx.tilt_shift_shader.is_valid() ) {
        g_ctx.tilt_shift_state = cata_shader::render_state::create( renderer,
                                 g_ctx.tilt_shift_shader );
    }
    if( !g_ctx.tilt_shift_state.is_valid() ) {
        write_status( "tilt-shift composite unavailable; using the normal composite" );
    }
}

void teardown_postprocess()
{
    g_ctx.tilt_shift_state = {};
    g_ctx.tilt_shift_shader = {};
}

bool composite_postprocess_texture( SDL_Renderer *renderer, SDL_Texture *color_tex_sdl,
                                  const SDL_FRect &dest )
{
    if( !g_ctx.tilt_shift_state.is_valid() ) {
        return SDL_RenderTexture( renderer, color_tex_sdl, nullptr, &dest );
    }
    if( !unbind_sprite_shader() ) {
        return false;
    }
    if( !SDL_SetGPURenderState( renderer, g_ctx.tilt_shift_state.get() ) ) {
        display_buffer_scope_signal_recovery_required();
        return false;
    }
    const bool rendered = SDL_RenderTexture( renderer, color_tex_sdl, nullptr, &dest );
    if( !SDL_SetGPURenderState( renderer, nullptr ) ) {
        display_buffer_scope_signal_recovery_required();
        return false;
    }
    return rendered;
}

bool build_compass_atlas( SDL_Renderer *renderer )
{
    constexpr int size = COMPASS_ATLAS_SIZE;
    constexpr float half = size * 0.5f;
    std::vector<Uint8> pixels( static_cast<size_t>( size ) * size * 4, 0 );
    for( int y = 0; y < size; ++y ) {
        const float ny = ( y + 0.5f - half ) / half;
        if( ny >= 0.0f ) {
            continue;
        }
        const float end_fade = smooth01( -ny / ( COMPASS_ARC_RADIUS_UV * 0.65f ) );
        for( int x = 0; x < size; ++x ) {
            const float nx = ( x + 0.5f - half ) / half;
            const float radius = std::hypot( nx, ny );
            const float radial = 1.0f - smooth01(
                                     ( std::abs( radius - COMPASS_ARC_RADIUS_UV ) - 0.015f ) / 0.045f );
            if( radial <= 0.0f ) {
                continue;
            }
            const size_t i = ( static_cast<size_t>( y ) * size + x ) * 4;
            pixels[i] = 110;
            pixels[i + 1] = 215;
            pixels[i + 2] = 255;
            pixels[i + 3] = static_cast<Uint8>( radial * end_fade * 0.9f * 255.0f );
        }
    }
    g_ctx.compass_tex = SDL_CreateTexture( renderer, SDL_PIXELFORMAT_RGBA32,
                                           SDL_TEXTUREACCESS_STATIC, size, size );
    if( !g_ctx.compass_tex ) {
        write_status( "compass atlas: texture creation failed: " + std::string( SDL_GetError() ) );
        return false;
    }
    if( !SDL_UpdateTexture( g_ctx.compass_tex, nullptr, pixels.data(), size * 4 ) ) {
        write_status( "compass atlas: texture upload failed: " + std::string( SDL_GetError() ) );
        SDL_DestroyTexture( g_ctx.compass_tex );
        g_ctx.compass_tex = nullptr;
        return false;
    }
    write_status( "compass atlas: built " + std::to_string( size ) + "x" + std::to_string( size ) );
    return true;
}

void push_world_compass( bucket_collector &collector, const tripoint_bub_ms &upos,
                         const tripoint_bub_ms &center, int &count )
{
    if( upos.z() != center.z() || !g_ctx.compass_tex || count + 2 > MAX_DRAW_INSTANCES ) {
        return;
    }
    const int cz = center.z();
    const float pcx = static_cast<float>( upos.x() - center.x() ) + 0.5f;
    const float pcy = static_cast<float>( upos.y() - center.y() ) + 0.5f;
    const float compass_z = ( upos.z() - cz ) * LEVEL_HEIGHT + COMPASS_WAIST_Z;
    sprite_info arc;
    arc.atlas = g_ctx.compass_tex;
    arc.u1 = 1.0f;
    arc.v1 = 1.0f;
    std::vector<float> &av = collector.for_mode( MODE_FLATQUAD_DECAL, arc.atlas );
    push_instance( av, pcx - COMPASS_QUAD_SIZE * 0.5f, pcy - COMPASS_QUAD_SIZE * 0.5f,
                   compass_z, COMPASS_QUAD_SIZE, COMPASS_QUAD_SIZE, 1.0f, arc,
                   1.0f, 1.0f, 1.0f, false, 0, false, -1.0f, false, 1.0f, false, true );
    ++count;
    sprite_info north;
    if( glyph_sprite( U'N', north ) ) {
        const float height = 0.45f;
        const float width = height * std::clamp( north.aspect, 0.5f, 2.0f );
        const float radius = COMPASS_QUAD_SIZE * 0.5f * COMPASS_ARC_RADIUS_UV;
        std::vector<float> &nv = collector.for_mode( MODE_BILLBOARD, north.atlas );
        push_instance( nv, pcx, pcy - radius, compass_z, width, height, 1.0f, north,
                       1.0f, 1.0f, 1.0f, false, 0, false, -1.0f, false, 1.0f, false, true );
        ++count;
    }
}

void mark_same_level_wall( std::vector<float> &out, const bool current_level )
{
    constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
    if( !g_same_level_only || !current_level || out.size() < stride ) {
        return;
    }
    out[out.size() - stride + 14] += 1024.0f;
}

} // namespace render3d::detail

#endif // TILES
