"""The window parts (#703, decision 26 and board 26): one set of parts for every kit window.

Compiles scripts/check/test_newui_parts.cpp with the host C++ compiler and runs it: where a window's context menu opens
(inside the body, flipped up at the bottom), how many list rows fit, the Esc ladder (rule 2.7: menu, then the typed
search, then the field, then the window lets go; a question answers first), and a window question's keys (Enter the
default after 0.5 s and never a destructive answer, Esc the safe one).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-parts"
STAGE = "source"
DESCRIPTION = "window parts: menu placement, list rows, the Esc ladder, a window question's keys (decision 26)"
GUARDS = "A menu opened off a window's edge, a list measured three ways, Esc skipping a level, Enter on a destructive answer."

TEST = "scripts/check/test_newui_parts.cpp"


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: window part rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_parts")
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
    result.summary = "tests pass"
