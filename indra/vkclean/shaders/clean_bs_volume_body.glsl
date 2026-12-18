// vkclean -- SPLIT TRANSPARENCY, STAGE A: shared translucency volume lighting body
// Included by both clean_bs_volume.frag (fullscreen fallback / noise-check reference) and
// clean_bs_volume.comp (indirect compute over compacted active 3D froxels).
//
// Caller must set #version 460, required extensions, #define CLEAN_SKY_LUT, optional
// #define CLEAN_PROJ_SHADOW_RAYQUERY, and (for compute) #define BS_VOL_WORK_READONLY
// before including this file.

#include "clean_view.glsl"
#define CLEAN_MAIN_VIEW_ONLY
#define CLEAN_CLOUD_COMP_FAST_TAIL
#define CLEAN_DEBUG_CONST
const bool kDebugViews = false;
#define CLEAN_SPEC_SETTINGS       // the graphics-setting specialization constants (the live key's)
#define CLEAN_COMPUTE_LIGHT       // no vertex inputs (clean_draw_common.glsl) ...
#define CLEAN_COMPUTE_V_FLAGS 0u  // ... and the opaque rules (no blend-layer sharing / front records)
vec2 g_bs_xy = vec2(0.0);         // the cell centre's main-view pixel
#define CLEAN_FRAG_XY g_bs_xy
// The disc noise's pixel: a HASHED position per cell (constant over frames; the frame phase moves it), never the cell's
// lattice pixel -- IGN on a regular ~24 px lattice is a stripe pattern that crawled column by column (#1678).
vec2 g_bs_noise = vec2(0.0);
#define CLEAN_NOISE_XY g_bs_noise
// ONE sun disc ray per cell and frame, whatever the opaque rule allows (clean_draw_common.glsl rtReceiverRays: up to the
// RT shadow ray count, today 1 -- vkRTShadowRays): the jittered accumulation (TEMPORAL) integrates the disc over frames,
// so a higher count would only add cost here.
#define CLEAN_RT_RECEIVER_RAYS 1u
#include "clean_draw_common.glsl"
#define CLEAN_GI_FORWARD
#define GI_STATE_SET 0
#define GI_STATE_BINDING 53
#define GI_STATE_ACCESS readonly
#define GI_STATE_READONLY
#include "clean_gi_common.glsl"
#include "clean_surface_light.glsl"   // surfacePost and the haze globals (lightSurface itself is not called)
#include "clean_vol_apply.glsl"
#include "clean_weather_veil.glsl"
#define BS_WRITE_VOLUME
#include "clean_bs_common.glsl"
#include "clean_bs_temporal.h"

// The tail at P for colour c (clean_draw.frag main's order for an alpha-blend lit face).
// Every term in the tail (haze, water fog, camera medium, froxel fog, weather veil) is affine in c;
// bsTailPrep(Pc) evaluates the ray's scatter/medium/fog/veil fetches ONCE per cell instead of twice
// (bit-identical to evaluating bsTail(0, Pc) and bsTail(1, Pc) separately, without pulling surfacePost's
// unused distance-fade sky path into this module).
vec3 g_bs_tail_o = vec3(0.0);
vec3 g_bs_tail_s = vec3(1.0);
void bsTailPrep(vec3 P)
{
    const vec3 cam = pc.u_cam_time.xyz;
    vec3 O = vec3(0.0), S = vec3(1.0);
    if (cmOn())
    {
        const vec3 origin = mainReceiverEye(P, cam);
        const CameraTransport ct = cmAt(P, CLEAN_VIEW);
        O = ct.L;
        S = ct.T;
        if (origin.z < waterHeight())
        {
            vec3 rel = P - origin;
            if (P.z > waterHeight()) rel *= clamp((waterHeight() - origin.z) / max(rel.z, 1e-7), 0.0, 1.0);
            const vec4 wf = waterFogLL(rel, origin.z - waterHeight());
            O = O * wf.a + wf.rgb;
            S *= wf.a;
        }
    }
    else
    {
        if (!litDbg(LDBG_NO_HAZE))
        {
            if (waterFogged(P))
            {
                const vec4 wf = waterFogLL(P - cam, cam.z - waterHeight());
                O = wf.rgb;
                S = vec3(wf.a);
            }
            else if (atmosEnabled())
            {
                vec3 add, att;
                atmosScatterHaze(P - cam, add, att);
                O = atmosSrgbToLinear(add * 2.0) * atmosHdrScale();
                S = vec3(att.r);
            }
        }
        if (volOn())
        {
            const vec4 vf = volFogAt(P);
            O = O * vf.a + vf.rgb;
            S *= vf.a;
        }
        if (ssr.weather[15].w > 0.0)
        {
            const float vt = weatherVeilT(P);
            O = O * vt + ssr.weather[15].rgb * (1.0 - vt);
            S *= vt;
        }
    }
    g_bs_tail_o = O;
    g_bs_tail_s = S;
}
vec3 bsTail(vec3 c, vec3 P)
{
    return c * g_bs_tail_s + g_bs_tail_o;
}

