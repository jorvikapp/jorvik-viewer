"""The texture and material picker in the new interface (#703, proposal 32, boards 38 and 38b).

Compiles scripts/check/test_newui_texpicker.cpp with the host C++ compiler and runs it: the buttons each slot offers
(Default, Blank, Transparent, None), the sources (Inventory, On disk, Bake), the permission filter and its line, search,
the order of names, the folder tree, Recent, paging, the more menu's rows, when the faces preview and typed keys
(ssnewuitexpickerrules.h).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-texpicker"
STAGE = "source"
DESCRIPTION = "the texture and material picker's rules: slots, buttons, sources, permission filter, search, folder tree, Recent"
GUARDS = "The new picker offering an item the faces may not take, a button the slot does not take, or losing a classic function."

RULES = "indra/newview/ssnewuitexpickerrules.h"
TEST = "scripts/check/test_newui_texpicker.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(RULES)):
        result.fail("%s is missing" % RULES)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: texture picker tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_texpicker")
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
        result.summary = "texture picker rules tested"
