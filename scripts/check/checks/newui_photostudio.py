"""The new interface's Photo Studio rules (#703, decision 31, boards 37 to 37c): indra/newview/ssnewuiphotostudiorules.h.

Compiles scripts/check/test_newui_photostudio.cpp with the host C++ compiler (plain and -ffast-math) and runs it over the
real catalog (slphotostudiocatalog.h): the tabs and the groups each shows, a group's header switch and rows, the units (EV,
K, f-number, mm, percent), when a value counts as changed, what is absent and what greyed with its reason, folds and pins,
the grading switches without a master switch, a group's Reset keys and the look's caption.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-photostudio"
STAGE = "source"
DESCRIPTION = "Photo Studio (boards 37 to 37c): catalog -> tabs / groups / rows, units, changed, absent, folds, pins (compiled tests)"
GUARDS = ("A Photo Studio group that shows a reset button or sub-heading as a row, a setting that cannot apply left in view, "
          "exposure out of stops, a pin or fold rule broken, grading that keeps a master switch.")

HEADER = "indra/newview/ssnewuiphotostudiorules.h"
TEST = "scripts/check/test_newui_photostudio.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: Photo Studio rules tests not run")
        return
    for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_photostudio")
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
    result.summary = "tabs / groups / rows / units / changed / absent / folds / pins / grading tests pass"