#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
// One weighted reservoir step on a single uniform number (clean_vol_light.comp volPickStep).
bool bsPickStep(inout float u, float p)
{
    if (u < p) { u = clamp(u / max(p, 1e-30), 0.0, 0.99999994); return true; }
    u = clamp((u - p) / max(1.0 - p, 1e-30), 0.0, 0.99999994);
    return false;
}
// An opaque shadow ray from P toward light li (a point: to its prim's sphere; a projector: to its near plane).
float bsLightRay(uint li, vec3 P)
{
    const Light L = lights[li];
    if (L.proj_origin.w < 0.5)
    {
        const vec3 C = L.pos_radius.xyz;
        const float nearClip = min(clamp(L.proj_axis.x, 0.0, 0.5 * L.pos_radius.w), RS_POINT_NEAR_MAX);
        const vec3 toL = C - P;
        const float len = length(toL);
        const float tmax = len - nearClip - 0.002;
        if (!(tmax > 0.0)) return 1.0;
        return traceShadowRayOpaque(P, toL / len, 0.0, tmax, RT_MASK_SHADOW & ~RT_MASK_BLEND);
    }
    const vec3 O = L.proj_origin.xyz, A = L.proj_axis.xyz;
    const float nearP = L.tex.z != 0u ? pshadow[L.tex.z - 1u].params.y : 0.0;
    const vec3 toL = O - P;
    const float len = length(toL);
    if (len <= 1e-4) return 1.0;
    const vec3 dir = toL / len;
    const float da = dot(dir, A), dp = dot(P - O, A);
    float tmax = (da < -1e-6) ? (nearP - dp) / da : len;
    tmax = min(tmax, len) - 0.002;
    if (!(tmax > 0.0)) return 1.0;
    return traceShadowRayOpaque(P, dir, 0.0, tmax, RT_MASK_SHADOW & ~RT_MASK_BLEND);
}
// The cell's rotated Weyl number of this frame: a per-cell offset from a FULL-AVALANCHE hash (bsCellHash) plus the
// golden-ratio step. The old offset (the low 16 bits of x*p1 ^ y*p2 ^ z*p3) kept the inputs' low bits almost unmixed:
// along a column the offsets formed a ramp whose sign flipped with the column's parity, so as every cell advanced by
// the same step the pick's choice crawled down one column and up the next (#1678 vertical bars). Spatially white
// offsets leave no front to move; each cell still walks a low-discrepancy sequence (the temporal blend converges it).
float bsSeq(ivec3 c, uint frame)
{
    const uint h = bsCellHash(c).x;
    // (the golden-ratio step in INTEGER (2^32 / phi): a float frame x 0.618 quantises u after ~2^20 frames)
    return float((h + frame * 0x9E3779B9u) >> 8u) * (1.0 / 16777216.0);
}
#endif

// Fast 1-tap hardware bilinear compare for the jittered/accumulated translucency volume
// (matches clean_vol_light.comp volProjShadowMap; preserves translucent tint when enabled).
vec3 bsProjShadowMap(Light L, uint idx, vec3 P)
{
    const ProjShadow s = pshadow[idx];
    if (s.params.w < 0.5) return vec3(1.0);
    const vec3  tl = L.proj_origin.xyz - P;
    const float d  = max(dot(-tl, L.proj_axis.xyz), 0.0);
    const vec3  l  = tl / max(length(tl), 1e-4);
    const vec3  Po = P + l * (s.params.x * d * s.texel.w);
    const vec4  c  = s.vp * vec4(Po - ssr.cam_origin.xyz, 1.0);   // camera-relative (#555)
    if (c.w <= 0.0) return vec3(1.0);
    const vec3 ndc = c.xyz / c.w;
    if (ndc.z >= 1.0 || ndc.z <= 0.0) return vec3(1.0);
    const vec2 uv = ndc.xy * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return vec3(1.0);
    const vec2 t = s.texel.xy;
    const vec2 lo = s.rect.xy + t * 0.5, hi = s.rect.xy + s.rect.zw - t * 0.5;
    const vec2 a = s.rect.xy + uv * s.rect.zw;
    const float vis = texture(uProjShadowAtlas, vec3(clamp(a, lo, hi), ndc.z));
    if (vis > 0.001 && specProjTransOn())
    {
        const vec2 t2 = t * 2.0;
        const vec2 tc = clamp(a, s.rect.xy + t2, s.rect.xy + s.rect.zw - t2);
        const float front = texture(uProjTransDepth, vec3(tc, ndc.z));
        if (front < 0.999) return vis * mix(textureLod(uProjTransColor, tc, 0.0).rgb, vec3(1.0), front);
    }
    return vec3(vis);
}

