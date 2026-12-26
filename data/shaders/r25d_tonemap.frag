#version 450

layout(set = 2, binding = 0) uniform sampler2D u_albedo;
layout(set = 2, binding = 1) uniform sampler2D u_emissive;

layout(set = 3, binding = 0) uniform TonemapParams {
    float exposure;
    float vignette_strength;
    float gamma;
    float pad;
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
    vec3 albedo = max( texture( u_albedo, v_uv ).rgb, vec3( 0.0 ) );
    vec3 emissive = max( texture( u_emissive, v_uv ).rgb, vec3( 0.0 ) );
    vec3 hdr = ( albedo + emissive ) * max( exposure, 0.01 );

    // Blend subtle ACES filmic rolloff with linear passthrough below white so
    // crisp pixel-art midtones retain their intended colors while HDR bloom
    // sources compress smoothly.
    vec3 aces = gentle_aces( hdr * 0.92 );
    vec3 base = clamp( hdr, 0.0, 1.0 );
    float luma = dot( hdr, vec3( 0.2126, 0.7152, 0.0722 ) );
    float knee = smoothstep( 0.65, 1.5, luma );
    vec3 mapped = mix( base, aces, knee );

    vec2 centered = v_uv * 2.0 - 1.0;
    float dist_sq = dot( centered, centered );
    float vig = 1.0 - clamp( dist_sq * vignette_strength, 0.0, 0.45 );
    mapped *= vig;

    float inv_gamma = 1.0 / max( gamma, 0.1 );
    vec3 srgb = pow( clamp( mapped, 0.0, 1.0 ), vec3( inv_gamma ) );
    out_color = vec4( srgb, 1.0 );
}
