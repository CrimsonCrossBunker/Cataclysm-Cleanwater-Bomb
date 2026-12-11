// Add visible local sun spill to the HDR scene. The world pass stores each
// receiver's roof-mask weight in the emissive target's alpha, resolved from the
// surface's own logical level, so this pass never infers a level from depth.
// The raw source limits double-lighting at the center of the direct-sun patch
// without erasing its luminous core.

#version 450

layout(set = 2, binding = 0) uniform sampler2D bounce_raw_tex;
layout(set = 2, binding = 1) uniform sampler2D bounce_blur_tex;
layout(set = 2, binding = 2) uniform sampler2D depth_tex;
layout(set = 2, binding = 3) uniform sampler2D material_tex;

layout(set = 3, binding = 0) uniform BounceApplyUBO {
    vec4 ray_params;   // x = tan(fov/2), y = aspect, z = near, w = far
    vec4 bounce_params; // x = gain, y/z = distance fade start/end
};

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

float linear_depth( float depth )
{
    float zn = ray_params.z;
    float zf = ray_params.w;
    return zn * zf / max( zf - depth * ( zf - zn ), 1.0e-5 );
}

void main()
{
    ivec2 size = textureSize( depth_tex, 0 );
    ivec2 pixel = clamp( ivec2( v_uv * vec2( size ) ), ivec2( 0 ), size - 1 );
    float depth = texelFetch( depth_tex, pixel, 0 ).r;
    if( depth >= 0.999999 ) {
        out_color = vec4( 0.0 );
        return;
    }
    float view_depth = linear_depth( depth );
    // Alpha: 0 outdoor, 0.25 fully roofed receiver, 1 water surface, and
    // negative for sun portals and remembered terrain, which receive nothing.
    float receiver = texelFetch( material_tex, pixel, 0 ).a;
    float indoor = ( receiver > 0.0 && receiver < 0.5 ) ? receiver * 4.0 : 0.0;
    float distance_fade = 1.0 - smoothstep( bounce_params.y, bounce_params.z, view_depth );
    if( indoor <= 0.0 || distance_fade <= 0.0 ) {
        out_color = vec4( 0.0 );
        return;
    }

    vec3 raw = max( texture( bounce_raw_tex, v_uv ).rgb, vec3( 0.0 ) );
    vec3 blurred = max( texture( bounce_blur_tex, v_uv ).rgb, vec3( 0.0 ) );
    float direct_luma = dot( raw, vec3( 0.2126, 0.7152, 0.0722 ) );
    float shadow_weight = 1.0 - smoothstep( 0.02, 0.35, direct_luma );
    vec3 indirect = min( blurred, vec3( 3.0 ) ) * bounce_params.x * indoor *
                    distance_fade * mix( 0.45, 1.0, shadow_weight );
    out_color = vec4( indirect, 0.0 );
}