// One hardware-compare cascade tap (matches clean_vol_light.comp cascadeTap).
float bsCascadeTap(int c, vec3 P)
{
    const vec4 s = shadowSpace(c, P);
    const vec2 uv = s.xy * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || s.z > 1.0) return 1.0;
    return texture(uShadowMap, vec4(uv, float(c), s.z - ssr.shadow_params.x));
}

// Fast 1-tap sun/moon visibility for the jittered/accumulated translucency volume (no PCSS / multi-gather
// PCF; RT twin keeps its single disc ray when specSunTraced()).
float bsSunShadowT(vec3 P, vec3 L, bool accum, out vec3 tint)
{
    tint = vec3(1.0);
    const float cloud = cloudShadowMap(P);
    if (!specSunOn() || litDbg(LDBG_NO_SUN_SHADOW)) return cloud;
    const float vz = dot(P - linfo.cam_pos.xyz, linfo.cam_fwd.xyz);
    if (vz >= ssr.shadow_clip.w) return cloud;
    if (specSunTraced())
    {
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
        const float fade = clamp((vz - ssr.shadow_clip.w * 0.8) / max(ssr.shadow_clip.w * 0.2, 1e-3), 0.0, 1.0);
        // Hardware-opaque shadow ray (matching bsLightRay): background translucency cells do not
        // need the full translucent alpha-walk shader clone (~100k SPV words + heavy RT contention).
        const float sv = mix(traceShadowRayOpaque(P, L, 0.0, ssr.shadow_clip.w, RT_MASK_SHADOW & ~RT_MASK_BLEND), 1.0, fade);
        return sv * cloud;
#else
        return cloud;   // (a traced frame without this twin: unshadowed under the clouds)
#endif
    }
    int c = shadowCascade(vz);
    const float cend = ssr.shadow_clip[c];
    const float t = clamp((vz - cend * 0.8) / max(cend * 0.2, 1e-3), 0.0, 1.0);
    float s;
    if (c < 3)
    {
        if (accum && t > 0.0 && shadowIGN(g_bs_noise) < t) c += 1;
        s = bsCascadeTap(c, P);
        if (!accum && t > 0.0) s = mix(s, bsCascadeTap(c + 1, P), t);
    }
    else
    {
        s = bsCascadeTap(3, P);
        if (t > 0.0) s = mix(s, 1.0, t);
    }
    if (s > 0.001 && specTransOn()) tint = shadowTint(c, P);
    return s * cloud;
}

layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer BsFroxelRef { uint w[]; };

// The local lights at P as three SH channels (+ the picked traced light's estimate, ray-query twin).
void bsLocal(vec3 P, ivec3 cell, inout vec4 shR, inout vec4 shG, inout vec4 shB)
{
    const uint count = uint(linfo.cam_pos.w);
    const bool useFroxel = (linfo.fwd.x | linfo.fwd.y) != 0u;
    const uint c = useFroxel ? 0u : mainClusterProject(P);
    const uint craw = useFroxel ? 0u : cluster_count[c];
    const bool walkAll = clusterWalkAll(craw);
    const uint n = (useFroxel || walkAll) ? min(count, uint(lights.length())) : clusterLen(craw);
    BsFroxelRef fr = BsFroxelRef(linfo.fwd.xy);
    uint fb = 0u, fw = 0u, fbits = 0u;
    const uint fnWords = (min(count, FROXEL_WORDS * 32u) + 31u) >> 5u;
    if (useFroxel)
    {
        // Every volume cell lies on the main view's frustum ray through g_bs_xy; index its froxel
        // tile directly (zero mat4 multiply, no jitter-edge fallback to walking all lights).
        const uvec4 fdims = linfo.fx_dims;
        const uvec2 ft = min(uvec2(max(g_bs_xy, vec2(0.0))) >> fdims.w, fdims.xy - 1u);
        const uint fs = froxelSlice(max(dot(P - FX_EYE(linfo).xyz, linfo.cam_fwd.xyz), 0.0), linfo.fx_slices, fdims.z);
        fb = FX_VIEW_BASE(linfo) + ((fs * fdims.y + ft.y) * fdims.x + ft.x) * FROXEL_WORDS;
    }
    const uint nrec = uint(pshadow.length());
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
    const bool trace = (bs.flags.y & BSF_TRACE) != 0u;
    const float uBase = bsSeq(cell, bs.flags.z);
    // Exact-up-to-4 + 2-exact / 2-stratified-tail direct positive NEE (zero dipole subtraction noise in shadow):
    // up to 4 traced lights are evaluated exactly; past 4, the 2 strongest stay exact and the tail uses 2
    // stratified weighted reservoirs, adding only visible shares (vis = 0 -> exact 0 in shadow).
    uint  exLi[4] = uint[4](0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
    float exW[4]  = float[4](0.0, 0.0, 0.0, 0.0);
    vec3  exE[4]  = vec3[4](vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0));
    vec3  exL[4]  = vec3[4](vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0));
    uint  exCnt   = 0u;
    float tailW   = 0.0;
    float uTail[2]   = float[2](uBase * 0.5, (1.0 + uBase) * 0.5);
    float ampTail[2] = float[2](1.0, 1.0);
    uint  rsLi[2]    = uint[2](0xFFFFFFFFu, 0xFFFFFFFFu);
    vec3  rsE[2]     = vec3[2](vec3(0.0), vec3(0.0));
    vec3  rsL[2]     = vec3[2](vec3(0.0), vec3(0.0));
