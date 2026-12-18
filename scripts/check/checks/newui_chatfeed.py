"""The chat lines the stream over the world and camera mode's chat line share (#703, decisions 6.4, 6.6 and 9.2;
boards 7a, 7b, 11 and 11b).

Compiles scripts/check/test_newui_chatfeed.cpp with the host C++ compiler (plain and -ffast-math) and runs it:
which nearby lines and messages to you show on each host, how a message to you is tagged (the lock and "IM", a
group's or conference's name, clipped by characters), the unread badge (9+), the conversations a reply can go
to (Tab: newest first, then nearby; Shift+Tab backwards; the same ring from the Chat panel's conversation list,
round without nearby where it is not on hand), the drafts kept per conversation, the chat line's Tab / Shift+Tab
/ Esc (lineKey: a name to complete first, a held key one step, Esc on an empty line back to nearby) and where a
line goes (an ended conversation sends nothing, never nearby).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-chatfeed"
STAGE = "source"
DESCRIPTION = ("shared chat lines (stream + camera mode): show / tag / unread / reply-target / send rules (compiled "
               "tests)")
GUARDS = "IMs missing from camera mode, a reply that goes to nearby chat when its conversation ended."

HEADER = "indra/newview/sschatfeed.h"
TEST = "scripts/check/test_newui_chatfeed.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the chat feed's rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags, tag in (([], "plain"), (["-ffast-math"], "fast-math")):
                exe = os.path.join(tmp, "test_newui_chatfeed_" + tag)
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                                   + flags + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s: %s%s" % (tag, r.stdout, r.stderr))
                    return
            tested = True
    if tested:
        result.summary = "rule tests pass (plain and fast-math)"
