"""The new interface's layer editor (#703, decision 37, board 45b): one BOM layer's channels against the channels the
worn body shows, its tint, its status line and buttons.

Compiles scripts/check/test_newui_layeredit.cpp with the host C++ compiler and runs it (ssnewuilayereditrules.h).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-layeredit"
STAGE = "source"
DESCRIPTION = "layer editor: channels on the body / other channels / status line / buttons / tint (compiled tests)"
GUARDS = "A layer's channels shown against the wrong body, Save on with nothing changed, a wrong tint value."

HEADER = "indra/newview/ssnewuilayereditrules.h"
TEST = "scripts/check/test_newui_layeredit.cpp"


# Decision 26: a window's header is its icon and its title, then where it lives and close; nothing else (no label
# beside the title). An item's window shows the item's type icon.
HEADER_SOURCE = "indra/newview/ssnewuilayeredit.cpp"


def header_problems(ctx):
    with open(ctx.path(HEADER_SOURCE), encoding="utf-8") as f:
        text = f.read()
    problems = []
    if "setHeadStatus(" in text:
        problems.append("%s sets a label beside the header's title (decision 26: icon and title only)" % HEADER_SOURCE)
    if ".wtic" not in text:
        problems.append("%s shows no type icon in its header (decision 26)" % HEADER_SOURCE)
    return problems

def run(ctx, result):
    for p in header_problems(ctx):
        result.fail(p)
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: layer editor tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_layeredit")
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
        result.summary = "channels / status / buttons / tint tests pass"
