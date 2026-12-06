// Experimental 3D terrain renderer: tileset atlas sampling with alpha cutout,
// plus a screen-door occlusion mask hiding geometry between camera and player.
// SDL GPU fragment samplers live in set 2, fragment uniform buffers in set 3.

#version 450
#extension GL_GOOGLE_include_directive : require

#include "memory_presets.glsl"
#include "nightvision_presets.glsl"

layout(set = 2, binding = 0) uniform sampler2D atlas_tex;

layout(set = 3, binding = 0) uniform FragUBO {
    vec4 eye_pos;      // xyz = camera position (scene coords)
    vec4 player_pos;   // xyz = player position (scene coords)
    vec4 cam_right;    // xyz = camera right basis (screen-horizontal)
    vec4 cam_up;       // xyz = camera up basis (screen-vertical)
    vec4 mask_params;  // x = inner radius along cam_right, y = inner radius along
                       // cam_up, z = player's ground plane z, w = mask enabled
    vec4 memory_params; // x = named memory preset 0..3, y = 1 for the custom mixer
    vec4 memory_dark;   // rgb = custom dark color, w = gamma
    vec4 memory_light;  // rgb = custom light color
    vec4 nv_params;     // x = 1 in a night vision frame (v_color.a then carries
                        // the tile light), y = night floor, z = overexpose start
    vec4 cursor_params; // xy = cursor in top-left screen UV, z = mask enabled
    vec4 effect_params; // xy = cursor ellipse radii, z = inverse wall height
};

layout(location = 0) in vec4 v_color;
layout(location = 1) in vec2 v_uv;
layout(location = 2) in float v_flags;
layout(location = 3) in float v_shade;
layout(location = 4) in vec3 v_world;
layout(location = 5) in vec2 v_screen;
layout(location = 6) in float v_opacity;

layout(location = 0) out vec4 out_color;

