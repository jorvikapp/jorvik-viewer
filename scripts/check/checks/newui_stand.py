"""The new interface's Stand up / Stop flying pill (#703, decision 5, board 1).

Compiles scripts/check/test_newui_stand.cpp with the host C++ compiler and runs it: when the pill
shows and what it says (the classic panel's button, in world, never in mouselook), greyed under
RLVa, 8 dp above the edge of the bar below it, the pointer on it keeping an open bar out, its glide.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-stand"
STAGE = "source"
DESCRIPTION = "Stand up / Stop flying pill: show / grey / place rules (compiled tests)"
GUARDS = "Someone sitting with no way to stand in the new interface; a pill that breaks under UI scale."

HEADER = "indra/newview/ssnewuistand.h"
TEST = "scripts/check/test_newui_stand.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the pill's rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_stand")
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
