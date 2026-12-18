"""Pictures waiting to reach the GPU stay bound every frame until they are ready (#703).

In-game the Chat panel's Contacts never showed a friend's picture. The Vulkan UI texture cache
moves an upload on only while the image is bound (prepare, record, publish) and retires prepared
work not bound in the last frame at its 1 Hz sweep (llrendervkbackend.cpp); Contacts asked for
its pictures once a second, so every upload was retired between two asks. Pictures asked four
times a second (the column, People) lost the race only some of the time.

Compiles scripts/check/test_newui_pictures.cpp with the host C++ compiler and runs it: a picture
asked for is visited at every frame (even when asked once a second), with the largest area asked;
one nobody asked for in 3 s is let go; forget() drops one that arrived; the list is bounded.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-pictures"
STAGE = "source"
DESCRIPTION = "waiting pictures are re-asked until they reach the GPU (compiled tests)"
GUARDS = "Profile pictures that never arrive when a panel asks for them less often than every frame (the Contacts list), "\
         "that never come back once their copy was dropped, or that arrive late after a login-screen quit."

HEADER = "indra/newview/ssrmluiwaiting.h"
TEST = "scripts/check/test_newui_pictures.cpp"


def run(ctx, result):
    for rel in (HEADER, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the waiting picture tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_pictures")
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
        result.summary = "waiting picture tests pass"
