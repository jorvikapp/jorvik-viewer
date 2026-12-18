#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require
// vkclean -- SPLIT TRANSPARENCY, STAGE A0: COLUMN FAR OPAQUE DEPTH (LLCleanBlendSplitVK).
//
// Fullscreen pass at the volume's XY grid resolution (W x H, e.g. 160 x 90 = 14,400 px): computes the
// view depth of the farthest opaque surface over each cell's 3 x 3 neighbourhood ONCE per (x, y) column
// instead of redundantly across all D (64) slices in clean_bs_volume.frag (64x fewer depth fetches and
// inverse-VP projections, bit-identical opaque culling).
#define BS_SET 2
#include "clean_bs_common.glsl"

layout(set = 0, binding = 40) uniform sampler2DArray uBsSceneDepth;
// Compacted active-tile + 16x16 front-depth occupancy bitmask written by clean_bs_front_scan.comp (LLCleanBlendSplitVK).
layout(std430, set = 2, binding = 25) readonly buffer BsTileOcc { uint w[]; } bs_occ;
layout(location = 0) out float outColFar;

void main()
{
    const ivec2 cell = ivec2(gl_FragCoord.xy);
    const vec2 grid = vec2(float(uint(bs.grid.x + 0.5)), float(uint(bs.grid.y + 0.5)));
    const vec2 rs = vec2(float(bs.flags.w & 0xFFFFu), float(bs.flags.w >> 16u));
    const vec2 lo = vec2(cell) / grid * rs;
    const vec2 hi = (vec2(cell) + 1.0) / grid * rs;
    const ivec2 res = textureSize(uBsSceneDepth, 0).xy;
    const vec2 cs = hi - lo;
    // Alpha-column culling (bs.tile.y != 0: Full front mode, no cluster-LOD alpha, no debug view):
    // check the exact 16x16 front-depth occupancy bitmask over the cell's 3x3 neighbourhood (1-cell border).
    // Empty 3x3 neighbourhood -> sentinel -1.0 culls all D slices in clean_bs_volume.frag immediately.
    if (bs.tile.y != 0u)
    {
        const ivec2 pLo = clamp(ivec2(floor(lo - cs)), ivec2(0), res - 1);
        const ivec2 pHi = clamp(ivec2(ceil(hi + cs)) - 1, ivec2(0), res - 1);
        const ivec2 tLo = pLo >> 4;
        const ivec2 tHi = pHi >> 4;
        const uint tiles16X = (uint(res.x) + 15u) >> 4u;
        const uint tiles16Y = (uint(res.y) + 15u) >> 4u;
        const uint occBase = 12u + tiles16X * tiles16Y;
        bool hasAlpha = false;
        for (int ty = tLo.y; ty <= tHi.y && !hasAlpha; ++ty)
        {
            const uint row = uint(ty) * tiles16X;
            for (int tx = tLo.x; tx <= tHi.x; ++tx)
            {
                const uint bit = row + uint(tx);
                if ((bs_occ.w[occBase + (bit >> 5u)] & (1u << (bit & 31u))) != 0u)
                {
                    hasAlpha = true;
                    break;
                }
            }
        }
        if (!hasAlpha)
        {
            outColFar = -1.0;
            return;
        }
    }
    float zmin = 1.0;
    for (int k = 0; k < 13; ++k)
    {
        vec2 f;
        if (k < 4) f = vec2(k & 1, k >> 1) * 0.9 + 0.05;
        else if (k == 4) f = vec2(0.5);
        else { const int n = k - 5 + (k - 5 >= 4 ? 1 : 0); f = vec2(n % 3 - 1, n / 3 - 1) + 0.5; }
        const ivec2 p = clamp(ivec2(lo + f * cs), ivec2(0), res - 1);
        zmin = min(zmin, texelFetch(uBsSceneDepth, ivec3(p, 0), 0).r);
    }
    if (!(zmin > 0.0))
    {
        outColFar = 1e30;
        return;
    }
    const vec2 uv = (lo + hi) * 0.5 / vec2(res);
    const vec4 h = bs.ivp * vec4(uv * 2.0 - 1.0, zmin, 1.0);
    outColFar = abs(h.w) > 1e-12 ? dot(h.xyz / h.w, bs.fwd.xyz) : 1e30;
}
