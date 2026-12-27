#version 450

layout(set = 2, binding = 0) uniform sampler2D u_albedo;
layout(set = 2, binding = 1) uniform sampler2D u_emissive;
layout(set = 2, binding = 2) uniform sampler2D u_gbuffer;
layout(set = 2, binding = 3) uniform sampler2D u_tile_grid;
layout(set = 2, binding = 4) uniform sampler2D u_world_pos;
layout(set = 2, binding = 5) uniform sampler2D u_shadow_map;
layout(set = 2, binding = 6) uniform sampler2D u_depth_tex;

layout(set = 3, binding = 0) uniform LightingParams {
    mat4 u_sun_view_proj;
    vec4 viewport_and_tile;
    vec4 grid_bounds;      // xy = grid_offset_xy, zw = grid_w, grid_h
    vec4 sun_params;       // xy = sun_dir, z = sun_elev, w = daylight
    vec4 sun_color;        // rgb = color, a = shadows_on
    vec4 ambient_color;    // rgb = color, a = time_sec
    vec4 light_meta;       // x = num_lights, y = debug_on, z = focus_depth, w = horizon_v (-10 if far off)
    vec4 cam_eye_params;   // xyz = eye_pos, w = ssao_on
    vec4 lights_pos_rad[32];
    vec4 lights_col_flicker[32];
};

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_lit;

float sample_wall_opacity( vec2 tile_coord )
{
    vec2 grid_sz = max( grid_bounds.zw, vec2( 1.0 ) );
    if( tile_coord.x < 0.0 || tile_coord.y < 0.0 ||
        tile_coord.x >= grid_sz.x || tile_coord.y >= grid_sz.y ) {
        return 0.0;
    }
    vec2 uv = ( tile_coord + vec2( 0.5 ) ) / grid_sz;
    return texture( u_tile_grid, uv ).r;
}

vec4 sample_grid_cell( vec2 tile_coord )
{
    vec2 grid_sz = max( grid_bounds.zw, vec2( 1.0 ) );
    vec2 uv = clamp( ( tile_coord + vec2( 0.5 ) ) / grid_sz, vec2( 0.0 ), vec2( 1.0 ) );
    return texture( u_tile_grid, uv );
}

float dda_point_shadow_ray( vec2 start_tile, vec2 dir, float max_dist, int steps )
{
    ivec2 origin_cell = ivec2( floor( start_tile ) );
    vec2 pos = start_tile;
    float step_len = max_dist / float( steps );
    float occ = 0.0;
    for( int i = 1; i <= steps; ++i ) {
        pos += dir * step_len;
        if( all( equal( ivec2( floor( pos ) ), origin_cell ) ) ) {
            continue;
        }
        float caster = sample_wall_opacity( pos );
        if( caster > 0.82 ) {
            float fade = 1.0 - float( i ) / float( steps + 2 );
            occ = max( occ, fade * 0.88 );
            if( occ > 0.85 ) {
                break;
            }
        }
    }
    return clamp( 1.0 - occ, 0.14, 1.0 );
}

float compute_shadow_map_vis( vec3 world_p, vec3 normal, vec3 sun_n )
{
    if( sun_color.a < 0.5 || sun_params.w < 0.04 ) {
        return 1.0;
    }
    vec4 ls = u_sun_view_proj * vec4( world_p, 1.0 );
    vec2 sh_uv = vec2( ls.x * 0.5 + 0.5, 0.5 - ls.y * 0.5 );
    float cur_z = ls.z;
    if( sh_uv.x < 0.01 || sh_uv.x > 0.99 || sh_uv.y < 0.01 || sh_uv.y > 0.99 ||
        cur_z <= 0.0 || cur_z >= 1.0 ) {
        return 1.0;
    }
    float ndotl = max( dot( normal, sun_n ), 0.0 );
    float bias = max( 0.0022 * ( 1.0 - ndotl ), 0.0007 );
    float texel = 1.35 / 2048.0;
    float lit_sum = 0.0;
    for( int dy = -1; dy <= 1; ++dy ) {
        for( int dx = -1; dx <= 1; ++dx ) {
            float sh_d = texture( u_shadow_map, sh_uv + vec2( float( dx ), float( dy ) ) * texel ).r;
            lit_sum += ( cur_z - bias <= sh_d ) ? 1.0 : 0.0;
        }
    }
    return mix( 0.18, 1.0, lit_sum / 9.0 );
}

