// Regression fixture for the cold-RT decisions (indra/newview/vkgfx/llcleanrtcold.h). Built and run
// by scripts/check/checks/rt_cold.py.
//
// 2026-12-14 owner log (RTX 5090, another process holding 7.7 GB): a teleport under VRAM pressure cut
// the RT budget, the cut evicted in-use BLAS (cold) without lowering RT memory, the sun went to
// cascades re-created at 2048 under pressure, the warm gate waited ~14 s for every static BLAS, then
// fitRetryTick grew the unused cascades and the static-caster layers were allocated (~220 MB nobody
// drew to), kept through a 148 s background pause. Checks:
//   1. budget trim tiers: far, then small, then (only with the 64 m rung engaged and a real overshoot)
//      the rest; visible / near casters last; the last resort takes whole chunks only;
//   2. warm-up order and caps: visible / near casters nearest first; the cold caps are bounded;
//      under pressure the boosted builds never grow the scratch buffer;
//   3. warm gate: warm once the visible casters are built (the owner's scene: well before 237 frames),
//      never before the used-slot feedback could come back, timeout as the backstop;
//   4. the sun while cold: under pressure nothing is allocated (trace; a snapshot / held merge keeps
//      what is held); otherwise the small set, which is temporary (no fit hold / static layers) and
//      goes back to the placeholder when RT is warm;
//      users on shadow maps (no RT sun) and the ladder's sun-off are untouched.
#include "vkgfx/llcleanrtcold.h"

#include <cstdio>

namespace
{
    using namespace LLCleanRTCold;
    int g_fail = 0;
    void check(bool ok, const char* what)
    {
        if (!ok)
        {
            std::printf("FAIL: %s\n", what);
            ++g_fail;
        }
    }

    void trimTiers()
    {
        check(trimTier(true, 200.f, 0.5f, false) == TIER_FAR, "a far caster is the first tier");
        check(trimTier(true, 40.f, 0.01f, false) == TIER_SMALL, "a small non-critical caster is the second tier");
        check(trimTier(true, 40.f, 0.2f, false) == TIER_OTHER, "a mid-range large caster waits for the last resort");
        check(trimTier(true, 200.f, 0.01f, true) == TIER_CRITICAL, "a visible caster is critical even when far");
        check(trimTier(false, 0.f, 0.f, false) == TIER_OTHER, "an unknown slot (worn attachment) is last resort, not first");
        check(slotCritical(5.f, false), "an off-screen caster within 16 m is critical (shadows onto the view)");
        check(!slotCritical(40.f, false) && slotCritical(40.f, true), "on screen = critical, off screen past 16 m = not");
        // Before the 64 m rung: far and small only, whatever the overshoot.
        check(maxTrimTier(false, 2000ull << 20, 890ull << 20) == TIER_SMALL, "no in-use near casters taken before the range rung");
        // With the rung: last resort only for a real overshoot.
        check(maxTrimTier(true, 1000ull << 20, 890ull << 20) == TIER_CRITICAL, "range rung + real overshoot: last resort allowed");
        check(maxTrimTier(true, 900ull << 20, 890ull << 20) == TIER_SMALL, "range rung + heap wobble: no last resort");
        // Far / small one by one; the last resort in whole chunks only.
        check(!wholeChunksOnly(TIER_FAR) && !wholeChunksOnly(TIER_SMALL) && wholeChunksOnly(TIER_OTHER)
              && wholeChunksOnly(TIER_CRITICAL), "the last resort takes whole chunks only");
        check(chunkTrimmable(TIER_FAR, TIER_FAR) && !chunkTrimmable(TIER_SMALL, TIER_FAR),
              "a chunk holding one small caster is not emptied in the far pass");
        check(!chunkTrimmable(TIER_CRITICAL, TIER_SMALL), "a chunk with a visible caster survives far / small trims");
        check(!cutMakesCold(1000, 0) && !cutMakesCold(1000, 100) && cutMakesCold(1000, 250) && !cutMakesCold(0, 0),
              "cold only when a quarter of the visible casters went");
    }

    void warmOrder()
    {
        check(slotKey(30.f, true) < slotKey(2.f, false), "every visible caster builds before any off-screen one");
        check(slotKey(3.f, true) < slotKey(30.f, true), "visible casters nearest first");
        check(slotKey(3.f, false) < slotKey(300.f, false), "then the rest nearest first");
        const BuildCaps warm = coldBuildCaps(64, 300000, 256, false);
        const BuildCaps cold = coldBuildCaps(64, 300000, 256, true);
        check(warm.builds == 64 && warm.tris == 300000, "warm: the settings' caps");
        check(cold.builds == 256 && cold.tris == 1200000, "cold: the hard build cap and 4x the triangles");
        check(coldScratchOk(false, true, 90, 20, 50), "normal-cap builds keep the old scratch rule under pressure");
        check(!coldScratchOk(true, true, 40, 20, 50), "boosted builds under pressure never grow the scratch buffer");
        check(coldScratchOk(true, true, 20, 20, 50), "boosted builds under pressure fit the scratch that exists");
        check(coldScratchOk(true, false, 90, 20, 50), "no pressure: the scratch budget alone binds");
    }

