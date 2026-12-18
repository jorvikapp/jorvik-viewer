"""The new interface's cards top right and the bell (#703 task 14, board 2, decision 4, rules 9.3, 9.5, 9.7, 9.8).

Compiles scripts/check/test_newui_cards.cpp (indra/newview/ssnewuinoticequeue.h and the column's gaps in
indra/newview/ssnewuicolumn.h) with the host C++ compiler, plain and with -ffast-math (the Windows build is
/fp:fast), and runs it: at most three cards, oldest first, nothing shown moves for a newcomer; the rest in
the list; folding in place (group notices never); the bell counts cards only; answered cards stay gone;
actions in order of likelihood with Block, Mute and Report behind the more button; camera mode holds
them; a closed item's gap closes after a pause and never under the pointer; the column clear of a right
pin bar.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-cards"
STAGE = "source"
DESCRIPTION = ("Cards top right and the bell: at most three, list, folding, bell counts cards only, gaps close after a "
               "pause (compiled tests)")
GUARDS = "A request shown as a card, a newcomer pushing a dialog down, a bell that counts notes or the classic well, a gap that closes under the pointer."

QUEUE = "indra/newview/ssnewuinoticequeue.h"
COLUMN = "indra/newview/ssnewuicolumn.h"
TEST = "scripts/check/test_newui_cards.cpp"


def run(ctx, result):
    for rel in (QUEUE, COLUMN, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the cards' tests not run")
    else:
        for extra in ([], ["-ffast-math"]):  # the Windows build is /fp:fast
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_cards")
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