float compute_depth_ssao( vec2 uv, vec3 world_p, vec3 normal, float view_depth )
{
    if( cam_eye_params.w < 0.5 ) {
        return 1.0;
    }
    float d_c = texture( u_depth_tex, uv ).r;
    if( d_c >= 0.9999 ) {
        return 1.0;
    }
    const vec2 ring[8] = vec2[8](
        vec2( 1.0, 0.0 ), vec2( -1.0, 0.0 ),
        vec2( 0.0, 1.0 ), vec2( 0.0, -1.0 ),
        vec2( 0.707, 0.707 ), vec2( -0.707, 0.707 ),
        vec2( 0.707, -0.707 ), vec2( -0.707, -0.707 )
    );
    float rad_px = clamp( 9.5 / max( view_depth * 0.04, 0.6 ), 4.0, 14.0 );
    vec2 step_uv = rad_px / max( viewport_and_tile.xy, vec2( 1.0 ) );
    float occ = 0.0;
    for( int i = 0; i < 8; ++i ) {
        vec2 suv = clamp( uv + ring[i] * step_uv, vec2( 0.001 ), vec2( 0.999 ) );
        vec4 nw = texture( u_world_pos, suv );
        if( nw.w <= 0.001 ) {
            continue;
        }
        vec3 n_world = vec3( nw.x - grid_bounds.x, nw.z, nw.y - grid_bounds.y );
        vec3 delta = n_world - world_p;
        float dist = length( delta );
        if( dist > 0.05 && dist < 0.90 ) {
            float range_w = smoothstep( 0.90, 0.12, dist );
            float facing = clamp( dot( normal, delta / dist ) - 0.18, 0.0, 1.0 );
            occ += range_w * facing;
        }
    }
    return clamp( 1.0 - ( occ / 8.0 ) * 1.15, 0.46, 1.0 );
}

vec3 compute_sky_horizon( float v_y, float daylight, vec3 sun_col )
{
    float t = smoothstep( 0.55, 0.0, v_y );
    vec3 horiz = mix( vec3( 0.04, 0.06, 0.11 ), vec3( 0.54, 0.68, 0.84 ), daylight );
    vec3 zenith = mix( vec3( 0.015, 0.025, 0.055 ), vec3( 0.24, 0.42, 0.68 ), daylight );
    vec3 warm = max( sun_col, vec3( 0.0 ) ) * ( 0.08 * daylight * ( 1.0 - t ) );
    return mix( horiz, zenith, t ) + warm;
}

