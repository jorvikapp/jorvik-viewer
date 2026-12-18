"""Guard THE LATE GI ON MOVING SURFACES (GI_LAG_MOVER, 2026-11-25): under RenderVKGILatencyFrame the combine reads last
frame's GI (clean_deferred_light.comp deferGiFetchLag). A pixel on a surface that MOVED on its own (a skinned / attached
avatar part, a rigid mover) must never take the radiance cache's WORLD cell at its current P: that cell was filled by
whatever passed through it -- the owner's boxy, constantly changing pattern on a moving avatar.

The check runs BASE's OWN deferGiFetchLag with deferGiLagPrev's mover detection (scripts/check/test_gi_lag.cpp "mover",
via checks/_gi_lag_fixture.py) on one receiver whose last-frame taps / ring are built texel by texel: a strict tap is
taken by a static receiver and a mover alike; a static disocclusion takes the cache; a mover's self-disocclusion takes
its own nearby texel (from the taps or the ring); a mover over the background or over another face only takes the
probes, never a cell; a standing avatar (skinned, no measured motion) keeps the static ladder.
Plus one piece of wiring the fixture cannot see (ad6ed9c534 lost it and every mover read as static): ensureTemporal
re-points the motion target's other readers (writePdnMotion) wherever it (re)creates or frees the target.
"""
import re

from checks import _gi_lag_fixture

NAME = "gi-lag-mover"
STAGE = "source"
DESCRIPTION = "late (one-frame-latency) GI on a moving surface: BASE's own fetch takes validated taps or a bounded on-surface stand-in, never a world cell"
GUARDS = ("Boxy, flickering cache-cell patches on moving avatars under RenderVKGILatencyFrame 1 (world cells filled by "
          "other body parts / the background / emissive attachments, read at the mover's current position), and the "
          "motion target's readers left on the init placeholder (no mover ever detected).")

RENDERER = "indra/newview/vkgfx/llcleanrenderervk.cpp"


def _body(src, sig):
    i = src.find(sig)
    if i < 0:
        return None
    j = src.find("{", i)
    depth = 0
    for k in range(j, len(src)):
        depth += {"{": 1, "}": -1}.get(src[k], 0)
        if depth == 0:
            return src[i:k + 1]
    return None


def run(ctx, result):
    # (KEEP-WIRING) the motion target's other readers re-point with it
    with open(ctx.path(RENDERER), encoding="utf-8", errors="replace") as f:
        rsrc = re.sub(r"//[^\n]*", "", f.read())
    ens = _body(rsrc, "void LLCleanRendererVK::ensureTemporal(") or ""
    if ens.count("writeMotionDescriptor();") < 2 or ens.count("writePdnMotion();") != ens.count("writeMotionDescriptor();"):
        result.fail("ensureTemporal: every motion-target (re)creation / free must call writePdnMotion() (the denoisers' "
                    "binding 5 + set 3 binding 28, uReuseMotion) beside writeMotionDescriptor()")
    ran = _gi_lag_fixture.run_cases(ctx, result, "mover")
    if ran and result.passed:
        result.summary = "8 ladder cases (taps, cache, mover stand-in, probes) on %s; motion readers re-pointed" % (
            ", ".join(ran))
