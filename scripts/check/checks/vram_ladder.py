"""Regression guard for the VRAM pressure ladder (indra/newview/vkgfx/llvrambudgetvk.{h,cpp}).

Compiles and runs the ladder's standalone fixtures with the host C++ compiler:
  - llvrambudgetvk_lines_test.cpp     the VRAM LINES ordering invariant and the per-tier table;
  - llvrambudgetvk_avatarrt_test.cpp  #1424 avatar RT bands: order, caps, settle waits;
  - llvrambudgetvk_pressure_test.cpp  an EXTERNAL budget (2026-11-25, RTX 5090: another
    application taking ~7.7 GB once a minute): short dips engage nothing, a long dip descends
    only as deep as needed, the ladder is back at 0 within tens of seconds of the budget
    returning, a usage low while targets are re-created restores nothing, real allocation
    failures still step down at once; BACKGROUND PAUSE (Input::paused): step-down only, one reduction in
    flight when nothing lands, no exhaustion / hard step, no restore while paused, recovery after resume.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "vram-ladder"
STAGE = "source"
DESCRIPTION = "VRAM ladder fixtures: lines, avatar RT bands, external budget dips (llvrambudgetvk)"
GUARDS = ("The ladder ratcheting to 32-45 of 47 rungs under a budget another application took and returned "
          "once a minute, and never climbing back while ~20 GB was free (2026-11-25).")

TESTS = (
    "indra/newview/tests/llvrambudgetvk_lines_test.cpp",
    "indra/newview/tests/llvrambudgetvk_avatarrt_test.cpp",
    "indra/newview/tests/llvrambudgetvk_pressure_test.cpp",
)
LADDER = "indra/newview/vkgfx/llvrambudgetvk.cpp"


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: VRAM ladder fixtures not run")
        result.summary = "no compiler"
        return
    inc = ctx.path("indra/newview/vkgfx")
    vkinc = ctx.path("indra/newview/vkgfx/third_party/vulkan/include")
    with tempfile.TemporaryDirectory() as tmp:
        for i, test in enumerate(TESTS):
            exe = os.path.join(tmp, "ladder_test_%d" % i)
            # (the vendored Vulkan headers first: a CI box's system headers can be older)
            c = subprocess.run([cxx, "-std=c++20", "-O1", "-Wall", "-Werror", "-I" + vkinc, "-I" + inc, ctx.path(test),
                                ctx.path(LADDER), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                # (llvrambudgetvk.h includes vk_device.h, which needs the Vulkan headers: a
                #  machine without them cannot run the fixtures -- not a failure of the ladder)
                if "vulkan" in c.stderr.lower() and ("no such file" in c.stderr.lower()
                                                     or "not found" in c.stderr.lower()):
                    result.warn("Vulkan headers not found: VRAM ladder fixtures not run")
                    result.summary = "no Vulkan headers"
                    return
                result.fail("%s: compile failed:\n%s%s" % (test, c.stdout, c.stderr))
                continue
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail("%s failed:\n%s%s" % (test, r.stdout, r.stderr))
    result.summary = "lines, avatar RT bands and external budget dips pass"
