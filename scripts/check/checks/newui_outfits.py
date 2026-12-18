"""The new interface's outfit windows (#703, decision 22, the design owner's of 2026-11-29): Appearance (the outfit
chooser) and Edit outfit.

Compiles scripts/check/test_newui_outfits.cpp with the host C++ compiler and runs it: the My Outfits tree as rows
(folders first, the given order, closed folders, the search), the worn outfit's word, the save buttons, the Wearing
list's groups and controls, the list geometry and the add list's choice (ssnewuioutfitsmodel.h).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-outfits"
STAGE = "source"
DESCRIPTION = "outfit chooser and Edit outfit: tree / search / worn word / save / Wearing groups (compiled tests)"
GUARDS = "An outfit worn on a press or by a selection; a wrong worn word or Wearing grouping in the outfit chooser."

HEADER = "indra/newview/ssnewuioutfitsmodel.h"
TEST = "scripts/check/test_newui_outfits.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: outfit tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_outfits")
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
        result.summary = "tree / search / worn word / save / Wearing tests pass"
