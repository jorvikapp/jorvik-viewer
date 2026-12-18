"""The maps of the new interface (#703, decision 38): the map element's mesh, the mini map and world map rules.

Compiles scripts/check/test_newui_maps.cpp with the host C++ compiler and runs it: the mesh sizes,
scene changes, and (as the tasks land) the mini map and world map models.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-maps"
STAGE = "source"
DESCRIPTION = "Maps: one mesh per map, mini map and world map rules (compiled tests)"
GUARDS = "A map mesh that grows without bound or rebuilds every frame; wrong map placement, heights, clusters, zoom or search rules."

HEADER = "indra/newview/ssnewuimapscene.h"
TEST = "scripts/check/test_newui_maps.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: map tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_maps")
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
        result.summary = "map tests pass"
