"""The command surface (Ctrl+K), board 4 (#703, decision 1, rules 1.7, 5.5, 7.4).

Compiles scripts/check/test_newui_palette.cpp with the host C++ compiler and runs it: the browse path
of each result, the matched letters, the ranking with landmarks, which results pin, the arrow keys.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-palette"
STAGE = "source"
DESCRIPTION = ("command surface: browse path, matched letters, ranking with landmarks, pin and arrow rules (compiled "
               "tests)")
GUARDS = "A search result that does not say where to browse to it."

HEADER = "indra/newview/llcommandsurface.h"
TEST = "scripts/check/test_newui_palette.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the command surface's rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_palette")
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
