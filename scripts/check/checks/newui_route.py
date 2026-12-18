"""The routing table (#703, task 18, decision 12, rule 11.4): native panels by default where they do the job
(People, Profile and Inventory; chat on the maintainer's flag).

Compiles scripts/check/test_newui_route.cpp with the host C++ compiler and runs it: which classic window
opens as a native panel per state (the new interface on / off / abandoned, the maintainer's development
flag for chat, the classic row's bypass), RLVa's refusal, the toolbar commands and the side panels.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-route"
STAGE = "source"
DESCRIPTION = ("routing table: native People and Inventory by default, chat on its flag, bypass, abandoned, login, RLVa "
               "(compiled tests)")
GUARDS = "A rebuilt panel hidden behind a development switch; a classic window opened twice; chat routed against its owner's flag; system lines lost from nearby chat."

HEADER = "indra/newview/ssnewuiwindowroute.h"
TEST = "scripts/check/test_newui_route.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: routing tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_route")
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
        result.summary = "routing tests pass"
