"""Regression guard for frame generation's moving labels (indra/newview/vkgfx/llvkframegenlabels.h, #1517 Task 7e).

Compiles scripts/check/test_framegen_labels.cpp with the host C++ compiler and runs it: how far a label
moved since the last real frame (and when it steps instead), packing labels into the per-slot atlas, the
atlas size (grow on overflow, cap, shrink when idle), the tiles each label can reach, the in-between phase.
(The atlas's idle shrink behaviour: test_framegen_present.cpp, run by framegen-present.)
"""
import os
import shutil
import subprocess
import tempfile

NAME = "framegen-labels"
STAGE = "source"
DESCRIPTION = "frame generation moving labels: history, atlas, tiles (tests)"
GUARDS = ("A label streaking across the screen after a teleport, labels overlapping in the atlas, an "
          "atlas that grows without bound or never shrinks, a label missing from a tile it reaches.")

HEADER = "indra/newview/vkgfx/llvkframegenlabels.h"
TEST = "scripts/check/test_framegen_labels.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: frame generation label tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_framegen_labels")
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


