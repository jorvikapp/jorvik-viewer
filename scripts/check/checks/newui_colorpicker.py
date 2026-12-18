"""The color picker in the new interface (#703, proposal 35, boards 42 and 42b).

Compiles scripts/check/test_newui_colorpicker.cpp with the host C++ compiler and runs it: classic's color math, the hex,
LSL vector and vector4 texts, the typed fields, the square's and the bar's markers, and the saved colors' empty slots,
rows, + Save, tips and menu (ssnewuicolorpickerrules.h).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-colorpicker"
STAGE = "source"
DESCRIPTION = "the color picker's rules: classic's color math, hex / LSL texts, typed fields, saved colors' rows and slots"
GUARDS = "The new picker computing a color differently from classic's, losing a palette slot, or showing rows the saved colors do not need."

RULES = "indra/newview/ssnewuicolorpickerrules.h"
TEST = "scripts/check/test_newui_colorpicker.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(RULES)):
        result.fail("%s is missing" % RULES)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: color picker tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_colorpicker")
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
        result.summary = "color picker rules tested"
