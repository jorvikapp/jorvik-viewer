"""Regression guard for VR pacing: one native rate and a windowed throttle (#1137, #1594).

Compiles scripts/check/test_vr_pacing.cpp with the host C++ compiler and runs it (llvrpacing.h: the native
rate from a runtime that flips between its throttled and native rate every frame, a session that starts
throttled, one odd short prediction, never growing; the windowed throttle and its hysteresis).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "vr-pacing"
STAGE = "source"
DESCRIPTION = "VR native rate + windowed throttle (llvrpacing.h compiled tests)"
GUARDS = ("The safety governor judging a 90 Hz headset as 45 Hz (#1137: a native-rate guess that a runtime flipping "
          "every frame never settled); space warp never engaging on a throttle that flips every other frame (#1594).")

TEST = "scripts/check/test_vr_pacing.cpp"


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: native-rate / throttle-window tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_vr_pacing")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
    result.summary = "native-rate / throttle-window tests pass"
