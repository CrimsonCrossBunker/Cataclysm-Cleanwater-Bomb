#version 450

layout(set = 2, binding = 0) uniform sampler2D u_lit;
layout(set = 2, binding = 1) uniform sampler2D u_gbuffer;
layout(set = 2, binding = 2) uniform sampler2D u_tile_grid;
layout(set = 2, binding = 3) uniform sampler2D u_world_pos;

layout(set = 3, binding = 0) uniform WaterParams {
    vec4 viewport_and_tile;
    vec4 grid_bounds;
    vec4 env_params;
    vec4 sun_dir_and_color;
};

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_scene;

float hash21( vec2 p )
{
    p = fract( p * vec2( 234.34, 435.345 ) );
    p += dot( p, p + 34.23 );
    return fract( p.x * p.y );
}

vec2 water_wave_offset( vec2 tile_pos, float t )
{
    float w1 = sin( tile_pos.x * 3.1 + tile_pos.y * 2.2 + t * 1.9 );
    float w2 = cos( tile_pos.x * 2.4 - tile_pos.y * 3.6 + t * 1.5 );
    float w3 = sin( tile_pos.x * 5.7 + tile_pos.y * 4.3 - t * 2.6 );
    return vec2( w1 * 0.45 + w3 * 0.20, w2 * 0.45 - w3 * 0.20 );
}

float rain_ripple_ring( vec2 tile_pos, float t, float scale, float seed )
{
    vec2 cell_id = floor( tile_pos * scale );
    vec2 local = fract( tile_pos * scale ) - vec2( 0.5 );
    float rnd = hash21( cell_id + vec2( seed, seed * 1.7 ) );
    float phase = fract( t * 0.95 + rnd );
    vec2 center = ( vec2( hash21( cell_id + rnd ), hash21( cell_id - rnd ) ) - vec2( 0.5 ) ) * 0.42;
    float d = length( local - center );
    float ring_r = phase * 0.48;
    float ring = exp( -pow( ( d - ring_r ) / 0.045, 2.0 ) );
    return ring * ( 1.0 - phase ) * smoothstep( 0.0, 0.08, phase );
}

void main()
{
    vec4 base = texture( u_lit, v_uv );
    float enable_water = env_params.w;
    if( enable_water < 0.5 ) {
        out_scene = base;
        return;
    }

    vec4 gbuf = texture( u_gbuffer, v_uv );
    vec4 wpos = texture( u_world_pos, v_uv );
    if( wpos.w <= 0.001 ) {
        out_scene = base;
        return;
    }
    vec2 tile_coord = wpos.xy;
    float t = env_params.x;
    float rain = env_params.y;
    float daylight = env_params.z;

    if( abs( gbuf.a - 0.86 ) < 0.03 ) {
        vec2 wave = water_wave_offset( tile_coord * 0.45, t );
        float spec = pow( clamp( 0.5 + 0.5 * ( wave.x * sun_dir_and_color.x +
                                               wave.y * sun_dir_and_color.y ), 0.0, 1.0 ), 5.0 );
        vec3 sky_tint = mix( vec3( 0.04, 0.08, 0.14 ), vec3( 0.28, 0.42, 0.58 ), daylight );
        vec3 col = mix( base.rgb, sky_tint, 0.18 ) +
                   vec3( sun_dir_and_color.z, sun_dir_and_color.w, mix( 0.45, 0.85, daylight ) ) *
                   spec * mix( 0.03, 0.14, daylight );
        out_scene = vec4( max( col, vec3( 0.0 ) ), base.a );
        return;
    }

    vec2 grid_sz = max( grid_bounds.zw, vec2( 1.0 ) );
    vec2 grid_uv = clamp( ( tile_coord + vec2( 0.5 ) ) / grid_sz, vec2( 0.0 ), vec2( 1.0 ) );
    vec4 cell = texture( u_tile_grid, grid_uv );
    float outdoors = cell.g;

    bool is_water = ( abs( gbuf.a - 0.50 ) < 0.12 ) || ( cell.b > 0.35 && gbuf.a < 0.15 );
    if( !is_water ) {
        // Subtle wet puddle sheen and faint raindrop rings on dry outdoor ground.
        if( rain > 0.05 && outdoors > 0.5 && gbuf.a < 0.15 ) {
            float puddle = smoothstep( 0.55, 0.90,
                                       sin( tile_coord.x * 1.1 ) * cos( tile_coord.y * 0.9 ) * 0.5 + 0.5 );
            float ring = rain_ripple_ring( tile_coord, t, 2.0, 7.1 );
            float sheen = ( 0.04 + ring * 0.08 ) * rain * puddle;
            vec3 sky_tint = mix( vec3( 0.18, 0.24, 0.36 ), vec3( 0.60, 0.68, 0.80 ), daylight );
            out_scene = vec4( base.rgb + sky_tint * sheen, base.a );
            return;
        }
        out_scene = base;
        return;
    }

    vec2 wave = water_wave_offset( tile_coord, t );
    float frac_y = fract( tile_coord.y );
    vec2 refl_uv = vec2(
                       clamp( v_uv.x + wave.x * 0.004, 0.001, 0.999 ),
                       clamp( v_uv.y - ( 0.04 + frac_y * 0.08 ) + wave.y * 0.005, 0.001, 0.999 ) );
    vec3 refl = max( texture( u_lit, refl_uv ).rgb, vec3( 0.0 ) );

    vec3 deep_tint = mix( vec3( 0.04, 0.08, 0.15 ), vec3( 0.10, 0.22, 0.34 ), daylight );
    float fresnel = clamp( 0.22 + ( 1.0 - frac_y ) * 0.24, 0.20, 0.46 );
    vec3 col = mix( base.rgb * 0.88 + deep_tint * 0.25, refl * 0.92 + deep_tint * 0.18, fresnel );

    // Crisp sunlight/moonlight shimmer crests.
    float spec = pow( clamp( 0.5 + 0.5 * ( wave.x * sun_dir_and_color.x + wave.y * sun_dir_and_color.y ),
                             0.0, 1.0 ), 6.0 );
    col += vec3( sun_dir_and_color.z, sun_dir_and_color.w, mix( 0.45, 0.85, daylight ) ) *
           spec * mix( 0.05, 0.18, daylight ) * outdoors;

    // Animated raindrop ripple rings across outdoor water surfaces.
    if( rain > 0.01 && outdoors > 0.5 ) {
        float r0 = rain_ripple_ring( tile_coord, t, 1.6, 1.3 );
        float r1 = rain_ripple_ring( tile_coord, t * 1.15, 2.3, 4.7 );
        float r2 = rain_ripple_ring( tile_coord, t * 0.88, 3.1, 9.2 );
        float ripple = clamp( r0 + r1 * 0.8 + r2 * 0.6, 0.0, 1.4 );
        col += vec3( 0.55, 0.68, 0.82 ) * ripple * rain * mix( 0.16, 0.34, daylight );
    }

    out_scene = vec4( max( col, vec3( 0.0 ) ), base.a );
}
