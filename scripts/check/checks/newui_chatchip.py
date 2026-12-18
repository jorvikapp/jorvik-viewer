"""The new interface's chat chip (#703 task 15, board 2, decision 1, rule 4.7).

Compiles scripts/check/test_newui_chatchip.cpp with the host C++ compiler, with and without -ffast-math,
and runs it: the count (unread conversations plus requests), shown only while above 0, the 99+ cap, garbage
counts, the tip's words.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-chatchip"
STAGE = "source"
DESCRIPTION = "chat chip: count / label / tip rules (compiled tests)"
GUARDS = "A chip that counts messages instead of conversations or shows 0."

HEADER = "indra/newview/ssnewuichatchip.h"
TEST = "scripts/check/test_newui_chatchip.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the chip's tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for tag, flags in (("plain", []), ("fast", ["-ffast-math"])):
                exe = os.path.join(tmp, "test_" + tag)
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", *flags, "-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s build: %s%s" % (tag, r.stdout, r.stderr))
                    return
            tested = True
    if tested:
        result.summary = "tests pass (also -ffast-math)"
