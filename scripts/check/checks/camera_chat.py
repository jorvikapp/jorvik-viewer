"""Camera mode's chat line (#703, decision 9.2, boards 11 / 11b).

Compiles scripts/check/test_camera_chat.cpp with the host C++ compiler and runs it: the stream's count, fade,
pause and expiry, which log lines are new, the key routing (T opens, Enter sends and closes, Esc closes, every
key types while open, a held key is one press) and the field's state.

COLOUR: SSNewUIKit::chatColor, taken from ssnewuikitstyle.cpp and run (test_camera_chat_colour.cpp): 4.5:1 on
         the kit's surfaces in both themes, hue kept.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "camera-chat"
STAGE = "source"
DESCRIPTION = "camera mode's chat line: stream fade/count, key routing, field state, line colour contrast (tests)"
GUARDS = ("Enter that shoots while typing, keys that walk the avatar while the line is open, an unreadable "
          "chat line colour.")

HEADER = "indra/newview/sscamerachat.h"
TEST = "scripts/check/test_camera_chat.cpp"
COLOUR_TEST = "scripts/check/test_camera_chat_colour.cpp"
KIT = "indra/newview/ssnewuikitstyle.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: chat line tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        for flags, tag in (([], "plain"), (["-ffast-math"], "fast-math")):
            exe = os.path.join(tmp, "test_camera_chat_" + tag)
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                               + flags + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail("%s: %s%s" % (tag, r.stdout, r.stderr))
                return
        # COLOUR: the kit's chatColor, as shipped
        kit = _read(ctx, KIT)
        m = re.search(r"\nstd::string SSNewUIKit::chatColor\(.*?\n\}\n", kit, flags=re.S)
        if not m:
            result.fail("COLOUR: SSNewUIKit::chatColor not found in %s" % KIT)
            return
        with open(os.path.join(tmp, "chatcolour.inc"), "w", encoding="utf-8") as f:
            f.write(m.group(0))
        for flags, tag in (([], "plain"), (["-ffast-math"], "fast-math")):
            exe = os.path.join(tmp, "test_camera_chat_colour_" + tag)
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + tmp]
                               + flags + [ctx.path(COLOUR_TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("COLOUR: compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail("COLOUR %s: %s%s" % (tag, r.stdout, r.stderr))
                return
    result.summary = "tests pass (plain and fast-math)"