#endif
    for (uint i = 0u; ; ++i)
    {
        uint li;
        if (useFroxel)
        {
            while (fbits == 0u && fw < fnWords) { fbits = fr.w[fb + fw]; ++fw; }
            if (fbits == 0u) break;
            li = (fw - 1u) * 32u + uint(findLSB(fbits));
            fbits &= fbits - 1u;
        }
        else
        {
            if (i >= n) break;
            li = walkAll ? i : cluster_index[c * CLUSTER_CAP + i];
        }
        if (li >= count) continue;
        const vec4 cf = lights[li].color_falloff;
        vec3 lv;
        float dist;
        const float atten = lightReach(lights[li].pos_radius, cf, P, lv, dist);
        if (atten <= 0.0) continue;
        vec3 l = lv / max(dist, 1e-4);
        vec3 E;
        bool traced = false;
        if (lights[li].proj_origin.w < 0.5)
        {
            E = cf.rgb * atten;
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
            // (points: the ray-traced shadow the forward pass gives them only through pass 15 / the mask)
            traced = trace && lights[li].proj_axis.y < 0.5;
#endif
        }
        else
        {
            const Light L = lights[li];
            vec2 ptc;
            if (!lightProjFrustum(L.proj_mat, P, ptc)) continue;
            l = normalize(L.proj_origin.xyz - P);
            E = projDiffuse(L, -dot(lv, L.proj_axis.xyz), ptc.xy) * atten;
            if (specProjOn() && L.tex.z != 0u && L.tex.z - 1u < nrec && !(pshadow[L.tex.z - 1u].params.w < 0.5))
            {
                if (pshadow[L.tex.z - 1u].params.z > 1.5)
                {
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
                    traced = trace;
#endif
                }
                else E *= bsProjShadowMap(L, L.tex.z - 1u, P);
            }
        }
        if (any(isnan(E)) || any(isinf(E))) continue;
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
        if (traced)
        {
            float w = dot(E, vec3(0.2126, 0.7152, 0.0722));
            if (w > 1e-20)
            {
                uint cLi = li;
                vec3 cE = E, cL = l;
                bool hasTail = false;
                if (tailW == 0.0)
                {
                    [[unroll]] for (int j = 0; j < 4; ++j)
                        if (w > exW[j])
                        {
                            const float tw = exW[j]; const uint tl = exLi[j]; const vec3 te = exE[j], td = exL[j];
                            exW[j] = w; exLi[j] = cLi; exE[j] = cE; exL[j] = cL;
                            w = tw; cLi = tl; cE = te; cL = td;
                        }
                    if (exCnt < 4u)
                    {
                        ++exCnt;
                    }
                    else
                    {
                        // 5th traced light: demote slots 2 & 3 + evicted 5th into the 2 stratified tail reservoirs
                        uint  dLi[3] = uint[3](exLi[2], exLi[3], cLi);
                        float dW[3]  = float[3](exW[2], exW[3], w);
                        vec3  dE[3]  = vec3[3](exE[2], exE[3], cE);
                        vec3  dL[3]  = vec3[3](exL[2], exL[3], cL);
                        exW[2] = 0.0; exLi[2] = 0xFFFFFFFFu;
                        exW[3] = 0.0; exLi[3] = 0xFFFFFFFFu;
                        [[unroll]] for (int d = 0; d < 3; ++d)
                        {
                            const float dw = dW[d];
                            if (!(dw > 1e-20)) continue;
                            tailW += dw;
                            const float p = dw / tailW;
                            [[unroll]] for (int k = 0; k < 2; ++k)
                            {
                                bool take;
                                if (ampTail[k] < 1024.0)
                                {
                                    take = bsPickStep(uTail[k], p);
                                    ampTail[k] /= max(take ? p : 1.0 - p, 1e-6);
                                }
                                else
                                {
                                    const uint rh = bsCellHash(ivec3(cell.xy, cell.z ^ int(dLi[d] * 17u + uint(k) * 31u + bs.flags.z * 97u))).x;
                                    take = float(rh >> 8u) * (1.0 / 16777216.0) < p;
                                }
                                if (take) { rsLi[k] = dLi[d]; rsE[k] = dE[d] / dw; rsL[k] = dL[d]; }
                            }
                        }
                    }
                }
                else
                {
                    [[unroll]] for (int j = 0; j < 2; ++j)
                        if (w > exW[j])
                        {
                            const float tw = exW[j]; const uint tl = exLi[j]; const vec3 te = exE[j], td = exL[j];
                            exW[j] = w; exLi[j] = cLi; exE[j] = cE; exL[j] = cL;
                            w = tw; cLi = tl; cE = te; cL = td;
                        }
                    hasTail = w > 1e-20;
                }
                if (hasTail)
                {
                    tailW += w;
                    const float p = w / tailW;
                    [[unroll]] for (int k = 0; k < 2; ++k)
                    {
                        bool take;
                        if (ampTail[k] < 1024.0)
                        {
                            take = bsPickStep(uTail[k], p);
                            ampTail[k] /= max(take ? p : 1.0 - p, 1e-6);
                        }
                        else
                        {
                            const uint rh = bsCellHash(ivec3(cell.xy, cell.z ^ int(cLi * 17u + uint(k) * 31u + bs.flags.z * 97u))).x;
                            take = float(rh >> 8u) * (1.0 / 16777216.0) < p;
                        }
                        if (take) { rsLi[k] = cLi; rsE[k] = cE / w; rsL[k] = cL; }
                    }
                }
            }
            continue;
        }
#endif
        shR += bsShDelta(E.r, l); shG += bsShDelta(E.g, l); shB += bsShDelta(E.b, l);
    }
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
    if (tailW > 0.0)
    {
        exLi[2] = rsLi[0]; exE[2] = rsE[0] * (tailW * 0.5); exL[2] = rsL[0];
        exLi[3] = rsLi[1]; exE[3] = rsE[1] * (tailW * 0.5); exL[3] = rsL[1];
    }
    [[dont_unroll]] for (int j = 0; j < 4; ++j)
    {
        if (exLi[j] == 0xFFFFFFFFu) continue;
        const float vis = bsLightRay(exLi[j], P);
        if (vis > 0.0)
        {
            const vec3 Ev = exE[j] * vis;
            shR += bsShDelta(Ev.r, exL[j]); shG += bsShDelta(Ev.g, exL[j]); shB += bsShDelta(Ev.b, exL[j]);
        }
    }
