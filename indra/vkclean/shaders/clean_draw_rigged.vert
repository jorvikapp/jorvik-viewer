#version 450
#extension GL_GOOGLE_include_directive : require
#extension GL_ARB_shader_draw_parameters : require   // gl_BaseVertexARB: the source vertex (#616)
#include "clean_av_slots.glsl"
// vkclean — rigged draw vertex shader (Vulkan port of cleanPreSkinnedV.glsl).
//
// Source vertices come from the SKIN-OUTPUT buffer that the pre-skin compute
// (clean_preskin.comp) already filled with WORLD-space skinned positions/normals.
// So the VS does NO LBS and NO model_matrix apply -- it just projects the world
// position and passes the (already world-space) normal to the fragment shader,
// which lights with the world-space sun direction exactly like the static path.
//
// Per-instance constant data (material id, flags, tint, UV xform) still flows via
// gl_InstanceIndex (== the cull-written firstInstance) into the Instance SSBO,
// identical to the static path. The fragment shader (clean_draw.frag) is reused.
//
// DEPTH-ONLY VARIANTS (RenderVKDepthOnlyVS; -DCLEAN_DEPTH_ONLY, + -DCLEAN_DEPTH_MASK), as
// clean_draw.vert: only the position chain below (the collapse tests, the reduced-tier
// pelvis placement, the projection), + for MASK the alpha test's inputs (locations 0 / 1 /
// 3 / 4), from the same source lines. No previous-frame reads, normal frame or cel / pick.
// SLIM PRE-PASS VARIANTS (as clean_draw.vert): + -DCLEAN_DEPTH_MOTION 5 world position + 10
// previous world position (the re-skinned previous positions / held-pose pelvis chain below,
// verbatim); + -DCLEAN_DEPTH_NORMAL 2 world normal, 5 world position, 7 world tangent, 8 raw UV.
// SLIM G-BUFFER VARIANT (-DCLEAN_GBUFFER_VS, RenderVKGbufSlimVS; as clean_draw.vert): what the
// G-buffer FS reads -- no previous skinned position (10) and no pick outputs (12 13 14).
#if !defined(CLEAN_DEPTH_ONLY) || defined(CLEAN_DEPTH_MOTION) || defined(CLEAN_DEPTH_NORMAL) || defined(CLEAN_VS_MB_MOMENTS) || defined(CLEAN_VS_TERM_TRI)
#define CLEAN_VS_WORLD_POS      // 5 world position (omitted in CLEAN_VS_BS_PICK)
#endif
#if (!defined(CLEAN_DEPTH_ONLY) && !defined(CLEAN_GBUFFER_VS)) || defined(CLEAN_DEPTH_MOTION)
#define CLEAN_VS_PREV_POS       // 10 previous world position (+ bindings 24 / 25)
#endif
#if !defined(CLEAN_DEPTH_ONLY) || defined(CLEAN_DEPTH_NORMAL)
#define CLEAN_VS_NORMAL_FRAME   // 2 world normal, 7 world tangent, 8 raw UV
#endif
#if defined(CLEAN_VS_NORMAL_FRAME) || (defined(CLEAN_VS_MB_MOMENTS) && !defined(CLEAN_MB_MOMENTS_AV)) || defined(CLEAN_VS_TERM_TRI)
#define CLEAN_VS_WORLD_NORMAL   // 2 world normal (no tangent / raw UV in CLEAN_VS_MB_MOMENTS / CLEAN_VS_TERM_TRI; omitted in CLEAN_VS_BS_PICK & CLEAN_MB_MOMENTS_AV)
#endif
#if defined(CLEAN_VS_NORMAL_FRAME) || (defined(CLEAN_DEPTH_MOTION) && !defined(CLEAN_NO_PREV_NORMAL)) || (defined(CLEAN_VS_BS_PICK) && !defined(CLEAN_BS_PICK_FALLBACK))
#define CLEAN_VS_RAW_UV         // 8 raw UV (clean_receiver_normal.glsl reads v_uv_raw; bsPickReflects -> mapUV; omitted in CLEAN_BS_PICK_FALLBACK)
#endif
#if !defined(CLEAN_DEPTH_ONLY) && !defined(CLEAN_GBUFFER_VS)
#define CLEAN_VS_PICK           // 12 instance, 13 pick ST, 14 pick tangent
#endif
#if defined(CLEAN_VS_PICK) || defined(CLEAN_GBUFFER_VS)
#define CLEAN_VS_OUT_INST       // 12 instance id (gl_InstanceIndex) for pick & BlendSplit bsKey
#endif

// COMPACT SKINNED VERTEX (#616, clean_skinvert.glsl, 20 B): fp32 position + octahedral
// normal / tangent words (decoded below: the tangent's "none" sentinel and sign bit need
// the raw word). The texcoord is the SOURCE quantized vertex's, read through binding 39:
// this draw's vertices were skinned from [rig_cache RC_SRC, + vert count) of the static
// mega-VBO in order, so the source index is that base + (gl_VertexIndex - vertexOffset).
// That holds for the per-frame ranges, the skin cache (#31), decimated steps (#561: the
// cull stores the step's own slot) and the shadow-caster LOD (#564: its index buffer
// renumbers onto the same skinned vertices, same vertexOffset).
layout(location = 0) in vec3 position;   // WORLD-space (pre-skinned)
layout(location = 2) in uint a_snrm;     // octahedral normal (WORLD-space)
layout(location = 3) in uint a_stan;     // octahedral tangent + bitangent sign (WORLD-space)
layout(std430, set = 0, binding = 39) readonly buffer QvWords { uint qv_words[]; };
#include "clean_skinvert.glsl"
#include "clean_receiver_skin.glsl"

