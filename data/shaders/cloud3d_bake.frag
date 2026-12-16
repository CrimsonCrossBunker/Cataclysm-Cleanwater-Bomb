// Bakes the two cloud coverage layers over a square region of the cloud plane
// into one small texture: R = low layer, G = high layer. The world shader
// projects each fragment along the sun onto the cloud plane and samples this
// texture instead of evaluating the cloud noise per pixel.

#version 450
#extension GL_GOOGLE_include_directive : require

#include "atmosphere3d.glsl"

layout(set = 3, binding = 0) uniform CloudBakeUBO {
    vec4 region;  // xy = region centre on the cloud plane, zw = 1 / region size
    vec4 mapping; // xy = map origin, z = cloud scale, w = storminess
    vec4 wind;    // xy = cloud drift, z = cloudiness
};

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_coverage;

void main()
{
    vec2 cloud_xy = region.xy + ( v_uv - 0.5 ) / region.zw;
    vec2 low_coordinates = atmosphere_cloud_coordinates( cloud_xy, mapping.xy, wind.xy, mapping.z );
    vec2 high_coordinates = atmosphere_high_cloud_coordinates( cloud_xy, mapping.xy, wind.xy, mapping.z );
    out_coverage = vec4( atmosphere_low_cloud_coverage( low_coordinates, wind.z, mapping.w ),
                         atmosphere_high_cloud_coverage( high_coordinates, wind.z, mapping.w ),
                         0.0, 1.0 );
}