#endif
}

// Dual-normal (+Z and -Z) irradiance-only probe lookup in ONE cluster walk (1x cluster lookup,
// 1x probeClusterFactors / probeTopNWeights, 1x probeWeight per probe; bit-identical to two
// sampleProbesEx calls with N = +Z and N = -Z).
void bsProbeIrrDualAccum(Probe p, vec3 P, vec3 au, vec3 ad, float w, inout vec3 isU, inout vec3 isD)
{
    const vec3 ctr = p.sphere.xyz;
    vec3 ndU = vec3(0.0, 0.0, 1.0), ndD = vec3(0.0, 0.0, -1.0);
    if (p.params.z > 0.5)
    {
        ndU = probeBoxHit(p, P, ndU, 3.0) - ctr;
        ndD = probeBoxHit(p, P, ndD, 3.0) - ctr;
    }
    const float amb = max(phdr.info.z, p.params.x);
    const float mixA = min(amb, 1.0);
    const vec3 itxU = textureLod(uProbeIrradiance, vec4(ndU, float(p.idx.x)), 0.0).rgb;
    const vec3 itxD = textureLod(uProbeIrradiance, vec4(ndD, float(p.idx.x)), 0.0).rgb;
    isU += mix(au, itxU * amb, mixA) * w;
    isD += mix(ad, itxD * amb, mixA) * w;
}
void bsSampleProbesDual(vec3 P, vec3 au, vec3 ad, inout vec3 Eu, inout vec3 Ed)
{
#ifdef CLEAN_ABL_PROBE_WALK
    return;
#endif
    if (phdr.info.w < 0.5 || probeCapture() || litDbg(LDBG_NO_PROBES)) return;
    if (uint(phdr.info.x) == 0u) return;
    const uint c = mirrorPass() ? mainClusterProject(P) : mainClusterFrag(P);
    const uint n = litDbg(LDBG_PROBE0_ONLY) ? 0u : min(probe_count[c] & 0xFFFFu, PROBE_CLUSTER_CAP);
    const uint topN = specProbeTopN();
    vec3 isU = vec3(0.0), isD = vec3(0.0);
    if (topN > 0u && n + 1u > topN)
    {
        uint bi[PROBE_TOPN_MAX + 1];
        float bw[PROBE_TOPN_MAX + 1];
        if (probeTopNWeights(c, n, topN, P, bi, bw) == 0u) return;
        for (uint j = 0u; j < topN; ++j)
        {
            uint id; float w;
            probeTopNPick(bi, bw, j, id, w);
            if (w <= 0.0) continue;
            bsProbeIrrDualAccum(probes[id], P, au, ad, w, isU, isD);
        }
    }
    else
    {
        vec3 gk;
        if (!probeClusterFactors(c, n, P, gk)) return;
        for (uint k = 0u; k <= n; ++k)
        {
            const uint pi = (k == n) ? 0u : probe_index[c * PROBE_CLUSTER_CAP + k];
            if (probeIdxBad(pi)) continue;
            const Probe p = probes[pi];
            float w, dw;
            if (!probeWeight(p, P, w, dw)) continue;
            const float fw = w * probeGroupK(gk, probeGroup(pi, p));
            bsProbeIrrDualAccum(p, P, au, ad, fw, isU, isD);
        }
    }
    Eu = lgFinite(isU, LG_PROBE);
    Ed = lgFinite(isD, LG_PROBE);
}

