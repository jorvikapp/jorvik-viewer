"""The new interface's edges are anti-aliased (#703: rounded corners, borders, circles and drawn icons
looked pixellated at 1080p, UI scale 1).

RmlUi tessellates rounded boxes, borders and paths into plain triangles and leaves the edge
anti-aliasing to the backend (its GL3 reference renders its layers multisampled). Compiles
scripts/check/test_rmlui_msaa.cpp with the host C++ compiler and runs it: the sample count (4 at up
to 1.25 px per UI unit, 2 above, capped by memory and device support, no setting) and the flat-quad
test that keeps text, images and square boxes single-sampled.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "rmlui-msaa"
STAGE = "source"
DESCRIPTION = "the RmlUi layer draws anti-aliased: sample policy and flat-quad tests (compiled)"
GUARDS = "#703: the new interface's curved edges aliased (a wrong sample count, or multisampled flat quads)."

HEADER = "indra/newview/vkgfx/ssrmluimsaa.h"
TEST = "scripts/check/test_rmlui_msaa.cpp"


def run(ctx, result):
    for rel in (HEADER, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the anti-aliasing tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_rmlui_msaa")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview/vkgfx"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True, timeout=30)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    if tested:
        result.summary = "sample policy / flat-quad tests pass"
