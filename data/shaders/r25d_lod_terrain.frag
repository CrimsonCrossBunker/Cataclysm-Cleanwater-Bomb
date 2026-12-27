#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec4 v_color_mat;
layout(location = 2) in vec4 v_world_grid;
layout(location = 3) in vec2 v_abs_xz;

layout(location = 0) out vec4 out_albedo;
layout(location = 1) out vec4 out_emissive;
layout(location = 2) out vec4 out_gbuffer;
layout(location = 3) out vec4 out_world_pos;

float hash21( vec2 p )
{
    p = fract( p * vec2( 123.34, 456.21 ) );
    p += dot( p, p + 45.32 );
    return fract( p.x * p.y );
}

float value_noise( vec2 p )
{
    vec2 i = floor( p );
    vec2 f = fract( p );
    f = f * f * ( 3.0 - 2.0 * f );
    float a = hash21( i );
    float b = hash21( i + vec2( 1.0, 0.0 ) );
    float c = hash21( i + vec2( 0.0, 1.0 ) );
    float d = hash21( i + vec2( 1.0, 1.0 ) );
    return mix( mix( a, b, f.x ), mix( c, d, f.x ), f.y );
}

void main()
{
    vec3 col = v_color_mat.rgb;
    vec3 n = normalize( v_normal );
    bool is_water = v_color_mat.a > 0.84;
    if( !is_water ) {
        float n1 = value_noise( v_abs_xz * 0.14 );
        float n2 = value_noise( v_abs_xz * 0.55 );
        float n3 = value_noise( v_abs_xz * 1.85 );
        float grain = ( n1 * 0.45 + n2 * 0.35 + n3 * 0.20 - 0.5 ) * 0.26;
        col *= clamp( 1.0 + grain, 0.78, 1.22 );
        float nx = value_noise( v_abs_xz * 0.55 + vec2( 0.35, 0.0 ) ) -
                   value_noise( v_abs_xz * 0.55 - vec2( 0.35, 0.0 ) );
        float nz = value_noise( v_abs_xz * 0.55 + vec2( 0.0, 0.35 ) ) -
                   value_noise( v_abs_xz * 0.55 - vec2( 0.0, 0.35 ) );
        n = normalize( n + vec3( nx, 0.0, nz ) * 0.14 );
    }
    vec3 linear_rgb = pow( max( col, vec3( 0.0 ) ), vec3( 2.2 ) );
    out_albedo = vec4( linear_rgb, 1.0 );
    out_emissive = vec4( 0.0, 0.0, 0.0, 0.0 );
    out_gbuffer = vec4( n * 0.5 + 0.5, v_color_mat.a );
    out_world_pos = v_world_grid;
}
