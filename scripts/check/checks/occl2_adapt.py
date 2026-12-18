"""Regression guard for adaptive two-phase occlusion (RenderVKOcclusion2Phase 2;
indra/newview/vkgfx/llcleanoccl2adapt.h).

Compiles scripts/check/test_occl2_adapt.cpp with the host C++ compiler and runs it: a steady open
view (low culled share) stands down after the window and then only runs short, backed-off probes;
an indoor scene (high share) never stands down; per-frame noise around the threshold does not
stand down; a scene that keeps flipping produces a bounded number of transitions; a camera cut
while stood down probes at once and a probe into a building resumes; a probe never decides
before its harvested-sample count (the stats ring lags 3 frames).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "occl2-adapt"
STAGE = "source"
DESCRIPTION = "adaptive two-phase occlusion stands down in open views, stays on indoors, does not flap"
GUARDS = ("two-phase occlusion costs more than it culls in open views (~3 ms at 4K on a GTX 1080; "
          "RTX 5090 house off-sim 84 -> 82-83 FPS) but wins indoors (55 -> 71 FPS); the adaptive "
          "default must stand down there without flapping or seeding phase 1 empty.")


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: adaptive occlusion fixtures not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_occl2_adapt.cpp")
    inc = ctx.path("indra/newview")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_occl2_adapt")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Werror", "-I" + inc, src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "outdoor stands down, indoor stays on, noise and flipping bounded, probes seed and wait for the lag"
