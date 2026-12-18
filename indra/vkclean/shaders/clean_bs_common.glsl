// vkclean -- SPLIT TRANSPARENCY (RenderVKBlendSplit; LLCleanBlendSplitVK): the module's set, its params block and
// the translucency lighting volume's grid / SH helpers, shared by its four stages:
//   A  VOLUME   (clean_bs_volume.frag): a camera-aligned froxel grid of the light arriving at every cell --
//               sun / moon x visibility (cascades or one traced ray), the local lights (cluster walk; shadow-map
//               projectors, traced picks in the ray-query twin), the probes' / GI cache's ambient, the forward
//               alpha tail (haze, water fog, distance fade, froxel fog, precipitation veil) as an affine map per
//               cell. Built once per frame by a fullscreen pass over a 2D layout of the cells.
//   B  FRONT    B1 (clean_draw.frag -DCLEAN_BS_FRONT -DCLEAN_BS_PICK): the front layer's pick key alone (no colour;
//               the reflective test decodes only the layers in its band) -- the nearest QUALIFYING layer, else the
//               nearest layer at all (THE FRONT PRIORITY below); B2 (-DCLEAN_BS_FRONT): the lists again EQUAL against
//               it -- that layer's decoded surface in the G-BUFFER's encoding (F0-F3 = G0-G3, clean_gbuffer.glsl; the
//               glow slot carries the legacy glare coverage), its identity (draw, primitive, face, water side) and its
//               true depth (F5). One decode and MRT write per pixel.
//   C  LIGHT    the DEFERRED UBER KERNEL (clean_deferred_light.comp, DEFER_FLAG_XLU) over the front surface: that layer
//               lit ONCE per pixel by the deferred lighting (lightSurface: cascades / the RT mask's shared visibility,
//               local lights, probes, SSR, the forward GI read, pass 14's RT forward reflection) -- no tail. No
//               module of its own.
//   D  BLEND    (clean_draw.frag -DCLEAN_BLEND_SPLIT, built on the CLEAN_BASIC placeholder module): every blend
//               layer -- material decode, ONE volume sample, an approximate specular, emissive / glow; the front
//               layer takes C's colour. Every layer then the cell's tail. No ray query, light loop, probe walk or GI
//               cache read.
//
// THE GRID: x / y the main view's screen (the unjittered camera-relative view-projection of the build), z
// exponential view-depth slices from bs.cam.w (near) to bs.grid.w (far): slice coordinate
// w = ln(vz / near) / ln(far / near). Past far: the last slice (clamped). Cells hold:
//   0 / 1 / 2  the incoming radiance of R / G / B as L1 SH (x L0, yzw L1 along world x y z), the sun excluded --
//              in the forward path's "legacy irradiance" units: a white legacy diffuse surface of normal N
//              receives E(N) = shIrradiance(c, N)
//   3          rgb the sun / moon irradiance at normal incidence x its visibility (the forward sunlit x scol),
//              a the cell's CONFIDENCE (its history length / the cap, clean_bs_temporal.h; 0 = culled / never
//              written). Cells 0-3 are stored PREMULTIPLIED by it: read them through bsVolumeRead.
//   4 / 5      THE TAIL: final = colour x slope (5.rgb) + offset (4.rgb) -- haze, water fog, distance fade, froxel
//              fog and veil as the forward alpha FS applies them at that point (affine in colour).
#ifndef CLEAN_BS_COMMON_GLSL
#define CLEAN_BS_COMMON_GLSL

#ifndef BS_SET
#define BS_SET 2
#endif

