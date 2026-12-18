"""Wheel-click scrolling in the new interface's windows (#703): press the wheel, move away to scroll.

Compiles scripts/check/test_newui_autoscroll.cpp with the host C++ compiler and runs it: the dead zone,
the speed for a distance, the wheel steps a list gets, held versus clicked.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-autoscroll"
STAGE = "source"
DESCRIPTION = "Wheel-click scrolling: dead zone, speed, list steps, held or clicked (compiled tests)"
GUARDS = "Wheel-click scrolling that drifts at rest, runs away, or never stops after a held drag."

HEADER = "indra/newview/ssnewuiautoscroll.h"
TEST = "scripts/check/test_newui_autoscroll.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: autoscroll tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_autoscroll")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    if tested:
        result.summary = "autoscroll tests pass"
