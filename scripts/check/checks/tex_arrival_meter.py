"""Guard for the "time to textured" report after a login, teleport or region change.

Warm-login plan phase 1 (2026-12-15 Cloudsdale log: ~2 minutes to settle the first view, no line said so). The
renderer feeds indra/newview/lltexarrivalmeter.h once per completed residency lap with the in-view / all-live counts
and logs one "time to textured" line per arrival. This runs its fixture: percentiles, the "stayed" time of a growing
set, rowless on-screen faces holding the report open, the hold-to-close and the maximum age.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "tex-arrival-meter"
STAGE = "source"
DESCRIPTION = "The time-to-textured meter reports first/stayed percentiles and closes when complete or too old"
GUARDS = "Texture loading after login measured by eye instead of a log line."


def run(ctx, result):
    hdr = ctx.path("indra/newview/lltexarrivalmeter.h")
    if not os.path.isfile(hdr):
        result.fail("indra/newview/lltexarrivalmeter.h is missing: no time-to-textured line after arrivals")
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the arrival meter fixture not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_tex_arrival_meter.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_tex_arrival_meter")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-I" + os.path.dirname(hdr),
                            src, "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("test_tex_arrival_meter.cpp did not compile:\n" + (c.stdout + c.stderr)[-2000:])
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail("test_tex_arrival_meter failed:\n" + (r.stdout + r.stderr)[-2000:])
            return
    result.summary = "percentiles, stayed times, rowless faces, hold and max-age close (fixture)"