struct Instance {
    mat4 model_matrix;
    vec4 aabb_min;
    vec4 aabb_max;
    vec4 tint;
    mat4 uv_matrix;
    uint lod_group_id;
    uint material_id;
    uint flags;
    uint skin_id;
    vec4 spin_axis;     // xyz world axis*rate, w t0 (GPU target omega)
    vec4 spin_pivot;    // xyz agent-space pivot
};
layout(std430, set = 0, binding = 0) readonly buffer Instances { Instance instances[]; };
#if (defined(CLEAN_DEPTH_NORMAL) || defined(CLEAN_GBUFFER_VS) || defined(CLEAN_VS_BS_PICK)) && !defined(CLEAN_SHADOW_VS)
// (F15) Material alpha / flags view for g_bs_pick / g_bs_front VS culling (f8 == 7u; matches Material in clean_draw_common.glsl).
struct VsMatAlpha {
    uvec2 base_color_handle;
    uvec2 normal_handle;
    uvec2 mr_handle;
    uvec2 emissive_handle;
    vec4  base_color_factor;
    vec4  emissive_factor;
    vec4  spec_color_gloss;
    float metallic_factor;
    float roughness_factor;
    float alpha_cutoff;
    uint  flags;
};
layout(std430, set = 0, binding = 1) readonly buffer VsMaterials { VsMatAlpha vs_materials[]; };
#endif
// #1033 SLIM RECORD (clean_vs_inst.glsl, derived every frame by clean_vs_inst.comp): the 112 B
// record carries every field read below; the full row is opened only for GPU texture animation.
#include "clean_vs_inst.glsl"
const uint VSI_HAS_NMAP = 0x10000000u; // hoisted in clean_vs_inst.comp: normal map or legacy bump
layout(std430, set = 0, binding = 54) readonly buffer VsInstances { VsInst vs_inst[]; };
// TEMPORAL (#84, stage 2): each skinned vertex's position LAST frame, eye-relative to
// THIS frame's eye like `position`, at the same index (clean_preskin.comp re-skins it
// with last frame's palettes). Only the motion pre-pass consumes what is derived from it.
// xyz + packed normal/tangent, 5 words per vertex (clean_preskin.comp binding 6).
#ifdef CLEAN_VS_PREV_POS
layout(std430, set = 0, binding = 24) readonly buffer PrevSkinned { uint prev_skinned[]; };
#endif
// REDUCED-TIER SKIN CACHE (#31, clean_cull.comp / clean_preskin.comp). The main cull's
// per-instance state word (rig_cache[id * RC_WORDS + RC_STATE]): bit 8 = this draw reads the avatar's
// cached PELVIS-LOCAL vertices (joint-table slot in bits 0..7), bit 9 = they were
// re-skinned this frame. Local vertices are placed with the pelvis's CURRENT transform
// from the joint table (it follows the root every frame, so a held pose still moves
// smoothly); held frames' previous position is the same local vertex under LAST
// frame's pelvis (root motion only, as recordPrevJoints makes the joint history).
layout(std430, set = 0, binding = 35) readonly buffer RigCache { uint rig_cache[]; };
#include "clean_joint_table.glsl"   // mat3x4 joint world rows (jointWorld())
layout(std430, set = 0, binding = 2) readonly buffer AvatarJointsSSBO { AvatarJoints avatar_joints[]; };
#ifdef CLEAN_VS_PREV_POS
layout(std430, set = 0, binding = 25) readonly buffer PrevAvatarJointsSSBO { AvatarJoints prev_avatar_joints[]; };
#endif

#ifdef CLEAN_SHADOW_VS
#define CLEAN_POS_PRECISE
#else
#define CLEAN_POS_PRECISE precise
#endif

// Rotation of a joint world matrix (LLMatrix4::initAll: columns = world axes x local
// scale). Must match clean_preskin.comp's rigidRot exactly.
mat3 rigidRot(mat4 m)
{
    vec3 c0 = m[0].xyz, c1 = m[1].xyz, c2 = m[2].xyz;
    // precise (#1088): feeds gl_Position, and `precise gl_Position` does not reach into
    // called functions; sqrt(dot) rather than length() so the decoration covers the dot.
    CLEAN_POS_PRECISE float l0 = sqrt(dot(c0, c0)), l1 = sqrt(dot(c1, c1)), l2 = sqrt(dot(c2, c2));
    if (!(l0 > 1e-8 && l1 > 1e-8 && l2 > 1e-8)) return mat3(1.0);
    return mat3(c0 / l0, c1 / l1, c2 / l2);
}

// The draw's view block (pc.u_*; u_water_fog.xyz = the main eye in MIRROR / PROBE
// captures, sun_color.w >= 1) + the 16 B push (view index, F8 mode); #238.
#include "clean_draw_view.glsl"

