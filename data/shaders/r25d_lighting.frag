#version 450

layout(set = 2, binding = 0) uniform sampler2D u_albedo;
layout(set = 2, binding = 1) uniform sampler2D u_emissive;
layout(set = 2, binding = 2) uniform sampler2D u_gbuffer;
layout(set = 2, binding = 3) uniform sampler2D u_tile_grid;
layout(set = 2, binding = 4) uniform sampler2D u_world_pos;

layout(set = 3, binding = 0) uniform LightingParams {
    vec4 viewport_and_tile;
    vec4 grid_bounds;
    vec4 sun_params;
    vec4 sun_color;
    vec4 ambient_color;
    vec4 light_meta;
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

float sample_caster_smooth( vec2 tile_coord )
{
    vec2 p = tile_coord - vec2( 0.5 );
    vec2 f = fract( p );
    vec2 b = floor( p ) + vec2( 0.5 );
    float c00 = sample_wall_opacity( b );
    float c10 = sample_wall_opacity( b + vec2( 1.0, 0.0 ) );
    float c01 = sample_wall_opacity( b + vec2( 0.0, 1.0 ) );
    float c11 = sample_wall_opacity( b + vec2( 1.0, 1.0 ) );
    return mix( mix( c00, c10, f.x ), mix( c01, c11, f.x ), f.y );
}

float dda_shadow_ray( vec2 start_tile, vec2 dir, float max_dist, int steps )
{
    ivec2 origin_cell = ivec2( floor( start_tile ) );
    float origin_caster = sample_wall_opacity( start_tile );
    bool is_low_origin = ( origin_caster > 0.35 && origin_caster < 0.60 );
    vec2 pos = start_tile;
    float step_len = max_dist / float( steps );
    float occ = 0.0;
    for( int i = 1; i <= steps; ++i ) {
        pos += dir * step_len;
        if( all( equal( ivec2( floor( pos ) ), origin_cell ) ) ) {
            continue;
        }
        float raw_c = sample_wall_opacity( pos );
        float sm_c = sample_caster_smooth( pos );
        if( sm_c > 0.28 ) {
            if( is_low_origin && raw_c <= 0.60 && sm_c <= 0.60 ) {
                continue;
            }
            float dist = float( i ) * step_len;
            float h_factor = smoothstep( 0.28, 0.85, sm_c );
            float weight = ( raw_c <= 0.60 && sm_c <= 0.60 )
                ? smoothstep( 2.0, 0.3, dist ) * 0.55
                : h_factor * 0.82;
            if( weight > 0.0 ) {
                float fade = 1.0 - float( i ) / float( steps + 3 );
                occ = max( occ, fade * weight );
                if( occ > 0.90 ) {
                    break;
                }
            }
        }
    }
    return clamp( 1.0 - occ * 0.78, 0.24, 1.0 );
}

float compute_sun_visibility( vec2 tile_coord, vec2 sun_dir, float world_h )
{
    if( sun_color.a < 0.5 || sun_params.w < 0.04 || world_h > 0.55 ) {
        return 1.0;
    }
    vec2 n_dir = normalize( sun_dir + vec2( 1.0e-5, 0.0 ) );
    float s_len = mix( 7.5, 2.8, clamp( sun_params.z, 0.0, 1.0 ) );

    float v0 = dda_shadow_ray( tile_coord, n_dir, s_len, 22 );
    float ca = cos( 0.16 );
    float sa = sin( 0.16 );
    vec2 perp = vec2( -n_dir.y, n_dir.x ) * 0.28;
    vec2 d1 = vec2( n_dir.x * ca - n_dir.y * sa, n_dir.x * sa + n_dir.y * ca );
    vec2 d2 = vec2( n_dir.x * ca + n_dir.y * sa, -n_dir.x * sa + n_dir.y * ca );
    float v1 = dda_shadow_ray( tile_coord + perp, d1, s_len, 16 );
    float v2 = dda_shadow_ray( tile_coord - perp, d2, s_len, 16 );
    return ( v0 * 0.5 + v1 * 0.25 + v2 * 0.25 );
}

float compute_indoor_window_sun( vec2 tile_coord, vec2 sun_dir )
{
    if( sun_color.a < 0.5 || sun_params.w < 0.04 ) {
        return 0.0;
    }
    vec2 n_dir = normalize( sun_dir + vec2( 1.0e-5, 0.0 ) );
    ivec2 origin_cell = ivec2( floor( tile_coord ) );
    const float max_dist = 4.5;
    const int steps = 16;
    float step_len = max_dist / float( steps );
    for( int i = 1; i <= steps; ++i ) {
        float dist = float( i ) * step_len;
        vec2 pos = tile_coord + n_dir * dist;
        if( all( equal( ivec2( floor( pos ) ), origin_cell ) ) ) {
            continue;
        }
        vec4 c = sample_grid_cell( pos );
        if( c.r > 0.85 ) {
            return 0.0;
        }
        if( c.g > 0.5 ) {
            return 0.88 * clamp( 1.0 - dist / 5.0, 0.0, 1.0 );
        }
    }
    return 0.0;
}

float compute_contact_ao( vec2 tile_coord, float mat_flag, float world_h )
{
    // Crisp ground-contact darkening along the base of vertical 3D walls.
    if( mat_flag >= 0.22 && mat_flag < 0.35 ) {
        return mix( 0.58, 1.0, smoothstep( 0.0, 0.32, world_h ) );
    }
    vec2 base_t = floor( tile_coord );
    vec2 frac_t = fract( tile_coord );
    float ao = 1.0;

    float w_n = sample_wall_opacity( base_t + vec2( 0.0, -1.0 ) );
    float w_s = sample_wall_opacity( base_t + vec2( 0.0, 1.0 ) );
    float w_w = sample_wall_opacity( base_t + vec2( -1.0, 0.0 ) );
    float w_e = sample_wall_opacity( base_t + vec2( 1.0, 0.0 ) );

    ao -= w_n * smoothstep( 0.48, 0.0, frac_t.y ) * 0.46;
    ao -= w_s * smoothstep( 0.55, 1.0, frac_t.y ) * 0.26;
    ao -= w_w * smoothstep( 0.42, 0.0, frac_t.x ) * 0.32;
    ao -= w_e * smoothstep( 0.58, 1.0, frac_t.x ) * 0.32;

    if( mat_flag > 0.65 && mat_flag < 0.85 && world_h < 0.25 ) {
        float foot = smoothstep( 0.58, 0.98, frac_t.y );
        ao -= foot * 0.18;
    }
    return clamp( ao, 0.48, 1.0 );
}

void main()
{
    vec4 albedo_s = texture( u_albedo, v_uv );
    vec4 emissive_s = texture( u_emissive, v_uv );
    vec4 gbuf = texture( u_gbuffer, v_uv );
    vec4 wpos = texture( u_world_pos, v_uv );

    vec3 albedo = max( albedo_s.rgb, vec3( 0.0 ) );
    vec3 emissive = max( emissive_s.rgb, vec3( 0.0 ) );
    if( albedo_s.a < 0.005 || gbuf.a > 0.92 || wpos.w <= 0.001 ) {
        out_lit = vec4( albedo + emissive, albedo_s.a );
        return;
    }

    vec2 tile_coord = wpos.xy;
    float world_h = wpos.z;
    float view_depth = wpos.w;
    vec4 cell = sample_grid_cell( tile_coord );
    float outdoors = cell.g;

    vec3 normal = normalize( gbuf.rgb * 2.0 - 1.0 );
    float ao = compute_contact_ao( tile_coord, gbuf.a, world_h );

    vec2 sun_dir_2d = sun_params.xy;
    float outdoor_vis = outdoors > 0.02
        ? compute_sun_visibility( tile_coord, sun_dir_2d, world_h )
        : 0.0;
    float indoor_vis = ( outdoors < 0.98 && gbuf.a < 0.20 )
        ? compute_indoor_window_sun( tile_coord, sun_dir_2d )
        : 0.12;
    float sun_vis = mix( indoor_vis, outdoor_vis, outdoors );
    vec3 sun_n = normalize( vec3( sun_dir_2d.x, max( sun_params.z, 0.28 ), sun_dir_2d.y ) );
    float sun_ndotl = clamp( dot( normal, sun_n ) * 0.65 + 0.45, 0.25, 1.25 );
    vec3 sun_contrib = sun_color.rgb * sun_params.w * sun_vis * sun_ndotl;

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
            occ = dda_shadow_ray( tile_coord, normalize( to_l ),
                                  min( dist - 0.35, 12.0 ), 14 );
        }
        vec3 l_dir3 = normalize( vec3( to_l.x, max( 0.65 - world_h, 0.15 ), to_l.y ) );
        float l_ndotl = clamp( dot( normal, l_dir3 ) * 0.55 + 0.55, 0.35, 1.25 );
        point_contrib += lc.rgb * ( lp.w * att * flicker * occ * l_ndotl );
    }

    vec3 ambient = ambient_color.rgb * mix( 0.45, 1.0, outdoors ) * ao;
    vec3 lit = albedo * ( ambient + sun_contrib + point_contrib ) + emissive;

    // Subtle HD-2D atmospheric distance haze on far outdoor tiles.
    float focus_depth = max( light_meta.z, 1.0 );
    float dist_ratio = clamp( ( view_depth - focus_depth * 0.95 ) / max( focus_depth * 0.90, 1.0 ),
                              0.0, 1.0 );
    vec3 haze_col = mix( vec3( 0.07, 0.10, 0.18 ), vec3( 0.52, 0.58, 0.72 ), sun_params.w );
    lit = mix( lit, haze_col, dist_ratio * 0.16 * outdoors );

    if( light_meta.y > 0.5 && v_uv.x > 0.5 ) {
        lit = vec3( sun_vis, ao, clamp( world_h * 0.75, 0.0, 1.0 ) );
    }
    out_lit = vec4( max( lit, vec3( 0.0 ) ), albedo_s.a );
}
