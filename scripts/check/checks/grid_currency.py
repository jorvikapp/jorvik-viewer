"""The grid's own name for its money in the viewer's words, and Empty Trash without AIS.

Compiles scripts/check/test_grid_currency.cpp with the host C++ compiler and runs it. Also holds that emptying
a folder always reaches AISAPI::PurgeDescendents, which has the older message for grids without AIS (OpenSim).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "grid-currency"
STAGE = "source"
DESCRIPTION = "L$ becomes the grid's own money name; Empty Trash works without AIS"
GUARDS = "A grid's money shown as L$, or its name breaking window text; Empty Trash refused on OpenSim."

TEST = "scripts/check/test_grid_currency.cpp"
INVENTORY = "indra/newview/llviewerinventory.cpp"


def run(ctx, result):
    with open(ctx.path(INVENTORY), encoding="utf-8") as f:
        source = f.read()
    begin = source.index("LLAdmission purge_descendents_of(")
    body = source[begin:source.index("\n}\n", begin)]
    if "AISAPI::PurgeDescendents(" not in body or "AISAPI::isAvailable()" in body:
        result.fail("purge_descendents_of must call AISAPI::PurgeDescendents with or without AIS")
        return
    with open(ctx.path("indra/newview/jvgridcurrency.cpp"), encoding="utf-8") as f:
        currency = f.read()
        if 'std::string("OS$")' not in currency:
            result.fail("an OpenSim grid that does not name its money shows OS$, not Second Life's L$")
            return
        if 'info["CurrencySymbol"]' not in currency or "fromGridPage(grid)" not in currency:
            result.fail("a region that does not name its money: the grid's info page is asked (AviWorlds: AV$)")
            return
        if "sendMoneyBalanceRequest()" not in currency:
            result.fail("another grid, another purse: the balance is asked for when the grid changes")
            return
        if "gStatusBar->renameCurrency(" not in currency:
            result.fail("the top bar is made once: a new money name must reach LLStatusBar::renameCurrency")
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: the currency rules not run")
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_grid_currency")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", ctx.path(TEST), "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "currency rules pass; Empty Trash works without AIS"
