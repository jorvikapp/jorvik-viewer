"""The notecard and script windows' editing model and colours (#703, board 28b): indra/newview/ssnewuicodeedit.h
(ssedit) and indra/newview/ssnewuicodesyntax.h (sssyntax).

Compiles scripts/check/test_newui_codeedit.cpp with the host C++ compiler (plain and -ffast-math) and runs it:
UTF-8 in and out (bad bytes, line breaks), the cursor's moves (words, Home, the goal column), selection, typing
and its undo groups (a space, a pause, the saved point), the classic editor's rules (Tab to the next stop of 4,
Backspace over a stop, auto-indent after '{', the '}' unindent, none of it in a notecard), paste and cut, the
byte limit (never inside a letter), find and replace (case, over lines, wrapping, one undo for all), embedded
items as one letter, and the colours of LSL and Luau (comments and strings over lines, numbers, the keyword
file's words, the preprocessor's directives). The script window's IDE parts in the editor (board 29): the two kinds
of problem mark (the check's and the save's), the many-place edit in one undo step (replaceEach), the linked edit a
rename types into (ssnewuicodelinked.h), the folds (ssnewuicodefold.h) and the rows they leave out, the paint of
followable names, uses and a jump's line. Source: the scroll bar's thumb drags and a press on its track jumps
there (SCROLL).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-codeedit"
STAGE = "source"
DESCRIPTION = "notecard/script editing model and colours: moves, undo, classic Tab/indent rules, limits, find, LSL/Luau spans, marks, linked edit, folds tested"
GUARDS = ("A script or notecard edited differently from the classic editor (Tab, Backspace over indent, auto-indent, "
          "the byte limit), an undo that does not come back to the saved text, a colour run that leaks over lines.")

HEADERS = ("indra/newview/ssnewuicodeedit.h", "indra/newview/ssnewuicodesyntax.h", "indra/newview/ssnewuicodelinked.h",
           "indra/newview/ssnewuicodefold.h")
TEST = "scripts/check/test_newui_codeedit.cpp"


def run(ctx, result):
    # the scroll bar takes the pointer (owner, 2026-12-07): its thumb drags, a press on the track jumps there
    with open(ctx.path("indra/newview/ssnewuicodeeditor.cpp"), encoding="utf-8") as f:
        ed = f.read()
    down = ed[ed.find('if (name == "ceDown")'):ed.find('if (name == "ceDbl")')]
    if 'IsClassSet("cetrack")' not in down or "thumbTo(" not in down:
        result.fail("SCROLL: a press on the editor's scroll bar must move it (ceDown: .cetrack, thumbTo)")
    if 'name == "ceMove" && mThumbDrag' not in ed:
        result.fail("SCROLL: dragging the editor's scroll bar thumb must scroll (ceMove while mThumbDrag)")
    for h in HEADERS:
        if not os.path.exists(ctx.path(h)):
            result.fail("%s is missing" % h)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: editing model tests not run")
        return
    for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_codeedit")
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
    result.summary = "editing model and colour tests pass"
