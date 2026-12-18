/**
 * @file llcleanrtcold.h
 * @brief The decisions around a COLD RT scene (LLCleanRTVK sunReady false: first use, after the
 *        idle release, after a budget cut that took in-use BLAS) as pure arithmetic, so the
 *        fixture scripts/check/test_rt_cold.cpp drives exactly the code the viewer runs:
 *          - which in-use BLAS a budget cut may take, outside in (trimTier, chunk tiers);
 *          - the warm-up order and caps (slotKey, coldBuildCaps);
 *          - when the scene is warm (WarmGate: the visible casters are built, or the timeout);
 *          - what the sun does meanwhile (sunColdFallback) and what the cascades are sized to
 *            (sunMapsRequest).
 *
 * WHY (2026-12-14, owner log, RTX 5090 with another process holding 7.7 GB): a teleport under VRAM
 * pressure cut the RT budget to 890 MB and the cut evicted IN-USE BLAS ("budget cut evicted in-use
 * BLAS" -> cold). RT memory did not go down (the evicted slots were still inside the TLAS radius,
 * re-wanted and rebuilt, and scattered frees empty no arena chunk), the sun fell back to the cascades
 * and those were re-created at 2048 under pressure (fit hold to 1024), the warm gate waited for every
 * static BLAS (15185 / 64 per frame = 237 frames, ~14 s), then fitRetryTick grew the now unused
 * cascades back to 2048 and allocated the static-caster layers (~220 MB for maps nobody drew to),
 * kept through a 148 s background pause. The owner's rule: a fallback must be very cheap; under VRAM
 * pressure we CUT, never add. RenderVKSunShadows itself is never lowered by any of this.
 */

#pragma once

#include <algorithm>
#include <cstdint>

namespace LLCleanRTCold
{
    // ---- 1. budget trim, outside in ----
    // A resident in-use slot's tier for a budget cut (lower goes first). Distances are the slot's
    // nearest TLAS instance (sphere surface, metres); ang = the largest instance radius / distance
    // (its angular size, radians); critical = a visible or near caster (see slotCritical).
    constexpr float kTrimFarM = 128.f;       // "far": past the far-shadows rung's 128 m range
    constexpr float kTrimSmallAng = 0.02f;   // "small": under ~1.1 degrees from the camera
    constexpr float kNearM = 16.f;           // casters this close are critical even off screen
    enum Tier : uint8_t
    {
        TIER_FAR = 0,      // past kTrimFarM: the first in-use BLAS a cut may take
        TIER_SMALL = 1,    // small on screen and not critical
        TIER_OTHER = 2,    // non-critical, or unknown (no priority: worn attachments): last resort
        TIER_CRITICAL = 3  // visible / near casters: last resort, and the scene goes cold
    };
    constexpr bool slotCritical(float dist, bool on_screen) { return on_screen || dist < kNearM; }
    constexpr uint8_t trimTier(bool known, float dist, float ang, bool critical)
    {
        return !known ? TIER_OTHER
             : critical ? TIER_CRITICAL
             : dist > kTrimFarM ? TIER_FAR
             : ang < kTrimSmallAng ? TIER_SMALL
             : TIER_OTHER;
    }
    // The highest tier a cut may take at this point of the ladder. Far and small go whenever RT is
    // over its budget; the rest only once the ladder's 64 m RT range rung is engaged (the TLAS radius
    // is <= 64 m, so the trims above had their turn and that rung took what lay beyond) and the
    // overshoot is real (> 1/16 of the budget: not the ~10% wobble of a measured heap budget).
    constexpr uint8_t maxTrimTier(bool short_range_engaged, uint64_t held, uint64_t budget)
    {
        return (short_range_engaged && held > budget + budget / 16u) ? TIER_CRITICAL : TIER_SMALL;
    }
    // The arena gives VRAM back per 16 MB chunk. FAR / SMALL casters are taken one by one: the
    // cheapest casters to lose, their freed space takes nearer casters' builds instead of new chunks
    // (and a chunk they empty is freed). The LAST RESORT (other / visible casters) must actually
    // lower usage: it takes whole chunks only -- an arena chunk is emptied only when EVERY live BLAS
    // in it may go (chunk_tier = the highest tier among its residents).
    constexpr bool wholeChunksOnly(uint8_t tier) { return tier >= TIER_OTHER; }
    constexpr bool chunkTrimmable(uint8_t chunk_tier, uint8_t max_tier) { return chunk_tier <= max_tier; }
    // The scene goes cold only when a cut took a real share of its critical casters.
    constexpr bool cutMakesCold(uint32_t crit_before, uint32_t crit_evicted)
    {
        return crit_evicted > 0 && crit_evicted * 4u >= crit_before;
    }

