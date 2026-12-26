#version 450

layout(set = 2, binding = 0) uniform sampler2D u_atlas;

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
    vec3 em = v_emissive.rgb * v_emissive.a * linear_rgb;

    out_albedo = vec4( linear_rgb, alpha );
    out_emissive = vec4( em, alpha );
    out_gbuffer = vec4( 0.5, 0.5, clamp( v_meta.z, 0.0, 1.0 ), v_meta.w );
}
