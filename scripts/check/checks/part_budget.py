"""Regression guard for scripted particles (a sled's rope, a leash) vanishing for a minute at a time in busy places.

The spawn throttle was one shared burst rate for every source. In a busy scene (351 sources asking for ~60 000 live
particles) it fell toward zero, and whenever the live count touched the cap it was set to exactly zero; the climb back
took about a minute, and in that minute no source spawned anything -- a 50-particle rope by the camera included. The
rule now lives in indra/newview/llcleanpartbudget.h: each source may keep up to share / distance particles alive (a
quarter out of view), so small and near sources run at full rate and the big far effects are thinned; at the cap the
share halves and never reaches zero.

  * the fixture (scripts/check/test_part_budget.cpp, includes the header).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "part-budget"
STAGE = "source"
DESCRIPTION = ("the particle budget favors near, in-view and small sources; the share never drops to zero")
GUARDS = ("A worn rope / leash particle system that only shows now and then in a busy place: every source starved "
          "for a minute whenever the live count touched the cap.")


def run(ctx, result):
    hdr = ctx.path("indra/newview/llcleanpartbudget.h")
    if not os.path.isfile(hdr):
        result.fail("indra/newview/llcleanpartbudget.h is missing: one shared burst rate throttles every source again")
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the budget fixture not run )")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_part_budget.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_part_budget")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-I" + os.path.dirname(hdr), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "near / small sources keep their rate; the share never hits zero (fixture)"
