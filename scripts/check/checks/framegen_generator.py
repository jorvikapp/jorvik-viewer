"""Regression guard for frame generation's generator seam (#1544): indra/newview/vkgfx/llvkframegengenerator.h
(what a generator is given, in the renderer's own terms, and the interface it implements) and the DLSS
generator behind it (llvkframegendlss.*).

Compiles llvkframegendlss.cpp and scripts/check/test_framegen_generator.cpp on the host against a fake add-on
(scripts/check/stubs: logging, and a stand-in for glm) and runs it: LLVKFrameGenDlss::toEval gives the add-on,
field by field and bit for bit, what the viewer gave it before the seam existed (a frozen copy of that
derivation is the oracle; two cameras, every RenderVKFrameGenConventionDebug value), init answers each of the
add-on's and the GPU's blocks with the right detail and log text, prepare / fits / release follow the display
size and colour format only, and evaluate hands toEval's result to the add-on.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "framegen-generator"
STAGE = "source"
DESCRIPTION = "frame generation's generator seam: neutral inputs handed to the DLSS generator bit for bit (tests)"
GUARDS = ("The DLSS generator given other inputs than before the generator seam (a warped or doubled generated "
          "frame), or init reporting the wrong block or log text.")

VK = "indra/newview/vkgfx"
GEN_H = VK + "/llvkframegengenerator.h"
DLSS_H = VK + "/llvkframegendlss.h"
DLSS = VK + "/llvkframegendlss.cpp"
TEST = "scripts/check/test_framegen_generator.cpp"
STUBS = "scripts/check/stubs"


def run(ctx, result):
    missing = [p for p in (GEN_H, DLSS_H, DLSS, TEST) if not os.path.exists(ctx.path(p))]
    if missing:
        result.fail("missing: %s" % ", ".join(missing))
        result.summary = "files missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: frame generation generator tests not run")
        result.summary = "tests not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_framegen_generator")
        c = subprocess.run([cxx, "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers",
                            "-pthread", "-I" + ctx.path(STUBS), "-I" + ctx.path(VK),
                            "-I" + ctx.path(VK + "/third_party/vulkan/include"), ctx.path(DLSS), ctx.path(TEST), "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        try:
            r = subprocess.run([exe], capture_output=True, text=True, timeout=120)
        except subprocess.TimeoutExpired:
            result.fail("the test timed out after 120 s")
            return
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "tests pass"
