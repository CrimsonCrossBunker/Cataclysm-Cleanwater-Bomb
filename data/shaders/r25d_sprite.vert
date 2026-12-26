#version 450

layout(set = 1, binding = 0) uniform FrameParams {
    vec2 viewport_size;
    vec2 inv_viewport_size;
};

layout(location = 0) in vec2 a_corner;
layout(location = 1) in vec4 i_dst_rect;
layout(location = 2) in vec4 i_uv_rect;
layout(location = 3) in vec4 i_color_mod;
layout(location = 4) in vec4 i_emissive;
layout(location = 5) in vec4 i_meta;

layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_color_mod;
layout(location = 2) out vec4 v_emissive;
layout(location = 3) out vec4 v_meta;
layout(location = 4) out vec2 v_local_uv;

void main()
{
    int flip_bits = int( i_meta.y + 0.5 );
    vec2 uv_t = a_corner;
    if( ( flip_bits & 1 ) != 0 ) {
        uv_t.x = 1.0 - uv_t.x;
    }
    if( ( flip_bits & 2 ) != 0 ) {
        uv_t.y = 1.0 - uv_t.y;
    }
    v_uv = mix( i_uv_rect.xy, i_uv_rect.zw, uv_t );
    v_local_uv = a_corner;
    v_color_mod = i_color_mod;
    v_emissive = i_emissive;
    v_meta = i_meta;

    vec2 centered = ( a_corner - vec2( 0.5 ) ) * i_dst_rect.zw;
    float s = sin( i_meta.x );
    float c = cos( i_meta.x );
    vec2 rotated = vec2( centered.x * c - centered.y * s,
                         centered.x * s + centered.y * c );
    vec2 px = i_dst_rect.xy + i_dst_rect.zw * 0.5 + rotated;
    vec2 ndc = vec2( px.x * inv_viewport_size.x * 2.0 - 1.0,
                     1.0 - px.y * inv_viewport_size.y * 2.0 );
    gl_Position = vec4( ndc, 0.0, 1.0 );
}
