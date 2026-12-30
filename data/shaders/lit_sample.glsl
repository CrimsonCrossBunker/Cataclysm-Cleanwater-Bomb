// Filtered light sampling for the smooth_filtered lighting mode, using
// register-only vec4/uvec4 math (no private stack arrays) and early exits for
// unseen or uniform-neighborhood regions.
//
// include memory_presets.glsl before this file: lit_sample_common.glsl calls
// into it.

#include "lit_sample_common.glsl"

// reach mask of a cell fetch_light found valid
uint fetch_reach(ivec2 cell)
{
    uvec4 b = uvec4(texelFetch(u_lightmap, ivec2(cell.x + u_size.w, cell.y), 0) * 255.0 + 0.5);
    return b.r | (b.g << 8) | (b.b << 16) | (b.a << 24);
}

// cubic B-spline weights for fractional offset t in [0, 1] across taps -1..2
vec4 bspline4(float t)
{
    float g = 1.0 - t;
    float t2 = t * t;
    float g2 = g * g;
    return vec4(
        g2 * g,
        4.0 - 6.0 * t2 + 3.0 * t2 * t,
        4.0 - 6.0 * g2 + 3.0 * g2 * g,
        t2 * t
    ) * (1.0 / 6.0);
}

float select4(vec4 v, int idx)
{
    if (idx == 0) {
        return v.x;
    }
    if (idx == 1) {
        return v.y;
    }
    if (idx == 2) {
        return v.z;
    }
    return v.w;
}

void accum_center_tap(lit_texel t, uint b00, float w_ij, uvec4 masks,
                      inout vec4 w_sum, inout vec4 l_sum,
                      inout vec4 chr_sum, inout vec4 chg_sum, inout vec4 chb_sum)
{
    if (!t.detail) {
        return;
    }
    uvec4 hit = (masks >> uvec4(b00, b00 - 1u, b00 - 5u, b00 - 6u)) & uvec4(1u);
    vec4 wt = vec4(hit) * w_ij;
    w_sum += wt;
    l_sum += wt * t.light;
    // chroma by filter weight alone: weighting it by light would give a faint
    // colored cell its full hue
    chr_sum += wt * t.chroma.r;
    chg_sum += wt * t.chroma.g;
    chb_sum += wt * t.chroma.b;
}

