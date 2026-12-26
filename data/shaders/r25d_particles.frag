#version 450

layout(location = 0) in vec2 v_local;
layout(location = 1) in vec4 v_color;
layout(location = 2) in vec4 v_params;

layout(location = 0) out vec4 out_color;

void main()
{
    float kind = v_params.y;
    float alpha = 0.0;
    float r = length( v_local );

    if( kind < 0.5 ) {
        // Soft glowing ember / dust mote / firefly / snow dot.
        alpha = exp( -r * r * 3.8 ) * smoothstep( 1.0, 0.55, r );
    } else if( kind < 1.5 ) {
        // Elongated diagonal rain streak.
        float core = exp( -pow( v_local.x / 0.28, 2.0 ) );
        float len_fade = smoothstep( 1.0, 0.15, abs( v_local.y ) );
        alpha = core * len_fade;
    } else {
        // Expanding impact shockwave ring.
        float ring = exp( -pow( ( r - 0.78 ) / 0.14, 2.0 ) );
        float inner = exp( -pow( r / 0.85, 4.0 ) ) * 0.12;
        alpha = clamp( ring + inner, 0.0, 1.0 ) * smoothstep( 1.02, 0.88, r );
    }

    float final_a = alpha * v_color.a;
    if( final_a < 0.004 ) {
        discard;
    }
    out_color = vec4( v_color.rgb, final_a );
}