// The ambient irradiance pair (+Z, -Z) at P: the probes (or the sky ambient), GI-mixed as giForwardRefl.
void bsAmbient(vec3 P, uvec3 nh, uint frame, bool accum, out vec3 Eu, out vec3 Ed)
{
    // (uniform sky ambient only: no redundant atmosScatterHaze per cell)
    const vec3 au = atmosAmbientTerm(vec3(0.0, 0.0, 1.0));
    const vec3 ad = atmosAmbientTerm(vec3(0.0, 0.0, -1.0));
    Eu = au; Ed = ad;
    if ((bs.flags.y & BSF_PROBES) != 0u)
        bsSampleProbesDual(P, au, ad, Eu, Ed);
    if (giFrameOn() && (gi.cfg.x & GI_F_ON) != 0u && (gi.cfg.x & GI_F_CACHE) != 0u && giCacheSlots() != 0u)
    {
        const float floorA = clamp(gi.prm.y, 0.0, 1.0);
        const float giScale = max(gi.prm.x, 0.0);
        float wfU, wfD;
        bool inSph;
        vec3 EgU = max(giCacheForward(P, vec3(0.0, 0.0, 1.0), linfo.cam_pos.xyz, wfU, inSph), vec3(0.0)) * giScale;
        vec3 EgD = max(giCacheForward(P, vec3(0.0, 0.0, -1.0), linfo.cam_pos.xyz, wfD, inSph), vec3(0.0)) * giScale;
        // Vertical surfaces (walls, avatars, hair) populate +-X / +-Y cache buckets rather than +-Z.
        // When either vertical bucket has low coverage, query all 4 horizontal buckets deterministically
        // (avoiding frame-cycling cache-hit vs. cache-miss oscillation) before falling back to sky ambient.
        if (wfU < 0.5 || wfD < 0.5)
        {
            const vec3 hDirs[4] = vec3[4](vec3(1.0, 0.0, 0.0), vec3(-1.0, 0.0, 0.0), vec3(0.0, 1.0, 0.0), vec3(0.0, -1.0, 0.0));
            vec3 EhSum = vec3(0.0);
            float wfH = 0.0;
            [[unroll]] for (int hi = 0; hi < 4; ++hi)
            {
                float w1;
                vec3 e1 = max(giCacheForward(P, hDirs[hi], linfo.cam_pos.xyz, w1, inSph), vec3(0.0)) * giScale;
                if (w1 > 0.0) { EhSum += e1 * w1; wfH += w1; }
            }
            if (wfH > 0.0)
            {
                const vec3 Eh = EhSum / wfH;
                const float covH = min(wfH, 1.0);
                if (wfU < 0.5)
                {
                    const float wNew = clamp(wfU + (1.0 - wfU) * covH, 0.0, 1.0);
                    EgU = (EgU * wfU + Eh * ((1.0 - wfU) * covH)) / max(wNew, 1e-4);
                    wfU = wNew;
                }
                if (wfD < 0.5)
                {
                    const float wNew = clamp(wfD + (1.0 - wfD) * covH, 0.0, 1.0);
                    EgD = (EgD * wfD + Eh * ((1.0 - wfD) * covH)) / max(wNew, 1e-4);
                    wfD = wNew;
                }
            }
        }
        float occSky = 1.0;
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
        // Probes are gated off while RT GI runs, so Eu/Ed hold unoccluded outdoor sky ambient.
        // On cache misses (wf < 1), test upper-hemisphere sky visibility against opaque world geometry
        // so indoor rooms never leak bright outdoor sky into the translucency volume.
        const float skyLum = max(max(max(Eu.r, Eu.g), Eu.b), max(max(Ed.r, Ed.g), Ed.b));
        if ((bs.flags.y & BSF_TRACE) != 0u && (wfU < 0.99 || wfD < 0.99) && floorA < 0.999 && skyLum > 1e-5)
        {
            const uint f = accum ? frame : 0u;
            const float u1 = float((nh.y + f * 0xC13FA9A9u) >> 8u) * (1.0 / 16777216.0);
            const float u2 = float((nh.z + f * 0x91E10DA5u) >> 8u) * (1.0 / 16777216.0);
            const float phi = 6.2831853 * u1;
            const float cosT = sqrt(clamp(u2, 0.01, 1.0));
            const float sinT = sqrt(max(1.0 - cosT * cosT, 0.0));
            const vec3 skyDir = vec3(sinT * cos(phi), sinT * sin(phi), cosT);
            occSky = traceShadowRayOpaque(P, skyDir, 0.0, max(gi.prm.z, 32.0), RT_MASK_WORLD_BLOCK & ~RT_MASK_BLEND);
        }
#endif
        if (atmosClassic())
        {
            EgU = atmosLinearToSrgb(EgU);
            EgD = atmosLinearToSrgb(EgD);
        }
        Eu = max(mix(Eu * occSky, EgU, wfU), Eu * floorA);
        Ed = max(mix(Ed * occSky, EgD, wfD), Ed * floorA);
    }
}

