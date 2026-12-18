"""Docking a native panel by drag (#703, task 17a; decision 3, board 6, rules 2.3, 2.4, 8.7).

Compiles scripts/check/test_newui_dock.cpp with the host C++ compiler (plain and -ffast-math: the
Windows build is /fp:fast) and runs it: the spot under the pointer (three edges, four corners, narrow
zones, nothing at the top edge), the docked rect at the panel's own size (at most half the window,
under the top bar, clear of the pin bars, their tabs, the Stand up pill and the top bar at the bottom
edge), which sides lie on the screen edge, room to dock, the hint's words and place, the menu's spots,
the drag threshold and the saved spot (garbage floats).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-dock"
STAGE = "source"
DESCRIPTION = "panel docking: drop zones, own-size docked rects, room, hint and saved spot (compiled tests)"
GUARDS = "A panel docked over the bars or the top bar, a lost or garbage saved spot."

HEADER = "indra/newview/ssnewuiwindowdock.h"
TEST = "scripts/check/test_newui_dock.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the docking tests not run")
    else:
        for extra in ([], ["-ffast-math"]):  # the Windows build is /fp:fast
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_dock")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                                   + extra + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed:\n" + c.stdout + c.stderr)
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail(r.stdout + r.stderr)
                    return
        tested = True
    if tested:
        result.summary = "dock tests pass (plain and fast-math)"
