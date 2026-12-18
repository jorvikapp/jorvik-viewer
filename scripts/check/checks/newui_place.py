"""The place field in the top bar (#703, board 1c, decision 1.1).

Compiles scripts/check/test_newui_place.cpp with the host C++ compiler, plain and with -ffast-math (the
Windows build is /fp:fast), and runs it: the short list while nothing is typed (favourites, six at most
then "Show N more", three recent places that are neither a favourite nor here, no repeats), the one
ranked list once something is typed (a full match first, then favourites, landmarks, places visited,
regions and the search row; eight rows at most, a late region row joins above the search row and keeps
the highlight), SLURL / Region/x/y/z / x/y/z read as one "Go to" row, the arrows and what Enter takes,
the star's state and its click (copy into Favourites; unstar moves to Landmarks), when an inventory
change re-indexes, and garbage input.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-place"
STAGE = "source"
DESCRIPTION = "place field: empty list, ranked list, SLURL rows, Enter, star and re-index rules (compiled tests)"
GUARDS = ("The place list showing the whole teleport history; landmarks not found by name; the star sending a "
          "favourite to the Trash.")

HEADER = "indra/newview/ssnewuiplacelist.h"
TEST = "scripts/check/test_newui_place.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the place field's rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_place")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags +
                                   ["-I" + ctx.path("indra/newview"), ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed %s:\n%s%s" % (" ".join(flags), c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail(("fast-math: " if flags else "") + r.stdout + r.stderr)
                    return
            tested = True
    if tested:
        result.summary = "rule tests pass (plain and fast-math)"