#include "clean_uv_common.glsl"
#ifndef CLEAN_SHADOW_VS
// #783 M3: ssr.weather[6].z -- avatars carry snow (else no slot lookup); #1678: mirrorViewClip (every non-shadow variant)
#include "clean_frame_info.glsl"
#endif
#if !defined(CLEAN_DEPTH_ONLY) && !defined(CLEAN_VS_BS_MB)
#define CEL_VERTEX
#include "clean_cel_common.glsl"    // avatar slot + cel scope (#549 / #550): v_cel
#ifndef CLEAN_NO_WEATHER
// #901 REST-POSE ACCUMULATION (clean_weather_accum.glsl; draw set 0 binding 50): the record's head
#define WX_AC_SET 0
#define WX_AC_BINDING 50
#include "clean_weather_accum.glsl"
#endif
#endif
#ifndef CLEAN_SHADOW_VS
#define GMDX_REZFX_VS
#include "gmdx_rezfx.glsl"          // <GMDX> rez effects: de-rez vertex effects, v_rez / v_rez_box
#include "clean_headless_self.glsl" // #1585 VR headless self: the per-vertex head test (every non-shadow variant)
#endif

#if !defined(CLEAN_DEPTH_ONLY) || defined(CLEAN_DEPTH_MASK) || (defined(CLEAN_DEPTH_MOTION) && !defined(CLEAN_NO_PREV_NORMAL))
// v_uv invariant in every non-shadow variant (clean_draw.vert): mask pre-pass and EQUAL lit FS sample alike.
layout(location = 0) flat out uint v_material_id;
#ifdef CLEAN_SHADOW_VS
layout(location = 1)      out vec2 v_uv;
#else
layout(location = 1) invariant out vec2 v_uv;
#endif
#endif
#if !defined(CLEAN_DEPTH_ONLY) || defined(CLEAN_DEPTH_MASK) || defined(CLEAN_DEPTH_MOTION)
layout(location = 4) flat out uint v_flags;      // match the shared fragment shader interface
#endif
#if !defined(CLEAN_DEPTH_ONLY) || defined(CLEAN_DEPTH_MASK)
layout(location = 3) flat out vec4 v_tint;
#if !defined(CLEAN_SHADOW_VS) && !defined(CLEAN_GBUFFER_LEAN_OUT)
#if !defined(CLEAN_VS_NO_REZ_OUT) && !(defined(CLEAN_VS_BS_PICK) && defined(CLEAN_NO_REZFX))
// <GMDX> rez effects (gmdx_rezfx.glsl): invariant, as v_uv (the mask pre-pass's de-rez cut)
layout(location = 16) invariant out vec4 v_rez;   // <GMDX> 16 / 17 (15 is #901's v_wx_rest)
layout(location = 17) invariant flat out vec4 v_rez_box;
#endif
layout(location = 18) flat out uint v_akdraw;     // #1147 gl_DrawID + g_bs_pick drawSlot + Moments->Shade vis
#endif
#endif
#ifdef CLEAN_VS_WORLD_NORMAL
layout(location = 2)      out vec3 v_world_normal;
#endif
#ifdef CLEAN_VS_NORMAL_FRAME
layout(location = 7)      out vec4 v_world_tangent;
#endif
#ifdef CLEAN_VS_RAW_UV
layout(location = 8)      out vec2 v_uv_raw;        // pre-transform texcoord (per-map UV transforms)
#endif
#ifdef CLEAN_VS_WORLD_POS
layout(location = 5)      out vec3 v_world_pos;   // (rigged is never terrain, but the FS reads both)
#endif
#ifdef CLEAN_VS_PREV_POS
// Motion pre-pass interface (clean_draw.vert): where this vertex was last frame (world
// space). No other FS reads it, so every other pipeline drops it and the prev read.
layout(location = 10)     out vec3 v_prev_world_pos;
layout(location = 20) out vec3 v_prev_world_normal;
layout(location = 21) out vec4 v_prev_world_tangent;
layout(location = 19) flat out uint v_receiver_class; // 1 static, 2 skinned/joint-attached
#endif
#if !defined(CLEAN_DEPTH_ONLY) && !defined(CLEAN_VS_BS_MB)
layout(location = 9) flat out uint v_terrain_rec;   // shared FS interface (never terrain; #783 M3: 0x80000000 | the avatar's slot -- its own snow)
// AVATAR MASK / CEL (#549 / #550): avatar slot + 1 (from the skin meta) | toon-lit bit 16.
layout(location = 11) flat out uint v_cel;
#ifndef CLEAN_NO_WEATHER
// #901 REST-POSE ACCUMULATION (clean_weather_surface.glsl weatherAvatarAccum): xyz the vertex's
// REST-POSE position (its bind pose: bind_shape x the source position), w its rest normal's z;
// w -2 = none (the accumulation off, no skin meta: the lit FS keeps the per-avatar values).
layout(location = 15) out vec4 v_wx_rest;
#endif
#elif defined(CLEAN_VS_BS_MB) && !defined(CLEAN_DEPTH_ONLY)
// Lean rigged BS/MBOIT VS: drops v_cel (cel_skin_meta SSBO) and v_wx_rest (weather bind-shape mat4);
// keeps location 9 (zero SSBO loads) to satisfy shared bsShade FS interface.
layout(location = 9) flat out uint v_terrain_rec;
#endif   // !CLEAN_DEPTH_ONLY
#ifdef CLEAN_VS_OUT_INST
// GPU CURSOR PICK (#702, clean_pick.frag) and Blend-Split bsKey (location 12): the instance slot.
layout(location = 12) flat out uint v_inst;
#endif
#ifdef CLEAN_VS_PICK
// ... and its surface as LL's pick reports it (#704, clean_draw.vert): texcoord0 and the
// skinned tangent (world, w = handedness; 0 = none).
layout(location = 13)      out vec2 v_pick_st;
layout(location = 14)      out vec4 v_pick_tangent;
#endif   // CLEAN_VS_PICK
// DEPTH PRE-PASS invariance: the depth pre-pass pipelines run this source (the
// CLEAN_DEPTH_ONLY module, or this one with no FS / alpha-test FS) and pass 1 then
// depth-tests EQUAL. Without `invariant` the driver may compile gl_Position differently
// per pipeline / module (varying DCE, FMA contraction) and an ULP of difference punches
// z-fighting holes.
// #1088: + `precise` (NoContraction on every operation feeding the position): `invariant`
// alone did not hold on an AMD Windows driver (Vega iGPU) across the pre-pass and shading
// pipelines -- thin unlit lines along triangle edges. With no FMA contraction left to the
// backend, every module evaluates the same exact IEEE operations in the same order.
#ifndef CLEAN_SHADOW_VS
invariant gl_Position;
precise gl_Position;
#endif

