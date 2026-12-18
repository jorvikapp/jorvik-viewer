"""The new interface's notes, top centre (#703 task 13, board 2, decision 4, rules 9.2, 2.6, 9.1).

Compiles scripts/check/test_newui_notes.cpp (indra/newview/ssnewuinoticequeue.h) with the host C++
compiler, plain and with -ffast-math (the Windows build is /fp:fast), and runs it: where a notification
goes (note, card, request, stream, classic), at most two notes, 6 s with the last 0.4 s fading, ordering,
held in camera mode, the opacity text never "nan".
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-notes"
STAGE = "source"
DESCRIPTION = "Notes top centre: routing, at most two, 6 s fade, ordering (compiled tests)"
GUARDS = ("A friend coming online as a note, a request or a card as a note, three notes at once, a note that never "
          "leaves.")

HEADER = "indra/newview/ssnewuinoticequeue.h"
TEST = "scripts/check/test_newui_notes.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the notes' tests not run")
    else:
        for extra in ([], ["-ffast-math"]):  # the Windows build is /fp:fast
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_notes")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                                   + extra + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed:\n" + c.stdout + c.stderr)
                    return
                r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
                if r.returncode:
                    result.fail(r.stdout + r.stderr)
                    return
        tested = True
    if tested:
        result.summary = "tests pass"
