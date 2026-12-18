"""The new interface's card column: script dialogs (#703 task 12, board 2, decision 4, rules 8.8, 9.7, 9.8).

Compiles scripts/check/test_newui_column.cpp (indra/newview/ssnewuicolumn.h) with the host C++ compiler
and runs it: the column 8 dp under the top bar (the status area's row included; at the window's top when
the bar is at the bottom edge), a new item below the lowest in arrival order with a 6 dp gap, a closed
one's gap kept, a moved one out of the stack, a full column cascaded on screen, a resize keeping every
item on screen and the column on the right edge.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-column"
STAGE = "source"
DESCRIPTION = ("Card column placement (script dialogs): stacking, arrival order, moved dialogs, resize (compiled tests)")
GUARDS = "A script dialog stacked wrongly, under the top bar, off screen, or pushed down under the pointer."

HEADER = "indra/newview/ssnewuicolumn.h"
TEST = "scripts/check/test_newui_column.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the column's tests not run")
    else:
        for extra in ([], ["-ffast-math"]):  # the Windows build is /fp:fast
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_column")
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
        result.summary = "tests pass"
