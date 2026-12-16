#version 450
#extension GL_GOOGLE_include_directive : require

layout(set = 0, binding = 0) uniform sampler2D height_tex;
layout(set = 0, binding = 1) uniform sampler2D grid_material_tex;
layout(set = 1, binding = 0) uniform UBO {
    mat4 mvp;
    vec4 cam_right;
    vec4 cam_up;
    vec4 params; // x = reserved, y = display height per logical level
    vec4 sun_dir;
    vec4 water_vertex;
    vec4 water_flow;
    vec4 height_mapping; // xy = grid origin, z = logical level base, w = enabled
};

#include "heightfield3d.glsl"
#include "terrain_grid_geometry3d.glsl"

layout(location = 0) out vec4 v_color;
layout(location = 1) out vec2 v_uv;
layout(location = 2) out float v_flags;
layout(location = 3) out vec3 v_normal;
layout(location = 4) out vec3 v_world;
layout(location = 5) out vec2 v_screen;
layout(location = 6) out float v_wrap;
layout(location = 7) out vec4 v_tile;
layout(location = 8) out vec4 v_emission;
layout(location = 9) out float v_grid;
layout(location = 10) out float v_opacity;

void main()
{
    terrain_grid_vertex_data vertex = decode_terrain_grid_vertex( gl_VertexIndex );
    vec3 world = vertex.world;
    v_color = vec4( 1.0 );
    v_uv = vertex.uv;
    v_flags = vertex.flags;
    v_normal = vertex.normal;
    v_world = world;
    v_wrap = 0.0;
    v_tile = vec4( world.xy, height_mapping.z, 0.0 );
    v_emission = vec4( 0.0 );
    v_grid = vertex.kind;
    v_opacity = 1.0;
    gl_Position = mvp * vec4( world, 1.0 );
    vec2 ndc = gl_Position.xy / gl_Position.w;
    v_screen = vec2( ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5 );
}
