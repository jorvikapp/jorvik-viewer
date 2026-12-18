"""Contacts and permissions (#703, decision 21 A, board 21): indra/newview/ssnewuicontactmarks.h.

Compiles scripts/check/test_newui_contactmarks.cpp (plain and -ffast-math) and runs it: a friend's row
marks what they let you do (a pin, a pencil), packed at the right, none for a stranger, a group or a name
RLVa hides; the person card on a half-second rest, closed after a grace off the row and the card, kept by a
click, never while a button is held.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-contactmarks"
STAGE = "source"
DESCRIPTION = "Contacts marks (what a friend lets you do) and the person card on a rest (compiled tests)"
GUARDS = "A mark that shows what you let them (not what they let you), or a card that opens on a crossing."

HEADER = "indra/newview/ssnewuicontactmarks.h"
TEST = "scripts/check/test_newui_contactmarks.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: contact marks tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_contactmarks" + ("_fm" if flags else ""))
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags + ["-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed%s:\n" % (" (fast-math)" if flags else "") + c.stdout + c.stderr)
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail(("fast-math: " if flags else "") + r.stdout + r.stderr)
                    return
            tested = True
    if tested:
        result.summary = "tests pass (plain and fast-math)"
