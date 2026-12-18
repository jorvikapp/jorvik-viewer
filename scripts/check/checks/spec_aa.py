"""Regression guard for specular aliasing on glossy normal-mapped surfaces (the wood-door moire, 2026-11-24).

A glossy dark-wood door with a wavy normal map turned into large swirling blotches at a distance, at native
DLAA as well as upscaled. Two causes:
  * no specular anti-aliasing: the GGX / Blinn-Phong lobe kept its material width while the normal turned over
    between neighbouring pixels, so the highlight was point-sampled below the normal's frequency;
  * the material mip bias: normal maps took taaLodBias (RenderVKTAAMipBias -0.5, DLSS's -1 at every scale), a
    mip sharper than the pixel, feeding the lobe frequencies the temporal resolve cannot average.
The fix: the lit surfaces' lobe is widened by the screen-space variance of the final shading normal
(indra/vkclean/shaders/clean_spec_aa.h, shared by the shader and the fixture) once, where the G-buffer is
written, so every consumer reads it; the data maps (normal, bump taps, ORM / specular) sample with dataLodBias
(the render scale's log2 only).

  * the fixture (scripts/check/test_spec_aa.cpp, host C++ compiler): identity at zero variance, never sharper,
    the kappa clamp (inf / NaN safe), monotone, 8-bit G2.x storage, legacy gloss floor, the door case, and the
    water glint's former inline kernel equal to the shared one.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "spec-aa"
STAGE = "source"
DESCRIPTION = "Specular AA lobe widening (clean_spec_aa.h): identity at zero variance, never sharper, clamp, monotone, G2 storage, legacy floor, the door case (compiled fixture)"
GUARDS = ("Specular moire / swirling blotches on glossy normal-mapped surfaces at a distance: a lobe that is not "
          "widened for the normal's sub-pixel variance.")

SH = "indra/vkclean/shaders/"


def run(ctx, result):
    hdr = ctx.path(SH + "clean_spec_aa.h")
    if not os.path.isfile(hdr):
        result.fail(SH + "clean_spec_aa.h is missing: no specular anti-aliasing")
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the spec-aa fixture not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_spec_aa.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_spec_aa")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-Werror", "-I" + os.path.dirname(hdr), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "lobe widening identity / clamp / monotone / G2 / legacy floor / door"
