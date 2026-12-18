"""The person card and the person menu behind a name (#703, task 20, board 8, decision 7, rules 7.9
and 8.4): indra/newview/ssnewuipersoncard.h.

Compiles scripts/check/test_newui_person.cpp with the host C++ compiler (plain and -ffast-math) and
runs it: the card's face in order of likelihood (Message filled, Profile, Offer teleport, Pay), Add
friend for someone who is not a friend, a friend's three permissions, the rest behind the more button
with Remove friend, Block and Report as the last group; the right-click menu of board 8; Block and
Remove friend in the bad colour, Report not; nothing harmful on a face; RLVa's @shownames as the
classic nearby menu; the name, user name, picture and friend mark shown; the card, menu and submenu
kept inside the screen.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-person"
STAGE = "source"
DESCRIPTION = "person card and menu: rows per relation, harm last and red, RLVa, placement (compiled tests)"
GUARDS = "Block or Report on a card's face, Block not red or not last, a hidden name revealed under RLVa."

HEADER = "indra/newview/ssnewuipersoncard.h"
TEST = "scripts/check/test_newui_person.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: person card tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_person" + ("_fm" if flags else ""))
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags + ["-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed%s:\n" % (" (fast-math)" if flags else "") + c.stdout + c.stderr)
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail(("fast-math: " if flags else "") + r.stdout + r.stderr)
                    return
            tested = True
    if tested:
        result.summary = "tests pass (plain and fast-math)"