layout(std140, set = BS_SET, binding = 0) uniform BsParamsBlock
{
    mat4  vp;      // camera-relative (P - cam.xyz) unjittered view-projection of the build
    mat4  ivp;     // its inverse
    mat4  pvp;     // the previous build's view-projection, relative to THIS build's camera (temporal reprojection)
    vec4  cam;     // xyz the camera (world), w the grid's near depth (m)
    vec4  fwd;     // xyz the camera forward, w ln(far / near)
    vec4  grid;    // xyz cells, w far (m)
    vec4  pfwd;    // xyz the previous camera's forward, w the previous camera's view depth offset (dot(cam - pcam, pfwd))
    vec4  knobs;   // x front min alpha, y front min alpha of a reflective layer, z temporal weight of this frame, w debug slice
    uvec4 flags;   // x debug view (BSD_*), y BSF_* bits, z frame counter, w render w | h << 16
    uvec4 tile;    // x tiles per row of the build's 2D layout, yzw 0
} bs;

// THE SET (LLCleanBlendSplitVK; every image GENERAL): 0 the params, 1-6 the volume as the readers sample it
// (trilinear, clamped), 7-11 the front surface F0-F4, 12 the front depth (F5), 13 the front layer's lit colour (stage C),
// 14-19 the volume as stage A writes it, 20-23 the previous build's lighting (stage A's history).
#ifdef BS_READ_VOLUME
layout(set = BS_SET, binding = 1) uniform sampler3D uBsShR;
layout(set = BS_SET, binding = 2) uniform sampler3D uBsShG;
layout(set = BS_SET, binding = 3) uniform sampler3D uBsShB;
layout(set = BS_SET, binding = 4) uniform sampler3D uBsSun;
layout(set = BS_SET, binding = 5) uniform sampler3D uBsPostO;
layout(set = BS_SET, binding = 6) uniform sampler3D uBsPostS;
// THE LIGHTING READ (every reader of cells 0-3): the cells are stored premultiplied by cell 3's alpha (the confidence,
// clean_bs_temporal.h), so the trilinear sums divided by the filtered alpha are the confidence-weighted mean of the cells
// around tc -- culled cells (0) drop out. All culled: zeros.
void bsVolumeRead(vec3 tc, out vec4 r, out vec4 g, out vec4 b, out vec3 sun)
{
    r = textureLod(uBsShR, tc, 0.0); g = textureLod(uBsShG, tc, 0.0); b = textureLod(uBsShB, tc, 0.0);
    const vec4 s = textureLod(uBsSun, tc, 0.0);
    const float iw = s.a > 1e-6 ? 1.0 / s.a : 0.0;
    r *= iw; g *= iw; b *= iw;
    sun = s.rgb * iw;
}
#endif
#ifdef BS_READ_FRONT
// F0-F3 the G-buffer's G0-G3 (clean_gbuffer.glsl gbufferPack; G2.z = the legacy glare coverage, not a glow); F4 RG32UI
// the identity (bsKey); 12 the front depth (F5 R32F: the layer's true reversed-Z depth, 0 = no front layer -- NOT the
// pick's key depth, THE FRONT PRIORITY); 13 the lit colour (stage C: rgb without the tail, a the glare coverage).
layout(set = BS_SET, binding = 7) uniform texture2D uBsF0;
layout(set = BS_SET, binding = 8) uniform texture2D uBsF1;
layout(set = BS_SET, binding = 9) uniform texture2D uBsF2;
layout(set = BS_SET, binding = 10) uniform texture2D uBsF3;
layout(set = BS_SET, binding = 11) uniform utexture2D uBsKey;
layout(set = BS_SET, binding = 12) uniform texture2D uBsDepth;
layout(set = BS_SET, binding = 13) uniform texture2D uBsLit;
#endif
#ifdef BS_WRITE_VOLUME
layout(set = BS_SET, binding = 14, rgba16f) uniform writeonly image3D uBsOutShR;
layout(set = BS_SET, binding = 15, rgba16f) uniform writeonly image3D uBsOutShG;
layout(set = BS_SET, binding = 16, rgba16f) uniform writeonly image3D uBsOutShB;
layout(set = BS_SET, binding = 17, rgba16f) uniform writeonly image3D uBsOutSun;
layout(set = BS_SET, binding = 18, rgba16f) uniform writeonly image3D uBsOutPostO;
layout(set = BS_SET, binding = 19, rgba16f) uniform writeonly image3D uBsOutPostS;
layout(set = BS_SET, binding = 20) uniform sampler3D uBsHistR;
layout(set = BS_SET, binding = 21) uniform sampler3D uBsHistG;
layout(set = BS_SET, binding = 22) uniform sampler3D uBsHistB;
layout(set = BS_SET, binding = 23) uniform sampler3D uBsHistSun;
layout(set = BS_SET, binding = 24) uniform texture2D uBsColFar;
#ifdef BS_VOL_WORK_READONLY
layout(std430, set = BS_SET, binding = 26) readonly buffer BsVolWork { uint w[]; } bs_vol_work;
#elif defined(BS_VOL_WORK_RW)
layout(std430, set = BS_SET, binding = 26) buffer BsVolWork { uint w[]; } bs_vol_work;
#endif
#endif

