"""Where a Ctrl+K result opens while the new interface runs (#703, round 3: the maintainer's report that the
command surface opened the classic windows' paths).

Compiles scripts/check/test_newui_search_route.cpp with the host C++ compiler and runs it: windows with a
native panel open it, Snapshot is camera mode, every Settings floater, tab and setting opens the native
Settings at its own row, and a window not rebuilt stays classic.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-search-route"
STAGE = "source"
DESCRIPTION = "Ctrl+K results open the new interface's panels, camera mode and Settings rows; classic fallbacks tested"
GUARDS = "A Ctrl+K result opening the classic window, or a Settings result landing on Settings' first page."

TEST = "scripts/check/test_newui_search_route.cpp"


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: search route tests not run")
        out = ""
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_search_route")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            out = r.stdout.strip()
    result.summary = out
