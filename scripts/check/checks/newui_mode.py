"""The interface choice takes effect at login (#703, login card task 1): UIRenderer is the session's mode, read
at startup and changed between frames, with no restart.

Compiles scripts/check/test_newui_mode.cpp with the host C++ compiler and runs it: a request waits for the next
frame (the last one of a frame wins, asked away and back is nothing), what each change from -> to stops and starts
(nothing stopped while the host's RmlUi session is down or poisoned), when the host is wanted (the login card keeps
it in classic mode, a poisoned host never comes back) and when classic mode records nothing.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-mode"
STAGE = "source"
DESCRIPTION = "the interface renderer changes at login with no restart: mode transitions (compiled tests)"
GUARDS = "A mode change applied half way through a frame."

HEADER = "indra/newview/ssnewuimode.h"
TEST = "scripts/check/test_newui_mode.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: mode tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_mode")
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
        result.summary = "mode tests pass"
