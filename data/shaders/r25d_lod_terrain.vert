#version 450

layout(set = 1, binding = 0) uniform LodTerrainParams {
    mat4 u_view_proj;
    vec4 u_grid_offset; // xy = grid_offset_xy, z = focus_depth, w = 0
    vec4 u_lod_origin;  // x = cache_origin_x - cam_abs_x, y = -terrain_ref_m, z = cache_origin_y - cam_abs_y, w = vertical_scale
    vec4 u_world_meta;  // xy = wrapped cache origin [0..4096), z = time_sec, w = 0
};

layout(location = 0) in vec3 a_pos;       // cache-relative X, elevation metres Y, cache-relative Z
layout(location = 1) in vec3 a_normal;    // unit world normal
layout(location = 2) in vec4 a_color_mat; // rgb = sRGB biome color, a = material_flag (0.80/0.82 land, 0.86 water)

layout(location = 0) out vec3 v_normal;
layout(location = 1) out vec4 v_color_mat;
layout(location = 2) out vec4 v_world_grid;
layout(location = 3) out vec4 v_abs_meta;

void main()
{
    vec2 rel_xz = vec2( a_pos.x + u_lod_origin.x, a_pos.z + u_lod_origin.z );
    float h_dist = length( rel_xz );
    float boost = mix( 1.0, 1.75, smoothstep( 140.0, 1800.0, h_dist ) );
    vec3 wp = vec3( rel_xz.x,
                    ( a_pos.y + u_lod_origin.y ) * u_lod_origin.w * boost - 0.10,
                    rel_xz.y );
    vec4 clip_p = u_view_proj * vec4( wp, 1.0 );

    v_normal = normalize( vec3( a_normal.x * boost, a_normal.y, a_normal.z * boost ) );
    v_color_mat = a_color_mat;
    v_world_grid = vec4( wp.x + u_grid_offset.x, wp.z + u_grid_offset.y, wp.y, clip_p.w );
    v_abs_meta = vec4( a_pos.x + u_world_meta.x, a_pos.z + u_world_meta.y, a_pos.y, u_world_meta.z );
    gl_Position = clip_p;
}
