#version 450

layout(set = 2, binding = 0) uniform sampler2D u_atlas;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_alpha_mode;

void main()
{
    if( v_alpha_mode.y > 0.5 ) {
        if( v_alpha_mode.x < 0.25 ) {
            discard;
        }
        return;
    }
    float alpha = texture( u_atlas, v_uv ).a * v_alpha_mode.x;
    if( alpha < 0.25 ) {
        discard;
    }
}
