#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require
// vkclean -- MBOIT PRE-MOMENTS OPAQUE DEPTH PUSH (RenderVKAlphaMBOIT full-res Early-Z; LLCleanAlphaMBOITVK).
//
// Fullscreen depth-only triangle into mboitCutoffDepth (no colour; depth compare ALWAYS, write on), run
// immediately before full-resolution g_p2_mb_moments* (!mHalf). Writes each pixel's opaque scene depth
// pushed BACK by a provably conservative upper bound on the #731 blend depth tolerance (mbDepthKeep in
// clean_draw.frag), so hardware Early-Z / Hi-Z (reversed-Z GEQUAL, depthWrite off) rejects occluded alpha
// geometry BEFORE launching mbMomentsMain() while guaranteeing zero quality loss (mbDepthKeep still applies
// the exact per-fragment tolerance test to every surviving fragment).
//
// Exact bound derivation (perspective, reversed-Z: iw = 1/v = kz * z + i33 with kz > 0):
//   mbDepthKeep keeps a fragment behind zO iff:
//     secTheta * (vF - vO) <= max((base + scale * secTheta * vF) * graze, 2e-5 * secTheta * vF)
//   where secTheta = distF / vF >= 1.0 (by Cauchy-Schwarz: vF = |dot(p - cam, fwd)| <= ||p - cam|| = distF)
//   and graze <= grazeMax = max(ssr.blend_tol.z, 1.0). Dividing by secTheta >= 1.0 gives:
//     vF - vO <= base * grazeMax + max(scale * grazeMax, 2e-5) * vF = B + K * vF
//   => vF <= vO + (B + K * vO) / (1 - K)  for K < 1.
#include "clean_frame_info.glsl"    // ssr.blend_tol
#include "clean_draw_view.glsl"     // pc: the main view (u_inv_view_proj)
#define MB_SET 2
#include "clean_mboit.glsl"
layout(set = 0, binding = 40) uniform sampler2DArray uBlendSceneDepth;

void main()
{
    const ivec2 px = ivec2(gl_FragCoord.xy);
    const float zO = texelFetch(uBlendSceneDepth, ivec3(px, 0), 0).r;
    const float kz = pc.u_inv_view_proj[2][3];
    const float i33 = pc.u_inv_view_proj[3][3];
    float zOut = 0.0;   // sky / orthographic / degenerate: everything passes reversed-Z GEQUAL
    if (zO > 0.0 && mb.flags.z == 0u && kz > 1e-12)
    {
        const float iwO = kz * zO + i33;
        if (iwO > 1e-12)
        {
            const float vO = 1.0 / iwO;
            const float graze = max(ssr.blend_tol.z, 1.0);
            const float B = ssr.blend_tol.x * graze;
            const float K = max(ssr.blend_tol.y * graze, 2e-5);
            if (K < 0.99)
            {
                const float dv = ((B + K * vO) / (1.0 - K)) * 1.02;
                const float zPush = (1.0 / (vO + dv) - i33) / kz;
                // Guard against fp32 rounding between gl_FragCoord.w and kz * gl_FragCoord.z + i33.
                zOut = clamp(zPush - max(zPush * 1e-6, 1e-7), 0.0, 1.0);
            }
        }
    }
    gl_FragDepth = zOut;
}
