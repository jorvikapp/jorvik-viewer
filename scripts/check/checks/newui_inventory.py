"""The native Inventory panel to board 6 (#703, task 19, decision 3.1).

Compiles scripts/check/test_newui_inventory.cpp with the host C++ compiler and runs it: the row menu's
actions per selection (Delete only for removable items), the "worn" word, the line-set icon for each
classic icon, the flat view's row label.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-inventory"
STAGE = "source"
DESCRIPTION = "Inventory panel: row menu actions, worn word, line icons (compiled tests)"
GUARDS = "A wrong row-menu action, icon or worn word in the Inventory panel's pure helpers."

HEADER = "indra/newview/ssnewuiinventoryrules.h"
TEST = "scripts/check/test_newui_inventory.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: inventory tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_inventory")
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
        result.summary = "menu / icon tests pass"
