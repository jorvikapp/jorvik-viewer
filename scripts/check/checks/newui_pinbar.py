"""The new interface's pin bars (#703, decision 2, rule 1.8; boards 1, 1b, 5 and 5b), grown from the tool grid.

Compiles scripts/check/test_newui_pinbar.cpp with the host C++ compiler (plain, and with -ffast-math)
and runs it: the four default pins and the first start's seed from customised classic toolbars, the
saved string (garbage gives the defaults and is left alone; kept open and Open panel on pointing),
unpinning, the pin model's moves (a pin, a whole bar, merged onto an occupied edge), the names switch,
bar styles and Apply to all bars, the top bar's ids, "more", the Add slot, the pointing timer, Speak
held, where the bars and their tabs sit in each state (side bars centred, Full width strips), the
menu's rows, what the Stand up pill rides on and the first-login hint; drag and drop (ssnewuipindrag.h, task
11): the 3 dp threshold, the press / drag / drop / cancel machine and the click after it, the target under
the pointer, what lights up, the drop slot and the gap, the bar's ids, a whole bar merged, an empty
edge's outline; decision 17 (board 17): a side bar's grid (a column's places from half the edge, the
fit with More, the columns, fill order, names on one column, the surface's shape and reach, the drop
band and the slot in a grid); and (2026-11-29) the bottom bar's names while they fit, its icons in up
to three rows (fill order, More, its height, what it keeps clear, the slot in its rows).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-pinbar"
STAGE = "source"
DESCRIPTION = ("pin bars: defaults / seed / saved string / moves / styles / top bar / more / Add / pointing / hold / "
               "place / menu / stand input / hint (compiled tests)")
GUARDS = ("A new account without its four pins, a bar that opens on a passing pointer, a lost or overwritten pin list, Speak stuck on, "
          "a pin that cannot leave its bar, a style that does not apply, pins pushed off a bar with no way to them.")

HEADER = "indra/newview/ssnewuipinbar.h"
TEST = "scripts/check/test_newui_pinbar.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the pin bar's rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for tag, extra in (("plain", []), ("fast-math", ["-ffast-math"])):
                exe = os.path.join(tmp, "test_newui_pinbar_" + tag)
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + extra +
                                   ["-I" + ctx.path("indra/newview"), ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("(%s) %s%s" % (tag, r.stdout, r.stderr))
                    return
            tested = True
    if tested:
        result.summary = "rule tests pass (plain and fast-math)"
