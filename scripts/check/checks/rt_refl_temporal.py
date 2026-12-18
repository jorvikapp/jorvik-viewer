"""Regression guard for the opaque RT reflections' "dance": the resolve's history thrown away on noise.

Pass 13 (clean_deferred_light.comp, RenderVKRTReflectionsTemporal) accumulates each mirror / near-mirror receiver's
resolved reflection over frames (rtrTemporal). The old rule clamped the history to the gather's mean +- 1.25 sigma and
went back to this frame once it sat 0.25 sigma outside. sigma was the gather's SPATIAL spread only, and a mirror's
gather is mostly its own ray (the neighbours weighed down by the plane / lobe / hit-distance tests) while that ray's
hit shading is noisy: the box sat on this frame and the anti-lag fired in about half the frames. Reset and held pixels
alternated -- the shimmer the owner reported (2026-11-09), worse while the camera moved, where also:
  * a receiver with any normal-map / curvature spread (aa > 0.02) took the SURFACE's motion only, so its reflection
    swam with the camera instead of following its virtual image;
  * the history was fetched at the nearest previous texel: snapped to the pixel grid on every camera move (a crawl);
  * under DLSS RR our full-length history stacked with the network's.

Now (indra/vkclean/shaders/clean_rt_refl_temporal.h, shared with the fixture):
  * the fixture (scripts/check/test_rt_refl_temporal.cpp, the header as-is, against the old rule reproduced): a
    mirror pixel's frame-to-frame RMS <= 0.6 x the old rule's with resets in <= 5 % of the frames and <= 3 % bias, for
    a gather with neighbours and one that is just the own ray, under grey and under two-colour light noise; a hit's
    single shadow ray (two-valued 0.02 / 0.12, 0.002 / 0 + 10 % x 0.3, sparse 0.1 + 2 % x 3) converged within 3 % of
    its mean at the RR cap and 8 (2026-11-09: the log-symmetric clamp settled at the geometric mean, shadows in
    reflections 3-17 % too dark; now a linear box below the log anti-lag); a fresh
    own-ray-only history resets at most once in its first 8 frames; a 5 x change in the reflection (a light on, then
    off -- the ghost case of a spread kept in absolute terms) followed within 4 / 8 frames; a running mean after a
    reset capped at the history length (the RR cap included); a steady reflection held exactly; and the hit's
    light picks (clean_hit_nee.h, the production helpers): the STRATIFIED draw the RT reflection kernels run
    (hnStratInit / hnAddS) takes each light w / W exactly over its uniform, is unbiased, never noisier than the
    hashed draw (hnAdd) at the RR cap, and at least 20 % less noisy for 2-4 still lights at 2-4 rays (2026-11-09:
    the picks were independent every frame -- the crawl that remained at 4 shadow rays).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "rt-refl-temporal"
STAGE = "source"
DESCRIPTION = "the opaque RT reflections' history keeps converging (variance anti-lag, virtual image, bilinear)"
GUARDS = ("Shimmer / 'dancing' of RT reflections on opaque mirrors and near-mirrors (pass 13): the history clamped to a "
          "spatial-only box and reset on the own ray's shading noise in about half the frames; bumpy mirrors "
          "reprojected by the surface's motion; a nearest-texel history fetch; our history stacked with DLSS RR's.")

_SH = "indra/vkclean/shaders/"


def run(ctx, result):
    hdr = ctx.path(_SH + "clean_rt_refl_temporal.h")
    if not os.path.isfile(hdr):
        result.fail(_SH + "clean_rt_refl_temporal.h is missing: the opaque RT reflections' history is clamped to a "
                    "spatial-only box and reset on noise (the 'dance')")
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the temporal fixture not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_rt_refl_temporal.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_rt_refl_temporal")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-I" + os.path.dirname(hdr), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    mirror = [l.split("): ", 1)[1].split(";")[0] for l in r.stdout.splitlines() if l.startswith("MIRROR")]
    strat = [l for l in r.stdout.splitlines() if l.startswith("STRAT (mirror, 8 lights)")]
    result.summary = "mirror: " + "; ".join(mirror) + (("; " + strat[0]) if strat else "")
