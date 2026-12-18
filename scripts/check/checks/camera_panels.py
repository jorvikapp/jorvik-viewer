"""Panels from camera mode's own Menu (#703, decision 9.3, boards 11 / 11b).

Compiles scripts/check/test_camera_panels.cpp with the host C++ compiler and runs it: the Menu's rows (Inventory
first, no Photo Studio row, the Chat slot kept until the maintainer's chat is ready, greyed rows say why), the band
the panels float in, their default home, clamping, dragging and resizing inside the band, camera mode's own saved
places (garbage loads nothing), play's layout put back on leaving, Esc's order and the stream keeping clear.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "camera-panels"
STAGE = "source"
DESCRIPTION = "camera mode's panels: Menu rows, band, home, clamps, places, play layout back, Esc order (tests)"
GUARDS = "A panel covering the camera's controls, play's layout overwritten by camera mode, drops eaten by the overlay."

HEADER = "indra/newview/sscamerapanels.h"
TEST = "scripts/check/test_camera_panels.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: camera panel tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        for flags, tag in (([], "plain"), (["-ffast-math"], "fast-math")):
            exe = os.path.join(tmp, "test_camera_panels_" + tag)
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                               + flags + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail("%s: %s%s" % (tag, r.stdout, r.stderr))
                return
    result.summary = "tests pass (plain and fast-math)"