void main()
{
    vec4 albedo_s = texture( u_albedo, v_uv );
    vec4 emissive_s = texture( u_emissive, v_uv );
    vec4 gbuf = texture( u_gbuffer, v_uv );
    vec4 wpos = texture( u_world_pos, v_uv );

    vec3 albedo = max( albedo_s.rgb, vec3( 0.0 ) );
    vec3 emissive = max( emissive_s.rgb, vec3( 0.0 ) );
    if( albedo_s.a < 0.005 || wpos.w <= 0.001 ) {
        if( light_meta.w > -5.0 && v_uv.y <= light_meta.w ) {
            out_lit = vec4( compute_sky_horizon( v_uv.y, sun_params.w, sun_color.rgb ), 1.0 );
        } else if( light_meta.w > -5.0 ) {
            out_lit = vec4( vec3( 0.02, 0.022, 0.028 ), 1.0 );
        } else {
            out_lit = vec4( albedo + emissive, albedo_s.a );
        }
        return;
    }
    if( gbuf.a > 0.92 ) {
        out_lit = vec4( albedo + emissive, albedo_s.a );
        return;
    }

    vec3 normal = normalize( gbuf.rgb * 2.0 - 1.0 );
    vec3 sun_n = normalize( vec3( sun_params.x, max( sun_params.z, 0.35 ), sun_params.y ) );

    if( gbuf.a >= 0.78 && gbuf.a <= 0.90 ) {
        vec3 world_p = vec3( wpos.x - grid_bounds.x, wpos.z, wpos.y - grid_bounds.y );
        float sun_ndotl = clamp( dot( normal, sun_n ) * 0.75 + 0.30, 0.22, 1.15 );
        vec3 outdoor_amb = ambient_color.rgb * 0.58;
        vec3 lit = albedo * ( outdoor_amb + sun_color.rgb * ( sun_params.w * sun_ndotl * 0.82 ) );
        float h_dist = length( world_p.xz );
        float fog_t = smoothstep( 65.0, 440.0, h_dist ) * 0.80;
        lit = mix( lit, compute_sky_horizon( 0.5, sun_params.w, sun_color.rgb ), fog_t );
        out_lit = vec4( max( lit, vec3( 0.0 ) ), 1.0 );
        return;
    }

    vec2 tile_coord = wpos.xy;
    float world_h = wpos.z;
    float view_depth = wpos.w;
    vec3 world_p = vec3( tile_coord.x - grid_bounds.x, world_h, tile_coord.y - grid_bounds.y );
    vec4 cell = sample_grid_cell( tile_coord );
    float outdoors = cell.g;

    float sun_vis = compute_shadow_map_vis( world_p, normal, sun_n );
    float ssao = compute_depth_ssao( v_uv, world_p, normal, view_depth );
    float wall_ao = ( gbuf.a >= 0.22 && gbuf.a < 0.35 )
                    ? mix( 0.62, 1.0, smoothstep( 0.0, 0.34, world_h ) )
                    : 1.0;
    float ao = min( ssao, wall_ao );

    float sun_ndotl = clamp( dot( normal, sun_n ) * 0.65 + 0.38, 0.28, 1.12 );
    float sun_scale = mix( 0.34, 0.76, outdoors );
    vec3 sun_contrib = sun_color.rgb * ( sun_params.w * sun_vis * sun_ndotl * sun_scale );

    vec3 view_dir = normalize( cam_eye_params.xyz - world_p );
    vec3 half_v = normalize( sun_n + view_dir );
    float spec_str = ( gbuf.a >= 0.22 && gbuf.a < 0.85 ) ? 0.03 : 0.0;
    float spec = pow( max( dot( normal, half_v ), 0.0 ), 48.0 ) * spec_str * sun_vis * sun_params.w;

    vec3 point_contrib = vec3( 0.0 );
    int count = min( int( light_meta.x + 0.5 ), 32 );
    float t_sec = ambient_color.a;
    for( int i = 0; i < 32; ++i ) {
        if( i >= count ) {
            break;
        }
        vec4 lp = lights_pos_rad[i];
        vec4 lc = lights_col_flicker[i];
        vec2 to_l = lp.xy - tile_coord;
        float dist = length( to_l );
        float rad = max( lp.z, 0.5 );
        if( dist >= rad ) {
            continue;
        }
        float att = pow( 1.0 - dist / rad, 1.75 );
        float flicker = 1.0 + lc.a * sin( t_sec * 7.3 + float( i ) * 3.17 ) * 0.14;
        float occ = 1.0;
        if( sun_color.a > 0.5 && dist > 0.65 && gbuf.a < 0.20 ) {
            occ = dda_point_shadow_ray( tile_coord, normalize( to_l ),
                                        min( dist - 0.35, 12.0 ), 14 );
        }
        vec3 l_dir3 = normalize( vec3( to_l.x, max( 0.72 - world_h, 0.18 ), to_l.y ) );
        float l_ndotl = clamp( dot( normal, l_dir3 ) * 0.60 + 0.50, 0.35, 1.25 );
        point_contrib += lc.rgb * ( lp.w * att * flicker * occ * l_ndotl );
    }

    vec3 indoor_amb = vec3( 0.56, 0.57, 0.60 ) * mix( 0.28, 1.0, sun_params.w );
    vec3 outdoor_amb = ambient_color.rgb * 0.55;
    vec3 ambient = mix( indoor_amb, outdoor_amb, outdoors ) * ao;
    float seen = cell.a;
    if( seen < 0.5 ) {
        float l = dot( albedo, vec3( 0.2126, 0.7152, 0.0722 ) );
        albedo = mix( albedo, vec3( l ) * vec3( 0.75, 0.80, 0.92 ), 0.78 );
        float mem_shade = clamp( dot( normal, normalize( vec3( 0.35, 0.82, 0.45 ) ) ) * 0.45 + 0.55,
                                 0.40, 1.0 );
        sun_contrib = vec3( 0.0 );
        spec = 0.0;
        ambient = vec3( 0.52, 0.55, 0.62 ) * ao * mem_shade;
        emissive *= 0.15;
    }
    vec3 lit = albedo * ( ambient + sun_contrib + point_contrib ) +
               albedo * sun_color.rgb * spec + emissive;

    if( light_meta.y > 0.5 && v_uv.x > 0.5 ) {
        lit = vec3( sun_vis, ao, clamp( world_h * 0.70, 0.0, 1.0 ) );
    }
    out_lit = vec4( max( lit, vec3( 0.0 ) ), albedo_s.a );
}
