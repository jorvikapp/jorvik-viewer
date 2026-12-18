"""Camera mode's Lighting section (#703, decision 9.4, boards 11 / 11b).

Compiles scripts/check/test_camera_light.cpp with the host C++ compiler and runs it: the rows of the classic
Personal Lighting window with its ranges in the board's order, the glow and colour mappings, nan-safety, value
text, "changed", and what leaving camera mode does to the sky (lighting kept, scenarios through a model).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "camera-light"
STAGE = "source"
DESCRIPTION = "camera mode's Lighting rows: ranges, mappings, nan-safety, the personal environment on leaving (tests)"
GUARDS = "Lighting rows that disagree with the classic Personal Lighting window, nan in a value, leaving that installs the wrong personal environment or a frozen sky."

HEADER = "indra/newview/sscameralight.h"
TEST = "scripts/check/test_camera_light.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: camera lighting tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        for flags, tag in (([], "plain"), (["-ffast-math"], "fast-math")):
            exe = os.path.join(tmp, "test_camera_light_" + tag)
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