// THE FRONT LAYER'S IDENTITY (stage B writes it, stage D compares it): x the draw (gl_DrawID, saturated at 0xFFFF) |
// the face (bit 16, gl_FrontFacing) | the water side (bit 17: the post-water list) | the rigged list (18) | valid (31); y the primitive
// (gl_PrimitiveID) -- the surface itself is in F0-F3 (the G-buffer encoding). A triangle covers a pixel once, so the draw, primitive,
// face and list name the front fragment exactly (the two face passes of the sorted draw rasterize each triangle once).
const uint BSK_VALID = 0x80000000u;
// x bit 19 (rt-front-split): the layer REFLECTS (bsFrontReflects, B2) -- RT FRONT casts its reflection ray only then
// (clean_deferred_light.comp RFS_KEY_REFLECT). Not part of the identity: bsKeyMatch masks it out.
const uint BSK_REFLECT = 0x00080000u;
// THE FRONT PRIORITY (RenderVKBlendSplitFrontAlpha / FrontReflect are a priority, not a gate): the front layer of a pixel
// is the nearest QUALIFYING layer (cover >= bs.knobs.x, or reflective with cover >= bs.knobs.y; reflective-only mode:
// the latter alone) when there is one, else the nearest FALLBACK layer -- any layer the sorted pass would draw (cover >=
// BS_FRONT_FLOOR; reflective-only mode: a reflective one). A gate left a hard seam where a soft layer's alpha crossed
// the threshold (an avatar blush over skin: C-lit inside, volume-lit outside). Stage B draws its lists TWICE per pass
// (LLCleanBlendSplitVK::setPickClass): the qualifying class at the viewport depth range [0, 1] (its key is the true
// depth), then the fallback class at [0, BS_FB_DEPTH_SCALE] (key = depth x 2^-64, exact). Reversed-Z GREATER: every
// qualifying key (near / view depth >> 2^-32) beats every fallback key (<= 2^-64), the nearer wins within a class, and
// the early test drops the whole fallback draw wherever a qualifying layer was picked. B2 repeats both draws with the
// same ranges, so its EQUAL matches the pick bit for bit; the FS tells its class from gl_FragCoord.z (BS_FB_CLASS_MAX).
// The pick depth is therefore a KEY: B2 writes the front layer's true depth to F5, which every later reader takes
// (stage C's set 2 b4, its scan, RT FRONT's set 5 b4, binding 12 here). Stage D compares the identity (bsKeyMatch) only,
// so a fallback front is lit by C and composited exactly as a qualifying one.
const float BS_FB_DEPTH_SCALE   = 5.42101086242752217e-20;   // 2^-64 (LLCleanBlendSplitVK::kFallbackDepthMax)
const float BS_FB_DEPTH_UNSCALE = 1.8446744073709552e19;     // 2^64
const float BS_FB_CLASS_MAX     = 2.3283064365386963e-10;    // 2^-32: a key below it is the fallback class's
const float BS_FRONT_FLOOR      = 1.0 / 255.0;               // decodeSurface's transparent-texel discard
// pad0 bit 23: the fallback class of stage B (pick / front) when mFrontDepth carries the stencil class bit
// (VK_FORMAT_D32_SFLOAT_S8_UINT: full [0, 1] depth range for both classes instead of 2^-64 viewport compression).
const uint BS_FB_PUSH = 0x00800000u;
// pad0 bit 22 of the split pipelines' draws (B and D): the post-water list (the key's side bit)
const uint BS_POST_PUSH = 0x00400000u;
// pad0 bit 21: the RIGGED list (avatar alpha, the split's rigged-VS pipelines) -- its draw ids are a list of their own
const uint BS_RIG_PUSH = 0x00200000u;
// A full-avalanche 3D integer hash (PCG3D, Jarzynski and Olano 2020): every output bit depends on every input bit.
// The split's volume keys its per-cell sequences on it (#1678: a weak hash put column-parity structure in the noise).
uvec3 bsCellHash(ivec3 c)
{
    uvec3 v = uvec3(c) * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return v;
}
// pad0 bit 20 (#1678): a draw that took no part in stages B / C (the cluster LOD alpha lists): never the front layer
const uint BS_NOFRONT_PUSH = 0x00100000u;
// pad0 bit 24: 2S (double-sided) partition of a 1S/2S split draw (distinguishes rigged gl_DrawID
// 0..n2-1 in the 2S draw from 0..n1-1 in the 1S draw when B2 and MBOIT D share the same 1S/2S lists).
const uint BS_DS_PUSH  = 0x01000000u;
// x bit 30: draw keyed by its 26-bit instance ID (v_inst = gl_InstanceIndex:
// low 16 bits in 0..15, high 10 bits in 20..29) instead of gl_DrawID so Stage B2 (including
// winner-compacted g_bs_front lists) and Stage D (MBOIT 1S/2S, mStaticAvAlphaCmd, or sorted
// back-to-front — both static AND rigged) match identically regardless of list layout.
const uint BSK_INST_ID = 0x40000000u;
// x bit 20 (legacy gl_DrawID fallback when BSK_INST_ID == 0): 2S partition bit from BS_DS_PUSH.
const uint BSK_RIG_DS  = 0x00100000u;
// (the key's bit 18: the rigged list; set from the draw's pad0)
uvec2 bsKey(uint drawId, uint instId, bool useInstId, uint prim, bool front, uint pad0)
{
    const uint idBits = useInstId
        ? ((instId & 0xFFFFu) | (((instId >> 16u) & 0x3FFu) << 20u) | BSK_INST_ID)
        : (min(drawId, 0xFFFFu) | ((pad0 & BS_DS_PUSH) != 0u ? BSK_RIG_DS : 0u));
    return uvec2(idBits | (front ? 0x10000u : 0u) | ((pad0 & BS_POST_PUSH) != 0u ? 0x20000u : 0u)
                 | ((pad0 & BS_RIG_PUSH) != 0u ? 0x40000u : 0u) | BSK_VALID, prim);
}
bool bsKeyMatch(uvec2 stored, uvec2 own) { return (stored.x & ~BSK_REFLECT) == own.x && stored.y == own.y; }

