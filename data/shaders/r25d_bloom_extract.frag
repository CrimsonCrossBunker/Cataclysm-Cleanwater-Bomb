#version 450

layout(set = 2, binding = 0) uniform sampler2D u_lit;
layout(set = 2, binding = 1) uniform sampler2D u_emissive;

layout(set = 3, binding = 0) uniform BloomExtractParams {
    float threshold;
    float knee;
    float emissive_boost;
    float pad;
};

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_bright;

void main()
{
    vec3 lit = max( texture( u_lit, v_uv ).rgb, vec3( 0.0 ) );
    vec3 em = max( texture( u_emissive, v_uv ).rgb, vec3( 0.0 ) );
    vec3 src = lit + em * emissive_boost;

    float br = max( src.r, max( src.g, src.b ) );
    float soft = clamp( br - threshold + knee, 0.0, 2.0 * knee );
    soft = ( soft * soft ) / ( 4.0 * knee + 1.0e-5 );
    float contrib = max( br - threshold, soft ) / max( br, 1.0e-5 );
    out_bright = vec4( src * contrib, 1.0 );
}
