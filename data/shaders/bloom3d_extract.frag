#version 450

layout(set = 2, binding = 0) uniform sampler2D scene_tex;
layout(set = 2, binding = 1) uniform sampler2D emissive_tex;

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

void main()
{
    vec3 scene = max( texture( scene_tex, v_uv ).rgb, vec3( 0.0 ) );
    vec4 material = texture( emissive_tex, v_uv );
    // Negative alpha below -1.5 marks transmitted sunlight used by the bounce
    // extraction pass. That energy belongs on indoor receivers, not on the
    // window surface itself. Remembered terrain has alpha -1 and zero RGB.
    vec3 emission = material.a < -1.5 ? vec3( 0.0 ) : max( material.rgb, vec3( 0.0 ) );
    // The scene already contains the indoor-masked bounce apply. A little extra
    // emissive weight keeps small lamps and fire readable without blooming every
    // sprite or giving raw outdoor bounce sources a separate unmasked halo.
    vec3 source = scene + emission * 0.35;
    float brightness = dot( source, vec3( 0.2126, 0.7152, 0.0722 ) );
    const float threshold = 1.05;
    const float knee = 0.55;
    float soft = clamp( brightness - threshold + knee, 0.0, 2.0 * knee );
    soft = soft * soft / ( 4.0 * knee + 1.0e-5 );
    float contribution = max( brightness - threshold, soft ) / max( brightness, 1.0e-5 );
    vec3 bright = source * contribution;
    out_color = vec4( bright, 1.0 );
}
