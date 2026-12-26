#version 450

layout(set = 2, binding = 0) uniform sampler2D u_lit;
layout(set = 2, binding = 1) uniform sampler2D u_bloom0;
layout(set = 2, binding = 2) uniform sampler2D u_bloom1;
layout(set = 2, binding = 3) uniform sampler2D u_bloom2;
layout(set = 2, binding = 4) uniform sampler2D u_bloom3;
layout(set = 2, binding = 5) uniform sampler2D u_bloom4;

layout(set = 3, binding = 0) uniform TonemapParams {
    float exposure;
    float bloom_strength;
    float vignette_strength;
    float gamma;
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

void main()
{
    vec3 lit = max( texture( u_lit, v_uv ).rgb, vec3( 0.0 ) );
    vec3 bloom = texture( u_bloom0, v_uv ).rgb * 0.32 +
                 texture( u_bloom1, v_uv ).rgb * 0.26 +
                 texture( u_bloom2, v_uv ).rgb * 0.20 +
                 texture( u_bloom3, v_uv ).rgb * 0.14 +
                 texture( u_bloom4, v_uv ).rgb * 0.08;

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