// bs.flags.y
const uint BSF_FRONT  = 1u;    // stage B / C ran this frame: the front layer's identity and colour are valid
const uint BSF_HISTORY = 2u;    // the previous build is valid (temporal reprojection)
const uint BSF_CASCADE = 4u;    // the sun cascades were rendered (plain sun visibility source)
const uint BSF_LOCAL   = 8u;    // local lights on
const uint BSF_PROBES  = 16u;   // the probe irradiance feeds the ambient
const uint BSF_TRACE   = 32u;   // the ray-query twin traces (sun / picked light / sky visibility)
const uint BSF_POST    = 64u;   // the post textures hold this frame's tail (else identity)
const uint BSF_REFL_ONLY = 128u; // front layer accepts reflective surfaces only (RenderVKBlendSplitFront 2)

// bs.flags.x (RenderVKBlendSplitDebug)
const uint BSD_NONE    = 0u;
const uint BSD_VOLUME  = 1u;    // every blend layer: a white diffuse surface lit by the volume (+ the tail)
const uint BSD_SLICE   = 2u;    // fullscreen: the volume's slice bs.knobs.w (the overlay pass)
const uint BSD_FRONT   = 3u;    // the front layer green, every other layer blue
const uint BSD_C_ONLY  = 4u;    // the front layer's stage-C colour, every other layer black
const uint BSD_V_ONLY  = 5u;    // every other layer's volume colour, the front layer black
const uint BSD_HEAT    = 6u;    // layers shaded per pixel (each layer adds a constant)