lit_sample sample_light(vec4 coords)
{
    float column = coords.z + 0.5 * u_tone.y;
    ivec2 cell = ivec2(int(floor(column)), int(floor(coords.w + 0.5)));
    bool standing = fract(column) >= u_tone.y;
    int level = cell.y / u_size.z;
    vec2 local = coords.xy - vec2(cell);
    if (standing) {
        // light along the sprite's base line, the same all the way up: the
        // left to right corner diagonal of an iso tile, the middle row of an
        // ortho one. its ground mapping would reach tiles behind it
        if (u_mode.w != 0) {
            local = vec2((local.x + local.y) * 0.5);
        } else {
            local = vec2(local.x, 0.5);
        }
    }
    local = clamp(local, 0.0, 1.0);

    lit_sample s;
    // texel space: centers at whole numbers
    vec2 st = vec2(cell) + local - 0.5;
    ivec2 base = ivec2(floor(st));
    vec2 f = clamp(st - vec2(base), 0.0, 1.0);

    lit_texel c00 = fetch_light(base + ivec2(0, 0), level);
    lit_texel c10 = fetch_light(base + ivec2(1, 0), level);
    lit_texel c01 = fetch_light(base + ivec2(0, 1), level);
    lit_texel c11 = fetch_light(base + ivec2(1, 1), level);

    // 2x2 cells around the sample point that join the own cell through cells of
    // its class: a diagonal walled on both sides is not joined
    int own_k = (cell.y - base.y) * 2 + (cell.x - base.x);
    bool own_barrier = (own_k == 0) ? c00.barrier
                     : (own_k == 1) ? c10.barrier
                     : (own_k == 2) ? c01.barrier : c11.barrier;

    bvec4 joined = bvec4(
        c00.valid && c00.barrier == own_barrier,
        c10.valid && c10.barrier == own_barrier,
        c01.valid && c01.barrier == own_barrier,
        c11.valid && c11.barrier == own_barrier);
    // diagonal joins through either side cell
    if (own_k == 0) {
        joined.w = joined.w && (joined.y || joined.z);
    } else if (own_k == 1) {
        joined.z = joined.z && (joined.x || joined.w);
    } else if (own_k == 2) {
        joined.y = joined.y && (joined.w || joined.x);
    } else {
        joined.x = joined.x && (joined.z || joined.y);
    }

    bvec4 live = bvec4(
        joined.x && c00.detail,
        joined.y && c10.detail,
        joined.z && c01.detail,
        joined.w && c11.detail);

    if (!any(live)) {
        s.light = 0.0;
        s.hue = vec3(1.0);
        s.visible = 0.0;
        return s;
    }

    vec4 bw = vec4((1.0 - f.x) * (1.0 - f.y),
                   f.x * (1.0 - f.y),
                   (1.0 - f.x) * f.y,
                   f.x * f.y);
    vec4 jw = mix(vec4(0.0), bw, joined);
    vec4 aw = mix(vec4(0.0), bw, live);
    float sight_weight = dot(jw, vec4(1.0));
    float sight_sum = dot(aw, vec4(1.0));

    bvec4 need_filter = bvec4(
        live.x && !c00.uniform_reach,
        live.y && !c10.uniform_reach,
        live.z && !c01.uniform_reach,
        live.w && !c11.uniform_reach);

    vec4 cell_light = vec4(c00.light, c10.light, c01.light, c11.light);
    vec4 cell_chr = vec4(c00.chroma.r, c10.chroma.r, c01.chroma.r, c11.chroma.r);
    vec4 cell_chg = vec4(c00.chroma.g, c10.chroma.g, c01.chroma.g, c11.chroma.g);
    vec4 cell_chb = vec4(c00.chroma.b, c10.chroma.b, c01.chroma.b, c11.chroma.b);

    if (any(need_filter)) {
        uvec4 masks = uvec4(
            need_filter.x ? fetch_reach(base + ivec2(0, 0)) : 0u,
            need_filter.y ? fetch_reach(base + ivec2(1, 0)) : 0u,
            need_filter.z ? fetch_reach(base + ivec2(0, 1)) : 0u,
            need_filter.w ? fetch_reach(base + ivec2(1, 1)) : 0u);

        vec4 wx = bspline4(f.x);
        vec4 wy = bspline4(f.y);

        vec4 w_sum = vec4(0.0);
        vec4 l_sum = vec4(0.0);
        vec4 chr_sum = vec4(0.0);
        vec4 chg_sum = vec4(0.0);
        vec4 chb_sum = vec4(0.0);

        // Reuse the 4 center cells already fetched above.
        accum_center_tap(c00, 12u, wx.y * wy.y, masks, w_sum, l_sum, chr_sum, chg_sum, chb_sum);
        accum_center_tap(c10, 13u, wx.z * wy.y, masks, w_sum, l_sum, chr_sum, chg_sum, chb_sum);
        accum_center_tap(c01, 17u, wx.y * wy.z, masks, w_sum, l_sum, chr_sum, chg_sum, chb_sum);
        accum_center_tap(c11, 18u, wx.z * wy.z, masks, w_sum, l_sum, chr_sum, chg_sum, chb_sum);

        // Outer 12 taps of the 4x4 B-spline footprint.
        for (int j = -1; j <= 2; ++j) {
            float wj = select4(wy, j + 1);
            uint row_bit = uint(j + 2) * 5u;
            for (int i = -1; i <= 2; ++i) {
                if (i >= 0 && i <= 1 && j >= 0 && j <= 1) {
                    continue;
                }
                uint b00 = row_bit + uint(i + 2);
                uvec4 hit = (masks >> uvec4(b00, b00 - 1u, b00 - 5u, b00 - 6u)) & uvec4(1u);
                if (any(notEqual(hit, uvec4(0u)))) {
                    lit_texel t = fetch_light(base + ivec2(i, j), level);
                    if (t.detail) {
                        vec4 wt = vec4(hit) * (select4(wx, i + 1) * wj);
                        w_sum += wt;
                        l_sum += wt * t.light;
                        chr_sum += wt * t.chroma.r;
                        chg_sum += wt * t.chroma.g;
                        chb_sum += wt * t.chroma.b;
                    }
                }
            }
        }

        // a detail cell admits itself, at most one cell from the point
        vec4 inv_w = 1.0 / max(w_sum, vec4(MIN_WEIGHT));
        cell_light = mix(cell_light, l_sum * inv_w, need_filter);
        cell_chr = mix(cell_chr, chr_sum * inv_w, need_filter);
        cell_chg = mix(cell_chg, chg_sum * inv_w, need_filter);
        cell_chb = mix(cell_chb, chb_sum * inv_w, need_filter);
    }

    float blend_weight = sight_sum;
    float light_sum = dot(aw, cell_light);
    vec3 chroma_sum = vec3(dot(aw, cell_chr), dot(aw, cell_chg), dot(aw, cell_chb));

    s.light = blend_weight > MIN_WEIGHT ? light_sum / blend_weight : 0.0;
    s.hue = chroma_hue(blend_weight > MIN_WEIGHT ? chroma_sum / blend_weight : vec3(1.0 / 3.0));
    // sight is per tile, so its edge is a staircase; the half contour of its
    // bilinear over same class cells cuts the corners, and a narrow band around
    // it fades the edge without dimming whole tiles
    float in_sight = sight_weight > MIN_WEIGHT ? sight_sum / sight_weight : 0.0;
    s.visible = smoothstep(SIGHT_EDGE_START, SIGHT_EDGE_END, in_sight);
    return s;
}
