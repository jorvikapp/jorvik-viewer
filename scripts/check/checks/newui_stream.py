"""The new interface's stream: nearby chat over the world (#703, decision 6.6, rules 2.6, 6.5, 7.9, 8.6,
8.8 and 9.6; boards 1, 2, 7a, 7b and 8).

Compiles scripts/check/test_newui_stream.cpp with the host C++ compiler (plain and -ffast-math) and runs
it: the lines (five, 15 s, the fade), bursts folded into "x N", the pause in place with its count of new
lines, pointing with its grace, the place beside the Chat panel (side edge, above, below, its place while
closed, 48 dp above the bottom edge by default), the moved place, its drag and its saved form, and the
online line's text.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-stream"
STAGE = "source"
DESCRIPTION = "the stream (nearby chat over the world): lines / fold / pause / place / drag rules (compiled tests)"
GUARDS = "Nearby chat shown twice or not at all in the new interface, names that leak past RLVa."

HEADER = "indra/newview/sschatstream.h"
TEST = "scripts/check/test_newui_stream.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the stream's rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags, tag in (([], "plain"), (["-ffast-math"], "fast-math")):
                exe = os.path.join(tmp, "test_newui_stream_" + tag)
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                                   + flags + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s: %s%s" % (tag, r.stdout, r.stderr))
                    return
            tested = True
    if tested:
        result.summary = "rule tests pass (plain and fast-math)"
