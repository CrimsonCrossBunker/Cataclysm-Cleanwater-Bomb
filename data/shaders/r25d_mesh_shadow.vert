#version 450

layout(set = 1, binding = 0) uniform ShadowParams {
    mat4 u_sun_view_proj;
};

layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec2 a_uv;

layout(location = 3) in vec4 i_pos_scale;
layout(location = 4) in vec4 i_rot_meta;
layout(location = 5) in vec4 i_color_mod;

layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec2 v_alpha_mode;

void main()
{
    float ca = cos( i_rot_meta.x );
    float sa = sin( i_rot_meta.x );
    float s = i_pos_scale.w;

    vec3 lp = a_pos * s;
    vec3 wp = vec3( lp.x * ca + lp.z * sa, lp.y, -lp.x * sa + lp.z * ca ) + i_pos_scale.xyz;
    v_uv = a_uv;
    v_alpha_mode = vec2( i_color_mod.a, 1.0 );
    gl_Position = u_sun_view_proj * vec4( wp, 1.0 );
}