struct VsRigInst {
    uint flags;
    uint skin_id;
    uint aux;
};

void main()
{
    const VsRigInst inst = VsRigInst(vs_inst[gl_InstanceIndex].flags,
                                     vs_inst[gl_InstanceIndex].skin_id,
                                     vs_inst[gl_InstanceIndex].aux);

    // Position is EYE-RELATIVE (camera-relative palettes); the renderer pushes the
    // translation-free view-projection for rigged draws. World position for
    // lighting = eye + relative.
    // Mouselook with "Show me in Mouselook" off: main-view rigged draws carry
    // u_ambient_color.w = 1 and drop the agent's own avatar (bit13). Mirror /
    // probe / shadow draws never set it, so reflections and shadows keep it.
    // F8 (see clean_draw.vert): push f8 1 = the alpha cull-FRONT draw, where a
    // single-sided face's back side would only be discarded by the FS.
    // u_ambient_color.w = 0.25: only the agent's own system-avatar HEAD parts (head, eyes,
    // eyelashes, hair: instance bit 18) leave the main view -- LL's !needsRenderHead()
    // (mouselook with "Show me in Mouselook" on, RLVa showselfhead).
    // u_ambient_color.w = 0.5 (#1585 VR headless self, clean_headless_self.glsl): those head parts,
    // the own worn flexi prims on head points (bit 18 + bit 19), and below, per vertex, every own
    // vertex weighted mostly to the head.
    // CLUSTER LOD (#747): a pass that draws the cluster path's avatars itself (u_sky_zenith.w
    // = 1: the main view's opaque / mask passes; the sun cascades, projector tiles, mirror,
    // dynamic probe faces and the GPU pick when their cluster rig list / pick draw runs this
    // frame) drops an instance the cluster path owns (rig_cache state bit 1024, main cull).
    // The selection outline and the alpha-blend passes keep it.
    const uint rcb0 = uint(gl_InstanceIndex) * RC_WORDS;
    const bool cluster_owned = pc.u_sky_zenith.w > 0.5 && rcb0 + RC_WORDS <= uint(rig_cache.length())
                            && (rig_cache[rcb0 + RC_STATE] & RC_ST_CLUSTER) != 0u;
#ifdef CLEAN_SHADOW_VS
    if (cluster_owned)
    {
        gl_Position = vec4(0.0, 0.0, -2.0, 1.0);   // outside the [0,1] depth range: clipped
        return;
    }
#else
    bool f8_collapse = false;
    if (g_draw_push.f8 != 0u)
    {
        const bool water = (inst.flags & 2048u) != 0u;
        if (g_draw_push.f8 == 1u)
            f8_collapse = ((inst.flags & (256u | 8u)) == 0u) || water;
        else if (g_draw_push.f8 == 4u)
            // BlendOpaqueGBuffer collapse: water, invisiprim (65536), REZFX_DYING (0x00400000),
            // Highlight Transparent, or base_color_factor.a * tint.a < 0.99 never pass blendDepthKeeps.
            f8_collapse = water || (inst.flags & (65536u | 0x00400000u)) != 0u
                       || (inst.aux & VSI_BLEND_OPAQUE_SKIP) != 0u || ssr.ao_params2.z > 0.5;
        else if (g_draw_push.f8 == 8u)
            // g_av_alpha_depth rigged VS culling (zero-SSBO inst.flags check): Highlight Transparent, water, invisiprim, REZFX_DYING.
            f8_collapse = (ssr.ao_params2.z > 0.5) || water || (inst.flags & (65536u | 0x00400000u)) != 0u;
#if (defined(CLEAN_DEPTH_NORMAL) || defined(CLEAN_GBUFFER_VS) || defined(CLEAN_VS_BS_PICK)) && !defined(CLEAN_SHADOW_VS)
        else if (g_draw_push.f8 == 7u)
        {
            // (F15) g_bs_pick / g_bs_front rigged VS culling: collapse faces guaranteed to return OUT in bsFrontRule():
            // water, invisiprim when !hl_alpha, invisible / below-minTh faces (maxA < uintBitsToFloat(pad1)),
            // and non-textured BlendOpaqueGBuffer opaque-alpha faces (a0 == maxA >= kBlendSkipAlpha = 0.995).
            const bool hl = ssr.ao_params2.z > 0.5;
            const bool invis = (inst.flags & 65536u) != 0u && !hl;
            const uint mid = vs_inst[gl_InstanceIndex].material_id;
            bool tooFaint = false;
            bool gbufOpaque = false;
            if (mid < uint(vs_materials.length()))
            {
                const VsMatAlpha mat = vs_materials[mid];
                const float maxA = mat.base_color_factor.a * vs_inst[gl_InstanceIndex].tint.a;
                const float minTh = uintBitsToFloat(g_draw_push.pad1);
                tooFaint = (inst.flags & 32u) == 0u && !(maxA >= minTh);
                gbufOpaque = (g_draw_push.pad0 & 0x80000000u) != 0u && !hl
                          && (mat.flags & 1u) == 0u
                          && (inst.flags & (32u | 65536u | 0x00400000u)) == 0u
                          && rezfxSlotOf(inst.flags) == 0u
                          && maxA >= 0.995
                          && (mat.alpha_cutoff < 0.0 || maxA >= mat.alpha_cutoff);
            }
            f8_collapse = water || invis || tooFaint || gbufOpaque;
        }
#endif
    }
#ifdef CLEAN_VS_MB_MOMENTS
    // Moments VS face-collapse (100% parity with mbMomentsMain): collapse water, HUD, and invisiprim
    // using inst.flags already in registers (no per-vertex vs_materials SSBO load).
    if (!f8_collapse)
    {
        const bool hl = ssr.ao_params2.z > 0.5;
        if (((inst.flags & (2048u | 8u)) != 0u) || (((inst.flags & 65536u) != 0u) && !hl))
            f8_collapse = true;
    }
#endif
    // AVATAR ALPHA DEPTH (pad0 AVD_PREPASS_PUSH, clean_draw_view.glsl): the avatar pre-pass -- a
    // world flexi chain in the rigged lists is no avatar face.
    const bool av_pre_drop = (g_draw_push.pad0 & AVD_PREPASS_PUSH) != 0u && !avatarDepthFace(inst.flags);
    if (f8_collapse || cluster_owned || av_pre_drop
        || (pc.u_ambient_color.w > 0.5 && (inst.flags & 8192u) != 0u && (inst.flags & 8u) == 0u)
        || (pc.u_ambient_color.w > 0.2 && (inst.flags & 262144u) != 0u
            && ((inst.flags & 524288u) == 0u || headlessPass(pc.u_ambient_color.w))))
    {
        gl_Position = vec4(0.0, 0.0, -2.0, 1.0);   // outside the [0,1] depth range: clipped
        return;
    }
#endif
    // Pre-skinned verts are relative to the MAIN eye; the mirror and probe captures'
    // cam_time holds their own camera, so the main eye rides in u_water_fog.
    const vec3 eye = (pc.u_sun_color.w > 0.5) ? pc.u_water_fog.xyz : pc.u_cam_time.xyz;

#if defined(CLEAN_VS_WORLD_NORMAL) || defined(CLEAN_VS_PREV_POS)
    const vec3 normal  = svUnpackNormal(a_snrm);
#else
    const vec3 normal  = vec3(0.0);   // (no output reads it; depth mask / shadow mask / bs pick / av moments skip a_snrm unpack)
#endif
#if defined(CLEAN_VS_NORMAL_FRAME) || (defined(CLEAN_VS_PREV_POS) && !defined(CLEAN_NO_PREV_NORMAL))
#ifdef CLEAN_VS_PICK
    const bool wantTan = true;
#elif defined(CLEAN_VS_NORMAL_FRAME)
    // Skip a_stan / mat_uv[] / cleanFaceTangent on non-normal-mapped rigged faces (matches clean_draw.vert).
    const bool wantTan = (inst.aux & VSI_HAS_NMAP) != 0u
                      || (uint(ssr.lit_dbg.z + 0.5) == 11u || uint(ssr.lit_dbg.z + 0.5) == 12u);
#else
    const bool wantTan = (inst.aux & VSI_HAS_NMAP) != 0u;
#endif
    const vec4 tangent = wantTan ? svUnpackTangent(a_stan) : vec4(0.0);
#else
    const vec4 tangent = vec4(0.0);
#endif
    vec3 pos = position, nrm = normal;
    vec4 tng = tangent;
#ifdef CLEAN_VS_PREV_POS
    // gl_VertexIndex includes the draw's vertexOffset (= this item's private range).
    const uint pvb = uint(gl_VertexIndex) * 5u;
    const bool previousAvailable = pvb + 5u <= uint(prev_skinned.length());
    vec3 prev_world = previousAvailable
        ? uintBitsToFloat(uvec3(prev_skinned[pvb+0u], prev_skinned[pvb+1u], prev_skinned[pvb+2u])) + eye : position + eye;
#ifndef CLEAN_NO_PREV_NORMAL
    vec3 prev_nrm = previousAvailable ? receiverUnpackSkinnedNormal(prev_skinned[pvb+3u]) : vec3(0.0);
    vec4 prev_tng = (previousAvailable && wantTan) ? svUnpackTangent(prev_skinned[pvb+4u]) : vec4(0.0);
#endif
#endif
    const uint rcb = uint(gl_InstanceIndex) * RC_WORDS;
    const bool rc_ok = rcb + RC_WORDS <= uint(rig_cache.length());
    const uint rs = rc_ok ? rig_cache[rcb + RC_STATE] : 0u;
    if ((rs & RC_ST_LOCAL) != 0u && (inst.flags & 8u) == 0u)
    {
        const uint slot = rs & RC_ST_SLOT;
        // JOINT-ROW-GUARD (scripts/check rig-oob): a pelvis-local (skin-cache) range is placed by
        // its avatar's joint-table row. During a deferred joint-table grow the table can be
        // shorter than the slot (buildRiggedFrame "avatar joint table grow deferred"): the row
        // does not exist, so the range cannot be placed -- the draw is dropped for this frame
        // (clipped, as the cluster-owned drop above), never placed by whatever follows the table.
        if (slot >= uint(avatar_joints.length()))
        {
            gl_Position = vec4(0.0, 0.0, -2.0, 1.0);
            return;
        }
        const mat4 P = jointWorld(avatar_joints[slot].world[0]);
        const mat3 R = rigidRot(P);
        pos = R * position + (P[3].xyz - eye);
#if defined(CLEAN_VS_WORLD_NORMAL) || defined(CLEAN_VS_PREV_POS)
        nrm = R * normal;
#endif
#ifdef CLEAN_VS_NORMAL_FRAME
        if (wantTan) tng.xyz = R * tangent.xyz;
#endif
#ifdef CLEAN_VS_PREV_POS
        // (JOINT-ROW-GUARD: no previous row -> previous = current, zero object motion)
        if ((rs & RC_ST_SKINNED) == 0u && slot < uint(prev_avatar_joints.length()))
        {
            const mat4 PP = jointWorld(prev_avatar_joints[slot].world[0]);
            const mat3 PR = rigidRot(PP);
            prev_world = PR * position + PP[3].xyz;
#ifndef CLEAN_NO_PREV_NORMAL
            prev_nrm = PR * normal;
            prev_tng = wantTan ? vec4(PR * tangent.xyz, tangent.w) : vec4(0.0);
#endif
        }
        else if ((rs & RC_ST_SKINNED) == 0u)
        {
            prev_world = pos + eye;
#ifndef CLEAN_NO_PREV_NORMAL
            prev_nrm = nrm;
            prev_tng = tng;
#endif
        }
#endif
    }

#ifndef CLEAN_SHADOW_VS
    // #1585 VR HEADLESS SELF (clean_headless_self.glsl): the main view's own head vertices onto mHead.
    // (pos is eye-relative here, for a pelvis-local cache range too.)
    if (headlessPass(pc.u_ambient_color.w) && (inst.flags & (8192u | 8u)) == 8192u && rc_ok)
    {
        vec3 hl_target;
        if (headlessCollapse(inst.skin_id, rig_cache[rcb + RC_WBASE], uint(gl_VertexIndex - gl_BaseVertexARB),
                             eye, hl_target))
        {
            pos = hl_target;
#ifdef CLEAN_VS_PREV_POS
            prev_world = hl_target + eye;   // (no motion: the collapsed vertex is not seen)
#endif
        }
    }

    // <GMDX> REZ EFFECTS: the source (bind pose) vertex is the effects' object space; the de-rez
    // vertex effects move the skinned vertex (every non-shadow variant: the same source lines).
    vec3 rz_src = vec3(0.0);
    float rz_tc = 0.0;
    if (rezfxSlotOf(inst.flags) != 0u)
    {
        const uint sb = rc_ok ? rig_cache[rcb + RC_SRC] : 0xFFFFFFFFu;
        const uint lc = uint(gl_VertexIndex - gl_BaseVertexARB);
        if (sb != 0xFFFFFFFFu && sb >= QV_HEADER_VERTS && (sb + lc + 1u) * QV_WORDS <= uint(qv_words.length()))
            rz_src = qvPos(QV_LOAD_HEADER(qv_words, sb), qv_words[(sb + lc) * QV_WORDS], qv_words[(sb + lc) * QV_WORDS + 1u]);
        if ((inst.flags & 0x00400000u) != 0u)
        {
            const bool ctrOk = rc_ok && rig_cache[rcb + RC_CTR_KEY] == uint(gl_BaseVertexARB) + 1u;
            vec3 ctr = ctrOk ? uintBitsToFloat(uvec3(rig_cache[rcb + RC_CTR], rig_cache[rcb + RC_CTR + 1u], rig_cache[rcb + RC_CTR + 2u]))
                             : vec3(0.0);
            if (ctrOk && (rs & RC_ST_LOCAL) != 0u && (inst.flags & 8u) == 0u)   // pelvis-local, as `position`
            {
                const mat4 P = jointWorld(avatar_joints[rs & RC_ST_SLOT].world[0]);
                ctr = rigidRot(P) * ctr + (P[3].xyz - eye);
            }
            pos = rezfxRigDisplace(inst.flags, pos, rz_src, ctr, ctrOk, rz_tc);
        }
    }
    // </GMDX>
#endif
    gl_Position    = pc.u_view_proj * vec4(pos, 1.0);
#ifndef CLEAN_SHADOW_VS
    gl_ClipDistance[0] = mirrorViewClip(pc.u_sun_color.w, pos, eye);   // (#1678: eye-relative verts, the planar mirror view)
#endif
#ifdef CLEAN_VS_WORLD_NORMAL
    v_world_normal = nrm;   // already world-space from the pre-skin pass
#endif
#if !defined(CLEAN_DEPTH_ONLY) || defined(CLEAN_DEPTH_MASK)
    // The source vertex's texcoord (deferred past gl_Position / rezfxRigDisplace to cut live regs).
    vec2 texcoord0 = vec2(0.0);
    {
        const uint sbase = rc_ok ? rig_cache[rcb + RC_SRC] : 0xFFFFFFFFu;
        const uint local = uint(gl_VertexIndex - gl_BaseVertexARB);
        if (sbase != 0xFFFFFFFFu && (sbase + local + 1u) * QV_WORDS <= uint(qv_words.length()))
            texcoord0 = SV_SRC_UV(qv_words, sbase, local);
    }
    const uint inst_material_id = vs_inst[gl_InstanceIndex].material_id;
    const vec4 inst_uvlin = vs_inst[gl_InstanceIndex].uvlin;
    const vec2 inst_uvoff = vs_inst[gl_InstanceIndex].uvoff;
    const mat4 inst_uv = mat4(vec4(inst_uvlin.xy, 0.0, 0.0), vec4(inst_uvlin.zw, 0.0, 0.0),
                              vec4(0.0, 0.0, 1.0, 0.0), vec4(inst_uvoff, 0.0, 1.0));
    // Planar texgen needs object-local positions (the pre-skinned stream is
    // eye-relative), so rigged faces take the texcoord path; the anim still applies.
    // (depth variants: the alpha test's inputs, the same expressions)
    v_uv           = cleanFaceUV(inst.flags & ~64u,
                                 (inst.flags & 1024u) != 0u ? instances[gl_InstanceIndex].uv_matrix : inst_uv,
                                 texcoord0, nrm, pos, mat4(1.0), pc.u_cam_time.w);
    v_material_id  = inst_material_id;
    v_tint         = vs_inst[gl_InstanceIndex].tint;
    v_flags        = inst.flags & ~16384u;
#if !defined(CLEAN_SHADOW_VS) && !defined(CLEAN_GBUFFER_LEAN_OUT)
    v_akdraw       = uint(gl_DrawIDARB);   // #1147 + g_bs_pick drawSlot + Moments->Shade vis
#if !defined(CLEAN_VS_NO_REZ_OUT) && !(defined(CLEAN_VS_BS_PICK) && defined(CLEAN_NO_REZFX))
    rezfxRigOutputs(inst.flags, rz_src, rz_tc, v_rez, v_rez_box);   // <GMDX>
#endif
#endif
#elif defined(CLEAN_DEPTH_MOTION)
    // Opaque rigged motion VS (-DCLEAN_DEPTH_ONLY -DCLEAN_DEPTH_MOTION without -DCLEAN_DEPTH_MASK):
    // skips v_tint / v_akdraw / RezFX outputs, and skips qv_words UV decode + UV matrix loads
    // completely when (inst.aux & VSI_HAS_NMAP) == 0u (clean_receiver_normal.glsl never samples UVs then).
    v_flags        = inst.flags & ~16384u;
#ifndef CLEAN_NO_PREV_NORMAL
    const uint inst_material_id = vs_inst[gl_InstanceIndex].material_id;
    v_material_id  = inst_material_id;
    vec2 texcoord0 = vec2(0.0);
    mat4 inst_uv   = mat4(1.0);
    if ((inst.aux & VSI_HAS_NMAP) != 0u)
    {
        const uint sbase = rc_ok ? rig_cache[rcb + RC_SRC] : 0xFFFFFFFFu;
        const uint local = uint(gl_VertexIndex - gl_BaseVertexARB);
        if (sbase != 0xFFFFFFFFu && (sbase + local + 1u) * QV_WORDS <= uint(qv_words.length()))
            texcoord0 = SV_SRC_UV(qv_words, sbase, local);
        const vec4 inst_uvlin = vs_inst[gl_InstanceIndex].uvlin;
        const vec2 inst_uvoff = vs_inst[gl_InstanceIndex].uvoff;
        inst_uv = mat4(vec4(inst_uvlin.xy, 0.0, 0.0), vec4(inst_uvlin.zw, 0.0, 0.0),
                       vec4(0.0, 0.0, 1.0, 0.0), vec4(inst_uvoff, 0.0, 1.0));
        v_uv = cleanFaceUV(inst.flags & ~64u,
                           (inst.flags & 1024u) != 0u ? instances[gl_InstanceIndex].uv_matrix : inst_uv,
                           texcoord0, nrm, pos, mat4(1.0), pc.u_cam_time.w);
    }
    else
    {
        v_uv = vec2(0.0);
    }
#endif
#endif
#if !defined(CLEAN_DEPTH_ONLY) && !defined(CLEAN_VS_BS_MB)
    v_cel          = celVertexWord(inst.flags, inst.skin_id, true, false);
#endif
#ifdef CLEAN_VS_OUT_INST
    v_inst         = uint(gl_InstanceIndex);
#endif
#ifdef CLEAN_VS_WORLD_POS
    v_world_pos    = pos + eye;
#endif
#ifdef CLEAN_VS_PREV_POS
    v_prev_world_pos = prev_world;
    v_receiver_class = 2u;
#endif
#ifdef CLEAN_VS_RAW_UV
    v_uv_raw        = texcoord0;
#endif
#ifdef CLEAN_VS_NORMAL_FRAME
#if !defined(CLEAN_DEPTH_ONLY) && !defined(CLEAN_VS_BS_MB)
#ifdef CLEAN_NO_WEATHER
    v_terrain_rec = 0xFFFFFFFFu;
#else
    // #783 M3 SNOW ON AVATARS (clean_weather_surface.glsl weatherSnow): the wearer's joint-table
    // slot -- the skin cache's state word when it holds one (pelvis-local rows), else the skin
    // meta's avatar_idx (binding 38: valid whenever the skin meta exists, CEL_META). Flexi
    // chains (bit19) sit in pseudo slots: none.
    {
        uint av = 0xFFFFFFFFu;
        // (#901: also while the avatar shelter maps run -- in rain without snow the M3 rows do
        // not exist, and without its slot a rigged body was never sheltered by its umbrella)
        if ((ssr.weather[6].z > 0.5 || ssr.weather[6].w > 0.5) && (inst.flags & 524288u) == 0u)   // (weather off: no load)
        {
            if ((rs & RC_ST_LOCAL) != 0u) av = rs & RC_ST_SLOT;
            else if ((cel_flags & CEL_META) != 0u && inst.skin_id < 0x100000u
                     && inst.skin_id * CEL_SKIN_META_WORDS < uint(cel_skin_meta.length()))
                av = cel_skin_meta[inst.skin_id * CEL_SKIN_META_WORDS];
        }
        v_terrain_rec = av < AV_SLOT_CAP ? (0x80000000u | av) : 0xFFFFFFFFu;
        // #901 REST-POSE ACCUMULATION (ssr.weather[14].w bit 8: the grids live): the bind pose of
        // the SOURCE vertex this one was skinned from (the texcoord's, above) and its normal.
        v_wx_rest = vec4(0.0, 0.0, 0.0, -2.0);
        if (av < AV_SLOT_CAP && (uint(ssr.weather[14].w + 0.5) & 8u) != 0u && (cel_flags & CEL_META) != 0u
            && inst.skin_id < 0x100000u && (inst.skin_id + 1u) * CEL_SKIN_META_WORDS <= uint(cel_skin_meta.length()))
        {
            const uint sbase = rc_ok ? rig_cache[rcb + RC_SRC] : 0xFFFFFFFFu;
            const uint src = sbase + uint(gl_VertexIndex - gl_BaseVertexARB);
            if (sbase != 0xFFFFFFFFu && (src + 1u) * QV_WORDS <= uint(qv_words.length()))
            {
                const uint w = inst.skin_id * CEL_SKIN_META_WORDS + 1876u;   // (SkinMeta::bind_shape)
                mat4 BS;
                for (int c = 0; c < 4; ++c)
                    BS[c] = vec4(uintBitsToFloat(cel_skin_meta[w + 4u * uint(c)]), uintBitsToFloat(cel_skin_meta[w + 4u * uint(c) + 1u]),
                                 uintBitsToFloat(cel_skin_meta[w + 4u * uint(c) + 2u]), uintBitsToFloat(cel_skin_meta[w + 4u * uint(c) + 3u]));
                const QvHeader qh = QV_LOAD_HEADER(qv_words, max(sbase, QV_HEADER_VERTS));
                const vec3 rp = (BS * vec4(qvPos(qh, qv_words[src * QV_WORDS], qv_words[src * QV_WORDS + 1u]), 1.0)).xyz;
                const vec3 rn = wxAcCofactor(mat3(BS)) * qvNormal(qv_words[src * QV_WORDS + 3u]);
                if (!any(isnan(rp)) && !any(isinf(rp)) && dot(rn, rn) > 1e-20)
                    v_wx_rest = vec4(rp, normalize(rn).z);
            }
        }
    }
#endif   // !CLEAN_NO_WEATHER
#elif defined(CLEAN_VS_BS_MB) && !defined(CLEAN_DEPTH_ONLY)
    v_terrain_rec = uint(gl_InstanceIndex);
#endif
#endif   // CLEAN_VS_NORMAL_FRAME
#if defined(CLEAN_VS_NORMAL_FRAME) || (defined(CLEAN_VS_PREV_POS) && !defined(CLEAN_NO_PREV_NORMAL))
    // Skip mat_uv[] SSBO fetch + cleanFaceTangent on non-normal-mapped rigged faces
    // (applies to G-buffer, BlendSplit/MBOIT, normal pre-pass, and motion pre-pass alike).
    if (wantTan)
    {
        const mat4 nuvm = matMapOwnUV(inst_material_id, MAP_NORMAL) ? matMapUVMatrix(inst_material_id, MAP_NORMAL)
                                                                      : inst_uv;
#ifdef CLEAN_VS_NORMAL_FRAME
        v_world_tangent = cleanFaceTangent(inst.flags & ~64u, nuvm, nrm, tng);
#endif
#if defined(CLEAN_VS_PREV_POS) && !defined(CLEAN_NO_PREV_NORMAL)
        v_prev_world_tangent = cleanFaceTangent(inst.flags & ~64u, nuvm, prev_nrm, prev_tng);
#endif
    }
    else
    {
#ifdef CLEAN_VS_NORMAL_FRAME
        v_world_tangent = vec4(0.0);
#endif
#if defined(CLEAN_VS_PREV_POS) && !defined(CLEAN_NO_PREV_NORMAL)
        v_prev_world_tangent = vec4(0.0);
#endif
    }
#if defined(CLEAN_VS_PREV_POS) && !defined(CLEAN_NO_PREV_NORMAL)
    v_prev_world_normal = prev_nrm;
#endif
#endif
#ifdef CLEAN_VS_PICK
    v_pick_st       = texcoord0;
    v_pick_tangent  = (dot(tng.xyz, tng.xyz) > 1e-16) ? vec4(normalize(tng.xyz), tng.w) : vec4(0.0);
#endif   // CLEAN_VS_PICK
}
