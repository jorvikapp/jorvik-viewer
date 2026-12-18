"""The new interface's dialog rules (#703, the dialog audit and the owner's decisions of 2026-11-30).

Compiles scripts/check/test_newui_dialog.cpp with the host C++ compiler and runs it: Enter is the default (a
destructive one too, as the classic alerts: owner, 2026-12-05), Esc the safe answer (with a fallback when no button is named Cancel / Close / No), a dialog's
buttons laid out with the primary last and a notification's with it first (ssnewuidialogrules.h).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-dialog"
STAGE = "source"
DESCRIPTION = "dialog rules: Enter the default, Esc the safe answer, button order (compiled tests)"
GUARDS = "A dead Enter, a destructive Esc, or a dialog whose primary is not last."

RULES = "indra/newview/ssnewuidialogrules.h"
TEST = "scripts/check/test_newui_dialog.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(RULES)):
        result.fail("%s is missing" % RULES)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: dialog rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_dialog")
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
        result.summary = "dialog rule tests pass"