void main()
{
    int flags = int( v_flags + 0.5 );
    const bool same_level_wall = ( flags & 1024 ) != 0;
    const bool mask_candidate = mask_params.w > 0.5 && !same_level_wall &&
                                v_world.z > mask_params.z + 0.15;
    // Most fragments do not use screen-door transparency. Avoid evaluating a
    // sine hash unless this fragment can actually enter a dithered branch.
    float hash = 0.0;
    if( same_level_wall || mask_candidate || ( flags & ( 32 | 128 ) ) != 0 ) {
        hash = fract( sin( dot( gl_FragCoord.xy,
                                vec2( 12.9898, 78.233 ) ) ) * 43758.5453 );
    }

    // Same-level walls keep their full geometry, but only the lower third is
    // solid. A stable dither fades the next sixth; the entire upper half is gone.
    if( same_level_wall ) {
        float wall_h = clamp( v_world.z * effect_params.z, 0.0, 1.0 );
        if( wall_h >= 0.5 ) {
            discard;
        }
        float hide = smoothstep( 1.0 / 3.0, 0.5, wall_h );
        if( hash < hide ) {
            discard;
        }
    }

    // camera->player occlusion mask: hide geometry near the eye-to-player
    // segment so walls and roofs never block the player. the cross-section is
    // an ellipse aligned with the screen (wider than tall), the edge band is
    // softened with a screen-door dither instead of alpha blending (no sorting
    // needed). only fragments above the player's own floor are masked, so the
    // ground the player stands on stays put
    if( mask_candidate ) {
        vec3 pa = v_world - eye_pos.xyz;
        vec3 ba = player_pos.xyz - eye_pos.xyz;
        float t_raw = dot( pa, ba ) / max( dot( ba, ba ), 1e-6 );
        float t = clamp( t_raw, 0.0, 1.0 );
        vec3 off = pa - ba * t;
        // offset from the axis in screen-aligned coordinates, normalized by the
        // ellipse radii: de <= 1 fully hidden, >= 1.5 fully visible
        float er = dot( off, cam_right.xyz ) / mask_params.x;
        float eu = dot( off, cam_up.xyz ) / mask_params.y;
        float de = sqrt( er * er + eu * eu );
        // also fade out past the player along the axis: the wall the player is
        // FACING (beyond them from the camera) must stay readable
        float hide = ( 1.0 - smoothstep( 1.0, 1.5, de ) ) *
                     ( 1.0 - smoothstep( 0.9, 1.1, t_raw ) );
        if( hash < hide ) {
            discard;
        }
    }

    // cursor-centered occlusion hole: independent of the eye->player mask,
    // with the same screen-door edge and the same eligible geometry/height gate
    if( cursor_params.z > 0.5 && mask_candidate ) {
        vec2 cursor_delta = ( v_screen - cursor_params.xy ) / effect_params.xy;
        float hide = 1.0 - smoothstep( 1.0, 1.5, length( cursor_delta ) );
        if( hash < hide ) {
            discard;
        }
    }

    // ghost (bit5): dithered 50% transparency for the levels above an indoor
    // column the player can see into — the roof stays perceptible but the
    // interior shows through
    if( ( flags & 32 ) != 0 && hash > 0.5 ) {
        discard;
    }

    bool textured = ( flags & 1 ) != 0;
    bool no_discard = ( flags & 2 ) != 0;
    bool translucent = ( flags & 16384 ) != 0;
    // Alpha is an internal composite mask, not visible transparency. Distant
    // structural LOD and creature relations use distinct, exactly representable
    // values in the R8 offscreen target; the composite restores full opacity.
    float composite_alpha = 1.0;
    if( ( flags & 512 ) != 0 ) {
        composite_alpha = 0.0;
    } else if( ( flags & 2048 ) != 0 ) {
        composite_alpha = 0.25;
    } else if( ( flags & 4096 ) != 0 ) {
        composite_alpha = 0.5;
    } else if( ( flags & 8192 ) != 0 ) {
        composite_alpha = 0.75;
    }
    vec4 sampled = vec4( 1.0, 1.0, 1.0, v_opacity );
    if( textured ) {
        sampled = texture( atlas_tex, v_uv );
        sampled.a *= v_opacity;
        if( !no_discard && !translucent && sampled.a < 0.1 ) {
            discard;
        }
        // field layers: bit7 (128) renders translucent pixels as a screen-door
        // dither proportional to their alpha (the same trick as ghost), so
        // smoke, fire and blood edges read as translucent without blending
        if( ( flags & 128 ) != 0 && sampled.a < 0.9 && hash > sampled.a ) {
            discard;
        }
    }
    if( translucent ) {
        if( sampled.a <= 0.0 ) {
            discard;
        }
        // The translucent pipeline writes only RGB; alpha is its blend weight.
        composite_alpha = sampled.a;
    }
    vec3 rgb = v_color.rgb * sampled.rgb;
    // remembered terrain (bit6): 2D draws the map-memory overlay unlit, colored
    // by MEMORY_MAP_MODE (a named preset or the custom RGB/gamma mixer), so the
    // normal light tone and face shading do not apply
    if( ( flags & 64 ) != 0 ) {
        vec3 mem = memory_params.y > 0.5
                   ? memory_mixer( rgb, memory_dark.rgb, memory_light.rgb, memory_dark.w )
                   : memory_preset( int( memory_params.x + 0.5 ), rgb );
        out_color = vec4( mem, composite_alpha );
        return;
    }
    // night vision goggles (NV_GREEN_TOGGLE): 2D's reference_night_rgb. the
    // sprite color goes through the green ramp, dimmed by the tile light and
    // handing over to the overexposed look past the light threshold; the sun
    // face shade still shapes the surface. v_color.a carries the tile light in
    // an NV frame instead of the saturation
    if( nv_params.x > 0.5 ) {
        vec3 base = textured && ( flags & 32768 ) == 0 ? sampled.rgb : rgb;
        float light = clamp( v_color.a, 0.0, 1.0 );
        float av = ( base.r + base.g + base.b ) / 3.0;
        float night = min( av * ( av * 0.75 + 64.0 / 255.0 ) + 16.0 / 255.0, 1.0 );
        float over = min( 64.0 / 255.0 + av * ( av * 0.25 + 192.0 / 255.0 ), 1.0 );
        vec3 dim = nightvision_green( night * mix( nv_params.y, 1.0, light ) );
        vec3 nv = mix( dim, nightvision_green( over ),
                       smoothstep( nv_params.z, 1.0, light ) );
        out_color = vec4( nv * v_shade, composite_alpha );
        return;
    }
    // low light drains color, as 2D's lit shader does; v_color.a carries the
    // tile light's saturation (1 = full color, 0 = grayscale)
    float gray = ( rgb.r + rgb.g + rgb.b ) / 3.0;
    rgb = mix( vec3( gray ), rgb, v_color.a );
    out_color = vec4( rgb * v_shade, composite_alpha );
}
