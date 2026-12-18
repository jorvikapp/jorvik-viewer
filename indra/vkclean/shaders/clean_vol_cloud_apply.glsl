// vkclean -- VOLUMETRIC CLOUDS (#719): Pass 2 screen-cloud occlusion helper.
//
// Samples the finalized half-res cloud layer (mMarchA = pre-aerial-perspectived + lightning
// RGBA, mMarchB = entry distance, mean distance, opacity, scene distance; both written by
// clean_vol_cloud_aerial.comp) in draw set 0 bindings 31 / 32 so Pass 2 alpha-blend surfaces
// and particles lying behind a volumetric cloud (dist > entry) are attenuated and covered by
// the cloud instead of drawing in front of it, while objects in front stay cleanly in front.
//
// Zero texture fetches when clouds are off, on pre-water draws when clouds composite after
// water (mode 2), or on normal ground scenes where the camera-to-fragment segment does not
// overlap the cloud slab [ssr.vol_clouds[0].y, ssr.vol_clouds[0].z].
#ifndef CLEAN_VOL_CLOUD_APPLY_GLSL
#define CLEAN_VOL_CLOUD_APPLY_GLSL

layout(set = 0, binding = 31) uniform sampler2DArray uCloudScreenA;   // linear clamp: finalized (C.rgb, T_c)
layout(set = 0, binding = 32) uniform sampler2DArray uCloudScreenB;   // nearest clamp: (entry, dmean, opacity, sceneDist)

const uint VC_POST_PUSH = 0x00400000u;   // == LLCleanRendererVK::kPushBsPost / clean_bs_common.glsl BS_POST_PUSH

// Returns (C.rgb, T_c) to composite over a Pass 2 fragment at world position P from eye O.
// Identity (0, 0, 0, 1) when no cloud lies in front of the fragment.
// unjitterUv: true when uv comes from jittered gl_FragCoord; false when already unjittered (taa_cur_vp).
vec4 volCloudApplySample(vec3 P, vec3 O, vec2 uv, bool isPostWater, bool unjitterUv)
{
    const float mode = ssr.vol_clouds[2].w;
    if (mode < 0.5) return vec4(0.0, 0.0, 0.0, 1.0);
    if (mode > 1.5 && !isPostWater) return vec4(0.0, 0.0, 0.0, 1.0);

    // Planar slab early-out: zero texture fetches whenever eye and fragment lie on the same
    // side of the cloud slab (all normal ground scenes below base, or space scenes above top).
    const float base = ssr.vol_clouds[0].y;
    const float top  = ssr.vol_clouds[0].z;
    if (max(O.z, P.z) <= base || min(O.z, P.z) >= top) return vec4(0.0, 0.0, 0.0, 1.0);

    if (unjitterUv && ssr.taa_params.w > 0.5)
        uv -= 0.5 * ssr.taa_jitter.zw;
    uv = clamp(uv, vec2(0.0), vec2(1.0));

    const int eyeL = int(CLEAN_VIEW);
    const vec4 clLin = textureLod(uCloudScreenA, vec3(uv, float(eyeL)), 0.0);
    if (clLin.a >= 0.999 && dot(clLin.rgb, vec3(1.0)) <= 1e-5)
        return vec4(0.0, 0.0, 0.0, 1.0);

    const vec2 cdim = ssr.vol_clouds[3].xy;
    const vec2 cp = uv * cdim - 0.5;
    const ivec2 c0 = ivec2(floor(cp));
    const vec2 f = cp - vec2(c0);
    const ivec2 cmax = ivec2(cdim) - 1;
    const ivec2 q00 = clamp(c0, ivec2(0), cmax);
    const ivec2 q10 = clamp(c0 + ivec2(1, 0), ivec2(0), cmax);
    const ivec2 q01 = clamp(c0 + ivec2(0, 1), ivec2(0), cmax);
    const ivec2 q11 = clamp(c0 + ivec2(1, 1), ivec2(0), cmax);
    const float e00 = texelFetch(uCloudScreenB, ivec3(q00, eyeL), 0).x;
    const float e10 = texelFetch(uCloudScreenB, ivec3(q10, eyeL), 0).x;
    const float e01 = texelFetch(uCloudScreenB, ivec3(q01, eyeL), 0).x;
    const float e11 = texelFetch(uCloudScreenB, ivec3(q11, eyeL), 0).x;

    const float dist = length(P - O);
    if (dist <= min(min(e00, e10), min(e01, e11)))
        return vec4(0.0, 0.0, 0.0, 1.0);
    if (dist > max(max(e00, e10), max(e01, e11)))
        return vec4(max(clLin.rgb, vec3(0.0)), clamp(clLin.a, 0.0, 1.0));

    const float w00 = (1.0 - f.x) * (1.0 - f.y);
    const float w10 = f.x * (1.0 - f.y);
    const float w01 = (1.0 - f.x) * f.y;
    const float w11 = f.x * f.y;
    vec4 acc = vec4(0.0);
    if (dist > e00) acc += w00 * texelFetch(uCloudScreenA, ivec3(q00, eyeL), 0); else acc.a += w00;
    if (dist > e10) acc += w10 * texelFetch(uCloudScreenA, ivec3(q10, eyeL), 0); else acc.a += w10;
    if (dist > e01) acc += w01 * texelFetch(uCloudScreenA, ivec3(q01, eyeL), 0); else acc.a += w01;
    if (dist > e11) acc += w11 * texelFetch(uCloudScreenA, ivec3(q11, eyeL), 0); else acc.a += w11;
    return vec4(max(acc.rgb, vec3(0.0)), clamp(acc.a, 0.0, 1.0));
}

#endif
