"""Guard for the texture residency FAST LANE's bounded changed set.

At a busy region (2026-12 Baltimare log: ~22,000 live texture rows, 2.71 s residency lap) a texture
whose demand rose or that came on screen waited up to a full lap before its sharper image was asked
for: 90% -> 99% of in-view textures took ~8 s -> 71 s. The renderer now offers those rows from the
edge to indra/newview/lltexfastlane.h and evaluates a few due ones each pass. This runs its fixture:
dedupe, the fixed capacity (edges) and half capacity (retries) with overflow counts, the per-take
maximum, due passes (incl. wrap), and the latency histogram behind the once-a-minute summary line.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "tex-fast-lane"
STAGE = "source"
DESCRIPTION = "The texture residency fast lane dedupes, caps and counts overflow, and hands out due rows"
GUARDS = "An unbounded or duplicating changed-row set feeding the texture residency fast lane."


def run(ctx, result):
    hdr = ctx.path("indra/newview/lltexfastlane.h")
    if not os.path.isfile(hdr):
        result.fail("indra/newview/lltexfastlane.h is missing: the residency fast lane has no bounded changed set")
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the fast lane fixture not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_tex_fast_lane.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_tex_fast_lane")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-I" + os.path.dirname(hdr),
                            src, "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("test_tex_fast_lane.cpp did not compile:\n" + (c.stdout + c.stderr)[-2000:])
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail("test_tex_fast_lane failed:\n" + (r.stdout + r.stderr)[-2000:])
            return
    result.summary = "dedupe, cap + overflow counts, per-take max, due passes, latency histogram (fixture)"
