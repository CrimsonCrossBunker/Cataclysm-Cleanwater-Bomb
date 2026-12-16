#version 450
#extension GL_GOOGLE_include_directive : require

layout(set = 0, binding = 0) uniform sampler2D height_tex;
layout(set = 0, binding = 1) uniform sampler2D grid_material_tex;
layout(set = 1, binding = 0) uniform UBO {
    mat4 mvp;
    vec4 cam_right;
    vec4 cam_up;
    vec4 params;
    vec4 sun_dir;
    vec4 water_vertex;
    vec4 water_flow;
    vec4 height_mapping;
};

#include "heightfield3d.glsl"
#include "terrain_grid_geometry3d.glsl"

void main()
{
    terrain_grid_vertex_data vertex = decode_terrain_grid_vertex( gl_VertexIndex );
    gl_Position = mvp * vec4( vertex.world, 1.0 );
}
