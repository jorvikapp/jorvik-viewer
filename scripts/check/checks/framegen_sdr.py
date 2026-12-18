"""Regression guard for #1536 SDR frame generation.

Compiles scripts/check/test_framegen_sdr.cpp with the host C++ compiler and runs it: the SDR composite
(vkdisplay::composeLayerSdr, the mirror of the shader's displayComposeUiSdr) leaves a world texel with
no label and no interface unchanged, matches drawing straight onto the 8-bit world (exact for one
8-bit draw, within one step otherwise; two stacked translucent draws within two), and composes labels then the interface in order.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "framegen-sdr"
STAGE = "source"
DESCRIPTION = "SDR frame generation: the composite of world, labels and interface (tests)"
GUARDS = ("Generated or real SDR frames whose interface looks different from SDR without frame "
          "generation, labels in the wrong order.")

TEST = "scripts/check/test_framegen_sdr.cpp"


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: SDR frame generation tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_framegen_sdr")
            c = subprocess.run([cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
    result.summary = "composite tests pass"


