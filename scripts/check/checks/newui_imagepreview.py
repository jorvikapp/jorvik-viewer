"""The chat image preview in the new interface (#703): an image from a chat link in a native window.

Compiles scripts/check/test_newui_imagepreview.cpp with the host C++ compiler and runs it: the window's title
from the link (its file name, else its host), the image fitted in its well (aspect kept, never past 1:1), the
checker behind it, the format's name, whether an animation plays, the more menu's own rows, when Save works and
that an error always says why (ssnewuiimagepreviewrules.h).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-imagepreview"
STAGE = "source"
DESCRIPTION = "the chat image preview's native window: rules tested; routed, the classic handlers, its keys and words"
GUARDS = "The new interface's chat image preview opening the classic window, skipping the link policy, or showing a blank on error."

RULES = "indra/newview/ssnewuiimagepreviewrules.h"
TEST = "scripts/check/test_newui_imagepreview.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(RULES)):
        result.fail("%s is missing" % RULES)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: image preview tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_imagepreview")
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
        result.summary = "image preview rules tested"
