"""Split transparency's lighting volume: jittered cells, accumulated on every frame over valid history (2026-11-25).

The owner saw noise on alpha-blend surfaces lit by the volume -- mostly IN SHADOW (a hair strand on another avatar, more
surfaces with RenderVKBlendSplitFront 0) -- and a boxy pattern on windows. Stage A (clean_bs_volume.frag) evaluated every
cell at its centre and blended its lighting with the reprojected previous build at a fixed 0.25 on ray-traced frames
only: the per-frame terms (one jittered sun disc ray set, one stochastic local-light pick, the raw radiance-cache cells)
kept 0.38 of their deviation (all of it on plain frames), the centre point drew the cell lattice wherever the light is
discontinuous (a pane between a lit outside and a dark inside, the cache's 0.25 m cells), and the plain trilinear
history read averaged the opaque cull's zero cells in. The front layer (stage C) read the raw cache cells too.

Guard: the rule (clean_bs_temporal.h) through its CPU fixture (scripts/check/test_bs_temporal.cpp): quieter in
shadow, unbiased, cells converge to their footprint's average (no lattice), uniform jitter, exact valid-cell
history, running-mean start, bounded lag.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "bs-temporal"
STAGE = "source"
DESCRIPTION = "split volume accumulation rule: jittered cells over valid history (CPU fixture on clean_bs_temporal.h)"
GUARDS = ("Noisy alpha-blend layers in shadow and a cell lattice (boxes) on windows lit by the split's volume "
          "(owner report 2026-11-25).")

SH = "indra/vkclean/shaders/"


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the accumulation fixture not run")
        result.summary = "skipped (no compiler)"
        return
    src = ctx.path("scripts/check/test_bs_temporal.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_bs_temporal")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-I" + ctx.path(SH.rstrip("/")), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    lines = [l for l in r.stdout.splitlines() if l.startswith(("SHADOW", "LATTICE"))]
    result.summary = "; ".join(lines) + " "
