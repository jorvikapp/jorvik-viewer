"""Regression guard for the GI speckle on a close-up avatar: a pose-skipped rigged BLAS outside the drawn skin.

The #1007 POSE SKIP left an avatar's rig copy + BLAS refit out while its summed pose drift since the last refit
stayed under RenderVKRigRefitPoseThreshold -- 2 mm everywhere within 10 m, the near / protected avatars included.
GI rays leave the RASTER skin lifted by half a pixel footprint (giFreshRay: about 75 um at 0.3 m on a 4K view), so
wherever the stale traced skin lay outside the drawn one they started inside the body: the GI back-face stop
returned no light (RenderVKGIDebug 9: magenta over the whole skin), the reuse's visibility rays from inside were
blocked, and the few texels whose origin was still outside kept their GI -- pale single-pixel specks changing every
frame. The threshold (indra/newview/llcleanrigposeskip.h) is now capped by the smallest GI origin lift the avatar can
have on screen (its nearest point's distance x the view's corner pixel angle).

  * the fixture (scripts/check/test_rig_pose_skip.cpp, includes the header): with the old threshold every close-up
    receiver of a skin patch starts inside its stale BLAS (fixture sanity: the bug); with the new one none does over
    6 views (1080p .. 8K, 20 .. 90 deg) x 9 distances (0.25 .. 40 m) x 5 screen positions (centre, edges, corners);
    a far avatar at 1080p keeps the metric threshold (#1007's savings); ortho / no projection / off never skip.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "rig-pose-skip"
STAGE = "source"
DESCRIPTION = ("Rigged refit pose skip capped by the pixel footprint: a near avatar's BLAS never lags outside its drawn "
               "skin by more than the GI ray origin's lift (no GI back-face stops / pale specks up close)")
GUARDS = ("Pale single-pixel GI specks and missing GI on an avatar's skin seen up close: its pose-skipped rigged BLAS "
          "lies millimetres outside the drawn skin, so GI rays start inside the traced body.")


def run(ctx, result):
    hdr = ctx.path("indra/newview/llcleanrigposeskip.h")
    if not os.path.isfile(hdr):
        result.fail("indra/newview/llcleanrigposeskip.h is missing: the rigged pose skip lags near avatars' BLAS by a "
                    "fixed 2 mm again (GI back-face stops and pale specks on close-up skin)")
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the pose-skip fixture not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_rig_pose_skip.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_rig_pose_skip")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-I" + os.path.dirname(hdr), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "close-up receivers never start inside a pose-skipped BLAS (fixture)"
