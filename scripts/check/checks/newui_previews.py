"""The item previews in the new interface (#703, board r6 "Item previews"): indra/newview/ssnewuipreviewrules.h.

Compiles scripts/check/test_newui_previews.cpp with the host C++ compiler (plain and -ffast-math) and runs it:
the description and line cleaning, the animation's two buttons (the playing one is Stop, the other switches)
and its Details numbers, the window fitted to its content; the sound's times (current / length), the playhead
and a seek, the waveform's bars and the player's states; the gesture's steps drawn as groups and waits (start
times, words), moving and dragging a step, the wait's settings, the shortcut's keys (the classic choices), what
works when (the permission rules, preview, loading, Save after a change) and the unsaved-close question.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-previews"
STAGE = "source"
DESCRIPTION = "item previews: description cleaning, play buttons, Details, fitted height (compiled tests)"
GUARDS = ("Item preview rules drifting from the classic preview's (description cleaning, play buttons, Details, "
          "fitted height).")

HEADER = "indra/newview/ssnewuipreviewrules.h"
TEST = "scripts/check/test_newui_previews.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: preview tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_previews")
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
        result.summary = "preview rule tests pass"
