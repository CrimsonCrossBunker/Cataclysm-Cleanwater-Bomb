#version 450

layout(set = 1, binding = 0) uniform LodTerrainParams {
    mat4 u_view_proj;
    vec4 u_grid_offset; // xy = grid_offset_xy, z = focus_depth, w = 0
    vec4 u_lod_origin;  // x = cache_origin_x - cam_abs_x, y = -terrain_ref_m, z = cache_origin_y - cam_abs_y, w = vertical_scale
};

layout(location = 0) in vec3 a_pos;       // cache-relative X, elevation metres Y, cache-relative Z
layout(location = 1) in vec3 a_normal;    // unit world normal
layout(location = 2) in vec4 a_color_mat; // rgb = sRGB biome color, a = material_flag (0.82 land, 0.86 water)

layout(location = 0) out vec3 v_normal;
layout(location = 1) out vec4 v_color_mat;
layout(location = 2) out vec4 v_world_grid;
layout(location = 3) out vec2 v_abs_xz;

void main()
{
    vec3 wp = vec3( a_pos.x + u_lod_origin.x,
                    ( a_pos.y + u_lod_origin.y ) * u_lod_origin.w - 0.10,
                    a_pos.z + u_lod_origin.z );
    vec4 clip_p = u_view_proj * vec4( wp, 1.0 );

    v_normal = normalize( a_normal );
    v_color_mat = a_color_mat;
    v_world_grid = vec4( wp.x + u_grid_offset.x, wp.z + u_grid_offset.y, wp.y, clip_p.w );
    v_abs_xz = a_pos.xz;
    gl_Position = clip_p;
}
