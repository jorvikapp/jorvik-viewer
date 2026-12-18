"""The native People panel to board 9 (#703, task 21, decision 7).

Compiles scripts/check/test_newui_people.cpp with the host C++ compiler and runs it: the default view
(Nearby), the view order and routing words, decision 19's place groups (first fit), by distance within each
and then by distance, the lines with their counts, the distance text, the marks after a name (at most two,
live first), the new account's age chip and the row's tooltip.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-people"
STAGE = "source"
DESCRIPTION = "People panel: default view, place groups, by distance, marks, age chip, tooltip (compiled tests)"
GUARDS = "A friend not marked by the friend colour; notes or age shown under @shownames."

HEADER = "indra/newview/ssnewuipeoplelist.h"
TEST = "scripts/check/test_newui_people.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: people tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_people")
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
        result.summary = "view / place / ordering / readout tests pass"
