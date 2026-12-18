"""The new interface's Chat panel to boards 7a-7c (#703, decision 6; the maintainer's conversations window).

Compiles scripts/check/test_newui_chatpanel.cpp with the host C++ compiler, with and without -ffast-math, and
runs it: the column collapsed / expanded by its handle (a click, a drag past 120 dp, the width kept), its marks
and tooltip captions, the picture's stand-in, the log's selected lines as copied text, the emoji search,
Contacts' order (friends online, groups with "Show N more", friends offline folded, "Search all residents…").
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-chatpanel"
STAGE = "source"
DESCRIPTION = ("Chat panel (boards 7a-7c): column, marks, selection copy, emoji search, Contacts order (compiled tests)")
GUARDS = "A chat column unlike the boards, Contacts out of order, a log selection that cannot be copied."

HEADER = "indra/newview/ssnewuichatpanel.h"
TEST = "scripts/check/test_newui_chatpanel.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the chat panel's rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for extra in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_chatpanel")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", *extra, "-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed %s:\n%s%s" % (" ".join(extra), c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail(" ".join(extra) + "\n" + r.stdout + r.stderr)
                    return
            tested = True
    if tested:
        result.summary = "rule tests pass (fast-math too)"
