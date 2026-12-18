"""Camera mode shows a shot's file size (#703, decision 9.1, board 11).

Compiles scripts/check/test_camera_filesize.cpp with the host C++ compiler and runs it: MB with one decimal
(rounded up), KB under 1 MB, the "Warn above" steps and the over-the-limit decision, the joined lines.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "camera-filesize"
STAGE = "source"
DESCRIPTION = "camera mode's file size after a shot: format, rounding, warn-above steps, joined lines (tests)"
GUARDS = "A size that hides an overshoot (rounding down, wrong units or limit decision)."

HEADER = "indra/newview/sscamerafilesize.h"
TEST = "scripts/check/test_camera_filesize.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: file size tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_camera_filesize")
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
