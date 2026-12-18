#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require
// vkclean -- SPLIT TRANSPARENCY PICK DEPTH SEED (LLCleanBlendSplitVK::recordPickDepthSeed).
//
// Fullscreen pass into mFrontDepth (D32_SFLOAT_S8_UINT, stencil cleared to 0, no color attachment) before
// g_bs_pick: seeds depth with the opaque scene depth pushed BACK by the #731 tolerance's widest window
// (exact conservative lower bound on bsDepthKeep() in clean_draw.frag) so hardware Early-Z / ZCULL rejects
// occluded alpha fragments behind opaque walls/terrain/avatars before launching bsPickMain.
#include "clean_frame_info.glsl"    // ssr.blend_tol
#include "clean_draw_view.glsl"     // pc: the main view (u_inv_view_proj)
layout(set = 0, binding = 40) uniform sampler2DArray uBlendSceneDepth;

void main()
{
    const ivec2 res = textureSize(uBlendSceneDepth, 0).xy;
    const ivec3 zt = ivec3(clamp(ivec2(gl_FragCoord.xy), ivec2(0), res - 1), 0);
    const float zO = texelFetch(uBlendSceneDepth, zt, 0).r;
    float zOut = 0.0;
    if (zO > 0.0)
    {
        const float kz = pc.u_inv_view_proj[2][3];
        const float i33 = pc.u_inv_view_proj[3][3];
        if (kz > 1e-12)
        {
            const float vO = 1.0 / max(kz * zO + i33, 1e-12);
            const float graze = max(ssr.blend_tol.z, 1.0);
            const float b = ssr.blend_tol.x * graze;
            const float s = max(ssr.blend_tol.y * graze, 2e-5);
            if (s < 0.9)
            {
                // Exact upper bound on bsDepthKeep() view depth: vF - vO <= b + s * vF => vF <= (vO + b) / (1 - s).
                const float vMax = ((vO + b) / (1.0 - s)) * 1.02 + 1e-4;
                const float zMax = (1.0 / vMax - i33) / kz;
                // Strictly below zO (and below any fp32-rounded zF that passes bsDepthKeep) so
                // coplanar fragments (zF == zO) pass reversed-Z GREATER cleanly.
                zOut = max(min(zMax, zO) - max(zO * 1e-6, 1e-7), 0.0);
            }
        }
    }
    gl_FragDepth = zOut;
}
