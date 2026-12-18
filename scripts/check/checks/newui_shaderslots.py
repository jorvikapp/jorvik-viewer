"""The RmlUi backend's shader slots: one slot per distinct shader, shared and counted (#703).

In-game the Chat panel's Contacts discs (a linear-gradient per person) never drew: the log had
"Could not generate decorator element data: div.pic < div#contactOption-N.krow" for every row.
CompileShader had no free slot: every llimage(... solid) icon took a slot of its own (all with the
same bytes) and a session filled the 128.

Compiles scripts/check/test_newui_shaderslots.cpp with the host C++ compiler and runs it:
identical shader data shares one slot, different data takes its own, a shared slot retires with
its last user, a retiring slot is neither reused nor revived, a full table refuses.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-shaderslots"
STAGE = "source"
DESCRIPTION = ("RmlUi shader slots: identical shaders share one counted slot, a shared slot retires with its last user, a "
               "full table refuses (compiled tests)")
GUARDS = "Gradients (the Chat panel's discs) silently refused once a session's solid icons used up the shader slots."

HEADER = "indra/newview/vkgfx/ssrmluishaderslots.h"
TEST = "scripts/check/test_newui_shaderslots.cpp"


def run(ctx, result):
    for rel in (HEADER, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the shader slot tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_shaderslots")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview/vkgfx"),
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
        result.summary = "shader slot tests pass"
