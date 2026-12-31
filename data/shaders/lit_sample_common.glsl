// Shared uniforms, texel decoding, color helpers, and per-tile sampling for
// the smooth lighting shaders. smooth_lighting.h holds the C++ side of this
// contract.
//
// Include memory_presets.glsl before this file: lit_memory_rgb calls into it.
//
// Vertex colors carry light map coordinates in texels, rows counted over the
// whole stacked texture: xy is where the vertex falls on the ground plane, z
// the column of the sprite's own cell plus the standing marker for a standing
// sprite, w the row of its own cell.
//
// Light texels, left of u_size.w: r light, 0 at the vision threshold to 1 at
// full light; g and b red and green shares of the illumination color; a flag
// bits, see u_flags. Reach texels, from u_size.w on: the 25 bit mask of cells
// within two of a cell its light may be filtered from, little endian.

layout(set = 2, binding = 1) uniform sampler2D u_lightmap;

layout(set = 3, binding = 0) uniform lit_params {
    // x, y: light map size in texels; z: rows per z level; w: first reach column
    ivec4 u_size;
    // x: memory look, 0 to 3 the named presets, u_flags.z custom;
    // y: 1 to take each tile's own light rather than filter;
    // z: 1 to fade out of sight into the memory look, 0 into darkness;
    // w: 1 for iso
    ivec4 u_mode;
    // x: flag of a tile seen in detail; y: flag of a light barrier;
    // z: memory look id of the custom preset;
    // w: flag of a cell whose reachable 5x5 detail neighbors all share its light and chroma
    ivec4 u_flags;
    // x: brightness at the vision threshold; y: standing marker; z: light
    // from which sprites keep their full color; w: share of night vision's
    // look low light keeps
    vec4 u_tone;
    // custom memory look: rgb dark color, w gamma; rgb light color
    vec4 u_custom_dark;
    vec4 u_custom_light;
    // x: light over which night vision hands over to the overexposed look;
    // y: how far a fully colored light mixes a pixel toward its color
    vec4 u_look;
};

// cells the cubic B-spline reads each side of the sample point, and the side
// of the square the reach masks cover
const int FILTER_REACH = 2;
const int FILTER_WINDOW = 2 * FILTER_REACH + 1;
// sight edge fades over this band of the in-sight fraction
const float SIGHT_EDGE_START = 0.3;
const float SIGHT_EDGE_END = 0.7;
// filter weights below this count as nothing admitted
const float MIN_WEIGHT = 1.0e-4;

struct lit_sample {
    // 0 at vision threshold to 1 at full light
    float light;
    // illumination as a channel multiplier, brightest channel 1
    vec3 hue;
    // how far in sight, 0 to 1
    float visible;
};

struct lit_texel {
    bool valid;
    float light;
    vec3 chroma;
    bool detail;
    bool barrier;
    bool uniform_reach;
};

// light texel at `cell`, empty outside the light columns or the rows of
// z level `level`: a sample never leaves its own level
lit_texel fetch_light(ivec2 cell, int level)
{
    lit_texel o;
    o.valid = false;
    o.light = 0.0;
    o.chroma = vec3(0.0);
    o.detail = false;
    o.barrier = false;
    o.uniform_reach = false;
    int top = level * u_size.z;
    if (cell.x < 0 || cell.x >= u_size.w || cell.y < top || cell.y >= top + u_size.z) {
        return o;
    }
    vec4 t = texelFetch(u_lightmap, cell, 0);
    int flags = int(t.a * 255.0 + 0.5);
    o.valid = true;
    o.light = t.r;
    o.chroma = vec3(t.g, t.b, max(1.0 - t.g - t.b, 0.0));
    o.detail = (flags & u_flags.x) != 0;
    o.barrier = (flags & u_flags.y) != 0;
    o.uniform_reach = (flags & u_flags.w) != 0;
    return o;
}

vec3 chroma_hue(vec3 chroma)
{
    return chroma / max(max(chroma.r, chroma.g), max(chroma.b, MIN_WEIGHT));
}

// `rgb` mixed toward the light's color at its own brightness, or as near it
// as the screen shows; `hue` is 1 - w + w * color, w the light's colored share
vec3 mix_in_hue(vec3 rgb, vec3 hue)
{
    float strength = 1.0 - min(min(hue.r, hue.g), hue.b);
    if (strength <= 0.0) {
        return rgb;
    }
    vec3 color = (hue - 1.0 + strength) / strength;
    // the pixel's brightness in the light's color, as far as that fits on
    // screen: color's brightest channel is 1, so a scale over 1 would clip
    float scale = min((rgb.r + rgb.g + rgb.b) / max(color.r + color.g + color.b, 3.0 * MIN_WEIGHT),
                      1.0);
    return mix(rgb, color * scale, u_look.y * strength);
}

// memory overlay look out-of-sight light fades into
vec3 lit_memory_rgb(vec3 rgb)
{
    if (u_mode.x == u_flags.z) {
        return memory_mixer(rgb, u_custom_dark.rgb, u_custom_light.rgb, u_custom_dark.w);
    }
    return memory_preset(u_mode.x, rgb);
}

// per-tile light sample for LIGHTING_MODE = "smooth": one texelFetch, no loops
lit_sample sample_light_tile(vec4 coords)
{
    float column = coords.z + 0.5 * u_tone.y;
    ivec2 cell = ivec2(int(floor(column)), int(floor(coords.w + 0.5)));
    int level = cell.y / u_size.z;
    lit_texel own = fetch_light(cell, level);
    lit_sample s;
    s.light = own.light;
    s.hue = chroma_hue(own.chroma);
    s.visible = own.detail ? 1.0 : 0.0;
    return s;
}
