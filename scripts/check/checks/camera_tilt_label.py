"""Regression guard for camera mode's tilt pill placement (indra/newview/sscamerafinderlayout.h, #703).

Compiles scripts/check/test_camera_tilt_label.cpp with the host C++ compiler and runs it: the "Tilt n°" pill
beside the tilt knob stays right of the knob while there is room, and moves to the knob's left when the
Photo Studio rail (or another panel) is there, clear of the arc, the knob, the "Looking up / down" pitch
pill and the value strip, at every roll, window size and UI scale.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "camera-tilt-label"
STAGE = "source"
DESCRIPTION = "camera mode's tilt pill: right of the knob, left of it when a panel is there, clear of arc / pitch / strip (tests)"
GUARDS = "The tilt pill hidden under the Photo Studio rail, or drawn over the pitch pill or the tilt arc."

HEADER = "indra/newview/sscamerafinderlayout.h"
TEST = "scripts/check/test_camera_tilt_label.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: tilt pill tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_camera_tilt_label")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                            ctx.path(TEST), "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "tests pass"
