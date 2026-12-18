"""UI sounds in the new interface: indra/newview/ssnewuisoundrules.h.

Compiles scripts/check/test_newui_sounds.cpp with the host C++ compiler and runs it: which press or click in an RmlUi
document plays classic's UISndClick or UISndClickRelease, and which stay silent (fields, greyed controls, a window's
own surfaces).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-sounds"
STAGE = "source"
DESCRIPTION = "New interface UI sounds: which presses click, which stay silent"
GUARDS = "Buttons in the new interface and Photo Studio going silent, or fields and window backgrounds clicking."

HEADER = "indra/newview/ssnewuisoundrules.h"
TEST = "scripts/check/test_newui_sounds.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: sound rules tests not run")
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_newui_sounds")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                            ctx.path(TEST), "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n%s%s" % (c.stdout, c.stderr))
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    # an Edit <-> Land tool swap is silent: both yields call quietSwap, close and open honour it
    def rd(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    win = rd("indra/newview/ssnewuiwindow.cpp")
    bad = []
    if "!w->mQuietClose" not in win or "swapQuietUntil" not in win:
        bad.append("SWAPSOUND: close() and open() must stay silent for an Edit <-> Land swap (mQuietClose, swapQuietUntil)")
    for rel in ("indra/newview/ssnewuiedit.cpp", "indra/newview/ssnewuilandtools.cpp"):
        if "quietSwap(this)" not in rd(rel):
            bad.append("SWAPSOUND: %s hands over to the other tool window without quietSwap" % rel)
    if bad:
        result.fail("\n".join(bad))
        return
    result.summary = "sound rules tests pass, tool swaps silent"