// THE HISTORY at grid coordinate tc (clean_bs_temporal.h): the previous build's cells, premultiplied by their
// confidence -- the plain trilinear reads divided by the filtered confidence are the confidence-weighted mean, the
// culled cells (0) dropped out. False: the history length that stands for is under BS_HIST_MIN_LEN (a disocclusion) --
// this frame alone. nPrev: that length (frames).
bool bsHistRead(vec3 tc, float aMin, out vec4 hR, out vec4 hG, out vec4 hB, out vec3 hS, out float nPrev)
{
    hR = textureLod(uBsHistR, tc, 0.0); hG = textureLod(uBsHistG, tc, 0.0); hB = textureLod(uBsHistB, tc, 0.0);
    const vec4 s = textureLod(uBsHistSun, tc, 0.0);
    nPrev = bsHistLenOf(s.a, aMin);
    hS = vec3(0.0);
    if (!(nPrev >= BS_HIST_MIN_LEN)) { nPrev = 0.0; return false; }   // (NaN fails the test)
    const float iw = 1.0 / s.a;
    hR *= iw; hG *= iw; hB *= iw; hS = s.rgb * iw;
    if (any(isnan(hR)) || any(isnan(hG)) || any(isnan(hB)) || any(isnan(hS))
        || any(isinf(hR)) || any(isinf(hG)) || any(isinf(hB)) || any(isinf(hS))) { nPrev = 0.0; return false; }
    return true;
}

// The world point at view depth vz on the main view's ray through grid uv (camera-relative ray set-up: the near
// plane (reversed-Z 1) and mid depth through the inverse view-projection, so an ORTHOGRAPHIC view's parallel rays
// start on its image plane; a perspective ray passes the camera -- #1678: the split runs there).
vec3 bsViewPoint(vec2 uv, float vz)
{
    const vec4 h0 = bs.ivp * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    const vec4 h1 = bs.ivp * vec4(uv * 2.0 - 1.0, 0.5, 1.0);
    const vec3 o = abs(h0.w) > 1e-12 ? h0.xyz / h0.w : vec3(0.0);
    vec3 d = (abs(h1.w) > 1e-12 ? h1.xyz / h1.w : o + bs.fwd.xyz) - o;
    d = dot(d, d) > 1e-20 ? normalize(d) : bs.fwd.xyz;
    const float df = max(dot(d, bs.fwd.xyz), 1e-4);
    const float of = dot(o, bs.fwd.xyz);   // (the ray origin's view depth: ~the near distance, any projection)
    return bs.cam.xyz + o + d * ((vz - of) / df);
}

