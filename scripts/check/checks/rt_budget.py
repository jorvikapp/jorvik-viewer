"""Regression guard for the RT memory budget and the RT memory fallback
(indra/newview/vkgfx/llcleanrtbudget.h).

Compiles scripts/check/test_rt_budget.cpp with the host C++ compiler and runs it: the automatic
RT budget (headroom rule + the ladder's pressure cap) can never trip the over-budget test that
puts ray-traced shadows on shadow maps; the user's numbers (12 GB cap, 4.5 GB in use) reproduce
the old 384 MB floor tripping it and the old hold keeping RT off for minutes after the ladder
calmed; under an explicit RenderVKRTBlasBudgetMB the fallback does not flap and lifts within
seconds once the budget holds the working set.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "rt-budget"
STAGE = "source"
DESCRIPTION = "the automatic RT budget never forces RT shadows onto shadow maps (llcleanrtbudget.h fixtures)"
GUARDS = ("RT shadows on shadow maps for 10-20 min after VRAM pressure ended (2026-11-09: the headroom "
          "rule's 384 MB floor under the working set tripped the RT memory fallback).")


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: RT budget fixtures not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_rt_budget.cpp")
    inc = ctx.path("indra/newview")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_rt_budget")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Werror", "-I" + inc, src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "auto budget never over; user case reproduced and fixed; explicit budget lifts once it fits"
