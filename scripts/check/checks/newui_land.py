"""The native About this place window (#703, boards 27, 27b, 27c and 27d): indra/newview/ssnewuilandrules.h.

Compiles scripts/check/test_newui_land.cpp with the host C++ compiler (plain and -ffast-math) and runs it: the top
(the line under the name, the owner line, the chips), the actions and the more menu (a visitor, a buyer, the owner,
the region's owner), the tabs and where the top shows, About (the facts, the sale in words, deeding, the search
listing, the rating's box, the estate's rules), Permissions (the choices' flags, the switches' locks, what a visitor
reads), Access, Objects, Sound & media (the switches' locks, the kinds) and Environment (why it is locked, the summary,
the tracks' names, the sliders' values, the time of day).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-land"
STAGE = "source"
DESCRIPTION = "About this place: top, actions, all six tabs (compiled tests)"
GUARDS = ("An About this place that offers a change classic refuses (no GP_LAND_* power, the estate's lock) or stays "
          "open on a parcel classic would have closed.")

HEADER = "indra/newview/ssnewuilandrules.h"
TEST = "scripts/check/test_newui_land.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: land tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_land")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags +
                                   ["-I" + ctx.path("indra/newview"), ctx.path(TEST), "-o", exe],
                                   capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s: %s%s" % (tag, r.stdout, r.stderr))
                    return
                tested = True
    if tested:
        result.summary = "top / actions / tabs / About / Permissions / Access / Objects / Sound & media / Environment tests pass"
