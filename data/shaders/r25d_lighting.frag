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
    vec4 light_meta;       // x = num_lights, y = debug_on, z = focus_depth, w = far_terrain flag (1.0 on, -10.0 off)
    vec4 cam_eye_params;   // xyz = eye_pos, w = ssao_on
    vec4 cam_right;        // xyz = camera right, w = tan(fov_y/2) * aspect
    vec4 cam_up;           // xyz = camera up,    w = tan(fov_y/2)
    vec4 cam_fwd;          // xyz = camera fwd,   w = terrain_ref_m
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

float sky_hash21( vec2 p )
{
    p = fract( p * vec2( 127.1, 311.7 ) );
    p += dot( p, p + 34.17 );
    return fract( p.x * p.y );
}

float sky_noise( vec2 p )
{
    vec2 i = floor( p );
    vec2 f = fract( p );
    f = f * f * ( 3.0 - 2.0 * f );
    return mix( mix( sky_hash21( i ), sky_hash21( i + vec2( 1.0, 0.0 ) ), f.x ),
                mix( sky_hash21( i + vec2( 0.0, 1.0 ) ), sky_hash21( i + vec2( 1.0, 1.0 ) ), f.x ), f.y );
}

vec3 compute_sky_ray( vec2 uv )
{
    vec2 ndc = vec2( uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0 );
    return normalize( cam_fwd.xyz + ndc.x * cam_right.w * cam_right.xyz + ndc.y * cam_up.w * cam_up.xyz );
}

vec3 compute_sky_dome( vec3 ray_dir, vec3 sun_n, float daylight, vec3 sun_col, float t_sec )
{
    float elev = clamp( ray_dir.y, 0.0, 1.0 );
    float t = smoothstep( 0.0, 0.65, elev );
    vec3 horiz = mix( vec3( 0.05, 0.07, 0.13 ), vec3( 0.60, 0.74, 0.89 ), daylight );
    vec3 zenith = mix( vec3( 0.015, 0.025, 0.06 ), vec3( 0.18, 0.36, 0.68 ), daylight );
    vec3 sky = mix( horiz, zenith, t );

    float sun_dot = max( dot( ray_dir, sun_n ), 0.0 );
    vec3 sc = max( sun_col, vec3( 0.0 ) );
    sky += sc * ( ( pow( sun_dot, 7.0 ) * 0.26 + pow( sun_dot, 72.0 ) * 0.65 ) * max( daylight, 0.15 ) );
    sky += sc * ( smoothstep( 0.9986, 0.9996, sun_dot ) * 1.8 * daylight );

    if( ray_dir.y > 0.015 ) {
        vec2 cuv = ray_dir.xz / ( ray_dir.y + 0.16 );
        vec2 drift = cuv * 1.6 + vec2( t_sec * 0.012, t_sec * 0.005 );
        float c1 = sky_noise( drift );
        float c2 = sky_noise( drift * 2.4 + vec2( 4.2, -1.7 ) );
        float cloud = smoothstep( 0.56, 0.86, c1 * 0.65 + c2 * 0.35 );
        float fade = smoothstep( 0.02, 0.22, ray_dir.y );
        vec3 cloud_col = mix( vec3( 0.14, 0.18, 0.28 ), vec3( 0.94, 0.95, 0.98 ) + sc * 0.16, daylight );
        sky = mix( sky, cloud_col, cloud * fade * 0.52 );
    }
    return sky;
}

void main()
{
    vec4 albedo_s = texture( u_albedo, v_uv );
    vec4 emissive_s = texture( u_emissive, v_uv );
    vec4 gbuf = texture( u_gbuffer, v_uv );
    vec4 wpos = texture( u_world_pos, v_uv );

    vec3 sun_n = normalize( vec3( sun_params.x, max( sun_params.z, 0.35 ), sun_params.y ) );
    vec3 albedo = max( albedo_s.rgb, vec3( 0.0 ) );
    vec3 emissive = max( emissive_s.rgb, vec3( 0.0 ) );
    if( albedo_s.a < 0.005 || wpos.w <= 0.001 ) {
        if( light_meta.w > 0.5 ) {
            vec3 ray_dir = compute_sky_ray( v_uv );
            float edge_y = -atan( max( cam_eye_params.y, 1.0 ), 5200.0 ) - 0.015;
            if( ray_dir.y >= edge_y ) {
                out_lit = vec4( compute_sky_dome( ray_dir, sun_n, sun_params.w, sun_color.rgb, ambient_color.a ), 1.0 );
            } else {
                out_lit = vec4( vec3( 0.02, 0.022, 0.028 ), 1.0 );
            }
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

    if( gbuf.a >= 0.78 && gbuf.a <= 0.90 ) {
        vec3 ray_dir = compute_sky_ray( v_uv );
        vec3 world_p = vec3( wpos.x - grid_bounds.x, wpos.z, wpos.y - grid_bounds.y );
        float raw_ndotl = max( dot( normal, sun_n ), 0.0 );
        float wrap_ndotl = clamp( dot( normal, sun_n ) * 0.65 + 0.35, 0.0, 1.0 );
        vec3 cool_sky = mix( vec3( 0.22, 0.30, 0.46 ), vec3( 0.42, 0.50, 0.62 ), normal.y * 0.5 + 0.5 ) * ambient_color.rgb * 1.15;
        vec3 warm_sun = sun_color.rgb * ( sun_params.w * ( raw_ndotl * 1.15 + wrap_ndotl * 0.22 ) );
        vec3 lit = albedo * ( cool_sky + warm_sun );

        vec3 sky_col = compute_sky_dome( ray_dir, sun_n, sun_params.w, sun_color.rgb, ambient_color.a );
        if( gbuf.a > 0.85 && gbuf.a < 0.87 ) {
            vec3 view_dir = normalize( cam_eye_params.xyz - world_p );
            float fres = pow( 1.0 - max( dot( normal, view_dir ), 0.0 ), 4.0 );
            vec3 half_w = normalize( sun_n + view_dir );
            float spec_w = pow( max( dot( normal, half_w ), 0.0 ), 96.0 ) * 0.95 * sun_params.w;
            lit = mix( lit, sky_col, clamp( fres * 0.72 + 0.14, 0.0, 0.88 ) ) + sun_color.rgb * spec_w;
        } else if( gbuf.a >= 0.87 && gbuf.a < 0.885 ) {
            lit += emissive * ( 1.0 - sun_params.w * 0.75 );
        }

        float h_dist = length( world_p.xz );
        float base_fog = 1.0 - exp( -max( h_dist - 120.0, 0.0 ) * 0.00034 );
        float valley_factor = exp( -max( world_p.y + 12.0, 0.0 ) * 0.0085 );
        float aerial = clamp( base_fog * mix( 0.55, 1.15, valley_factor ), 0.0, 0.92 );
        float edge_fade = smoothstep( 4700.0, 5950.0, h_dist );
        vec3 mist_col = mix( sky_col, mix( vec3( 0.10, 0.14, 0.22 ), vec3( 0.62, 0.74, 0.88 ), sun_params.w ), 0.35 );
        lit = mix( lit, mist_col, aerial );
        lit = mix( lit, sky_col, edge_fade );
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
