/**
 * @file llcleanvisqueuelayout.h
 * @brief THE VISIBILITY QUEUE's region layout and sizing (#1039; #1678 round 8; visq-entry 2026-11-24): the host side
 *        of indra/vkclean/shaders/clean_vis_queue.glsl's word offsets (the `vis-queue-layout` check pins the two
 *        together and executes these functions against the shader's).
 *
 * A region: a 256-byte header, one 4-byte REQUEST per ray an entry can ask for (reqPer), and one ENTRY per consumer
 * entry (a GI texel of every view / an RT ray record): the hit's ray set-up once (P, the lift height, the oct Ng word,
 * the cones, the flags, the picks' light indices) + its results (the sun's, the unshadowed local-light sum, each
 * pick's blocked share; the RT region's occlusion ray + result; the layer composite where LAYERS runs). The old
 * layout carried a self-contained 48-byte request per ray and 16-byte result slots (192 B per GI texel at K 1).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 * $/LicenseInfo$
 */
#ifndef LL_LLCLEANVISQUEUELAYOUT_H
#define LL_LLCLEANVISQUEUELAYOUT_H

#include <cstdint>

namespace llcleanvq
{
constexpr uint32_t kHdrBytes = 16u * 16u;   // VQ_HDR_WORDS uvec4
constexpr uint32_t kKMax = 4u;              // VQ_K_MAX
// the layout bits (header q[2].w; VQ_L_*)
constexpr uint32_t kLayoutOcc = 1u;         // the occlusion ray + its result (the RT region)
constexpr uint32_t kLayoutLayers = 2u;      // LAYERS' composite (the RT region; the GI's with gi-glass)
// the entry's words (VQ_E_* .. VQ_LAYER_WORDS)
constexpr uint32_t kSetupWords = 8u;        // P 3, lift, Ng, cone0 (foot|w0 fp16), cone1 (spread|aniso fp16), flags (then (K+1)/2 packed u16 light indices)
constexpr uint32_t kSunWords = 1u;          // packed unorm24 mono / unorm10x3 RGB + walked bit (VQ_SEL_REUSE: f32 vis.x)
constexpr uint32_t kSumWords = 2u;          // unshadowable remainder (fp16 rgb) + unshadowed sum lum (fp16)
constexpr uint32_t kPickWords = 2u;         // shadowable share / lit share (fp16 rgb) + flags / lamp-why (u16)
constexpr uint32_t kOccWords = 2u;          // REQ oct oR (origin derived from P/Ng) -> WALK vis + blocker distance (f32)
constexpr uint32_t kLayerWords = 4u;        // LAYERS composite: lsum (fp16 rgb) + T (fp16) + T3 (fp16 rgb) + count (u16)
// entries < 2^26: a request word holds entry << 3 | the ray (clean_vis_queue.glsl VQ_SEL_*)
constexpr uint64_t kMaxEntries = 1ull << 26;

// the most requests an entry makes: the sun / moon ray, (occlusion) the occlusion ray, K budget picks
constexpr uint32_t reqPer(uint32_t K, uint32_t layout)
{
    return 1u + ((layout & kLayoutOcc) != 0u ? 1u : 0u) + K;
}
constexpr uint32_t liWords(uint32_t K)
{
    return (K + 1u) >> 1u;
}
// an entry's words (vqStrideWords)
constexpr uint32_t strideWords(uint32_t K, uint32_t layout)
{
    return kSetupWords + liWords(K) + kSunWords + kSumWords + kPickWords * K + ((layout & kLayoutOcc) != 0u ? kOccWords : 0u)
         + ((layout & kLayoutLayers) != 0u ? kLayerWords : 0u);
}
// bytes per consumer entry: its requests' capacity + the entry itself
constexpr uint64_t entryBytes(uint32_t K, uint32_t layout)
{
    return 4ull * ((uint64_t)reqPer(K, layout) + strideWords(K, layout));
}
constexpr uint64_t regionBytes(uint64_t entries, uint32_t K, uint32_t layout)
{
    return kHdrBytes + entries * entryBytes(K, layout);
}
// The shader indexes the region in 32-bit words: every word of it must have an index below 2^32.
constexpr bool wordIndexable(uint64_t entries, uint32_t K, uint32_t layout)
{
    return entries <= kMaxEntries && regionBytes(entries, K, layout) / 4u <= 0xFFFFFFFFull;
}

// The 2026-11-24 owner case (RTX 5090, DLAA 3840 x 2088, GI scale 1, K 1): 8,017,920 GI texels.
static_assert(entryBytes(1u, 0u) == 64u, "GI entry at K 1 without gi-glass");
static_assert(entryBytes(1u, kLayoutLayers) == 80u, "GI entry at K 1 with gi-glass");
static_assert(regionBytes(8017920u, 1u, 0u) < (512ull << 20), "the owner's 4K DLAA GI region fits under 512 MB");
static_assert(entryBytes(4u, kLayoutOcc | kLayoutLayers) == 132u, "RT entry (K 4, occlusion + layers)");
} // namespace llcleanvq

#endif
