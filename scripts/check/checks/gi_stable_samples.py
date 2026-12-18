"""Regression guard for reduced-resolution GI on small receivers: the GI sample lattice (RenderVKGIStableSamples).

Owner report 2026-11-09: at RenderVKGIScale 0.5 (worse at 0.25) avatar bodies past ~5 m swim; full-resolution GI does
not. Below full resolution GI texel m samples ONE render pixel of its cell, floor((m + 0.5 + J) r) with J the TAA /
DLSS jitter (giRenderPixel): a receiver a few texels wide is sampled at a different point every frame, and the
combine's normal / depth-weighted taps and the GI denoiser's history tests pick differently every frame.
GI_F_STABLE_SAMPLES (an A/B, default off) samples the fixed floor((m + 0.5) r) instead.

  * the fixture (scripts/check/test_gi_stable_samples.cpp, host C++ compiler): a one-scanline model of the trace, the
    GI denoiser's temporal pass and the GI_F_LAG combine under the viewer's jitter sequence -- the old lattice swims
    on a small limb at quarter extent (>= 1.5 x full resolution: the report's shape), the stable lattice cuts it by
    >= 40 % still or swaying, half extent stays bounded, the wall around the body does not take the swim, full
    resolution is unchanged;
  * the host and shader bit GI_F_STABLE_SAMPLES agree, and the deleted mover-sample path (RenderVKGIMoverSamples)
    stays deleted.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "gi-stable-samples"
STAGE = "source"
DESCRIPTION = ("GI below full resolution on small / moving receivers: the sample lattice (RenderVKGIStableSamples), "
               "no mover-sample path (deleted) + the swim model")
GUARDS = ("Swimming GI on distant avatars at half / quarter GI resolution (owner report 2026-11-09): the jittered "
          "GI sample lattice on receivers a few texels wide; and any texel -> pixel mapping that disagrees with the "
          "trace's when the stable lattice is on (the denoiser following another pixel's motion vector, the "
          "combine's taps offset by the jitter).")


def _wiring(ctx):
    """Cross-file constant agreement and the deleted mover-sample path staying deleted."""
    missing = []

    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    common = read("indra/vkclean/shaders/clean_gi_common.glsl")
    defer = read("indra/vkclean/shaders/clean_deferred_light.comp")
    gi = read("indra/newview/vkgfx/llcleangivk.cpp")
    settings = read("indra/newview/app_settings/settings.xml")
    shader_bit = re.search(r"#define GI_F_STABLE_SAMPLES (\d+)u", common)
    host_bit = re.search(r"GI_F_STABLE_SAMPLES = (\d+)u", gi)
    if not shader_bit or not host_bit or shader_bit.group(1) != host_bit.group(1):
        missing.append("GI_F_STABLE_SAMPLES differs between clean_gi_common.glsl and llcleangivk.cpp")
    # (RenderVKGIMoverSamples DELETED, owner decision 2026-11-22) no mover pass, kernel, consumer read or setting
    spv = read("indra/vkclean/regen_world_spv.py")
    for gone, where in (("kWorldDeferGiMoverSpv", spv), ("CLEAN_GI_MOVER", defer), ("deferGiMoverRead(", defer),
                        ("recordGIMovers(", gi), ("<key>RenderVKGIMoverSamples</key>", settings)):
        if gone in where:
            missing.append("the deleted GI mover samples are back: " + gone)
    return missing


def run(ctx, result):
    missing = _wiring(ctx)
    if missing:
        result.fail("\n".join(missing))
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the swim model not run")
        result.summary = "skipped (no compiler)"
        return
    src = ctx.path("scripts/check/test_gi_stable_samples.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_gi_stable_samples")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", src, "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = ("stable lattice cuts the quarter-extent swim in the model; no mover samples")
