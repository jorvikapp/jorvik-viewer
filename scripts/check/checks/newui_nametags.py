"""Name tags and speech bubbles (#703, decision 20, boards 20 and 20b), in both interfaces.

Compiles scripts/check/test_newui_nametags.cpp with the host C++ compiler and runs it: the bubble's
lines (four at most, two a message, newest kept), their 15 s fade, their colours, the name's colour
precedence (RLVa's anonym, group, contact set, you, friend, blocked, Linden), the friend icon and the
typing dots.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-nametags"
STAGE = "source"
DESCRIPTION = "Name tags and speech bubbles: bubble, fade, colour and typing rules (compiled tests)"
GUARDS = "A tag that loses its friend mark or RLVa's anonym; a bubble that grows past ten lines."

HEADER = "indra/newview/llnametagrules.h"
TEST = "scripts/check/test_newui_nametags.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the name tag rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_nametags")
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
        result.summary = "rule tests pass"
