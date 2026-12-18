"""The native Profile panel (#703, board 9b, decision 7): indra/newview/ssnewuiprofilepage.h.

Compiles scripts/check/test_newui_profile.cpp with the host C++ compiler (plain and -ffast-math) and runs
it: the five tabs (no counts) and the words that open one, the Copy menu's rows (what each copies and
shows, the SLurl and the web profile link, truncation that never cuts a letter), the birth date and age
line, the interests chips, the actions (theirs in the card's order less Profile, Show on map only for a
friend who lets you find them; yours Change picture and Preview as others; the more menu with harm last),
the page (read / edit / preview), the changed fields and the footer text, what Save sends, the unsaved-close
decision and the notes saved as you type.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-profile"
STAGE = "source"
DESCRIPTION = "Profile panel: tabs, Copy rows, age, actions, edit / preview, footer, close, notes (compiled tests)"
GUARDS = "Profile rules drifting from the classic panel's (tabs, age, actions, unsaved changes lost on close)."

HEADER = "indra/newview/ssnewuiprofilepage.h"
TEST = "scripts/check/test_newui_profile.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: profile tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_profile")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags +
                                   ["-I" + ctx.path("indra/newview"), ctx.path(TEST), "-o", exe],
                                   capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s: %s%s" % (tag, r.stdout, r.stderr))
                    return
                tested = True
    if tested:
        result.summary = "tests pass"
