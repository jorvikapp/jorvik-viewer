"""Regression guard for camera mode's AF point (indra/newview/sscamerafocusmark.h, #703, decision 9).

Compiles scripts/check/test_camera_af_point.cpp with the host C++ compiler and runs it: the AF point has one
neutral look at rest, focused or not, still or moving; it is heavier with "AF-L" only while focus is locked;
while a focus is held it sits where the focused point is in the frame (at the edge, dimmed, when that point is
outside it); B focuses at the pointer on the picture, else at the AF point.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "camera-af-point"
STAGE = "source"
DESCRIPTION = "camera mode's AF point: neutral look, AF-L heavier, follows the held focus, B at the pointer (tests)"
GUARDS = "The AF point turning accent when focused, showing a place the depth of field is not on, or B not moving it."

HEADER = "indra/newview/sscamerafocusmark.h"
TEST = "scripts/check/test_camera_af_point.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: AF point tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_camera_af_point")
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
