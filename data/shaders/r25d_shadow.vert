#version 450

layout(set = 1, binding = 0) uniform ShadowParams {
    mat4 u_sun_view_proj;
};

layout(location = 0) in vec2 a_corner;
layout(location = 1) in vec4 i_origin;
layout(location = 2) in vec4 i_right;
layout(location = 3) in vec4 i_down;
layout(location = 4) in vec4 i_normal_flag;
layout(location = 5) in vec4 i_uv_rect;
layout(location = 6) in vec4 i_color_mod;
layout(location = 7) in vec4 i_emissive;

layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec2 v_alpha_mode;

void main()
{
    vec3 world_p = i_origin.xyz + i_right.xyz * a_corner.x + i_down.xyz * a_corner.y;
    world_p.y += i_down.w * a_corner.x * a_corner.y;
    v_uv = mix( i_uv_rect.xy, i_uv_rect.zw, a_corner );
    v_alpha_mode = vec2( i_color_mod.a, i_right.w );
    gl_Position = u_sun_view_proj * vec4( world_p, 1.0 );
}
