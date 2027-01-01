#version 450

layout(set = 2, binding = 0) uniform sampler2D u_atlas;
layout(set = 2, binding = 1) uniform sampler2D u_emissive_sidecar;
layout(set = 2, binding = 2) uniform sampler2D u_normal_sidecar;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color_mod;
layout(location = 2) in vec4 v_emissive;
layout(location = 3) in vec4 v_normal_flag;
layout(location = 4) in vec4 v_world_grid;
layout(location = 5) in vec2 v_local_uv;
layout(location = 6) flat in vec4 v_uv_bounds;
layout(location = 7) in vec2 v_mat_extra;

layout(location = 0) out vec4 out_albedo;
layout(location = 1) out vec4 out_emissive;
layout(location = 2) out vec4 out_gbuffer;
layout(location = 3) out vec4 out_world_pos;

float lum_of( vec3 c )
{
    return dot( c, vec3( 0.299, 0.587, 0.114 ) );
}

vec4 sample_interior_solid( vec4 bounds )
{
    const vec2 pts[4] = vec2[4](
        vec2( 0.35, 0.35 ), vec2( 0.65, 0.35 ),
        vec2( 0.35, 0.65 ), vec2( 0.65, 0.65 )
    );
    vec3 sum = vec3( 0.0 );
    float w_sum = 0.0;
    for( int i = 0; i < 4; ++i ) {
        vec4 s = texture( u_atlas, mix( bounds.xy, bounds.zw, pts[i] ) );
        float w = smoothstep( 0.15, 0.85, s.a );
        sum += s.rgb * w;
        w_sum += w;
    }
    if( w_sum > 0.01 ) {
        return vec4( sum / w_sum, 1.0 );
    }
    return vec4( texture( u_atlas, mix( bounds.xy, bounds.zw, vec2( 0.5 ) ) ).rgb, 1.0 );
}

void main()
{
    float edge_mode = v_mat_extra.y;
    vec3 base_n = normalize( v_normal_flag.xyz );

    if( edge_mode >= 0.5 ) {
        // Solid auto-sampled color for 3D cabinet/slab/car side & top faces (no stretched art).
        vec4 solid = sample_interior_solid( v_uv_bounds );
        float alpha = v_color_mod.a;
        if( alpha < 0.04 ) {
            discard;
        }
        vec2 e = min( v_local_uv, vec2( 1.0 ) - v_local_uv );
        float bevel = smoothstep( 0.0, 0.09, min( e.x, e.y ) );
        vec3 srgb = max( solid.rgb * v_color_mod.rgb * mix( 0.84, 1.02, bevel ), vec3( 0.0 ) );
        vec3 linear_rgb = pow( srgb, vec3( 2.2 ) );
        out_albedo = vec4( linear_rgb, alpha );
        out_emissive = vec4( 0.0, 0.0, 0.0, 0.0 );
        out_gbuffer = vec4( base_n * 0.5 + 0.5, v_normal_flag.w );
        out_world_pos = v_world_grid;
        return;
    }

    vec4 tex = texture( u_atlas, v_uv );
    float alpha = tex.a * v_color_mod.a;
    if( alpha < 0.08 ) {
        discard;
    }

    vec3 srgb = max( tex.rgb * v_color_mod.rgb, vec3( 0.0 ) );
    vec3 linear_rgb = pow( srgb, vec3( 2.2 ) );

    vec4 em_tex = texture( u_emissive_sidecar, v_uv );
    vec3 sidecar_em = pow( max( em_tex.rgb, vec3( 0.0 ) ), vec3( 2.2 ) ) * em_tex.a * 2.5;

    float peak = max( tex.r, max( tex.g, tex.b ) );
    float accent_mask = smoothstep( 0.32, 0.78, peak );
    vec3 auto_em = v_emissive.rgb * v_emissive.a * linear_rgb * accent_mask;
    vec3 total_em = sidecar_em + auto_em;

    // External sidecar normal if present; otherwise real-time Sobel pixel micro-relief.
    vec2 n_tex = texture( u_normal_sidecar, v_uv ).xy;
    float sidecar_dev = length( n_tex - vec2( 0.5, 0.5 ) );
    vec2 grad;
    if( sidecar_dev > 0.03 ) {
        grad = ( n_tex - vec2( 0.5 ) ) * 1.4;
    } else {
        vec2 texel = 1.0 / vec2( textureSize( u_atlas, 0 ) );
        vec2 uv_min = min( v_uv_bounds.xy, v_uv_bounds.zw ) + texel * 0.5;
        vec2 uv_max = max( v_uv_bounds.xy, v_uv_bounds.zw ) - texel * 0.5;
        float lL = lum_of( texture( u_atlas, clamp( v_uv - vec2( texel.x, 0.0 ), uv_min, uv_max ) ).rgb );
        float lR = lum_of( texture( u_atlas, clamp( v_uv + vec2( texel.x, 0.0 ), uv_min, uv_max ) ).rgb );
        float lU = lum_of( texture( u_atlas, clamp( v_uv - vec2( 0.0, texel.y ), uv_min, uv_max ) ).rgb );
        float lD = lum_of( texture( u_atlas, clamp( v_uv + vec2( 0.0, texel.y ), uv_min, uv_max ) ).rgb );
        grad = clamp( vec2( lL - lR, lU - lD ) * 1.65, vec2( -0.55 ), vec2( 0.55 ) );
    }

    vec3 up_ref = abs( base_n.y ) > 0.9 ? vec3( 0.0, 0.0, -1.0 ) : vec3( 0.0, 1.0, 0.0 );
    vec3 T = normalize( cross( up_ref, base_n ) );
    vec3 B = cross( base_n, T );
    vec3 final_n = normalize( base_n + T * grad.x + B * grad.y );

    out_albedo = vec4( linear_rgb, alpha );
    out_emissive = vec4( total_em, alpha );
    out_gbuffer = vec4( final_n * 0.5 + 0.5, v_normal_flag.w );
    out_world_pos = v_world_grid;
}
