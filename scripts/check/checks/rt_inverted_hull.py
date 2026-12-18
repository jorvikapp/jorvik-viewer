"""Regression guard for inverted-hull cel-shading outlines in ray tracing (GI fireflies, lamp shadows).

An inverted-hull outline is a rigged copy of the body pushed a few mm out with its winding flipped: back-face
culled, the raster shows only its far inside past the silhouette. Ray traced, every ray leaving the skin starts
inside it and meets its near face from the FRONT:
  * point lights / projectors shadowed the whole wrapped avatar -- their shadow rays had no facing cull (the sun's
    rays did: RenderVKRTRiggedFacingParity). LL's spot-shadow maps cull back faces (renderShadow, GL_CULL_FACE).
    Fixed by rtFacingCullSet (clean_rt_common.glsl) around every positional shadow trace.
  * GI rays took the shell's dark inside, millimetres off the skin, for the world; the shell's hits face the body,
    so a lamp beyond a thin part (an ear, a finger) lit them through it -- their shadow ray (rtrProjRaySetup,
    1 cm along N toward the lamp) starts past the part: bright samples the reservoirs spread (fireflies). No
    facing rule can remove these hits (from the skin the shell IS front-facing), so the shell is detected
    (indra/newview/llcleaninvhull.h, once per captured rigged face) and left out of the ray-traced scene
    (LLCleanRTVK's rigged plan; RenderVKRTOutlineHullExclude). The raster still draws it.

  * the fixture (scripts/check/test_inv_hull.cpp, includes llcleaninvhull.h): the classifier marks the inverted
    body / sleeve / head shells and nothing wound outward, no flat card, no tiny detail; the old positional rule
    shadows every lamp-facing receiver of the wrapped body, the facing cull and the exclusion none, another body
    still shadows; GI rays all hit the traced hull within mm and none with it out; the ear leak reproduces.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "rt-inverted-hull"
STAGE = "source"
DESCRIPTION = ("Inverted-hull outlines: the shell classifier and the shadow / GI ray models (compiled fixture): no GI "
               "fireflies, no lamp self-shadow")
GUARDS = ("A cel-shaded avatar's inverted-hull outline shadowing the avatar under point lights / projectors, and GI "
          "fireflies / darkening on the skin it wraps.")


def run(ctx, result):
    hdr = ctx.path("indra/newview/llcleaninvhull.h")
    if not os.path.isfile(hdr):
        result.fail("indra/newview/llcleaninvhull.h is missing: inverted-hull outlines are ray traced again")
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the inverted-hull fixture not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_inv_hull.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_inv_hull")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-I" + os.path.dirname(hdr), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "hull shells classified; lamp self-shadow + GI hull hits gone (fixture)"
