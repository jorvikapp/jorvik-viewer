"""Own-crossing kill rule (indra/newview/slarrivalkeep.h, used by llcrossingkeep.cpp).

Compiles scripts/check/test_arrival_keep.cpp with the host C++ compiler and runs it: the
observed crossing (the region we enter kills its avatars 0.8 s
before CrossedRegion and re-sends them ~3 s later) is deferred and promoted with a wait that
covers the re-send; standing still at a border, a region we are not heading for, our own
region's plain objects, teleports and kills after the crossing window still apply at once,
and a deferral before CrossedRegion that no crossing follows applies within the short wait.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "arrival-keep"
STAGE = "source"
DESCRIPTION = "our own crossing: the regions' reset kills wait for the re-send, real departures still apply"
GUARDS = ("walking into a busy region killed and re-created every avatar there (Ruthed clouds, "
          "re-rezzed attachments) because the region resets what it sent our child agent; the "
          "rule must keep those without delaying real departures for long.")


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: own-crossing kill fixtures not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_arrival_keep.cpp")
    inc = ctx.path("indra/newview")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_arrival_keep")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Werror", "-I" + inc, src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "reset kills deferred and promoted, departures / teleports / late kills applied"
