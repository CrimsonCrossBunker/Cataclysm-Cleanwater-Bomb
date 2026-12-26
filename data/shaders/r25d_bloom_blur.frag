#version 450

layout(set = 2, binding = 0) uniform sampler2D u_src;

layout(set = 3, binding = 0) uniform BloomBlurParams {
    vec2 texel_step;
    float pad0;
    float pad1;
};

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

void main()
{
    vec3 acc = texture( u_src, v_uv ).rgb * 0.227027;
    acc += texture( u_src, v_uv + texel_step * 1.0 ).rgb * 0.1945946;
    acc += texture( u_src, v_uv - texel_step * 1.0 ).rgb * 0.1945946;
    acc += texture( u_src, v_uv + texel_step * 2.0 ).rgb * 0.1216216;
    acc += texture( u_src, v_uv - texel_step * 2.0 ).rgb * 0.1216216;
    acc += texture( u_src, v_uv + texel_step * 3.0 ).rgb * 0.054054;
    acc += texture( u_src, v_uv - texel_step * 3.0 ).rgb * 0.054054;
    acc += texture( u_src, v_uv + texel_step * 4.0 ).rgb * 0.016216;
    acc += texture( u_src, v_uv - texel_step * 4.0 ).rgb * 0.016216;
    out_color = vec4( max( acc, vec3( 0.0 ) ), 1.0 );
}
