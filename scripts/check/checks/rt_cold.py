"""Regression guard for the cold-RT decisions (indra/newview/vkgfx/llcleanrtcold.h).

Compiles scripts/check/test_rt_cold.cpp with the host C++ compiler and runs it: a budget cut takes
in-use BLAS outside in (far, small, then only after the 64 m range rung the rest, in whole arena
chunks); the warm-up builds visible casters first and goes warm on them (not on every BLAS); while
cold the sun traces the partial TLAS under VRAM pressure (nothing allocated) or uses a small
temporary cascade set, freed when RT is warm and never grown; shadow-map users are untouched.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "rt-cold"
STAGE = "source"
DESCRIPTION = "cold RT: outside-in budget trim, visible-casters warm gate, no fallback growth under VRAM pressure"
GUARDS = ("2026-12-14: a teleport under VRAM pressure evicted in-use BLAS for nothing, waited ~14 s for every "
          "BLAS before tracing the sun again, and allocated ~220 MB of cascades / static layers nobody drew to.")


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: RT cold fixtures not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_rt_cold.cpp")
    inc = ctx.path("indra/newview")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_rt_cold")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Werror", "-I" + inc, src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "trim outside in; warm on visible casters; no fallback allocation / growth under pressure"
