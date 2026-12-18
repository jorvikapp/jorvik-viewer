"""The new interface's status area (#703, decision 1, board 1).

Compiles scripts/check/test_newui_status_levels.cpp with the host C++ compiler, with and without
-ffast-math (the Windows build is /fp:fast: no "nan" in the status), and runs it.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-status"
STAGE = "source"
DESCRIPTION = "status area: default set and order, L$ chip, SLT clock, no more part; levels and NaN readings tested"
GUARDS = "A crowded status area, a clock in PST, a status reading nan, a part that comes back in the wrong place."

HEADER = "indra/newview/ssnewuistatuslevels.h"
TEST = "scripts/check/test_newui_status_levels.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the level tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for tag, flags in (("plain", []), ("fast", ["-ffast-math"])):
                exe = os.path.join(tmp, "test_" + tag)
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", *flags, "-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s build: %s%s" % (tag, r.stdout, r.stderr))
                    return
            tested = True
    if tested:
        result.summary = "level tests pass (also -ffast-math)"
