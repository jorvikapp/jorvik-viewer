"""Regression guard for how bright an environment's light may drive the frame (slenvdynamics.h).

Compiles scripts/check/test_env_dynamics.cpp with the host C++ compiler and runs it (the default
sky keeps LL's clamp and the bloom threshold; a creator sky with explicit zero probe ambiance and a
bright sun takes the HDR path and lifts the bloom threshold to its sunlit white; the dynamics ends).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "env-dynamics"
STAGE = "source"
DESCRIPTION = "explicit-zero probe ambiance HDR path and bloom sunlit limit (slenvdynamics.h fixture)"
GUARDS = ("A creator sky with explicit zero probe ambiance and a bright sun clipping every sunlit surface "
          "to flat pale yellow / white through LL's NoPost clamp, and its bloom whiting out the screen; "
          "the default sky drifting off LL's clamp.")


def _fixtures(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: environment dynamics fixtures not run")
        return False
    src = ctx.path("scripts/check/test_env_dynamics.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_env_dynamics")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-I" + ctx.path("indra/newview"), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return False
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return False
    return True


def run(ctx, result):
    ran = _fixtures(ctx, result)

    result.summary = ("default sky keeps LL's clamp; creator sky HDR path + bloom limit"
                      + ("" if ran else " (fixtures skipped)"))
