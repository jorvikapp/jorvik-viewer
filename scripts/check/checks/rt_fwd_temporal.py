"""Regression guard for the forward RT reflections' noise: the blend / water layers' traced reflection used raw.

Pass 14 (clean_deferred_light.comp, RenderVKRTReflectionsForward) traces one mirror ray per 2 x 2 block through the
jittered camera. The opaque reflections have a resolve (pass 13: lattice gather, lobe filter, rtrTemporal); the
forward ones had none. Each frame's block rays went to the forward FS raw, read from the nearest half-resolution
texel. On a normal-mapped layer (the owner's pool "water" prim, 2026-11-08) the jitter moves each block's ray to
another normal every frame, so the reflection jumped between parts of the room: heavy grain, "held back / not filling
in the picture". DLSS RR treats blend as TRANSP and only upscales it.

Now pass 14 resolves its own rays (indra/vkclean/shaders/clean_rt_fwd_temporal.h, shared with the fixture): the
same-layer 3 x 3 of the workgroup's tile, the reprojected history (surface or virtual image, depth-validated) with
its own luminance moment, a clamp box and an anti-lag test on the larger of the spatial and temporal spread, an
8-frame EMA. The FSs upsample it per pixel (rtFwdIn: the 2 x 2 texels, bilinear x the same-layer depth test).

  * the fixture (scripts/check/test_rt_fwd_temporal.cpp, the header as-is): an 8 x 8 tile of block rays reflecting a
    room with a bright window / a small bright glint in a rippled layer -- the resolved texels' frame-to-frame RMS
    <= 0.4 x the raw rays' and their mean within 3 % (no darkening); a switched light in the reflection followed
    within 4 frames; no stale history on a disocclusion; a steady reflection held exactly.

THE WINDOW FLICKER (owner video, 2026-11-09: soft round blobs on window glass brightening / darkening frame to frame,
the size of a 0.25 m radiance-cache cell at the glass):
  * the resolve passed REGION-WIDE noise (every ray of the 3 x 3 agreeing: the hits' cache ambient) almost unfiltered:
    its moment was blended at the anti-lag weight and centred on the resolved colour, so one reset zeroed the spread
    and every next frame reset again (the fixture's COHERENT case: 60 % of 5 % noise, 95 % of 20 % came through).
    Now the resolve takes pass 13's rule (clean_rt_refl_temporal.h rrtResolve: per-channel log variance kept across
    resets) on the own ray mixed with its 3 x 3 -- COHERENT <= 0.4 x the raw frame-to-frame change, unbiased, a real
    step under that noise (COHERENT CHANGE) followed in 4 frames, and a light switched off (CHANGE OFF) too;
  * the glass's own GI read the cache cells raw (giFwdCache -> giCacheForward, no history: a blend fragment has no GI
    pixel), carrying each cell's short-window noise. Now pass 14 resolves the front layer's cache read over frames
    (rows [5 h, 10 h) of uRtFwd, the layer's depth in |a| of the reflection rows) and the FS takes it (rtFwdGiIn).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "rt-fwd-temporal"
STAGE = "source"
DESCRIPTION = "the forward RT reflections (blend / water layers) are resolved and accumulated, not used raw"
GUARDS = ("Grain / 'dancing' on reflective alpha-blend layers (a water prim, rippled glass): pass 14's one jittered "
          "mirror ray per 2 x 2 block reached the forward FS raw, with no resolve or history; and the blend layer's "
          "occlusion ray along the normal-mapped R flickering per pixel per frame. Soft blob flicker on window glass "
          "(2026-11-09): region-wide noise through the resolve's collapsing moment, and the glass's raw per-frame "
          "radiance-cache read.")

_SH = "indra/vkclean/shaders/"


def run(ctx, result):
    hdr = ctx.path(_SH + "clean_rt_fwd_temporal.h")
    if not os.path.isfile(hdr):
        result.fail(_SH + "clean_rt_fwd_temporal.h is missing: the forward RT reflections reach the blend / water "
                    "layers raw (one jittered ray per 2 x 2 block, no resolve, no history)")
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the resolve fixture not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_rt_fwd_temporal.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_rt_fwd_temporal")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-I" + os.path.dirname(hdr), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    steady = [l.split(": ", 1)[1] for l in r.stdout.splitlines() if l.startswith("STEADY")]
    coherent = [l.split(": ", 1)[1] for l in r.stdout.splitlines() if l.startswith("COHERENT (20")]
    result.summary = "resolve: " + "; ".join(steady[:2] + coherent[:1])
