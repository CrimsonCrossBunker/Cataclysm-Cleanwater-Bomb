#version 450

layout(set = 1, binding = 0) uniform FrameParams {
    mat4 u_view_proj;
    vec4 u_grid_offset; // xy = grid_offset_xy, z = focus_depth, w = 0
};

layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec2 a_uv;

layout(location = 3) in vec4 i_pos_scale; // xyz = world bottom-center, w = uniform scale
layout(location = 4) in vec4 i_rot_meta;  // x = yaw_rad, y = material_flag, z = desat_amount, w = emissive_strength
layout(location = 5) in vec4 i_color_mod; // rgba

layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec4 v_world_grid;
layout(location = 3) out vec4 v_color_mod;
layout(location = 4) out vec4 v_meta;

void main()
{
    float ca = cos( i_rot_meta.x );
    float sa = sin( i_rot_meta.x );
    float s = i_pos_scale.w;

    vec3 lp = a_pos * s;
    vec3 wp = vec3( lp.x * ca + lp.z * sa, lp.y, -lp.x * sa + lp.z * ca ) + i_pos_scale.xyz;
    vec3 wn = vec3( a_normal.x * ca + a_normal.z * sa, a_normal.y, -a_normal.x * sa + a_normal.z * ca );

    vec4 clip_p = u_view_proj * vec4( wp, 1.0 );
    v_uv = a_uv;
    v_normal = normalize( wn );
    v_world_grid = vec4( wp.x + u_grid_offset.x, wp.z + u_grid_offset.y, wp.y, clip_p.w );
    v_color_mod = i_color_mod;
    v_meta = i_rot_meta;
    gl_Position = clip_p;
}