// Shade one active volume cell (cell = ivec3(cx, cy, k), already known unculled by zo / 3D occupancy)
// and store its 4 lighting channels + 2 tail channels.
void bsShadeCell(ivec3 cell, uint W, uint H, uint D, float zNear, float zo)
{
    const uint k = uint(cell.z);
    const vec2 rs = vec2(float(bs.flags.w & 0xFFFFu), float(bs.flags.w >> 16u));
    const vec2 uv = (vec2(cell.xy) + 0.5) / vec2(W, H);
    // THE JITTER (header): with history on, this frame's point inside the cell -- xy across its footprint, z through its
    // slice -- and a per-frame disc-noise position; history off (bs.knobs.z 1): the centre, the hashed constant noise.
    const float aMin = clamp(bs.knobs.z, 0.0, 1.0);
    const bool accum = aMin < 1.0;
    const uvec3 nh = bsCellHash(cell);
    const uint frame = bs.flags.z;
    vec3 jit = vec3(0.5);
    if (accum) jit = vec3(bsJitterAxis(nh.x, frame, BS_JIT_X), bsJitterAxis(nh.y, frame, BS_JIT_Y), bsJitterAxis(nh.z, frame, BS_JIT_Z));
    const vec2 uvj = (vec2(cell.xy) + jit.xy) / vec2(W, H);
    g_bs_xy = uvj * rs;
    {
        // (#1678: no screen-lattice structure; accumulating: a fresh position every frame, so the disc converges)
        const uvec3 fh = accum ? bsCellHash(ivec3(cell.xy, cell.z + int(D) * int(frame & 1023u) + 1)) : nh;
        g_bs_noise = vec2(float(fh.y & 0xFFFu), float(fh.z & 0xFFFu));
    }
    const float zMid = bsSliceDepth((float(k) + 0.5) / float(D));
    float vz = zMid;                                              // (the centre: the tail, the reprojection)
    float vzj = bsSliceDepth((float(k) + jit.z) / float(D));      // (the jittered point: the lighting)
    if (zNear > zo)
    {
        vz = max(zo - 0.02, 0.0);   // (the first one behind: the point just in front of the surface)
        vzj = vz;
    }
    else vzj = min(vzj, max(zo - 0.02, zNear));   // (a slice the surface cuts: its jitter stays in front of it)
    const vec3 Pc = bsViewPoint(uv, vz);
    const vec3 P = accum ? bsViewPoint(uvj, vzj) : Pc;

    // SUN / MOON (uniform sunlit term directly: no unused atmosScatterHaze per cell)
    const vec3 L = atmosLightDir();
    vec3 sunlit = ssr.atmos_k[5].rgb;
    if (atmosClassic()) sunlit *= 1.35;
    float vis = 1.0;
    vec3 tint = vec3(1.0);
    if (L.z > -0.2)
        vis = bsSunShadowT(P, L, accum, tint);
    vec4 sun = vec4(sunlit * tint * vis, vis);

    // LOCAL LIGHTS + AMBIENT
    vec4 shR = vec4(0.0), shG = vec4(0.0), shB = vec4(0.0);
    if ((bs.flags.y & BSF_LOCAL) != 0u)
        bsLocal(P, cell, shR, shG, shB);
    {
        vec3 Eu, Ed;
        bsAmbient(P, nh, frame, accum, Eu, Ed);
        shR += bsShVertical(Eu.r, Ed.r); shG += bsShVertical(Eu.g, Ed.g); shB += bsShVertical(Eu.b, Ed.b);
    }

    // TEMPORAL (header; clean_bs_temporal.h): the cell CENTRE's reprojected position in the previous build, its valid
    // cells only; cell 3's alpha carries the history length
    float nPrev = 0.0;
    if (accum && (bs.flags.y & BSF_HISTORY) != 0u)
    {
        const vec3 rel = Pc - bs.cam.xyz;
        const vec4 pc4 = bs.pvp * vec4(rel, 1.0);
        const float pvz = dot(rel, bs.pfwd.xyz) + bs.pfwd.w;
        if (pc4.w > 1e-4 && pvz > 0.0)
        {
            const vec2 puv = pc4.xy / pc4.w * 0.5 + 0.5;
            const float pw = log(max(pvz, bs.cam.w) / bs.cam.w) / max(bs.fwd.w, 1e-4);
            vec4 hR, hG, hB;
            vec3 hS;
            if (all(greaterThanEqual(puv, vec2(0.0))) && all(lessThanEqual(puv, vec2(1.0))) && pw <= 1.0
                && bsHistRead(vec3(puv, clamp(pw, 0.0, 1.0)), aMin, hR, hG, hB, hS, nPrev))
            {
                const float a = bsTemporalAlpha(nPrev, aMin);
                shR = mix(hR, shR, a); shG = mix(hG, shG, a); shB = mix(hB, shB, a);
                sun.rgb = mix(hS, sun.rgb, a);
            }
        }
    }
    // (stored premultiplied by the confidence, cell 3's alpha: > 0 for every lit cell -- bsVolumeRead divides)
    const float aW = accum ? aMin : 1.0;
    const float conf = bsConfidence(bsHistLenNext(nPrev, aW), aW);
    const vec4 lim = vec4(60000.0);
    imageStore(uBsOutShR, cell, clamp(shR, -lim, lim) * conf);
    imageStore(uBsOutShG, cell, clamp(shG, -lim, lim) * conf);
    imageStore(uBsOutShB, cell, clamp(shB, -lim, lim) * conf);
    imageStore(uBsOutSun, cell, vec4(clamp(sun.rgb, vec3(0.0), lim.rgb) * conf, conf));

    // THE TAIL (offset, slope): evaluated once at Pc via bsTailPrep, then applied as affine map
    vec3 O = vec3(0.0), S = vec3(1.0);
    if ((bs.flags.y & BSF_POST) != 0u)
    {
        bsTailPrep(Pc);
        vec3 t[2];
        for (int i = 0; i < 2; ++i) t[i] = bsTail(vec3(float(i)), Pc);
        O = t[0];
        S = t[1] - t[0];
    }
    imageStore(uBsOutPostO, cell, vec4(clamp(O, vec3(-60000.0), vec3(60000.0)), 1.0));
    imageStore(uBsOutPostS, cell, vec4(clamp(S, vec3(-60000.0), vec3(60000.0)), 1.0));
}
