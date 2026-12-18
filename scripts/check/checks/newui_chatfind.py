"""Find in a conversation: the Chat panel's find bar (#703, owner-approved 2026-11-29).

Compiles scripts/check/test_newui_chatfind.cpp with the host C++ compiler, with and without -ffast-math, and
runs it: case folding, a line's matches (its name, then its text), the "n of N" label, Enter / Shift+Enter
stepping, where the log scrolls to show a match, keeping the current match as the history changes, and the
bounded loading of older messages.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-chatfind"
STAGE = "source"
DESCRIPTION = "Chat panel find bar: folding, matches, count, stepping, scrolling, older messages (compiled tests)"
GUARDS = ("A find that miscounts or steps wrongly, loses the current match as history changes, or loads older "
          "messages without bound.")

HEADER = "indra/newview/ssnewuichatfind.h"
TEST = "scripts/check/test_newui_chatfind.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the find rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for extra in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_chatfind")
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
        result.summary = "find tests pass (fast-math too)"
