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

layout(location = 0) out vec4 out_albedo;
layout(location = 1) out vec4 out_emissive;
layout(location = 2) out vec4 out_gbuffer;
layout(location = 3) out vec4 out_world_pos;

void main()
{
    vec4 tex = texture( u_atlas, v_uv );
    float alpha = tex.a * v_color_mod.a;
    // Alpha cutout prevents transparent sprite borders from punching depth-buffer holes.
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

    vec2 n_tex = texture( u_normal_sidecar, v_uv ).xy;
    vec2 bevel = ( v_local_uv - vec2( 0.5 ) ) * 0.14;
    float sidecar_dev = length( n_tex - vec2( 0.5, 0.5 ) );
    vec2 perturb = sidecar_dev > 0.03 ? ( n_tex - vec2( 0.5 ) ) * 0.65 : bevel;
    vec3 base_n = normalize( v_normal_flag.xyz );
    vec3 final_n = normalize( base_n + vec3( perturb.x, 0.0, -perturb.y ) );

    out_albedo = vec4( linear_rgb, alpha );
    out_emissive = vec4( total_em, alpha );
    out_gbuffer = vec4( final_n * 0.5 + 0.5, v_normal_flag.w );
    out_world_pos = v_world_grid;
}
