#include "legacy_frontends/render3d/render3d_instances.h"

#if defined(TILES)

#include <algorithm>
#include <cmath>

namespace render3d::detail
{

std::array<float, 4> emission_from_light( const float emitted,
        const light_color_rgb &light_color )
{
    if( emitted <= 0.0f ) {
        return {};
    }
    const float gain = 3.0f * ( 1.0f - std::exp( -0.12f * emitted ) );
    const bool has_color = light_color.r > 0.0f || light_color.g > 0.0f || light_color.b > 0.0f;
    const light_color_rgb color = has_color
                                  ? light_color : light_color_rgb{ 1.0f, 0.82f, 0.6f };
    return { gain *std::clamp( color.r, 0.0f, 1.0f ),
             gain *std::clamp( color.g, 0.0f, 1.0f ),
             gain *std::clamp( color.b, 0.0f, 1.0f ), 1.0f };
}

void push_instance( instance_sink out, const float dx, const float dy,
                    const float z, const float sx, const float sy, const float sz,
                    const sprite_info &spr, const float r, const float g, const float b,
                    const bool no_discard, const int rota4,
                    const bool side_strip, const float pad_value,
                    const bool ghost, const float saturation,
                    const bool memory, const bool soft_alpha,
                    const bool edge_skirt, const int creature_relation,
                    const std::array<float, 4> &emission, const bool water,
                    const bool shadow_only, const float flat_angle_rad )
{
    if( water ) {
        ++g_water_instances;
    }
    out.data[0] = dx;
    out.data[1] = dy;
    out.data[2] = z;
    out.data[3] = sx;
    out.data[4] = sy;
    out.data[5] = sz;
    out.data[6] = spr.u0;
    out.data[7] = spr.v0;
    out.data[8] = spr.u1;
    out.data[9] = spr.v1;
    out.data[10] = r;
    out.data[11] = g;
    out.data[12] = b;
    // color alpha carries the tile light's saturation (1 = full color,
    // 0 = grayscale), matching 2D's lit shader low-light drain
    out.data[13] = saturation;
    // bit0: textured, bit1: no alpha cutout (ground layer),
    // bit2-3: top-face uv quarter turns, bit4: side faces sample the
    // horizontal strip at pad (the sprite's opaque bottom edge),
    // bit5: ghost — dithered 50% transparency (levels above an indoor column),
    // bit6: memory — map-memory look, unlit (2D leaves remembered tiles
    // unlit and recolors them through the MEMORY_MAP_MODE preset),
    // bit7: soft alpha — dithered translucency proportional to the sampled
    // alpha, for field sprites whose semi-transparent pixels 2D would blend
    // bit8: silhouette side — transpose linequad UV so the run follows sprite v
    // while sampling a fixed sprite-u edge column (independent of world rotation)
    // bit9: distant structural LOD — terrain3d stores a composite-only mask in
    // the offscreen alpha channel so tilt-shift never blurs detailed terrain
    // bit10: same-level wall — solid lower third, dithered fade, transparent top
    // bit11-13: hostile / neutral / friendly creature outline for the composite
    // bit14: water top surface, exported through the emissive target's alpha
    // bit15: shadow-only geometry, hidden from color and camera-depth passes
    // bit16: light-transmitting structure, visible everywhere except shadow depth
    // bit17: light-transmitting door/window opening, used as a sun-portal source
    // bit18: terrain-height deformation, bit19: cursor overlay excluded from occlusion holes
    // bit20: sprite alpha is visible opacity, drawn in the transparent pass
    // bit21: vertex RGB is part of the source color (glyph fallback)
    // pad: translucent billboard opacity, side-strip v, or the run direction for
    // MODE_LINEQUAD (0 = E-W). Flat decals instead pass flat_angle_rad (radians
    // about the quad centre) through the same slot; every other quad leaves it
    // 0 = axis aligned.
    out.data[14] = ( spr.atlas ? 1.0f : 0.0f ) + ( no_discard ? 2.0f : 0.0f ) +
                   static_cast<float>( ( rota4 & 3 ) << 2 ) + ( side_strip ? 16.0f : 0.0f ) +
                   ( ghost ? 32.0f : 0.0f ) + ( memory ? 64.0f : 0.0f ) +
                   ( soft_alpha ? 128.0f : 0.0f ) + ( edge_skirt ? 256.0f : 0.0f ) +
                   static_cast<float>( creature_relation ) + ( water ? WATER_FLAG : 0 ) +
                   ( shadow_only || g_shadow_only_gather ? SHADOW_ONLY_FLAG : 0 ) +
                   ( spr.translucent ? static_cast<float>( INST_FLAG_TRANSLUCENT ) : 0.0f ) +
                   ( spr.vertex_color_is_source ? static_cast<float>( INST_FLAG_SOURCE_RGB ) : 0.0f );
    out.data[15] = flat_angle_rad != 0.0f ? flat_angle_rad
                   : pad_value >= 0.0f ? pad_value
                   : spr.translucent ? spr.opacity
                   : ( side_strip ? spr.v1 - 0.02f * ( spr.v1 - spr.v0 ) : 0.0f );
    out.data[16] = emission[0];
    out.data[17] = emission[1];
    out.data[18] = emission[2];
    out.data[19] = emission[3];
    out.data[20] = std::isnan( g_emit_logical_z ) ? z : g_emit_logical_z;
}

void mark_cursor( std::vector<float> &out )
{
    constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
    if( out.size() >= stride ) {
        out[out.size() - stride + 14] += static_cast<float>( CURSOR_FLAG );
    }
}

void mark_terrain_height( std::vector<float> &out )
{
    constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
    if( out.size() >= stride ) {
        out[out.size() - stride + 14] += static_cast<float>( TERRAIN_HEIGHT_FLAG );
        ++g_profile.height_instances;
    }
}

void mark_water_surface( std::vector<float> &out )
{
    constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
    if( out.size() >= stride ) {
        out[out.size() - stride + 14] += static_cast<float>( WATER_FLAG );
        ++g_water_instances;
    }
}

void mark_same_level_wall( std::vector<float> &out, const bool current_level,
                           const terrain_class &tc )
{
    constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
    if( !g_same_level_only || !current_level || !tc.building_wall_assembly ||
        out.size() < stride ) {
        return;
    }
    // Keep full-height geometry. The fragment shader fades the wall assembly
    // from a solid lower third to a fully transparent upper half.
    out[out.size() - stride + 14] += 1024.0f;
}

void mark_sun_transparent( std::vector<float> &out, const bool transmits_sun,
                           const bool sun_portal )
{
    constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
    if( !transmits_sun || out.size() < stride ) {
        return;
    }
    out[out.size() - stride + 14] += static_cast<float>( SUN_TRANSPARENT_FLAG );
    if( sun_portal ) {
        out[out.size() - stride + 14] += static_cast<float>( SUN_PORTAL_FLAG );
    }
}

void push_lod_instance( instance_sink out, const float dx, const float dy,
                        const float z, const float sx, const float sy, const float sz,
                        const sprite_info &spr, const float r, const float g, const float b,
                        const bool no_discard, const int rota4 )
{
    push_instance( out, dx, dy, z, sx, sy, sz, spr, r, g, b, no_discard, rota4 );
    out.data[14] += 512.0f;
}


namespace
{

void inverse_rot_point( const int rot, const float u, const float v, float &x, float &y )
{
    if( rot == 1 ) {
        x = 1.0f - v;
        y = u;
    } else if( rot == 2 ) {
        x = 1.0f - u;
        y = 1.0f - v;
    } else if( rot == 3 ) {
        x = v;
        y = 1.0f - u;
    } else {
        x = u;
        y = v;
    }
}

void inverse_rot_direction( const int rot, const float u, const float v, float &x, float &y )
{
    if( rot == 1 ) {
        x = -v;
        y = u;
    } else if( rot == 2 ) {
        x = -u;
        y = -v;
    } else if( rot == 3 ) {
        x = v;
        y = -u;
    } else {
        x = u;
        y = v;
    }
}

struct utility_edge_ctx {
    std::vector<float> &side_out;
    float dx;
    float dy;
    float side_base;
    float side_height;
    const sprite_info &spr;
    float r;
    float g;
    float b;
    int rot;
    bool ghost;
    float saturation;
    bool memory;
    int &emitted;
};

void emit_utility_edge( const utility_edge_ctx &ctx, const float lo, const float hi,
                        const float fixed, const float uv_lo, const float uv_hi,
                        const float uv_fixed, const bool along_x )
{
    if( hi <= lo ) {
        return;
    }
    sprite_info edge = ctx.spr;
    const auto atlas_u = [&]( const float u ) {
        return ctx.spr.u0 + u * ( ctx.spr.u1 - ctx.spr.u0 );
    };
    const auto atlas_v = [&]( const float v ) {
        return ctx.spr.v0 + v * ( ctx.spr.v1 - ctx.spr.v0 );
    };
    if( along_x ) {
        edge.u0 = atlas_u( uv_lo );
        edge.u1 = atlas_u( uv_hi );
        edge.v0 = edge.v1 = atlas_v( uv_fixed );
    } else {
        edge.u0 = edge.u1 = atlas_u( uv_fixed );
        edge.v0 = atlas_v( uv_lo );
        edge.v1 = atlas_v( uv_hi );
    }
    const float cx = along_x ? ( lo + hi ) * 0.5f : fixed;
    const float cy = along_x ? fixed : ( lo + hi ) * 0.5f;
    float wx = 0.0f;
    float wy = 0.0f;
    float dirx = 0.0f;
    float diry = 0.0f;
    inverse_rot_point( ctx.rot, cx, cy, wx, wy );
    inverse_rot_direction( ctx.rot, along_x ? 1.0f : 0.0f, along_x ? 0.0f : 1.0f, dirx, diry );
    const float run_pad = std::abs( diry ) > 0.5f ? 1.0f : 0.0f;
    const bool reversed = run_pad == 0 ? dirx < 0.0f : diry < 0.0f;
    if( reversed ) {
        if( along_x ) {
            std::swap( edge.u0, edge.u1 );
        } else {
            std::swap( edge.v0, edge.v1 );
        }
    }
    push_instance( ctx.side_out, ctx.dx + wx, ctx.dy + wy, ctx.side_base, hi - lo,
                   ctx.side_height, 1.0f, edge, ctx.r, ctx.g, ctx.b, false, 0, false, run_pad,
                   ctx.ghost, ctx.saturation, ctx.memory, false, !along_x );
    ++ctx.emitted;
}

void emit_utility_edge_runs( const utility_edge_ctx &ctx, const std::vector<int> &edges,
                             const int span, const int cross, const float fixed_bias,
                             const bool along_x )
{
    for( int i = 0; i < span; ) {
        const int edge = edges[i];
        if( edge < 0 ) {
            ++i;
            continue;
        }
        const int begin = i;
        int end = begin + 1;
        while( end < span && edges[end] == edge ) {
            ++end;
        }
        emit_utility_edge( ctx, begin / static_cast<float>( span ),
                           end / static_cast<float>( span ),
                           ( edge + fixed_bias ) / static_cast<float>( cross ),
                           ( begin + 0.5f ) / span, ( end - 0.5f ) / span,
                           ( edge + 0.5f ) / cross, along_x );
        i = end;
    }
}

} // namespace

int push_utility_shell( std::vector<float> &top_out, std::vector<float> &side_out,
                        const float dx, const float dy, const float wz,
                        const sprite_info &spr, const float r, const float g, const float b,
                        const int rota4, const bool ghost, const float saturation,
                        const bool memory, const std::array<float, 4> &emission )
{
    push_instance( top_out, dx, dy, wz + FLAT_UTILITY_Z, 1.0f, 1.0f, 1.0f, spr,
                   r, g, b, false, rota4, false, -1.0f, ghost, saturation, memory,
                   false, false, 0, emission );
    int emitted = 1;
    const int w = std::max( spr.px_w, 1 );
    const int h = std::max( spr.px_h, 1 );
    sprite_alpha_profile fallback;
    const sprite_alpha_profile *profile = spr.alpha_profile.get();
    if( profile == nullptr || static_cast<int>( profile->top.size() ) < w ||
        static_cast<int>( profile->bottom.size() ) < w ||
        static_cast<int>( profile->left.size() ) < h ||
        static_cast<int>( profile->right.size() ) < h ) {
        fallback.top.assign( w, 0 );
        fallback.bottom.assign( w, h - 1 );
        fallback.left.assign( h, 0 );
        fallback.right.assign( h, w - 1 );
        profile = &fallback;
    }
    const utility_edge_ctx ctx{
        side_out, dx, dy, wz - 0.001f, FLAT_UTILITY_Z + 0.001f,
        spr, r, g, b, rota4 & 3, ghost, saturation, memory, emitted
    };
    emit_utility_edge_runs( ctx, profile->top, w, h, 0.0f, true );
    emit_utility_edge_runs( ctx, profile->bottom, w, h, 1.0f, true );
    emit_utility_edge_runs( ctx, profile->left, h, w, 0.0f, false );
    emit_utility_edge_runs( ctx, profile->right, h, w, 1.0f, false );
    return emitted;
}

} // namespace render3d::detail

#endif // TILES
