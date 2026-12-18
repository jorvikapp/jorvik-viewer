"""The new interface's top bar (#703, board 1, decision 1, rules 1.4, 7.13, 8.3).

Compiles scripts/check/test_newui_bar_layout.cpp (indra/newview/ssnewuibarlayout.h) with the host C++
compiler, plain and with -ffast-math (the Windows build is /fp:fast), and runs it: three pills in Fit to
content, the command field on the window's centre line whatever the side pills' widths, 360 dp at most;
on a narrow window the field shrinks to 260 dp, then the place name narrows, the status parts fold (all
but the clock and the L$: bandwidth, ping and loss, parcel, gestures, camera and graphics presets,
media, volume, the frame rate last), the pins drop their names, the field becomes its icon, and last
the status area moves under the top bar. The keycap, the Menu's tip and the place chip's text are tested there
too.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-bar"
STAGE = "source"
DESCRIPTION = "top bar layout: three pills, field on the centre line, give-way order (compiled tests)"
GUARDS = ("The command field off the centre line or over a side pill; a narrow window that squeezes the status area "
          "or drops the clock.")

HEADER = "indra/newview/ssnewuibarlayout.h"
TEST = "scripts/check/test_newui_bar_layout.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the layout tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_bar_layout")
                comp = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags +
                                      ["-I" + ctx.path("indra/newview"), ctx.path(TEST), "-o", exe],
                                      capture_output=True, text=True)
                if comp.returncode:
                    result.fail("compile failed %s:\n%s%s" % (" ".join(flags), comp.stdout, comp.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s%s%s" % (" ".join(flags) + ": " if flags else "", r.stdout, r.stderr))
                    return
            tested = True
    if tested:
        result.summary = "layout tests pass (plain and fast-math)"