    // ---- 2. warm-up order and caps ----
    // Build order while cold (and while the budget is tight): on-screen / near casters nearest
    // first, then the rest nearest first. Lower = sooner.
    constexpr float kOffscreenKey = 1.0e5f;
    constexpr float slotKey(float dist, bool critical) { return critical ? dist : kOffscreenKey + dist; }
    // Per-frame static build caps while cold: 4x the normal triangle cap and the hard per-frame
    // build cap (kMaxBuildsPerFrame: the compaction query pool has that many entries per frame slot).
    // The scratch budget (96 MB) still binds as before; under VRAM pressure the builds past the
    // normal caps use only the scratch buffer that already exists (no growth: coldScratchOk).
    constexpr uint32_t kColdTrisScale = 4u;
    struct BuildCaps { uint32_t builds; uint64_t tris; };
    constexpr BuildCaps coldBuildCaps(uint32_t builds, uint64_t tris, uint32_t hard_builds, bool cold)
    {
        return cold ? BuildCaps{hard_builds, tris * kColdTrisScale} : BuildCaps{builds, tris};
    }
    // A build past the normal caps (extra = boosted) under pressure must fit the scratch that exists.
    constexpr bool coldScratchOk(bool extra, bool pressure, uint64_t used, uint64_t need, uint64_t have)
    {
        return !(extra && pressure) || used + need <= have;
    }

    // ---- 2b. warm gate ----
    // Warm when the visible casters are built and in the TLAS: no critical wanted slot left unbuilt
    // (behind a build limit or the budget) for kCleanFrames consecutive frames, counted only once the
    // used-slot feedback (kFeedbackFrames frames late) can have named them -- a first use after the
    // idle release wants nothing for 3 frames -- with few instances waiting to enter the TLAS. The
    // TLAS is rebuilt (not refit) on every cold frame that built something, so a caster built this
    // frame is in this frame's TLAS. The timeout stays the backstop (a scene whose critical casters never fit the budget).
    constexpr uint32_t kFeedbackFrames = 3;
    constexpr uint32_t kCleanFrames = 2;
    constexpr uint32_t kMinFrames = kFeedbackFrames + kCleanFrames;
    constexpr uint32_t kTimeoutFrames = 240;
    enum class Warm : uint8_t { No, Visible, Timeout };
    struct WarmGate
    {
        uint32_t frames = 0, clean = 0;
        void reset() { frames = clean = 0; }
        // crit_pending: critical wanted slots not built this frame (limits / budget), deferred: the
        // readback's instances waiting to enter the TLAS, defer_max: its early-build threshold.
        Warm step(uint32_t crit_pending, uint32_t deferred, uint32_t defer_max)
        {
            ++frames;
            clean = (crit_pending || frames <= kFeedbackFrames) ? 0u : clean + 1u;
            if (frames >= kMinFrames && clean >= kCleanFrames && deferred < defer_max) return Warm::Visible;
            if (frames >= kTimeoutFrames) return Warm::Timeout;
            return Warm::No;
        }
    };

    // ---- 3. the sun while RT is cold ----
    // Under VRAM pressure nothing is allocated: the sun traces the partial TLAS (the visible casters
    // fill in over the warm-up frames). Otherwise a small cascade set (kColdShadowRes, the static-
    // caster layers off, never grown, no fit hold) until RT is warm, freed the frame RT is ready.
    enum class SunCold : uint8_t { None, Trace, SmallMaps };
    constexpr SunCold sunColdFallback(bool rt_sun_wanted, bool rt_warm, bool pressure)
    {
        return (!rt_sun_wanted || rt_warm) ? SunCold::None : pressure ? SunCold::Trace : SunCold::SmallMaps;
    }
    // 512^2 x 4 cascades: 4 MB of depth (+ ~2 MB of half-resolution translucency layers) -- the bytes
    // of one 1024^2 layer, but four cascades, so the near cascade keeps its texel density and the
    // shading, caching and filtering code needs no single-cascade mode.
    constexpr uint32_t kColdShadowRes = 512u;
    constexpr uint32_t kPlaceholderRes = 1u;
    struct MapsRequest
    {
        uint32_t res;
        bool temporary;   // the cold set: no fit hold / note, no static layers, never grown
    };
    // The cascade size to hold at the next frame start.
    //   sun_off: the VRAM ladder turned sun shadows off (256, as before)
    //   rt_sun_wanted: the setting asks for ray-traced sun shadows and RT can (else: the setting's size)
    //   genuine_recent: the cascades drew the sun within the grace for a reason that lasts (a held
    //                   merge, a snapshot, a predicted frame's neighbours) -- not the cold fallback
    //   cold_small: the cold fallback wants the small set this frame
    //   pressure: VRAM pressure (ladder engaged / budget mode)
    //   cur: the size held now (1 = placeholder), wanted: the setting's size
    //   shadows_enabled: RenderShadowDetail > 0 (false = shadows off -> 1x1x4 placeholder, ~4 KB)
    constexpr MapsRequest sunMapsRequest(bool sun_off, bool rt_sun_wanted, bool genuine_recent, bool cold_small,
                                         bool pressure, uint32_t cur, uint32_t wanted, bool shadows_enabled = true)
    {
        if (!shadows_enabled) return {kPlaceholderRes, false};
        if (sun_off) return {256u, false};
        if (!rt_sun_wanted) return {wanted, false};
        // A genuine use outside pressure: the full set (the old rule). Under pressure: what is held,
        // never grown, and temporary (no static-caster layers, no fit hold) -- the placeholder stays
        // the placeholder (a held merge / a snapshot under pressure takes the sun unshadowed rather
        // than allocating).
        if (genuine_recent)
            return pressure ? MapsRequest{std::min(cur, wanted), cur > kPlaceholderRes}
                            : MapsRequest{wanted, false};
        if (cold_small && !pressure) return {std::min(kColdShadowRes, wanted), true};
        return {kPlaceholderRes, false};
    }
}
