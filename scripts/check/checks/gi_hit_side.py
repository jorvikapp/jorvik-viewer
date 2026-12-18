"""Regression guard for the GI fireflies behind back-facing layers: GI hits lit through flipped-normal surfaces.

rtSurfaceEval oriented a ray-traced hit's shading normal by the triangle's winding alone (the raster's
gl_FrontFacing rule). On a mesh whose vertex normals oppose its winding -- flipped-normal uploads, inside-out
sculpts, double-sided cloth / leaves with one side's normals -- the normal then points AWAY from the ray: the GI
hit is lit by the lamps BEHIND the layer (N . l > 0) and their shadow rays start on the lamps' side
(rtrProjRaySetup turns the origin toward the light along N), so they never cross the layer. A lamp just behind a
thin layer makes a few hits on its hidden side very bright; the reservoirs prefer them and hand them on: isolated
bright pixels on the surface just behind a back-facing layer. GI hits now take the side the ray arrived from
(indra/vkclean/shaders/clean_rt_hit_side.h, shared by the shader and the fixture), as the GI receivers already do.

  * the fixture (scripts/check/test_rt_hit_side.cpp, host C++ compiler): a lamp 5 cm behind a flipped-normal
    sheet lights none of the hits a receiver behind the sheet sees (the raster rule: it does -- fixture sanity), a
    lamp on the ray's side lights them as an agreeing sheet's, agreeing normals unchanged, and over random
    geometry the GI rule's normal is always on the arrival side;
"""
import os
import shutil
import subprocess
import tempfile

NAME = "gi-hit-side"
STAGE = "source"
DESCRIPTION = "GI hits shade the side their ray arrived from (clean_rt_hit_side.h): no lamp light through flipped-normal layers"
GUARDS = ("GI fireflies on surfaces behind back-facing / flipped-normal / inside-out layers: GI hits shaded with a "
          "normal pointing away from the ray, lit unshadowed by the lamps behind the layer.")


def run(ctx, result):
    hdr = ctx.path("indra/vkclean/shaders/clean_rt_hit_side.h")
    if not os.path.isfile(hdr):
        result.fail("indra/vkclean/shaders/clean_rt_hit_side.h is missing: GI hits on flipped-normal layers are lit "
                    "through themselves again")
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the hit-side fixture not run")
        result.summary = "skipped (no compiler)"
        return
    src = ctx.path("scripts/check/test_rt_hit_side.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_rt_hit_side")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-I" + os.path.dirname(hdr), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "flipped-normal sheet: no lamp through it, ray-side lamp as agreeing; arrival side always"
