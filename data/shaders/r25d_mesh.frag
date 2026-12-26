#version 450

layout(set = 2, binding = 0) uniform sampler2D u_albedo;
layout(set = 2, binding = 1) uniform sampler2D u_emissive;
layout(set = 2, binding = 2) uniform sampler2D u_orm;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec4 v_world_grid;
layout(location = 3) in vec4 v_color_mod;
layout(location = 4) in vec4 v_meta;

layout(location = 0) out vec4 out_albedo;
layout(location = 1) out vec4 out_emissive;
layout(location = 2) out vec4 out_gbuffer;
layout(location = 3) out vec4 out_world_pos;

void main()
{
    vec4 alb = texture( u_albedo, v_uv );
    float alpha = alb.a * v_color_mod.a;
    if( alpha < 0.08 ) {
        discard;
    }
    vec4 em = texture( u_emissive, v_uv );
    vec4 orm = texture( u_orm, v_uv );

    vec3 srgb = max( alb.rgb * v_color_mod.rgb, vec3( 0.0 ) );
    vec3 lin = pow( srgb, vec3( 2.2 ) );

    // Apply subtle cavity AO baked into ORM.r
    lin *= mix( 0.72, 1.0, orm.r );

    // Desaturate cool-gray for low-light/out-of-focus memory parity
    float desat = v_meta.z;
    if( desat > 0.01 ) {
        float luma = dot( lin, vec3( 0.2126, 0.7152, 0.0722 ) );
        lin = mix( lin, vec3( luma ) * vec3( 0.86, 0.90, 1.0 ), desat );
    }

    vec3 em_lin = pow( max( em.rgb, vec3( 0.0 ) ), vec3( 2.2 ) ) * v_meta.w;
    out_albedo = vec4( lin, alpha );
    out_emissive = vec4( em_lin, alpha );
    out_gbuffer = vec4( normalize( v_normal ) * 0.5 + 0.5, v_meta.y );
    out_world_pos = v_world_grid;
}
