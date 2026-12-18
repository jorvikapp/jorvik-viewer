"""Regression guard for frame generation's rules (indra/newview/vkgfx/llvkframegenpolicy.h).

Compiles scripts/check/test_framegen_policy.cpp with the host C++ compiler and runs it: which
condition makes frame generation unavailable (and the reason text the player sees), how the
requested multiplier maps to generated frames on RTX 50 / 40 / none, and how a frame cap (on-screen
frames) maps to Reflex's limit on real frames; (#1544) which generator runs (DLSS, FSR, a forced one, the
reason shown when neither does), FSR's caps (2x only, never driver-paced), the scratch image's format per
generator, and the generator's images in the one-set admission.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "framegen-policy"
STAGE = "source"
DESCRIPTION = "frame generation availability, multiplier and frame cap rules (tests)"
GUARDS = ("Frame generation running where it must not (VR, background, no DLSS, scRGB, Linux), a "
          "wrong reason shown, a multiplier the GPU cannot do, or a frame cap off by the multiplier.")

HEADER = "indra/newview/vkgfx/llvkframegenpolicy.h"
TEST = "scripts/check/test_framegen_policy.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: frame generation policy tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_framegen_policy")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                            ctx.path(TEST), "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "tests pass"
