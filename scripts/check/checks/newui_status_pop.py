"""The status area's popovers (#703, decision 15, board 15 option A).

Compiles scripts/check/test_newui_status_pop.cpp with the host C++ compiler, with and without
-ffast-math (the Windows build is /fp:fast: no "nan" in a reading), and runs it.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-status-pop"
STAGE = "source"
DESCRIPTION = "status popovers: open / leave timing, volume rows, media rows, presets (compiled tests)"
GUARDS = "A popover that grabs the keyboard on hover, leaves under a dragged slider, or a renamed volume row."

HEADER = "indra/newview/ssnewuistatuspop.h"
TEST = "scripts/check/test_newui_status_pop.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the popover tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for tag, flags in (("plain", []), ("fast", ["-ffast-math"])):
                exe = os.path.join(tmp, "test_" + tag)
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", *flags, "-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s build: %s%s" % (tag, r.stdout, r.stderr))
                    return
            tested = True
    if tested:
        result.summary = "popover tests pass (also -ffast-math)"
