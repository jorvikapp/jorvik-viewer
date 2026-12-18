"""The native panels' frame (#703, task 16, decision 3, board 6): header, where-it-lives menu.

Compiles scripts/check/test_newui_panel_frame.cpp with the host C++ compiler and runs it: the menu's
rows per panel and their order, the classic link last and set apart, what each choice does, where the
menu opens.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-panel-frame"
STAGE = "source"
DESCRIPTION = "panel frame: where-it-lives rows, classic last, menu placement (compiled tests)"
GUARDS = "The classic link anywhere but last among a panel's where-it-lives rows."

HEADER = "indra/newview/ssnewuiwindowwhere.h"
TEST = "scripts/check/test_newui_panel_frame.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: panel frame tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_panel_frame")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    if tested:
        result.summary = "rows / placement tests pass"
