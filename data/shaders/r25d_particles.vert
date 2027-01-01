#version 450

layout(set = 1, binding = 0) uniform ParticleFrameParams {
    vec2 viewport_size;
    vec2 inv_viewport_size;
};

layout(location = 0) in vec2 a_corner;
layout(location = 1) in vec4 i_pos_size;
layout(location = 2) in vec4 i_color;
layout(location = 3) in vec4 i_params;

layout(location = 0) out vec2 v_local;
layout(location = 1) out vec4 v_color;
layout(location = 2) out vec4 v_params;

void main()
{
    vec2 local = a_corner * 2.0 - 1.0;
    vec2 scaled = local * i_pos_size.zw;
    float s = sin( i_params.x );
    float c = cos( i_params.x );
    vec2 rotated = vec2( scaled.x * c - scaled.y * s,
                         scaled.x * s + scaled.y * c );
    vec2 px = i_pos_size.xy + rotated;
    vec2 ndc = vec2( px.x * inv_viewport_size.x * 2.0 - 1.0,
                     1.0 - px.y * inv_viewport_size.y * 2.0 );

    v_local = local;
    v_color = i_color;
    v_params = i_params;
    gl_Position = vec4( ndc, 0.0, 1.0 );
}
