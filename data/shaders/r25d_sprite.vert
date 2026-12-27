#version 450

layout(set = 1, binding = 0) uniform FrameParams {
    mat4 u_view_proj;
    vec4 u_grid_offset; // xy = grid_offset_xy, z = focus_depth, w = 0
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
layout(location = 1) out vec4 v_color_mod;
layout(location = 2) out vec4 v_emissive;
layout(location = 3) out vec4 v_normal_flag;
layout(location = 4) out vec4 v_world_grid;
layout(location = 5) out vec2 v_local_uv;
layout(location = 6) flat out vec4 v_uv_bounds;
layout(location = 7) out vec2 v_mat_extra;

void main()
{
    vec3 world_p = i_origin.xyz + i_right.xyz * a_corner.x + i_down.xyz * a_corner.y;
    world_p.y += i_down.w * a_corner.x * a_corner.y;
    vec4 clip_p = u_view_proj * vec4( world_p, 1.0 );

    v_uv = mix( i_uv_rect.xy, i_uv_rect.zw, a_corner );
    v_color_mod = i_color_mod;
    v_emissive = i_emissive;
    v_normal_flag = i_normal_flag;
    v_world_grid = vec4( world_p.x + u_grid_offset.x,
                         world_p.z + u_grid_offset.y,
                         world_p.y,
                         clip_p.w );
    v_local_uv = a_corner;
    v_uv_bounds = i_uv_rect;
    v_mat_extra = vec2( i_origin.w, i_right.w );
    gl_Position = clip_p;
}
