"""The world menu (#703, decision 14, board 14; rules 1.4, 2.10, 6.2, 6.5, 8.4):
indra/newview/ssnewuiworldrows.h.

Compiles scripts/check/test_newui_worldmenu.cpp with the host C++ compiler (plain and -ffast-math) and
runs it: one menu per kind of thing right-clicked (another person, their attachment, an object, yourself,
something you wear, land); the person menu with Zoom in and the world's rows under More; at most nine
rows at the top, the least likely moving to More; what cannot apply absent, what is off greyed with its
reason; harm last, what destroys red; classic entries no table names kept under More.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-worldmenu"
STAGE = "source"
DESCRIPTION = "world menu: rows per kind, nine at the top, absent / greyed / red (compiled tests)"
GUARDS = "Harm not last in the world menu, more than nine rows at the top, a classic entry dropped."

HEADER = "indra/newview/ssnewuiworldrows.h"
TEST = "scripts/check/test_newui_worldmenu.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: world menu tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_worldmenu" + ("_fm" if flags else ""))
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags + ["-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed%s:\n" % (" (fast-math)" if flags else "") + c.stdout + c.stderr)
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail(("fast-math: " if flags else "") + r.stdout + r.stderr)
                    return
            tested = True
    if tested:
        result.summary = "tests pass (plain and fast-math)"
