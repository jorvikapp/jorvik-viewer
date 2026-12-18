"""Regression guard for camera mode's quick-shot bar (indra/newview/sscamerabarlayout.h, #1572).

Compiles scripts/check/test_camera_bar_layout.cpp with the host C++ compiler and runs it: the shutter on the
window's centre line at any width and UI scale, mirrored side widths (104 / 168 dp), the bar's width, labels
shrinking one type step before truncating, and the 8 s hint row.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "camera-bar-layout"
STAGE = "source"
DESCRIPTION = "camera mode's bar: shutter exactly centred, mirrored sides, label fit, hint time (tests)"
GUARDS = "The shutter drifting off centre, or one side of the camera bar wider than the other."

HEADER = "indra/newview/sscamerabarlayout.h"
TEST = "scripts/check/test_camera_bar_layout.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: camera bar tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_camera_bar_layout")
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
