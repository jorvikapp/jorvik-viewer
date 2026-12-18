"""The Chat history window (#703, board 36).

Compiles scripts/check/test_newui_history.cpp with the host C++ compiler, plain and with -ffast-math (the Windows build is
/fp:fast), and runs it: the list's sections (Today, Yesterday, Earlier this week, the month, month and year), a row's time,
the day line between days and the date chip, the "N of M" stepping and the "999+" count, the snippet with the match marked
(RML escaped, case-insensitive, cut around the first match) and the month calendar the date chip opens (grid, month stepping, titles).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-chat-history"
STAGE = "source"
DESCRIPTION = "chat history window: sections, labels, match count, marked snippet and calendar grid tested"
GUARDS = ("A conversation listed under the wrong day, a search count that shows 1000 instead of 999+, a match marked inside "
          "an escaped tag, or a calendar whose days sit under the wrong weekday.")

HEADER = "indra/newview/ssnewuihistoryrules.h"
TEST = "scripts/check/test_newui_history.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the chat history rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_history")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags +
                                   ["-I" + ctx.path("indra/newview"), ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed %s:\n%s%s" % (" ".join(flags), c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail(("fast-math: " if flags else "") + r.stdout + r.stderr)
                    return
            tested = True
    if tested:
        result.summary = "rule tests pass (plain and fast-math)"