// Normalised grid coordinate of the world point P (xy the screen, z the slice), and its view depth.
vec3 bsGridCoord(vec3 P, out float vz)
{
    const vec3 rel = P - bs.cam.xyz;
    const vec4 c = bs.vp * vec4(rel, 1.0);
    vz = dot(rel, bs.fwd.xyz);
    const vec2 uv = abs(c.w) > 1e-6 ? c.xy / c.w * 0.5 + 0.5 : vec2(0.5);
    const float w = log(max(vz, bs.cam.w) / bs.cam.w) / max(bs.fwd.w, 1e-4);
    return vec3(clamp(uv, vec2(0.0), vec2(1.0)), clamp(w, 0.0, 1.0));
}
// The view depth of slice coordinate w (0..1).
float bsSliceDepth(float w) { return bs.cam.w * exp(w * bs.fwd.w); }

// ---- L1 SH (radiance; Y00 = 0.282095, Y1m = 0.488603 (x, y, z)) ----
const float BS_Y0 = 0.282095;
const float BS_Y1 = 0.488603;
// Cosine-lobe convolution: A0 = pi, A1 = 2 pi / 3.
const float BS_A0 = 3.14159265;
const float BS_A1 = 2.09439510;
// Irradiance at normal N from the radiance coefficients c (x L0, yzw L1 x y z). Clamped at 0 (L1 rings).
float bsShIrr(vec4 c, vec3 N) { return max(BS_A0 * BS_Y0 * c.x + BS_A1 * BS_Y1 * dot(c.yzw, N), 0.0); }
vec3 bsShIrradiance(vec4 r, vec4 g, vec4 b, vec3 N) { return vec3(bsShIrr(r, N), bsShIrr(g, N), bsShIrr(b, N)); }
// Radiance along direction D (the blurry L1 reconstruction; clamped at 0).
float bsShRad(vec4 c, vec3 D) { return max(BS_Y0 * c.x + BS_Y1 * dot(c.yzw, D), 0.0); }
vec3 bsShRadiance(vec4 r, vec4 g, vec4 b, vec3 D) { return vec3(bsShRad(r, D), bsShRad(g, D), bsShRad(b, D)); }
// The coefficients of a delta light of irradiance E (at normal incidence) from direction l: its exact projection
// (energy-preserving over the sphere of normals; L1 reconstructs 0.75 E facing it and 0.25 E side-on -- the
// deep layers' local lights are that much softer than the front layer's exact ones).
vec4 bsShDelta(float E, vec3 l) { return E * vec4(BS_Y0, BS_Y1 * l); }
// The coefficients of an irradiance pair measured at +Z (Eu) and -Z (Ed): a vertical gradient (no horizontal L1).
//   E(+z) = A0 Y0 c0 + A1 Y1 c1z, E(-z) = A0 Y0 c0 - A1 Y1 c1z
vec4 bsShVertical(float Eu, float Ed) { return vec4(0.5 * (Eu + Ed) / (BS_A0 * BS_Y0), 0.0, 0.0, 0.5 * (Eu - Ed) / (BS_A1 * BS_Y1)); }

#endif   // CLEAN_BS_COMMON_GLSL
