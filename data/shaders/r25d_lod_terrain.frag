#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec4 v_color_mat;
layout(location = 2) in vec4 v_world_grid;
layout(location = 3) in vec4 v_abs_meta;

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

float fbm2( vec2 p )
{
    float s = value_noise( p ) * 0.62;
    s += value_noise( p * 2.13 + vec2( 7.1, 3.7 ) ) * 0.38;
    return s;
}

void main()
{
    vec2 p = v_abs_meta.xy;
    float elev_m = v_abs_meta.z;
    float t_sec = v_abs_meta.w;
    float view_d = max( v_world_grid.w, 1.0 );
    vec3 n = normalize( v_normal );
    vec3 col = v_color_mat.rgb;

    if( v_color_mat.a > 0.84 ) {
        float w1 = value_noise( p * 0.22 + vec2( t_sec * 0.6, t_sec * 0.35 ) );
        float w2 = value_noise( p * 0.55 - vec2( t_sec * 0.9, -t_sec * 0.45 ) );
        float wx = value_noise( p * 0.22 + vec2( 0.4 + t_sec * 0.6, t_sec * 0.35 ) ) - w1;
        float wz = value_noise( p * 0.55 + vec2( -t_sec * 0.9, 0.4 + t_sec * 0.45 ) ) - w2;
        col = mix( col * 0.82, col * 1.18, clamp( w1 * 0.6 + w2 * 0.4, 0.0, 1.0 ) );
        n = normalize( n + vec3( wx, 0.0, wz ) * 0.16 );
    } else {
        float f_macro = fbm2( p * 0.0045 );
        float f_mid = fbm2( p * 0.018 + vec2( f_macro * 1.4, -f_macro * 1.1 ) );
        float f_med = value_noise( p * 0.075 );
        float f_fine = value_noise( p * 0.32 );
        float micro_w = smoothstep( 900.0, 140.0, view_d );
        float f_micro = mix( 0.5, value_noise( p * 1.35 ), micro_w );

        float slope = 1.0 - clamp( n.y, 0.0, 1.0 );

        // Rich pine/moss canopy dapple on vegetated & forested land
        float veg_factor = ( v_color_mat.a < 0.81 ) ? 1.0 : 0.55;
        float canopy = clamp( ( f_mid * 0.5 + f_med * 0.32 + f_micro * 0.18 - 0.5 ) * 0.65 * veg_factor, -0.32, 0.28 );
        vec3 deep_pine = col * vec3( 0.66, 0.78, 0.68 );
        vec3 sun_moss = col * vec3( 1.24, 1.18, 0.92 );
        col = mix( deep_pine, sun_moss, clamp( f_med * 0.55 + f_macro * 0.45 + canopy * 0.5, 0.0, 1.0 ) );
        col *= clamp( 1.0 + ( f_fine - 0.5 ) * 0.22 + ( f_micro - 0.5 ) * 0.16 * micro_w, 0.76, 1.24 );

        // Alpine scree / tundra transition above treeline
        float scree_line = 1250.0 + ( f_macro - 0.5 ) * 360.0;
        float scree_mask = smoothstep( scree_line - 140.0, scree_line + 420.0, elev_m );
        vec3 scree_col = mix( vec3( 0.34, 0.31, 0.24 ), vec3( 0.42, 0.41, 0.38 ), f_med );
        col = mix( col, scree_col, scree_mask * 0.78 );

        // Slope-driven cliff rock strata
        float rock_mask = smoothstep( 0.15, 0.40, slope + ( f_mid - 0.5 ) * 0.14 );
        float strata = sin( elev_m * 0.085 + f_macro * 4.5 + f_mid * 1.2 ) * 0.5 + 0.5;
        vec3 canyon_rock = vec3( 0.46, 0.34, 0.25 );
        vec3 granite_rock = vec3( 0.32, 0.34, 0.37 );
        float granite_t = clamp( smoothstep( 900.0, 2100.0, elev_m ) * 0.75 + f_macro * 0.35, 0.0, 1.0 );
        vec3 rock_col = mix( canyon_rock, granite_rock, granite_t );
        rock_col *= mix( 0.76, 1.16, strata );
        rock_col *= mix( 0.72, 1.14, clamp( f_med * 0.55 + f_fine * 0.45, 0.0, 1.0 ) );
        col = mix( col, rock_col, rock_mask );

        // High-altitude snowfields (shed from steep cliffs)
        float snow_line = 1750.0 + ( f_macro - 0.5 ) * 520.0 + ( f_mid - 0.5 ) * 220.0;
        float elev_snow = smoothstep( snow_line - 180.0, snow_line + 260.0, elev_m );
        float snow_hold = 1.0 - smoothstep( 0.28, 0.54, slope - ( f_mid - 0.5 ) * 0.12 );
        float snow_mask = elev_snow * snow_hold;
        vec3 snow_col = mix( vec3( 0.76, 0.82, 0.90 ), vec3( 0.90, 0.93, 0.97 ), clamp( f_med * 0.7 + f_fine * 0.3, 0.0, 1.0 ) );
        col = mix( col, snow_col, snow_mask );

        // Finite-difference micro-bump normal perturbation
        float eps = 3.2;
        float g0 = value_noise( p * 0.085 );
        float gx = value_noise( ( p + vec2( eps, 0.0 ) ) * 0.085 ) - g0;
        float gz = value_noise( ( p + vec2( 0.0, eps ) ) * 0.085 ) - g0;
        float bump_str = mix( 0.14 * veg_factor + 0.08, 0.26, rock_mask );
        bump_str = mix( bump_str, 0.05, snow_mask );
        n = normalize( n + vec3( gx, 0.0, gz ) * bump_str * 1.4 );
    }

    vec3 linear_rgb = pow( max( col, vec3( 0.0 ) ), vec3( 2.2 ) );
    out_albedo = vec4( linear_rgb, 1.0 );
    out_emissive = vec4( 0.0, 0.0, 0.0, 0.0 );
    out_gbuffer = vec4( n * 0.5 + 0.5, v_color_mat.a );
    out_world_pos = v_world_grid;
}
