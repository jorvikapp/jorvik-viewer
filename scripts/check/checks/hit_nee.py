"""Regression guard for the sealed-room leak: light through solid walls at ray-traced GI hits.

The GI hits' shadow-ray budget traced the K brightest lights at a hit and lit it with every other light
UNSHADOWED, so a closed room's GI bounces carried the next room's lamps through its walls. The hits now
SAMPLE their K rays among every shadowable light (indra/vkclean/shaders/clean_hit_nee.h, shared by the GPU
walk and this fixture). The fixture:

  * the fixture (scripts/check/test_hit_nee.cpp, host C++ compiler): the sealed room (every light behind a
    wall -> 0 for every seed and K), the room's own lamp beside blocked ones (the mean is the own lamp), the
    estimator's mean over random light sets (unbiased), the budget's slot contract;
"""
import os
import shutil
import subprocess
import tempfile

NAME = "hit-nee"
STAGE = "source"
DESCRIPTION = "sealed-room fixture: every light at a GI hit is shadow-tested (clean_hit_nee.h)"
GUARDS = ("Light leaking into closed rooms through walls at GI hits: lights past the hit shadow-ray budget "
          "lit unshadowed, record-less projectors and dim lights skipping their shadow test, a 0-ray budget.")


def run(ctx, result):
    hdr = ctx.path("indra/vkclean/shaders/clean_hit_nee.h")
    if not os.path.isfile(hdr):
        result.fail("indra/vkclean/shaders/clean_hit_nee.h is missing: the GI hits light through walls again")
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: hit sampling fixtures not run")
        result.summary = "skipped (no compiler)"
        return
    src = ctx.path("scripts/check/test_hit_nee.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_hit_nee")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-I" + os.path.dirname(hdr), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "sealed room 0, unbiased mean, exact reflection budgets 2..4"
