#version 450

layout(set = 2, binding = 0) uniform sampler2D u_atlas;
layout(set = 2, binding = 1) uniform sampler2D u_emissive_sidecar;
layout(set = 2, binding = 2) uniform sampler2D u_normal_sidecar;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color_mod;
layout(location = 2) in vec4 v_emissive;
layout(location = 3) in vec4 v_meta;
layout(location = 4) in vec2 v_local_uv;

layout(location = 0) out vec4 out_albedo;
layout(location = 1) out vec4 out_emissive;
layout(location = 2) out vec4 out_gbuffer;

void main()
{
    vec4 tex = texture( u_atlas, v_uv );
    float alpha = tex.a * v_color_mod.a;
    if( alpha < 0.01 ) {
        discard;
    }

    vec3 srgb = max( tex.rgb * v_color_mod.rgb, vec3( 0.0 ) );
    vec3 linear_rgb = pow( srgb, vec3( 2.2 ) );

    // Sidecar emissive map overrides/boosts auto-emissive rules when present.
    vec4 em_tex = texture( u_emissive_sidecar, v_uv );
    vec3 sidecar_em = pow( max( em_tex.rgb, vec3( 0.0 ) ), vec3( 2.2 ) ) * em_tex.a * 2.5;

    // Rule-based auto-emissive targets bright accents (visors, flames, screens)
    // while keeping matte armor plates and dark pixels un-bloomed.
    float peak = max( tex.r, max( tex.g, tex.b ) );
    float accent_mask = smoothstep( 0.32, 0.78, peak );
    vec3 auto_em = v_emissive.rgb * v_emissive.a * linear_rgb * accent_mask;
    vec3 total_em = sidecar_em + auto_em;

    // Sidecar normal overrides procedural 2.5D bevel normal when non-neutral.
    vec2 n_tex = texture( u_normal_sidecar, v_uv ).xy;
    vec2 bevel = ( v_local_uv - vec2( 0.5 ) ) * vec2( 0.35, -0.35 ) * clamp( v_meta.z, 0.0, 1.0 );
    vec2 proc_n = clamp( vec2( 0.5, 0.5 ) + bevel, 0.0, 1.0 );
    float sidecar_dev = length( n_tex - vec2( 0.5, 0.5 ) );
    vec2 final_n = sidecar_dev > 0.03 ? n_tex : proc_n;

    out_albedo = vec4( linear_rgb, alpha );
    out_emissive = vec4( total_em, alpha );
    out_gbuffer = vec4( final_n.x, final_n.y, clamp( v_meta.z, 0.0, 1.0 ), v_meta.w );
}