    void warmGate()
    {
        // The owner's teleport: 15185 wanted BLAS, ~600 of them visible / near. At 256 builds a frame
        // in priority order, the visible ones are done by frame ~3 after the feedback arrives.
        {
            WarmGate g;
            const uint32_t visible = 600, per_frame = 256;
            uint32_t built = 0;
            uint32_t warm_at = 0;
            Warm how = Warm::No;
            for (uint32_t f = 1; f <= 400 && how == Warm::No; ++f)
            {
                // the used-slot feedback arrives kFeedbackFrames late: nothing wanted before
                const bool fed = f > kFeedbackFrames;
                if (fed) built = built + per_frame > visible ? visible : built + per_frame;
                const uint32_t pending = fed ? visible - built : 0;
                how = g.step(pending, 0, 16);
                warm_at = f;
            }
            check(how == Warm::Visible, "the teleport scene goes warm on its visible casters, not the timeout");
            check(warm_at < 16, "the teleport scene is warm within 16 frames (was 237)");
            check(warm_at > kFeedbackFrames, "never warm before the used-slot feedback could come back");
        }
        {
            WarmGate g;
            Warm how = Warm::No;
            uint32_t f = 0;
            while (how == Warm::No && f < 1000) { ++f; how = g.step(1, 0, 16); }   // a visible caster never fits
            check(how == Warm::Timeout && f == kTimeoutFrames, "the timeout stays the backstop");
        }
        {
            WarmGate g;
            Warm how = Warm::No;
            for (uint32_t f = 0; f < 20; ++f) how = g.step(0, 40, 16);   // casters built, TLAS still deferring
            check(how == Warm::No, "not warm while many instances wait to enter the TLAS");
        }
        {
            WarmGate g;
            for (int i = 0; i < 10; ++i) g.step(0, 0, 16);
            g.reset();
            check(g.step(0, 0, 16) == Warm::No, "a reset (markCold) restarts the gate");
        }
    }

    void sunCold()
    {
        check(sunColdFallback(true, false, true) == SunCold::Trace, "cold under pressure: trace, allocate nothing");
        check(sunColdFallback(true, false, false) == SunCold::SmallMaps, "cold without pressure: the small set");
        check(sunColdFallback(true, true, true) == SunCold::None, "warm: no fallback");
        check(sunColdFallback(false, false, false) == SunCold::None, "no RT sun (shadow-map users): no fallback");
        const uint32_t wanted = 2048;
        // Users on shadow maps: the setting's size, never temporary, whatever else.
        {
            const MapsRequest q = sunMapsRequest(false, false, false, true, true, 1, wanted);
            check(q.res == wanted && !q.temporary, "shadow-map users keep their size, pressure or not");
        }
        check(sunMapsRequest(true, true, false, true, false, 1, wanted).res == 256, "the ladder's sun-off: 256 as before");
        // Cold, under pressure: the placeholder (nothing allocated).
        {
            const MapsRequest q = sunMapsRequest(false, true, false, true, true, 1, wanted);
            check(q.res == kPlaceholderRes, "cold under pressure: no cascades allocated");
        }
        // Cold, no pressure: the small set, temporary.
        {
            const MapsRequest q = sunMapsRequest(false, true, false, true, false, 1, wanted);
            check(q.res == kColdShadowRes && q.temporary, "cold: 512 x 4 (~4 MB depth), temporary");
        }
        check(sunMapsRequest(false, true, false, true, false, 1, 256).res == 256, "a 256 setting is never raised by the fallback");
        // RT warm again: back to the placeholder at once (no 45 s grace for the cold fallback).
        {
            const MapsRequest q = sunMapsRequest(false, true, false, false, false, kColdShadowRes, wanted);
            check(q.res == kPlaceholderRes, "warm: the small set is freed at the next frame start");
        }
        // RT owns the sun with a full set still in its grace from a genuine use: kept, not grown.
        {
            const MapsRequest q = sunMapsRequest(false, true, true, false, false, 1024, wanted);
            check(q.res == wanted && !q.temporary, "a genuine use outside pressure: the full set (the old rule)");
        }
        // A genuine use (held merge / snapshot) under pressure: never grown, temporary.
        {
            const MapsRequest q = sunMapsRequest(false, true, true, false, true, 1024, wanted);
            check(q.res == 1024 && q.temporary, "a genuine use under pressure keeps what is held (no 1024 -> 2048)");
            const MapsRequest p = sunMapsRequest(false, true, true, false, true, 1, wanted);
            check(p.res == kPlaceholderRes, "a genuine use under pressure from the placeholder: nothing allocated");
        }
        // The 2026-12-14 sequence, outside the fallback: RT warm, no genuine use -> placeholder; the
        // fit retry then has nothing to grow (the request is the placeholder, not 2048).
        check(sunMapsRequest(false, true, false, false, true, 1024, wanted).res == kPlaceholderRes,
              "RT owns the sun: the request is the placeholder, so nothing re-grows the cascades");
        // RenderShadowDetail == 0 (shadows disabled): always the 1x1x4 placeholder regardless of mode/ladder.
        {
            const MapsRequest q1 = sunMapsRequest(false, false, false, false, false, 1, wanted, false);
            check(q1.res == kPlaceholderRes && !q1.temporary, "shadows off (maps): 1x1x4 placeholder");
            const MapsRequest q2 = sunMapsRequest(true, false, true, true, false, 1024, wanted, false);
            check(q2.res == kPlaceholderRes && !q2.temporary, "shadows off (ladder sun_off): 1x1x4 placeholder");
            const MapsRequest q3 = sunMapsRequest(false, true, true, true, false, 2048, wanted, false);
            check(q3.res == kPlaceholderRes && !q3.temporary, "shadows off (RT sun): 1x1x4 placeholder");
        }
    }
}

int main()
{
    trimTiers();
    warmOrder();
    warmGate();
    sunCold();
    if (g_fail)
    {
        std::printf("%d check(s) failed\n", g_fail);
        return 1;
    }
    std::printf("rt-cold: all checks passed\n");
    return 0;
}
