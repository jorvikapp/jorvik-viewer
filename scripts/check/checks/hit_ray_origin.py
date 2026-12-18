"""Regression guard for GI fireflies where faces lie millimetres apart: hit-point rays that jumped thin geometry.

Every light ray leaving a ray-traced hit (GI hits, RT reflection hits, the forward blend layers' own light) started
1 cm along the SHADING normal turned toward the light (rtrProjRaySetup), the reflection hits' / blend layers'
occlusion ray 1 cm along the plane's normal (RT_OCC_RAY_SETUP), a GI-frame blend layer's sun ray 1 cm along its
normal -- and the GI reuse's visibility ray toward a reused sample stopped a flat max(1 cm, 0.1 % dl) short of it.
Anything thinner than that offset was jumped: an ear, a roof's trim over its shingles, two faces a few mm apart. A
lamp lit a hit it could not reach, a reused sample reconnected through a layer just in front of it -- rare bright
samples the reservoirs prefer and spread: GI fireflies along near-coincident layers.

Now (indra/vkclean/shaders/clean_rt_ray_origin.h, shared by the shaders and the fixture): one origin rule,
rtHitOrigin(P, Ng, err) -- Wachter & Binder's float-error offset along the GEOMETRIC normal on the leaving side, plus
the point's own position error (0 at a barycentric ray-traced hit, the depth error at a raster receiver, t's at a
parametric point); the light side by rtHitLightSide (the main view's / the sun's back-face self-shadow rule); the
reuse segment ends RT_REUSE_END_CLEAR (2 mm, the rigged pose skip's drift bound) / cos before the sample.

  * the fixture (scripts/check/test_hit_ray_origin.cpp, host C++ compiler, the header included as-is): a 4 mm ear
    2 mm above a hit with the lamp straight above (N . l = 1), the roof's near-coincident layers (0.5 .. 9 mm gaps:
    every hit under the shingles lit by the lamp above under the old rule, none under the new; the sun never
    leaked -- its rule never took the 1 cm), a reused sample under the sheet (the old end leaks, the new one tests
    every layer past 2 mm), a turned-away hit, and self-intersection: random region / region-corner / skybox
    (4000 m) triangles with light directions down to cos 0.02 -- the origin strictly on the leaving side, a float
    re-test against the hit triangle and its coplanar / convex neighbours never hits, and an unblocked sample's
    own triangle never stops its reuse ray;
  * negatives: no shader builds a ray origin from a flat `n * 0.01` again, no second offsetRayOrigin, and no reuse
    visibility ray stops a flat 1 cm short of its sample.
On the tree before this change the header does not exist: the check fails.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "hit-ray-origin"
STAGE = "source"
DESCRIPTION = ("hit-point light / occlusion / reuse rays leave by the hit's float error along its geometric normal "
               "(clean_rt_ray_origin.h): no flat 1 cm through thin layers")
GUARDS = ("GI fireflies where two faces lie a few mm apart (a roof's trim over its shingles, an ear): a hit's shadow "
          "ray starting 1 cm off the surface jumped the layer, a reused sample reconnected through a layer < 1 cm in "
          "front of it.")

_SH = "indra/vkclean/shaders/"


def _negatives(ctx):
    missing = []

    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    if re.search(r"\bvec3 offsetRayOrigin\(", read(_SH + "clean_rt_common.glsl")):
        missing.append("clean_rt_common.glsl defines its own offsetRayOrigin (the fixture would test another copy)")
    if "max(dl - max(0.01, dl * 1e-3), 0.0)" in read(_SH + "clean_deferred_light.comp"):
        missing.append("a GI reuse visibility ray still stops a flat 1 cm short of its sample")

    # no flat-centimetre origin anywhere in the shaders
    flat = re.compile(r"(offsetRayOrigin|rtHitOrigin|rtReceiverOrigin)\([^;]*[+]\s*\w+(\.\w+)?\s*\*\s*0\.0[1-9]\b")
    for name in sorted(os.listdir(ctx.path(_SH))):
        if not name.endswith((".glsl", ".comp", ".frag", ".vert", ".h")):
            continue
        for i, line in enumerate(read(_SH + name).splitlines(), 1):
            if flat.search(line):
                missing.append("%s:%d builds a ray origin from a flat centimetre offset: %s" % (name, i, line.strip()))
    return missing


def run(ctx, result):
    hdr = ctx.path(_SH + "clean_rt_ray_origin.h")
    if not os.path.isfile(hdr):
        result.fail(_SH + "clean_rt_ray_origin.h is missing: hit-point rays leave 1 cm off the surface again (GI "
                    "fireflies through thin layers)")
        return
    missing = _negatives(ctx)
    if missing:
        result.fail("\n".join(missing))
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the hit-ray-origin fixture not run")
        result.summary = "skipped (no compiler)"
        return
    src = ctx.path("scripts/check/test_hit_ray_origin.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_hit_ray_origin")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-I" + os.path.dirname(hdr), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "ear / roof layers / reuse: no leak, no self-hit at grazing / skybox coordinates; no flat-centimetre origins"
