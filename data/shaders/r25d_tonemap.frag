#version 450

layout(set = 2, binding = 0) uniform sampler2D u_lit;
layout(set = 2, binding = 1) uniform sampler2D u_bloom0;
layout(set = 2, binding = 2) uniform sampler2D u_bloom1;
layout(set = 2, binding = 3) uniform sampler2D u_bloom2;
layout(set = 2, binding = 4) uniform sampler2D u_bloom3;
layout(set = 2, binding = 5) uniform sampler2D u_bloom4;
layout(set = 2, binding = 6) uniform sampler2D u_world_pos;

layout(set = 3, binding = 0) uniform TonemapParams {
    vec4 tone_params; // x=exposure, y=bloom_strength, z=vignette_strength, w=gamma
    vec4 dof_params;  // x=dof_strength, y=focus_depth, z=inv_vp_w, w=inv_vp_h
};

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

vec3 gentle_aces( vec3 x )
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp( ( x * ( a * x + b ) ) / ( x * ( c * x + d ) + e ), 0.0, 1.0 );
}

vec3 sample_tilt_shift( vec2 uv )
{
    vec3 center = max( texture( u_lit, uv ).rgb, vec3( 0.0 ) );
    if( dof_params.x <= 0.01 ) {
        return center;
    }
    float edge = max( smoothstep( 0.24, 0.0, uv.y ), smoothstep( 0.80, 1.0, uv.y ) );
    float w_depth = texture( u_world_pos, uv ).w;
    float d_blur = w_depth > 0.001
        ? clamp( abs( w_depth - dof_params.y ) / max( dof_params.y * 0.38, 1.0 ) - 0.25, 0.0, 1.0 )
        : edge;
    float radius_px = clamp( max( edge * 0.85, d_blur * 0.75 ) * dof_params.x * 3.2, 0.0, 3.6 );
    if( radius_px <= 0.25 ) {
        return center;
    }
    const vec2 offsets[8] = vec2[8](
        vec2( 1.0, 0.0 ), vec2( -1.0, 0.0 ),
        vec2( 0.0, 1.0 ), vec2( 0.0, -1.0 ),
        vec2( 0.707, 0.707 ), vec2( -0.707, 0.707 ),
        vec2( 0.707, -0.707 ), vec2( -0.707, -0.707 )
    );
    vec2 step_uv = radius_px * dof_params.zw;
    vec3 sum = center * 2.0;
    for( int i = 0; i < 8; ++i ) {
        sum += max( texture( u_lit, clamp( uv + offsets[i] * step_uv, vec2( 0.0 ), vec2( 1.0 ) ) ).rgb,
                    vec3( 0.0 ) );
    }
    return sum * 0.1;
}

void main()
{
    vec3 lit = sample_tilt_shift( v_uv );
    vec3 bloom = texture( u_bloom0, v_uv ).rgb * 0.32 +
                 texture( u_bloom1, v_uv ).rgb * 0.26 +
                 texture( u_bloom2, v_uv ).rgb * 0.20 +
                 texture( u_bloom3, v_uv ).rgb * 0.14 +
                 texture( u_bloom4, v_uv ).rgb * 0.08;

    float exposure = tone_params.x;
    float bloom_strength = tone_params.y;
    float vignette_strength = tone_params.z;
    float gamma = tone_params.w;

    vec3 hdr = ( lit + max( bloom, vec3( 0.0 ) ) * max( bloom_strength, 0.0 ) ) *
               max( exposure, 0.01 );

    vec3 aces = gentle_aces( hdr * 0.92 );
    vec3 base = clamp( hdr, 0.0, 1.0 );
    float luma = dot( hdr, vec3( 0.2126, 0.7152, 0.0722 ) );
    float knee = smoothstep( 0.55, 1.45, luma );
    vec3 mapped = mix( base, aces, knee );

    // Gentle cool-shadow / warm-highlight filmic grading.
    float mapped_luma = dot( mapped, vec3( 0.2126, 0.7152, 0.0722 ) );
    vec3 cool_tint = vec3( 0.94, 0.98, 1.07 );
    vec3 warm_tint = vec3( 1.06, 1.01, 0.93 );
    mapped *= mix( cool_tint, warm_tint, smoothstep( 0.18, 0.78, mapped_luma ) );
    float graded_luma = dot( mapped, vec3( 0.2126, 0.7152, 0.0722 ) );
    mapped = mix( vec3( graded_luma ), mapped, 1.08 );

    vec2 centered = v_uv * 2.0 - 1.0;
    float dist_sq = dot( centered, centered );
    float vig = 1.0 - clamp( dist_sq * vignette_strength, 0.0, 0.45 );
    mapped *= vig;

    float inv_gamma = 1.0 / max( gamma, 0.1 );
    vec3 srgb = pow( clamp( mapped, 0.0, 1.0 ), vec3( inv_gamma ) );
    out_color = vec4( srgb, 1.0 );
}
