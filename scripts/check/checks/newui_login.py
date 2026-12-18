"""The login card (#703, login card task 2): the card's rules, tested on the host.

Compiles scripts/check/test_newui_login.cpp with the host C++ compiler and runs it: which surface shows (the card,
or the classic panel when the RmlUi host cannot run or the card's document never came up), what the card shows per
state (saved-account chips, the Options fold, Grid, Start in VR), the local errors (name first, then password), the
password and its stored-hash filler (never sent, never shown, replaced by typing), Remember me (a listed account
cannot be un-remembered), the Modern/Classic choice and UIRenderer, and the backdrop (the last screen with its
shade, drift and parallax, the Flow light; Classic the same, standing still; reduce motion stops it, an unfocused window
pauses it).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-login"
STAGE = "source"
DESCRIPTION = ("the login card's rules: surface, fields per state, errors, password filler, remember, choice, backdrop "
               "(compiled tests)")
GUARDS = ("A stored password's filler sent or shown as the password; a listed account un-remembered; the backdrop "
          "not telling Modern from Classic.")

HEADER = "indra/newview/ssnewuilogin.h"
TEST = "scripts/check/test_newui_login.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: login rule tests not run")
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_newui_login")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                            ctx.path(TEST), "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "login rule tests pass"
